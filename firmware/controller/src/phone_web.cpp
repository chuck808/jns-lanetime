#include <Arduino.h>
#include <WiFi.h>
#include <esp_http_server.h>
#include <DNSServer.h>
#include <esp_wifi.h>
#include "phone_web.hpp"
#include "phone_page.hpp"

namespace phone {
using namespace jns;
static httpd_handle_t server=nullptr;
static portMUX_TYPE lock=portMUX_INITIALIZER_UNLOCKED;
static PhoneState current;
static PhoneRequest pending;
// Every name resolves to ST-1, and every unknown address redirects to the control page.
// Phones then see a "sign in to network" portal and open the page by themselves.
static DNSServer dns;
static bool dnsRunning=false;
constexpr uint8_t kMaxPhones=4;

// Serial diagnostics for the hotspot. Arduino-ESP32 2.x (IDF 4.4) reports no reason code
// when a phone leaves or fails the WPA2 handshake, so probe requests are logged as well:
// they show whether a phone's own transmissions reach ST-1 at all, and how strongly.
// The MagTag's USB serial buffer is only 64 bytes, so availableForWrite() cannot gate a
// whole line: print only while a serial monitor holds the port open.
static void logLine(const char* format,...) {
  if (!Serial) return;
  char line[120]; va_list args; va_start(args,format); vsnprintf(line,sizeof(line),format,args); va_end(args);
  Serial.println(line);
}
static bool probeDue(const uint8_t* mac) {
  static struct { uint8_t mac[6]; uint32_t at; } seen[8]={};
  const uint32_t now=millis();
  for (auto& s:seen) if (!memcmp(s.mac,mac,6)) {
    if (now-s.at<5000) return false;
    s.at=now; return true;
  }
  auto* oldest=&seen[0];
  for (auto& s:seen) if (s.at<oldest->at) oldest=&s;
  memcpy(oldest->mac,mac,6); oldest->at=now; return true;
}
static void wifiEvent(arduino_event_id_t event,arduino_event_info_t info) {
  switch (event) {
    case ARDUINO_EVENT_WIFI_AP_START: logLine("WIFI AP started"); break;
    case ARDUINO_EVENT_WIFI_AP_STOP: logLine("WIFI AP stopped"); break;
    case ARDUINO_EVENT_WIFI_AP_STACONNECTED: {
      const uint8_t* m=info.wifi_ap_staconnected.mac;
      logLine("WIFI joined %02x:%02x:%02x:%02x:%02x:%02x aid=%u (%u connected)",
        m[0],m[1],m[2],m[3],m[4],m[5],info.wifi_ap_staconnected.aid,WiFi.softAPgetStationNum());
      break;
    }
    case ARDUINO_EVENT_WIFI_AP_STADISCONNECTED: {
      const uint8_t* m=info.wifi_ap_stadisconnected.mac;
      logLine("WIFI left %02x:%02x:%02x:%02x:%02x:%02x aid=%u (no reason code in core 2.x)",
        m[0],m[1],m[2],m[3],m[4],m[5],info.wifi_ap_stadisconnected.aid);
      break;
    }
    case ARDUINO_EVENT_WIFI_AP_STAIPASSIGNED:
      logLine("WIFI address %s given out",IPAddress(info.wifi_ap_staipassigned.ip.addr).toString().c_str());
      break;
    case ARDUINO_EVENT_WIFI_AP_PROBEREQRECVED: {
      const uint8_t* m=info.wifi_ap_probereqrecved.mac;
      if (probeDue(m)) logLine("WIFI probe from %02x:%02x:%02x:%02x:%02x:%02x rssi=%d dBm",
        m[0],m[1],m[2],m[3],m[4],m[5],info.wifi_ap_probereqrecved.rssi);
      break;
    }
    default: break;
  }
}

void publish(const PhoneState& state) {
  portENTER_CRITICAL(&lock); current=state; portEXIT_CRITICAL(&lock);
}
PhoneRequest take() {
  portENTER_CRITICAL(&lock);
  PhoneRequest r=pending; pending.action=PhoneAction::None;
  portEXIT_CRITICAL(&lock); return r;
}
static esp_err_t page(httpd_req_t* req) {
  httpd_resp_set_hdr(req,"Cache-Control","no-store");
  httpd_resp_set_type(req,"text/html; charset=utf-8");
  return httpd_resp_send(req,kPhonePage,sizeof(kPhonePage)-1);
}
static esp_err_t status(httpd_req_t* req) {
  portENTER_CRITICAL(&lock); const PhoneState s=current; portEXIT_CRITICAL(&lock);
  // Newline-delimited fields keep controller messages out of HTML and JSON.
  const char* label="Fault";
  switch(s.state) {
    case State::Idle: label="Idle";break;
    case State::Preparing: label="Arming";break;
    case State::Armed: label="Armed";break;
    case State::Countdown: label="Countdown";break;
    case State::Running: label="Running";break;
    case State::Revealing: label="Revealing";break;
    case State::Complete: label="Finished";break;
    case State::Fault: break;
  }
  char out[800];
  snprintf(out,sizeof(out),"%08lx\n%lu\n%u\n%u\n%d\n%s\n%d\n%d\n%d\n%lu\n%s\n%s",
    (unsigned long)s.boot,(unsigned long)s.attempt,s.metres,s.lanes,s.flying,label,
    s.canArm,s.canCancel,s.startClear,(unsigned long)s.ms,s.finish,s.reason);
  auto append=[&](const Maintenance& m) {
    const size_t used=strlen(out);
    snprintf(out+used,sizeof(out)-used,"\n%u,%u,%u,%u,%lu,%lu,%lu,%lu,%lu",
      m.config.pwm,m.config.us,m.config.on,m.clear,(unsigned long)m.stats.raw,
      (unsigned long)m.stats.good,(unsigned long)m.stats.bad,(unsigned long)m.stats.last,
      (unsigned long)m.stats.shortest);
  };
  append(s.st); append(s.fn);
  const size_t used=strlen(out);
  snprintf(out+used,sizeof(out)-used,"\n%lu,%d,%d,%d,%d,%d,%lu,%lu,%lu,%lu,%lu,%lu\n%s",
    (unsigned long)s.revision,s.freeRide,s.cycling,s.editable,s.linked,s.waiting,
    (unsigned long)s.hold,(unsigned long)s.remaining,(unsigned long)s.starts,
    (unsigned long)s.finishes,(unsigned long)s.faults,(unsigned long)s.timeouts,s.feedback);
  httpd_resp_set_hdr(req,"Cache-Control","no-store");
  httpd_resp_set_type(req,"text/plain");
  return httpd_resp_sendstr(req,out);
}
static esp_err_t command(httpd_req_t* req) {
  // The custom header also ensures ordinary cross-origin forms cannot send a command.
  char view[64]; unsigned long boot,attempt; unsigned metres; char extra;
  if (httpd_req_get_hdr_value_str(req,"X-LaneTime-View",view,sizeof(view))!=ESP_OK ||
      sscanf(view,"%8lx/%10lu/%5u%c",&boot,&attempt,&metres,&extra)!=3 || metres>65535)
    return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Refresh the controller view");
  PhoneRequest r;

  char cmd[96]; unsigned long rev;
  unsigned action,target,operation,pwm,us,on,hold;
  if (httpd_req_get_hdr_value_str(req,"X-LaneTime-Command",cmd,sizeof(cmd))!=ESP_OK ||
      sscanf(cmd,"%10lu/%1u/%1u/%1u/%3u/%4u/%1u/%2u%c",&rev,&action,&target,&operation,&pwm,&us,&on,&hold,&extra)!=8 ||
      action<1 || action>6 || target>1 || pwm>128 || on>1)
    return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Invalid control");
  r.revision=rev; r.action=PhoneAction(action); r.target=target; r.operation=operation;
  r.config.pwm=pwm; r.config.on=on; r.config.us=us; r.seconds=hold;
  r.boot=boot; r.attempt=attempt; r.metres=metres; r.received=esp_timer_get_time();
  portENTER_CRITICAL(&lock);
  bool ok=pending.action==PhoneAction::None && r.applies(current,r.received);
  if (ok) pending=r;
  portEXIT_CRITICAL(&lock);
  httpd_resp_set_status(req,ok?"202 Accepted":"409 Conflict");
  return httpd_resp_sendstr(req,ok?"Queued":"Refresh state");
}
static esp_err_t portal(httpd_req_t* req,httpd_err_code_t) {
  httpd_resp_set_status(req,"302 Found");
  httpd_resp_set_hdr(req,"Location","http://192.168.4.1/");
  httpd_resp_set_hdr(req,"Cache-Control","no-store");
  return httpd_resp_send(req,nullptr,0);
}
void service() { if (dnsRunning) dns.processNextRequest(); }
uint8_t clients() { return WiFi.softAPgetStationNum(); }
void logState() {
  wifi_mode_t mode=WIFI_MODE_NULL; esp_wifi_get_mode(&mode);
  uint8_t primary=0; wifi_second_chan_t second; esp_wifi_get_channel(&primary,&second);
  logLine("WIFI mode=%d channel=%u phones=%u ap=%s",int(mode),primary,WiFi.softAPgetStationNum(),
    server?"up":"down");
}
void stop() {
  if (dnsRunning) { dns.stop(); dnsRunning=false; }
  if (server) { httpd_stop(server); server=nullptr; }
  take();
  WiFi.softAPdisconnect(true);
}
bool start(const char* name,const char* password) {
  WiFi.persistent(false);  // Never store the hotspot key in the Wi-Fi flash area.
  static bool hooked=false;
  if (!hooked) {
    WiFi.onEvent(wifiEvent); hooked=true;
    esp_wifi_set_event_mask(WIFI_EVENT_MASK_NONE);  // Also report probe requests.
  }
  WiFi.mode(WIFI_AP_STA);  // ESP-NOW runs on the station interface, phones join the AP.
  if (!WiFi.softAP(name,password,JNS_RADIO_CHANNEL,0,kMaxPhones)) {
    logLine("WIFI hotspot %s failed to start",name); return false;
  }
  logLine("WIFI hotspot %s on channel %u, up to %u phones, AP MAC %s",name,JNS_RADIO_CHANNEL,
    kMaxPhones,WiFi.softAPmacAddress().c_str());
  httpd_config_t cfg=HTTPD_DEFAULT_CONFIG();
  cfg.lru_purge_enable=true;
  cfg.task_priority=1;
  cfg.stack_size=8192;  // /status formats an 800-byte reply with many fields on this stack.
  if (httpd_start(&server,&cfg)!=ESP_OK) {server=nullptr;WiFi.softAPdisconnect(true);return false;}
  const httpd_uri_t routes[]={{"/",HTTP_GET,page,nullptr},{"/status",HTTP_GET,status,nullptr},
    {"/control",HTTP_POST,command,nullptr}};
  for (const auto& route:routes) if (httpd_register_uri_handler(server,&route)!=ESP_OK) {stop();return false;}
  if (httpd_register_err_handler(server,HTTPD_404_NOT_FOUND,portal)!=ESP_OK) {stop();return false;}
  dns.setErrorReplyCode(DNSReplyCode::NoError);
  dnsRunning=dns.start(53,"*",WiFi.softAPIP());
  return true;
}
}
