// Tests of the ESP-IDF stand-ins themselves: the log formatter behind ESP_LOGx.
#include <stdexcept>
#include <string>

#include "check.h"
#include "esp_log.h"
#include "fake_idf.h"

namespace {

const char* const TAG = "fake";

template <typename LogCall>
std::string Logged(LogCall log_call) {
  fake_idf::reset();
  log_call();
  return fake_idf::st().logs.empty() ? std::string("<none>") : fake_idf::st().logs.back().text;
}

template <typename LogCall>
bool Rejected(LogCall log_call) {
  fake_idf::reset();
  try {
    log_call();
  } catch (const std::invalid_argument&) {
    return fake_idf::st().logs.empty();
  }
  return false;
}

void TestConversions(Checker& t) {
  t.check(Logged([] { ESP_LOGI(TAG, "plain text"); }) == "plain text");
  t.check(Logged([] { ESP_LOGI(TAG, "%d|%i|%d", 42, -7, 0); }) == "42|-7|0");
  t.check(Logged([] { ESP_LOGI(TAG, "%u %x %X", 4000000000U, 0xbeefU, 0xbeefU); }) == "4000000000 beef BEEF");
  t.check(Logged([] { ESP_LOGI(TAG, "%x", -1); }) == "ffffffff");  // printf reads it as unsigned int
  t.check(Logged([] { ESP_LOGI(TAG, "%.2x:%.4x", 0x5, 0xab); }) == "05:00ab");
  t.check(Logged([] { ESP_LOGI(TAG, "[%2d][%-3d][%03d][%-4s]", 7, 7, -7, "ab"); }) == "[ 7][7  ][-07][ab  ]");
  t.check(Logged([] { ESP_LOGI(TAG, "%s=%.3s %c%%", "key", "value", 'Z'); }) == "key=val Z%");
  t.check(Logged([] { ESP_LOGW(TAG, "%ld %lu %zu", 5L, 6UL, sizeof(int)); }) == "5 6 4");
  t.check(Logged([] { ESP_LOGE(TAG, "%s", static_cast<const char*>(nullptr)); }) == "(null)");
  t.check(fake_idf::st().logs.back().level == ESP_LOG_ERROR && fake_idf::logged("(null)"));
}

void TestMisuseFailsTheTest(Checker& t) {
  t.check(Rejected([] { ESP_LOGI(TAG, "%d %d", 1); }));
  t.check(Rejected([] { ESP_LOGI(TAG, "%d", 1, 2); }));
  t.check(Rejected([] { ESP_LOGI(TAG, "%s", 1); }));
  t.check(Rejected([] { ESP_LOGI(TAG, "%d", "one"); }));
  t.check(Rejected([] { ESP_LOGI(TAG, "%c", "one"); }));
  t.check(Rejected([] { ESP_LOGI(TAG, "%f", 1); }));
  t.check(Rejected([] { ESP_LOGI(TAG, "%"); }));
}

}  // namespace

void RunFakeIdfTests(Checker& t) {
  TestConversions(t);
  TestMisuseFailsTheTest(t);
}
