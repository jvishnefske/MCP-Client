// Host tests of lib/cpp_tools/GeneralUtils and GPIO.
#include <array>
#include <cstdint>
#include <string>
#include <vector>

#include "GPIO.h"
#include "GeneralUtils.h"
#include "check.h"
#include "esp_wifi.h"
#include "fake_idf.h"

namespace {

void TestHexDump(Checker& t) {
  fake_idf::reset();
  std::vector<uint8_t> data;
  for (int i = 0; i < 20; i++) {
    data.push_back(static_cast<uint8_t>('A' + i));
  }
  data[3] = 0x00;  // not printable
  data[4] = 0xFF;
  GeneralUtils::hexDump(data.data(), static_cast<uint32_t>(data.size()));
  const auto& logs = fake_idf::st().logs;
  t.check(logs.size() == 4);
  if (logs.size() == 4) {
    t.check(logs[0].text == "     00 01 02 03 04 05 06 07 08 09 0a 0b 0c 0d 0e 0f");
    t.check(logs[1].text == "     -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- --");
    t.check(logs[2].text == "0000 41 42 43 00 ff 46 47 48 49 4a 4b 4c 4d 4e 4f 50  ABC..FGHIJKLMNOP");
    // A short last line is padded so the ASCII column stays aligned.
    t.check(logs[3].text == "0010 51 52 53 54                                      QRST");
    t.check(logs[2].level == ESP_LOG_DEBUG && logs[2].tag == "GeneralUtils");
  }
  fake_idf::reset();
  GeneralUtils::hexDump(data.data(), 0);
  t.check(fake_idf::st().logs.size() == 2);  // the header only
  fake_idf::reset();
  GeneralUtils::hexDump(data.data(), 16);
  t.check(fake_idf::st().logs.size() == 3);
}

void TestWifiErrorToString(Checker& t) {
  t.check(std::string(GeneralUtils::wifiErrorToString(ESP_OK)) == "ESP_OK (received SYSTEM_EVENT_STA_GOT_IP event)");
  t.check(std::string(GeneralUtils::wifiErrorToString(UINT8_MAX)) == "Not Connected (default value)");
  t.check(std::string(GeneralUtils::wifiErrorToString(WIFI_REASON_UNSPECIFIED)) == "WIFI_REASON_UNSPECIFIED");
  t.check(std::string(GeneralUtils::wifiErrorToString(WIFI_REASON_NO_AP_FOUND)) == "WIFI_REASON_NO_AP_FOUND");
  t.check(std::string(GeneralUtils::wifiErrorToString(WIFI_REASON_INVALID_PMKID)) == "WIFI_REASON_INVALID_PMKID");
  t.check(std::string(GeneralUtils::wifiErrorToString(WIFI_REASON_CONNECTION_FAIL)) == "WIFI_REASON_CONNECTION_FAIL");
  t.check(std::string(GeneralUtils::wifiErrorToString(12)) == "Unknown WiFi reason");  // 12 is not assigned
}

void TestStrings(Checker& t) {
  std::string encoded;
  t.check(GeneralUtils::base64Encode("Many hands", &encoded));
  t.check(encoded == "TWFueSBoYW5kcw==");
  std::string decoded;
  t.check(GeneralUtils::base64Decode(encoded, &decoded));
  t.check(decoded == "Many hands");
  t.check(GeneralUtils::split("a,b,,c", ',') == std::vector<std::string>({"a", "b", "", "c"}));
  t.check(GeneralUtils::trim("  door  ") == "door");
  t.check(GeneralUtils::trim("   ") == "   ");
  std::string mixed = "MakeICT";
  t.check(GeneralUtils::toLower(mixed) == "makeict");
  t.check(GeneralUtils::endsWith("path/", '/'));
  t.check(!GeneralUtils::endsWith("path", '/'));
  std::array<uint8_t, 4> ip = {192, 0, 2, 20};  // RFC 5737 documentation address
  t.check(GeneralUtils::ipToString(ip.data()) == "192.0.2.20");
  t.check(std::string(GeneralUtils::errorToString(ESP_ERR_NVS_NOT_FOUND)) == "ESP_ERR_NVS_NOT_FOUND");
  t.check(std::string(GeneralUtils::errorToString(ESP_ERR_WIFI_SSID)) == "ESP_ERR_WIFI_SSID");
  t.check(std::string(GeneralUtils::errorToString(0x7777)) == "Unknown ESP_ERR error");
  fake_idf::reset();
  GeneralUtils::dumpInfo();
  t.check(fake_idf::logged("Free heap: 123456"));
  t.check(fake_idf::logged("Chip Info: Model: 1, cores: 2, revision: 3"));
}

void TestGpio(Checker& t) {
  fake_idf::reset();
  ESP32CPP::GPIO::setOutput(GPIO_NUM_21);
  ESP32CPP::GPIO::high(GPIO_NUM_21);
  t.check(fake_idf::st().gpio.level[21] == 1 && ESP32CPP::GPIO::read(GPIO_NUM_21));
  ESP32CPP::GPIO::low(GPIO_NUM_21);
  t.check(!ESP32CPP::GPIO::read(GPIO_NUM_21));
  std::array<gpio_num_t, 4> pins = {GPIO_NUM_4, GPIO_NUM_5, GPIO_NUM_12, GPIO_NUM_13};
  ESP32CPP::GPIO::writeByte(pins.data(), 0x09, 4);
  t.check(fake_idf::st().gpio.level[4] == 1 && fake_idf::st().gpio.level[5] == 0);
  t.check(fake_idf::st().gpio.level[12] == 0 && fake_idf::st().gpio.level[13] == 1);
  t.check(ESP32CPP::GPIO::inRange(GPIO_NUM_39) && !ESP32CPP::GPIO::inRange(GPIO_NUM_MAX));
  ESP32CPP::GPIO::setInterruptType(GPIO_NUM_4, GPIO_INTR_NEGEDGE);
  ESP32CPP::GPIO::interruptEnable(GPIO_NUM_4);
  t.check(fake_idf::st().gpio.interrupt_type[4] == GPIO_INTR_NEGEDGE && fake_idf::st().gpio.interrupt_enabled[4]);
  ESP32CPP::GPIO::interruptDisable(GPIO_NUM_4);
  t.check(!fake_idf::st().gpio.interrupt_enabled[4]);
  ESP32CPP::GPIO::setInput(GPIO_NUM_4);
  t.check(fake_idf::st().gpio.direction[4] == GPIO_MODE_INPUT);
  fake_idf::st().gpio.set_level_result = ESP_ERR_INVALID_ARG;
  ESP32CPP::GPIO::write(GPIO_NUM_21, true);
  t.check(fake_idf::logged("<< gpio_set_level: pin=21, rc=258 ESP_ERR_INVALID_ARG"));
}

}  // namespace

void RunGeneralUtilsTests(Checker& t) {
  TestHexDump(t);
  TestWifiErrorToString(t);
  TestStrings(t);
  TestGpio(t);
}
