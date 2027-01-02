// Server URL, client id, NFC id and API token from arbitrary bytes. Built URLs
// and headers must fit the buffer, start with the validated parts and contain
// nothing else.
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "fuzz_check.h"
#include "mcp_protocol.h"

namespace {

constexpr char GUARD = 0x7f;  // written past out_size; must survive every call

void check_url(std::string_view url) {
  fuzz_check(url.size() < MCP_URL_MAX_LEN);
  fuzz_check(url.starts_with("https://"));
  fuzz_check(url.find_first_of("?#@ \t\r\n\\") == std::string_view::npos);
}

void check_nfc(std::string_view nfc) {
  fuzz_check(!nfc.empty());
  fuzz_check(nfc.size() <= MCP_NFC_ID_MAX_LEN);
  fuzz_check(nfc.find_first_not_of("0123456789abcdefABCDEF") == std::string_view::npos);
}

void check_built(bool ok, const std::string& out, size_t out_size, bool inputs_ok, std::string_view expected) {
  fuzz_check(out[out_size] == GUARD);
  if (ok) {
    fuzz_check(inputs_ok);
    fuzz_check(std::string_view(out.c_str()) == expected);
  } else if (out_size > 0) {
    fuzz_check(out[0] == '\0');
    fuzz_check(!inputs_ok || expected.size() >= out_size);
  }
}

void check_token(const std::string& token, size_t out_size) {
  bool token_ok = mcp_valid_api_token(token.c_str());
  if (token_ok) {
    fuzz_check(token.size() >= MCP_API_TOKEN_MIN_LEN);
    fuzz_check(token.size() <= MCP_API_TOKEN_MAX_LEN);
    fuzz_check(token.find_first_not_of("ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_") ==
               std::string::npos);
  }
  std::string header(out_size + 1, GUARD);
  bool ok = mcp_bearer_header(header.data(), out_size, token.c_str());
  check_built(ok, header, out_size, token_ok, "Bearer " + token);
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  if (size < 5) {
    return 0;
  }
  uint32_t client_id = static_cast<uint32_t>(data[0]) | static_cast<uint32_t>(data[1]) << 8 |
                       static_cast<uint32_t>(data[2]) << 16 | static_cast<uint32_t>(data[3]) << 24;
  size_t out_size = data[4];  // 0..255, exercises truncation
  std::string rest(reinterpret_cast<const char*>(data + 5), size - 5);
  size_t split = rest.find('\n');
  std::string url = rest.substr(0, split);
  std::string nfc = split == std::string::npos ? std::string() : rest.substr(split + 1);
  // C strings stop at the first NUL, as on the device.
  url = url.c_str();
  nfc = nfc.c_str();

  bool url_ok = mcp_valid_server_url(url.c_str());
  bool nfc_ok = mcp_valid_nfc_id(nfc.c_str());
  if (url_ok) {
    check_url(url);
  }
  if (nfc_ok) {
    check_nfc(nfc);
  }

  std::string base = url;
  if (!base.empty() && base.back() == '/') {
    base.pop_back();
  }
  std::string id = std::to_string(client_id);

  std::string out(out_size + 1, GUARD);
  bool ok = mcp_verify_url(out.data(), out_size, url.c_str(), client_id, nfc.c_str());
  check_built(ok, out, out_size, url_ok && nfc_ok, base + "/api/clients/" + id + "/verify/" + nfc);

  std::string out2(out_size + 1, GUARD);
  ok = mcp_deauthorize_url(out2.data(), out_size, url.c_str(), client_id);
  check_built(ok, out2, out_size, url_ok, base + "/api/clients/" + id + "/deauthorize");

  // The second line doubles as an API token, the first as WiFi settings:
  // all of them are untrusted provisioning input.
  check_token(nfc, out_size);
  if (mcp_valid_wifi_ssid(url.c_str())) {
    fuzz_check(!url.empty());
    fuzz_check(url.size() <= MCP_WIFI_SSID_MAX_LEN);
  }
  if (mcp_valid_wifi_password(nfc.c_str())) {
    fuzz_check(nfc.empty() || (nfc.size() >= 8 && nfc.size() <= MCP_WIFI_PASS_MAX_LEN));
  }
  return 0;
}
