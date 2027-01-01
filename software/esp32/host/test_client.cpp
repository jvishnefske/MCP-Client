// Host tests of src/mcp_config, src/mcp_api and the main loop in src/wifi_client_main, with NVS,
// HTTP, WiFi, GPIO and the card reader replaced by the stand-ins in fake_idf/.
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

#include "check.h"
#include "esp_wifi.h"
#include "fake_idf.h"
#include "mcp_api.h"
#include "mcp_config.h"
#include "mfrc522_sim.h"
#include "nvs_flash.h"

extern "C" void app_main();
int check_current();

using fake_idf::http_reply;
using fake_idf::iso14443a_card;
using fake_idf::st;

namespace {

const std::string kToken = "tok_" + std::string(40, 'x');
const std::string kServer = "https://mcp.example.org:4443";

// GPIO pins of the client board (wifi_client_main.cpp).
constexpr int kRed = 17;
constexpr int kYellow = 18;
constexpr int kGreen = 19;
constexpr int kDisarmAlarm = 25;
constexpr int kPowerSwitch = 32;
constexpr int kMachinePower = 33;

void ProvisionNvs() {
  st().nvs.namespace_present = true;
  st().nvs.strings["wifi_ssid"] = "makeict";
  st().nvs.strings["wifi_pass"] = "correct horse";
  st().nvs.strings["server_url"] = kServer;
  st().nvs.strings["api_token"] = kToken;
  st().nvs.u32["client_id"] = 7;
}

mcp_config_t ValidConfig() {
  fake_idf::reset();
  ProvisionNvs();
  mcp_config_t cfg{};
  mcp_config_load(&cfg);
  fake_idf::reset();
  return cfg;
}

void TestConfigFromNvs(Checker& t) {
  fake_idf::reset();
  ProvisionNvs();
  mcp_config_t cfg{};
  t.check(mcp_config_load(&cfg) == ESP_OK);
  t.check(std::string(cfg.wifi_ssid.data()) == "makeict");
  t.check(std::string(cfg.wifi_password.data()) == "correct horse");
  t.check(std::string(cfg.server_url.data()) == kServer);
  t.check(std::string(cfg.api_token.data()) == kToken);
  t.check(cfg.client_id == 7);
  t.check(st().nvs.opened_namespace == "mcp");
  t.check(st().nvs.open_handles == 0);  // closed again
  t.check(fake_idf::logged("Settings read from NVS namespace 'mcp'"));

  // Missing keys fall back to the build-time (Kconfig) settings.
  fake_idf::reset();
  st().nvs.namespace_present = true;
  st().nvs.strings["api_token"] = kToken;
  t.check(mcp_config_load(&cfg) == ESP_OK);
  t.check(std::string(cfg.wifi_ssid.data()) == "myssid");
  t.check(std::string(cfg.wifi_password.data()).empty());
  t.check(std::string(cfg.server_url.data()) == "https://securitytest.makeict.org:4443");
  t.check(cfg.client_id == 1);

  // A value longer than its field is ignored, not truncated.
  fake_idf::reset();
  ProvisionNvs();
  st().nvs.strings["wifi_ssid"] = std::string(40, 's');
  t.check(mcp_config_load(&cfg) == ESP_OK);
  t.check(std::string(cfg.wifi_ssid.data()) == "myssid");
}

void TestConfigValidation(Checker& t) {
  mcp_config_t cfg{};
  // No NVS namespace and no token in the build: refused.
  fake_idf::reset();
  t.check(mcp_config_load(&cfg) == ESP_ERR_INVALID_ARG);
  t.check(fake_idf::logged("No NVS namespace 'mcp' (ESP_ERR_NVS_NOT_FOUND); using build-time settings"));
  t.check(fake_idf::logged("Missing or invalid API token"));

  struct Case {
    const char* key;
    std::string value;
    const char* message;
  };
  const std::array<Case, 4> cases = {{
      {"wifi_ssid", "", "Invalid WiFi SSID"},
      {"wifi_pass", "short", "Invalid WiFi password length or characters"},
      {"server_url", "http://mcp.example.org", "Invalid server URL (https:// is required)"},
      {"api_token", "tok with spaces and more than thirty-two chars", "Missing or invalid API token"},
  }};
  for (const Case& c : cases) {
    fake_idf::reset();
    ProvisionNvs();
    st().nvs.strings[c.key] = c.value;
    t.check(mcp_config_load(&cfg) == ESP_ERR_INVALID_ARG);
    t.check(fake_idf::logged(c.message));
  }
}

void TestVerify(Checker& t) {
  const mcp_config_t cfg = ValidConfig();
  struct Case {
    http_reply reply;
    mcp_auth_result expected;
  };
  const std::array<Case, 6> cases = {{
      {{ESP_OK, 200, R"({"authorized": "true"})"}, mcp_auth_result::granted},
      {{ESP_OK, 200, R"({"authorized": "false"})"}, mcp_auth_result::denied},
      {{ESP_OK, 200, R"({"authorized": true})"}, mcp_auth_result::granted},
      {{ESP_OK, 200, "<html>gateway</html>"}, mcp_auth_result::invalid},
      {{ESP_OK, 403, R"({"authorized": "true"})"}, mcp_auth_result::invalid},  // only HTTP 200 counts
      {{ESP_OK, 200, R"({"authorized": "true", "pad": ")" + std::string(600, 'p') + "\"}"},
       mcp_auth_result::invalid},  // longer than the response buffer
  }};
  for (const Case& c : cases) {
    fake_idf::reset();
    st().http.replies.push_back(c.reply);
    t.check(mcp_api_verify_nfc(cfg, "0a1b2c3d000000") == c.expected);
    t.check(st().http.requests.size() == 1);
    t.check(st().http.open_clients == 0);
  }
  // The request: https URL with client id and card id, bearer token, timeout, certificate bundle.
  const fake_idf::http_request& request = st().http.requests.back();
  t.check(request.url == kServer + "/api/clients/7/verify/0a1b2c3d000000");
  t.check(request.headers.at("Authorization") == "Bearer " + kToken);
  t.check(request.timeout_ms == 5000 && request.has_crt_bundle);
  t.check(fake_idf::logged(", response too long"));

  fake_idf::reset();
  st().http.replies.emplace_back(ESP_OK, 200, R"({"authorized": "true"})");
  mcp_api_verify_nfc(cfg, "0a1b2c3d000000");
  t.check(fake_idf::logged("Card accepted"));
  fake_idf::reset();
  st().http.replies.emplace_back(ESP_OK, 200, R"({"authorized": "false"})");
  mcp_api_verify_nfc(cfg, "0a1b2c3d000000");
  t.check(fake_idf::logged("Card denied"));
  fake_idf::reset();
  st().http.replies.emplace_back(ESP_OK, 200, R"({"other": 1})");
  mcp_api_verify_nfc(cfg, "0a1b2c3d000000");
  t.check(fake_idf::logged("Card response invalid"));
}

void TestVerifyTransport(Checker& t) {
  const mcp_config_t cfg = ValidConfig();
  // One failed attempt is retried.
  fake_idf::reset();
  st().http.replies.emplace_back(ESP_ERR_TIMEOUT, 0, "");
  st().http.replies.emplace_back(ESP_OK, 200, R"({"authorized": "true"})");
  t.check(mcp_api_verify_nfc(cfg, "0a1b2c3d") == mcp_auth_result::granted);
  t.check(st().http.requests.size() == 2);
  t.check(fake_idf::logged("Request attempt 1 failed: ESP_ERR_TIMEOUT"));
  // Two failed attempts: no third.
  fake_idf::reset();
  t.check(mcp_api_verify_nfc(cfg, "0a1b2c3d") == mcp_auth_result::invalid);
  t.check(st().http.requests.size() == 2);
  t.check(fake_idf::logged("Verify failed: ESP_ERR_TIMEOUT, HTTP 0"));
  t.check(st().http.open_clients == 0);
  // No client, or the header can't be set.
  fake_idf::reset();
  st().http.init_fails = true;
  t.check(mcp_api_verify_nfc(cfg, "0a1b2c3d") == mcp_auth_result::invalid);
  t.check(fake_idf::logged("Verify failed: ESP_FAIL"));
  fake_idf::reset();
  st().http.set_header_result = ESP_FAIL;
  st().http.replies.emplace_back(ESP_OK, 200, R"({"authorized": "true"})");
  t.check(mcp_api_verify_nfc(cfg, "0a1b2c3d") == mcp_auth_result::invalid);
  t.check(st().http.requests.empty() && st().http.open_clients == 0);
  // A card id that is not hex never reaches the network.
  fake_idf::reset();
  t.check(mcp_api_verify_nfc(cfg, "../admin") == mcp_auth_result::invalid);
  t.check(fake_idf::logged("Cannot build verify URL") && st().http.requests.empty());
  // A token that cannot form the Authorization header.
  mcp_config_t bad_token = cfg;
  bad_token.api_token.fill('\0');
  fake_idf::reset();
  t.check(mcp_api_verify_nfc(bad_token, "0a1b2c3d") == mcp_auth_result::invalid);
  t.check(fake_idf::logged("Verify failed: ESP_ERR_INVALID_ARG") && st().http.requests.empty());
  // Body delivered in one piece and in single bytes.
  for (size_t chunk : {size_t{1}, size_t{512}}) {
    fake_idf::reset();
    st().http.chunk = chunk;
    st().http.replies.emplace_back(ESP_OK, 200, R"({"authorized": "false"})");
    t.check(mcp_api_verify_nfc(cfg, "0a1b2c3d") == mcp_auth_result::denied);
  }
}

void TestDeauthorize(Checker& t) {
  mcp_config_t cfg = ValidConfig();
  fake_idf::reset();
  st().http.replies.emplace_back(ESP_OK, 200, "{}");
  t.check(mcp_api_deauthorize(cfg));
  t.check(st().http.requests.size() == 1 && st().http.requests[0].url == kServer + "/api/clients/7/deauthorize");
  t.check(st().http.requests[0].headers.at("Authorization") == "Bearer " + kToken);
  fake_idf::reset();
  st().http.replies.emplace_back(ESP_OK, 500, "");
  t.check(!mcp_api_deauthorize(cfg));
  t.check(fake_idf::logged("Deauthorize failed: ESP_OK, HTTP 500"));
  fake_idf::reset();
  t.check(!mcp_api_deauthorize(cfg));  // no answer at all
  t.check(st().http.requests.size() == 2);
  constexpr std::string_view kFtpServer = "ftp://mcp.example.org";
  cfg.server_url.fill('\0');
  std::ranges::copy(kFtpServer, cfg.server_url.begin());
  fake_idf::reset();
  t.check(!mcp_api_deauthorize(cfg));
  t.check(fake_idf::logged("Cannot build deauthorize URL") && st().http.requests.empty());
}

// ---- the main loop ----

// Runs app_main until the scenario's step function throws stop_app. step is called at every
// 100 ms main-loop delay with the number of that iteration.
// app_main never returns: only the scenario's stop_app ends it.
void RunUntilStopped() {
  bool stopped = false;
  try {
    app_main();
  } catch (const fake_idf::stop_app&) {
    stopped = true;
  }
  st().clock.on_delay = nullptr;
  if (!stopped) {
    throw std::logic_error("app_main returned");
  }
}

template <typename Step>
void RunApp(Step step) {
  int iteration = 0;
  st().clock.on_delay = [&iteration, &step](TickType_t ticks) {
    if (ticks == 1) {  // the 10 ms main-loop yield
      step(++iteration);
    }
  };
  RunUntilStopped();
}

size_t CountRequests(std::string_view part) {
  return static_cast<size_t>(std::ranges::count_if(
      st().http.requests, [part](const fake_idf::http_request& r) { return r.url.contains(part); }));
}

void TestAppInvalidSettings(Checker& t) {
  fake_idf::reset();
  fake_idf::mfrc522_sim chip;
  int waits = 0;
  st().clock.on_delay = [&waits](TickType_t ticks) {
    if (ticks != 100) {
      return;
    }
    waits++;
    if (waits == 3) {  // the 1 s idle loop of an unprovisioned client
      throw fake_idf::stop_app{};
    }
  };
  RunUntilStopped();
  t.check(waits == 3);
  t.check(fake_idf::logged("Invalid settings; provision the 'mcp' NVS namespace"));
  t.check(st().gpio.level[kRed] == 1 && st().gpio.level[kYellow] == 0 && st().gpio.level[kGreen] == 0);
  t.check(st().wifi.starts == 0);  // never joins a network with unusable settings
  t.check(chip.regs[0x2A] == std::byte{0x80});  // the reader was initialised (TModeReg TAuto)
  t.check(fake_idf::logged("Firmware Version: 0x92 = v2.0"));
}

void TestAppNvsRecovery(Checker& t) {
  // An NVS partition from a newer layout is erased and initialised again.
  fake_idf::reset();
  fake_idf::mfrc522_sim chip;
  st().nvs.flash_init_results = {ESP_ERR_NVS_NEW_VERSION_FOUND};
  ProvisionNvs();
  RunApp([](int) { throw fake_idf::stop_app{}; });
  t.check(st().nvs.erases == 1);
  t.check(fake_idf::logged("NVS partition unreadable"));
  // A partition that stays unreadable is fatal.
  fake_idf::reset();
  fake_idf::mfrc522_sim chip2;
  st().nvs.flash_init_results = {ESP_ERR_NVS_NO_FREE_PAGES, ESP_FAIL};
  bool aborted = false;
  try {
    app_main();
  } catch (const fake_idf::error_check_failed& e) {
    aborted = e.rc == ESP_FAIL && e.expression == "err";
  }
  t.check(aborted && st().nvs.erases == 1);
}

void TestAppWaitsForNetwork(Checker& t) {
  fake_idf::reset();
  fake_idf::mfrc522_sim chip;
  ProvisionNvs();
  st().wifi.access_point_up = false;
  bool blocked = false;
  try {
    app_main();
  } catch (const fake_idf::blocked_forever&) {
    blocked = true;
  }
  t.check(blocked);  // waits for an IP before it reads any badge
  t.check(st().wifi.ssid == "makeict" && st().wifi.password == "correct horse");
  t.check(st().wifi.mode == WIFI_MODE_STA && st().wifi.storage == WIFI_STORAGE_RAM);
  t.check(st().wifi.connect_calls == 1);  // on WIFI_EVENT_STA_START
  t.check(fake_idf::logged("Setting WiFi configuration SSID makeict..."));
}

// The badge scenario, one main-loop iteration at a time.
struct BadgeFlow {
  Checker& t;
  fake_idf::mfrc522_sim& chip;
  iso14443a_card& card;
  std::vector<int> power_at;  // machine power level seen at each iteration

  void Step(int i) {
    power_at.push_back(st().gpio.level[kMachinePower]);
    switch (i) {
    case 1:  // switch off, nothing powered: lights off
      t.check(fake_idf::logged("Connected to AP"));
      t.check(st().gpio.level[kRed] == 0 && st().gpio.level[kYellow] == 0 && st().gpio.level[kGreen] == 0);
      st().gpio.level[kPowerSwitch] = 1;
      break;
    case 2:  // switched on, no badge yet: red light asks for one
      t.check(st().gpio.level[kRed] == 1 && st().http.requests.empty());
      chip.card = &card;
      st().http.replies.emplace_back(ESP_OK, 200, R"({"authorized": "false"})");
      break;
    case 3:
      Denied();
      break;
    case 4:  // granted: alarm disarmed, green light, machine powered
      t.check(st().gpio.level[kMachinePower] == 1 && st().gpio.level[kDisarmAlarm] == 1);
      t.check(st().gpio.level[kGreen] == 1 && st().gpio.level[kYellow] == 0);
      t.check(st().clock.wdt_resets == 2);
      st().clock.now_us = 5900000;  // 4.9 s later: still within the current timeout
      break;
    case 5:
      t.check(st().gpio.level[kMachinePower] == 1);
      t.check(CountRequests("/deauthorize") == 0);
      st().clock.now_us = 6000001;  // more than 5 s since the machine was powered
      st().http.replies.emplace_back(ESP_OK, 200, "{}");
      break;
    case 6:
      TimedOut();
      break;
    case 7:  // granted again; then the switch goes off
      t.check(st().gpio.level[kMachinePower] == 1);
      st().gpio.level[kPowerSwitch] = 0;
      st().http.replies.emplace_back(ESP_OK, 200, "{}");
      break;
    case 8:
      t.check(st().gpio.level[kMachinePower] == 0);
      t.check(CountRequests("/deauthorize") == 2);
      throw fake_idf::stop_app{};
    default:
      throw fake_idf::stop_app{};
    }
  }

  // Badge denied: red blinks three times, machine stays off.
  void Denied() {
    t.check(std::ranges::count(st().clock.delays, TickType_t{30}) == 3);
    t.check(CountRequests("/verify/0a1b2c3d000000") == 1);
    t.check(st().gpio.level[kMachinePower] == 0 && st().gpio.level[kYellow] == 0);
    card.current = iso14443a_card::state::idle;  // badge presented again
    st().http.replies.emplace_back(ESP_OK, 200, R"({"authorized": "true"})");
    st().clock.now_us = 1000000;
  }

  // Timed out: powered off and the server told; then the WiFi drops and the client reconnects.
  void TimedOut() {
    t.check(st().gpio.level[kMachinePower] == 0 && st().gpio.level[kDisarmAlarm] == 0);
    t.check(st().gpio.level[kGreen] == 0);
    t.check(CountRequests("/deauthorize") == 1);
    fake_idf::post_event(WIFI_EVENT, WIFI_EVENT_STA_DISCONNECTED);
    t.check(st().wifi.connect_calls == 2);
    card.current = iso14443a_card::state::idle;
    st().http.replies.emplace_back(ESP_OK, 200, R"({"authorized": "true"})");
  }
};

void TestAppBadgeFlow(Checker& t) {
  fake_idf::reset();
  fake_idf::mfrc522_sim chip;
  ProvisionNvs();
  iso14443a_card card({0x0A, 0x1B, 0x2C, 0x3D}, 0x08, iso14443a_card::kind::mifare_classic);
  BadgeFlow flow{t, chip, card, {}};
  RunApp([&flow](int i) { flow.Step(i); });
  t.check(flow.power_at.size() == 8);
  t.check(CountRequests("/verify/") == 3);
  t.check(st().http.open_clients == 0);
}

void TestCurrentSensor(Checker& t) {
  fake_idf::reset();
  st().gpio.adc_raw = 2048;
  t.check(check_current() == 2048);
}

}  // namespace

void RunConfigTests(Checker& t) {
  TestConfigFromNvs(t);
  TestConfigValidation(t);
}

void RunApiTests(Checker& t) {
  TestVerify(t);
  TestVerifyTransport(t);
  TestDeauthorize(t);
}

void RunAppTests(Checker& t) {
  TestAppInvalidSettings(t);
  TestAppNvsRecovery(t);
  TestAppWaitsForNetwork(t);
  TestAppBadgeFlow(t);
  TestCurrentSensor(t);
}
