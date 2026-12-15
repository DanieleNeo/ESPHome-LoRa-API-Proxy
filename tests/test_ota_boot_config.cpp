#include "../components/lora_api_wire/ota_boot_esp32.h"
#include <cassert>
#include <iostream>
int main(){esphome::lora_api_wire::ota::Esp32BootBackend b(true);assert(!b.exclusive_policy());std::cout<<"PASS: incompatible boot config rejected (no app-controlled rollback or eFuse anti-rollback)\n";}
