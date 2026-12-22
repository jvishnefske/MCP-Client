// Unit tests for lib/mcp_client/mcp_protocol, built on a host (C++20).
#include <array>
#include <cstdint>
#include <cstring>
#include <iostream>
#include <source_location>
#include <string>
#include <string_view>
#include <vector>

#include "mcp_protocol.h"

namespace {

class Checker {
public:
  void check(bool ok, std::source_location where = std::source_location::current()) {
    if (!ok) {
      std::cout << where.file_name() << ':' << where.line() << ": FAILED in " << where.function_name() << '\n';
      failures_++;
    }
  }

  int failures() const { return failures_; }

private:
  int failures_ = 0;
};

mcp_auth_result Parse(std::string_view body) {
  return mcp_parse_verify_response(body.data(), body.size());
}

const std::string kToken(43, 'A');

void TestUidFormat(Checker& t) {
  // A zero byte inside the UID must not cut it short (the old strncpy did).
  const std::array<uint8_t, 7> uid = {0x04, 0x00, 0xA1, 0xFF, 0x10, 0x00, 0x7B};
  std::array<char, 15> out{};
  t.check(mcp_format_uid(uid.data(), uid.size(), out.data(), out.size()));
  t.check(std::string_view(out.data()) == "0400a1ff10007b");
  t.check(!mcp_format_uid(uid.data(), uid.size(), out.data(), 14));  // no room for the terminator
  t.check(!mcp_format_uid(uid.data(), 0, out.data(), out.size()));
  const std::array<uint8_t, 11> eleven{};
  std::array<char, 32> big{};
  t.check(!mcp_format_uid(eleven.data(), eleven.size(), big.data(), big.size()));
}

void TestNfcId(Checker& t) {
  t.check(mcp_valid_nfc_id("0400a1ff10007b"));
  t.check(mcp_valid_nfc_id("ABCDEF0123456789abcd"));    // 20 characters
  t.check(!mcp_valid_nfc_id("ABCDEF0123456789abcde"));  // 21
  t.check(!mcp_valid_nfc_id(""));
  t.check(!mcp_valid_nfc_id("12/../34"));
  t.check(!mcp_valid_nfc_id("12 34"));
  t.check(!mcp_valid_nfc_id(nullptr));
}

void TestServerUrl(Checker& t) {
  t.check(mcp_valid_server_url("https://securitytest.makeict.org:4443"));
  t.check(mcp_valid_server_url("https://10.0.0.5:5000/"));
  t.check(mcp_valid_server_url("https://mcp.example.org"));
  // Requests carry the client's API token, so clear-text http is refused.
  t.check(!mcp_valid_server_url("http://10.0.0.5:5000/"));
  t.check(!mcp_valid_server_url("HTTPS://mcp.example.org"));
  t.check(!mcp_valid_server_url("ftp://mcp.example.org"));
  t.check(!mcp_valid_server_url("https://"));
  t.check(!mcp_valid_server_url("https://user@host"));
  t.check(!mcp_valid_server_url("https://host/path"));
  t.check(!mcp_valid_server_url("https://host:0"));
  t.check(!mcp_valid_server_url("https://host:65536"));
  t.check(!mcp_valid_server_url("https://host:123456"));
  t.check(!mcp_valid_server_url("https://host?x=1"));
  t.check(!mcp_valid_server_url("https://.host"));
  t.check(!mcp_valid_server_url("https://host-"));
  t.check(!mcp_valid_server_url(nullptr));
  t.check(!mcp_valid_server_url(("https://" + std::string(160, 'a')).c_str()));
}

void TestUrls(Checker& t) {
  std::array<char, 128> out{};
  t.check(mcp_verify_url(out.data(), out.size(), "https://mcp.example.org/", 3, "0400a1ff10007b"));
  t.check(std::string_view(out.data()) == "https://mcp.example.org/api/clients/3/verify/0400a1ff10007b");
  t.check(mcp_deauthorize_url(out.data(), out.size(), "https://h:443", 4294967295u));
  t.check(std::string_view(out.data()) == "https://h:443/api/clients/4294967295/deauthorize");
  t.check(mcp_deauthorize_url(out.data(), out.size(), "https://h", 0));
  t.check(std::string_view(out.data()) == "https://h/api/clients/0/deauthorize");
  t.check(!mcp_verify_url(out.data(), 20, "https://mcp.example.org", 3, "0400"));
  t.check(out[0] == '\0');
  // Exactly the length of the URL plus its terminator fits; one byte less does not.
  const std::string_view expected = "https://h/api/clients/7/verify/ab";
  t.check(mcp_verify_url(out.data(), expected.size() + 1, "https://h", 7, "ab"));
  t.check(!mcp_verify_url(out.data(), expected.size(), "https://h", 7, "ab"));
  t.check(!mcp_verify_url(out.data(), out.size(), "https://mcp.example.org", 3, "04/x"));
  t.check(!mcp_deauthorize_url(out.data(), out.size(), "mcp.example.org", 3));
  t.check(!mcp_deauthorize_url(nullptr, out.size(), "https://h", 3));
}

void TestApiToken(Checker& t) {
  t.check(mcp_valid_api_token(kToken.c_str()));
  t.check(mcp_valid_api_token("abcdefghijklmnopqrstuvwxyz-_0123"));          // 32
  t.check(mcp_valid_api_token(std::string(128, 'z').c_str()));
  t.check(!mcp_valid_api_token(std::string(129, 'z').c_str()));
  t.check(!mcp_valid_api_token("abcdefghijklmnopqrstuvwxyz-_012"));          // 31
  t.check(!mcp_valid_api_token((std::string(40, 'a') + "\r\nX-Evil: 1").c_str()));
  t.check(!mcp_valid_api_token((std::string(40, 'a') + "=").c_str()));
  t.check(!mcp_valid_api_token(nullptr));

  std::array<char, MCP_AUTH_HEADER_MAX_LEN> header{};
  t.check(mcp_bearer_header(header.data(), header.size(), kToken.c_str()));
  t.check(std::string_view(header.data()) == "Bearer " + kToken);
  t.check(mcp_bearer_header(header.data(), header.size(), std::string(128, 'q').c_str()));
  t.check(!mcp_bearer_header(header.data(), 7 + kToken.size(), kToken.c_str()));  // no room for NUL
  t.check(header[0] == '\0');
  t.check(!mcp_bearer_header(header.data(), header.size(), "short"));
  t.check(header[0] == '\0');
}

void TestVerifyResponse(Checker& t) {
  t.check(Parse(R"({"authorized": "true"})") == mcp_auth_result::granted);
  t.check(Parse(R"({"authorized": "false"})") == mcp_auth_result::denied);
  t.check(Parse(R"({"authorized": true})") == mcp_auth_result::granted);
  t.check(Parse(R"({"authorized": false, "error": "x"})") == mcp_auth_result::denied);
  // The old code dereferenced a missing item or a non-string value.
  t.check(Parse("{}") == mcp_auth_result::invalid);
  t.check(Parse(R"({"authorized": 1})") == mcp_auth_result::invalid);
  t.check(Parse(R"({"authorized": null})") == mcp_auth_result::invalid);
  t.check(Parse(R"({"authorized": "TRUE"})") == mcp_auth_result::invalid);
  t.check(Parse(R"({"Authorized": "true"})") == mcp_auth_result::invalid);
  t.check(Parse(R"(["authorized", "true"])") == mcp_auth_result::invalid);
  t.check(Parse(R"("true")") == mcp_auth_result::invalid);
  t.check(Parse("<html>502</html>") == mcp_auth_result::invalid);
  t.check(Parse("") == mcp_auth_result::invalid);
  t.check(mcp_parse_verify_response(nullptr, 3) == mcp_auth_result::invalid);
  // Body without a terminator: only len bytes may be read.
  const std::array<char, 13> cut = {'{', '"', 'a', 'u', 't', 'h', 'o', 'r', 'i', 'z', 'e', 'd', '"'};
  t.check(mcp_parse_verify_response(cut.data(), cut.size()) == mcp_auth_result::invalid);
  // Regression (fuzz_verify_response): object cut after ',' in an exact-size
  // heap buffer made cJSON 1.7.15 read one byte past the end.
  const std::string_view trailing_comma = R"({"autrd":true,)";
  const std::vector<char> exact(trailing_comma.begin(), trailing_comma.end());
  t.check(mcp_parse_verify_response(exact.data(), exact.size()) == mcp_auth_result::invalid);
  const std::string big = R"({"authorized": "true", "pad": ")" + std::string(600, 'x') + R"("})";
  t.check(Parse(big) == mcp_auth_result::invalid);  // over MCP_RESPONSE_MAX_LEN
}

void TestWifi(Checker& t) {
  t.check(mcp_valid_wifi_ssid("makeict"));
  t.check(mcp_valid_wifi_ssid(std::string(32, 's').c_str()));
  t.check(!mcp_valid_wifi_ssid(std::string(33, 's').c_str()));
  t.check(!mcp_valid_wifi_ssid(""));
  t.check(!mcp_valid_wifi_ssid(nullptr));
  t.check(mcp_valid_wifi_password(""));
  t.check(mcp_valid_wifi_password("12345678"));
  t.check(!mcp_valid_wifi_password("1234567"));
  t.check(mcp_valid_wifi_password(std::string(63, 'p').c_str()));
  t.check(mcp_valid_wifi_password(std::string(64, 'a').c_str()));
  t.check(!mcp_valid_wifi_password(std::string(64, 'p').c_str()));
  t.check(!mcp_valid_wifi_password(std::string(65, 'a').c_str()));
  t.check(!mcp_valid_wifi_password("pass\nword"));
  t.check(!mcp_valid_wifi_password(nullptr));
}

}  // namespace

int main() {
  Checker t;
  TestUidFormat(t);
  TestNfcId(t);
  TestServerUrl(t);
  TestUrls(t);
  TestApiToken(t);
  TestVerifyResponse(t);
  TestWifi(t);
  if (t.failures() != 0) {
    std::cout << t.failures() << " check(s) failed\n";
    return 1;
  }
  std::cout << "all protocol tests passed\n";
  return 0;
}
