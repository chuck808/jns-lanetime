// MagTag Wi-Fi and ESP-NOW diagnostic. No LaneTime code: if a phone cannot join this,
// the problem lies outside the timing firmware.
//   NeoPixel 1: green = hotspot up, red = hotspot failed.
//   NeoPixel 2: blue while a phone is joined.
//   NeoPixel 3: flashes white on each ESP-NOW packet heard from another LaneTime unit.
#include <Arduino.h>
#include <WiFi.h>
#include <WebServer.h>
#include <esp_now.h>
#include <esp_wifi.h>
#include <Adafruit_NeoPixel.h>

#ifndef DIAG_EXPLICIT_APSTA
#define DIAG_EXPLICIT_APSTA 1  // WiFi.mode(WIFI_AP_STA) before the hotspot starts.
#endif
#ifndef DIAG_ESPNOW
#define DIAG_ESPNOW 1          // ESP-NOW on the station interface, broadcasting each second.
#endif
constexpr uint8_t kChannel=6;
const char* kName="LaneTime-DIAG";
const char* kKey="jnstest2";
Adafruit_NeoPixel pixels(4,1,NEO_GRB+NEO_KHZ800);
WebServer web(80);
volatile uint32_t heard=0, sentOk=0, sentFail=0;
bool apUp=false;
const uint8_t broadcast[6]={255,255,255,255,255,255};

void logLine(const char* format,...) {
  if (!Serial) return;
  char line[120]; va_list args; va_start(args,format); vsnprintf(line,sizeof(line),format,args); va_end(args);
  Serial.println(line);
}
void wifiEvent(arduino_event_id_t event,arduino_event_info_t info) {
  if (event==ARDUINO_EVENT_WIFI_AP_STACONNECTED) {
    const uint8_t* m=info.wifi_ap_staconnected.mac;
    logLine("JOINED %02x:%02x:%02x:%02x:%02x:%02x",m[0],m[1],m[2],m[3],m[4],m[5]);
  } else if (event==ARDUINO_EVENT_WIFI_AP_STADISCONNECTED) {
    const uint8_t* m=info.wifi_ap_stadisconnected.mac;
    logLine("LEFT   %02x:%02x:%02x:%02x:%02x:%02x",m[0],m[1],m[2],m[3],m[4],m[5]);
  } else if (event==ARDUINO_EVENT_WIFI_AP_STAIPASSIGNED) {
    logLine("ADDRESS %s",IPAddress(info.wifi_ap_staipassigned.ip.addr).toString().c_str());
  }
}
void onReceive(const uint8_t*,const uint8_t*,int) { ++heard; }
void onSent(const uint8_t*,esp_now_send_status_t s) { if (s==ESP_NOW_SEND_SUCCESS) ++sentOk; else ++sentFail; }

void setup() {
  Serial.begin(115200);
  pinMode(21,OUTPUT); digitalWrite(21,LOW);  // NeoPixel power.
  pixels.begin(); pixels.setBrightness(16); pixels.clear(); pixels.show();
  WiFi.persistent(false);
  WiFi.onEvent(wifiEvent);
  if (DIAG_EXPLICIT_APSTA) { WiFi.mode(WIFI_AP_STA); WiFi.setSleep(false); }
  apUp=WiFi.softAP(kName,kKey,kChannel,0,4);
  bool nowOk=false;
  if (DIAG_ESPNOW) {
    esp_wifi_set_channel(kChannel,WIFI_SECOND_CHAN_NONE);
    esp_now_peer_info_t peer{}; memcpy(peer.peer_addr,broadcast,6);
    peer.channel=kChannel; peer.ifidx=WIFI_IF_STA;
    nowOk=esp_now_init()==ESP_OK && esp_now_register_recv_cb(onReceive)==ESP_OK &&
      esp_now_register_send_cb(onSent)==ESP_OK && esp_now_add_peer(&peer)==ESP_OK;
  }
  web.on("/",[]{
    char page[300];
    snprintf(page,sizeof(page),"<!doctype html><meta name=viewport content='width=device-width'>"
      "<h2>MagTag diagnostic OK</h2><p>Phones joined: %u<br>ESP-NOW heard: %lu<br>Sent: %lu ok, %lu failed</p>",
      WiFi.softAPgetStationNum(),(unsigned long)heard,(unsigned long)sentOk,(unsigned long)sentFail);
    web.send(200,"text/html",page);
  });
  web.onNotFound([]{ web.sendHeader("Location","http://192.168.4.1/"); web.send(302); });
  web.begin();
  pixels.setPixelColor(0,apUp?pixels.Color(0,255,0):pixels.Color(255,0,0)); pixels.show();
  delay(1500);
  logLine("DIAG hotspot %s key %s channel %u: %s; ESP-NOW %s",kName,kKey,kChannel,apUp?"up":"FAILED",nowOk?"ok":"FAILED");
}
void loop() {
  web.handleClient();
  static uint32_t lastSend=0, lastLog=0, lastHeard=0;
  const uint32_t now=millis();
  if (now-lastSend>=1000) {
    lastSend=now;
    const uint8_t probe[8]={'D','I','A','G',0,0,0,0};  // Not a LaneTime packet: other units ignore it.
    if (DIAG_ESPNOW) esp_now_send(broadcast,probe,sizeof(probe));
    pixels.setPixelColor(1,WiFi.softAPgetStationNum()?pixels.Color(0,0,255):0);
    pixels.setPixelColor(2,heard!=lastHeard?pixels.Color(255,255,255):0); lastHeard=heard;
    pixels.show();
  }
  if (now-lastLog>=10000) {
    lastLog=now;
    wifi_mode_t mode; esp_wifi_get_mode(&mode);
    uint8_t ch=0; wifi_second_chan_t second; esp_wifi_get_channel(&ch,&second);
    logLine("DIAG mode=%d channel=%u phones=%u espnow heard=%lu sent=%lu failed=%lu",
      int(mode),ch,WiFi.softAPgetStationNum(),(unsigned long)heard,(unsigned long)sentOk,(unsigned long)sentFail);
  }
  delay(2);
}
