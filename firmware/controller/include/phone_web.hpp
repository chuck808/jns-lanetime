#pragma once
#include "phone.hpp"

namespace phone {
bool start(const char* name,const char* password);
void stop();
void publish(const jns::PhoneState& state);
jns::PhoneRequest take();
}
