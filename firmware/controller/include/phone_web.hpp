#pragma once
#include "phone.hpp"

namespace phone {
bool start(const char* name,const char* password);
void stop();
void publish(const jns::PhoneState& state);
jns::PhoneRequest take();
// Answers DNS for the captive portal; call from the loop.
void service();
// Phones currently joined to the hotspot.
uint8_t clients();
// One serial line: Wi-Fi mode, channel, phones joined, server state.
void logState();
}
