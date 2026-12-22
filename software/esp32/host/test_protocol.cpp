// Unit tests for lib/mcp_client/mcp_protocol, built on a host.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "mcp_protocol.h"

static int failures = 0;

#define CHECK(cond)                                                    \
  do {                                                                 \
    if (!(cond)) {                                                     \
      std::printf("%s:%d: FAILED: %s\n", __FILE__, __LINE__, #cond);   \
      failures++;                                                      \
    }                                                                  \
  } while (0)

static mcp_auth_result Parse(const std::string& body) {
  return mcp_parse_verify_response(body.data(), body.size());
}

static void TestUidFormat() {
  // A zero byte inside the UID must not cut it short (the old strncpy did).
  const uint8_t uid[7] = {0x04, 0x00, 0xA1, 0xFF, 0x10, 0x00, 0x7B};
  char out[15];
  CHECK(mcp_format_uid(uid, 7, out, sizeof(out)));
  CHECK(std::strcmp(out, "0400a1ff10007b") == 0);
  CHECK(!mcp_format_uid(uid, 7, out, 14));  // no room for the terminator
  CHECK(!mcp_format_uid(uid, 0, out, sizeof(out)));
  uint8_t eleven[11] = {0};
  char big[32];
  CHECK(!mcp_format_uid(eleven, sizeof(eleven), big, sizeof(big)));
}

static void TestNfcId() {
  CHECK(mcp_valid_nfc_id("0400a1ff10007b"));
  CHECK(mcp_valid_nfc_id("ABCDEF0123456789abcd"));    // 20 characters
  CHECK(!mcp_valid_nfc_id("ABCDEF0123456789abcde"));  // 21
  CHECK(!mcp_valid_nfc_id(""));
  CHECK(!mcp_valid_nfc_id("12/../34"));
  CHECK(!mcp_valid_nfc_id("12 34"));
  CHECK(!mcp_valid_nfc_id(nullptr));
}

static void TestServerUrl() {
  CHECK(mcp_valid_server_url("https://securitytest.makeict.org:4443"));
  CHECK(mcp_valid_server_url("http://10.0.0.5:5000/"));
  CHECK(mcp_valid_server_url("https://mcp.example.org"));
  CHECK(!mcp_valid_server_url("ftp://mcp.example.org"));
  CHECK(!mcp_valid_server_url("https://"));
  CHECK(!mcp_valid_server_url("https://user@host"));
  CHECK(!mcp_valid_server_url("https://host/path"));
  CHECK(!mcp_valid_server_url("https://host:0"));
  CHECK(!mcp_valid_server_url("https://host:65536"));
  CHECK(!mcp_valid_server_url("https://host:123456"));
  CHECK(!mcp_valid_server_url("https://host?x=1"));
  CHECK(!mcp_valid_server_url("https://.host"));
  CHECK(!mcp_valid_server_url(std::string("https://" + std::string(160, 'a')).c_str()));
}

static void TestUrls() {
  char out[128];
  CHECK(mcp_verify_url(out, sizeof(out), "https://mcp.example.org/", 3, "0400a1ff10007b"));
  CHECK(std::strcmp(out, "https://mcp.example.org/api/clients/3/verify/0400a1ff10007b") == 0);
  CHECK(mcp_deauthorize_url(out, sizeof(out), "http://h:80", 4294967295u));
  CHECK(std::strcmp(out, "http://h:80/api/clients/4294967295/deauthorize") == 0);
  CHECK(!mcp_verify_url(out, 20, "https://mcp.example.org", 3, "0400"));
  CHECK(out[0] == '\0');
  CHECK(!mcp_verify_url(out, sizeof(out), "https://mcp.example.org", 3, "04/x"));
  CHECK(!mcp_deauthorize_url(out, sizeof(out), "mcp.example.org", 3));
}

static void TestVerifyResponse() {
  CHECK(Parse("{\"authorized\": \"true\"}") == MCP_AUTH_GRANTED);
  CHECK(Parse("{\"authorized\": \"false\"}") == MCP_AUTH_DENIED);
  CHECK(Parse("{\"authorized\": true}") == MCP_AUTH_GRANTED);
  CHECK(Parse("{\"authorized\": false, \"error\": \"x\"}") == MCP_AUTH_DENIED);
  // The old code dereferenced a missing item or a non-string value.
  CHECK(Parse("{}") == MCP_AUTH_INVALID);
  CHECK(Parse("{\"authorized\": 1}") == MCP_AUTH_INVALID);
  CHECK(Parse("{\"authorized\": null}") == MCP_AUTH_INVALID);
  CHECK(Parse("{\"authorized\": \"TRUE\"}") == MCP_AUTH_INVALID);
  CHECK(Parse("{\"Authorized\": \"true\"}") == MCP_AUTH_INVALID);
  CHECK(Parse("[\"authorized\", \"true\"]") == MCP_AUTH_INVALID);
  CHECK(Parse("\"true\"") == MCP_AUTH_INVALID);
  CHECK(Parse("<html>502</html>") == MCP_AUTH_INVALID);
  CHECK(Parse("") == MCP_AUTH_INVALID);
  // Body without a terminator: only len bytes may be read.
  const char cut[] = {'{', '"', 'a', 'u', 't', 'h', 'o', 'r', 'i', 'z', 'e', 'd', '"'};
  CHECK(mcp_parse_verify_response(cut, sizeof(cut)) == MCP_AUTH_INVALID);
  // Regression (fuzz_verify_response): object cut after ',' in an exact-size
  // heap buffer made cJSON 1.7.15 read one byte past the end.
  const char trailing_comma[] = "{\"autrd\":true,";
  char* exact = new char[sizeof(trailing_comma) - 1];
  std::memcpy(exact, trailing_comma, sizeof(trailing_comma) - 1);
  CHECK(mcp_parse_verify_response(exact, sizeof(trailing_comma) - 1) == MCP_AUTH_INVALID);
  delete[] exact;
  std::string big = "{\"authorized\": \"true\", \"pad\": \"" + std::string(600, 'x') + "\"}";
  CHECK(Parse(big) == MCP_AUTH_INVALID);  // over MCP_RESPONSE_MAX_LEN
}

static void TestWifi() {
  CHECK(mcp_valid_wifi_ssid("makeict"));
  CHECK(mcp_valid_wifi_ssid(std::string(32, 's').c_str()));
  CHECK(!mcp_valid_wifi_ssid(std::string(33, 's').c_str()));
  CHECK(!mcp_valid_wifi_ssid(""));
  CHECK(mcp_valid_wifi_password(""));
  CHECK(mcp_valid_wifi_password("12345678"));
  CHECK(!mcp_valid_wifi_password("1234567"));
  CHECK(mcp_valid_wifi_password(std::string(63, 'p').c_str()));
  CHECK(mcp_valid_wifi_password(std::string(64, 'a').c_str()));
  CHECK(!mcp_valid_wifi_password(std::string(64, 'p').c_str()));
  CHECK(!mcp_valid_wifi_password("pass\nword"));
}

int main() {
  TestUidFormat();
  TestNfcId();
  TestServerUrl();
  TestUrls();
  TestVerifyResponse();
  TestWifi();
  if (failures != 0) {
    std::printf("%d check(s) failed\n", failures);
    return 1;
  }
  std::printf("all protocol tests passed\n");
  return 0;
}
