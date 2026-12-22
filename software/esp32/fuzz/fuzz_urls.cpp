// Server URL, client id and NFC id from arbitrary bytes. Built URLs must fit
// the buffer, start with the server URL and contain only validated parts.
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>

#include "fuzz_check.h"
#include "mcp_protocol.h"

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
    FUZZ_CHECK(url.size() < MCP_URL_MAX_LEN);
    FUZZ_CHECK(url.rfind("http://", 0) == 0 || url.rfind("https://", 0) == 0);
    FUZZ_CHECK(url.find_first_of("?#@ \t\r\n\\") == std::string::npos);
  }
  if (nfc_ok) {
    FUZZ_CHECK(!nfc.empty() && nfc.size() <= MCP_NFC_ID_MAX_LEN);
    FUZZ_CHECK(nfc.find_first_not_of("0123456789abcdefABCDEF") == std::string::npos);
  }

  std::string base = url;
  if (!base.empty() && base.back() == '/') {
    base.pop_back();
  }
  char id[16];
  std::snprintf(id, sizeof(id), "%lu", static_cast<unsigned long>(client_id));

  std::string out(out_size + 1, '\x7f');  // guard byte past out_size
  bool ok = mcp_verify_url(&out[0], out_size, url.c_str(), client_id, nfc.c_str());
  FUZZ_CHECK(out[out_size] == '\x7f');
  std::string expected = base + "/api/clients/" + id + "/verify/" + nfc;
  if (ok) {
    FUZZ_CHECK(url_ok && nfc_ok);
    FUZZ_CHECK(std::string(out.c_str()) == expected);
  } else if (out_size > 0) {
    FUZZ_CHECK(out[0] == '\0');
    FUZZ_CHECK(!url_ok || !nfc_ok || expected.size() >= out_size);
  }

  std::string out2(out_size + 1, '\x7f');
  ok = mcp_deauthorize_url(&out2[0], out_size, url.c_str(), client_id);
  FUZZ_CHECK(out2[out_size] == '\x7f');
  expected = base + "/api/clients/" + id + "/deauthorize";
  if (ok) {
    FUZZ_CHECK(url_ok && std::string(out2.c_str()) == expected);
  } else if (out_size > 0) {
    FUZZ_CHECK(out2[0] == '\0');
    FUZZ_CHECK(!url_ok || expected.size() >= out_size);
  }

  // WiFi settings use the same strings as untrusted provisioning input.
  if (mcp_valid_wifi_ssid(url.c_str())) {
    FUZZ_CHECK(!url.empty() && url.size() <= MCP_WIFI_SSID_MAX_LEN);
  }
  if (mcp_valid_wifi_password(nfc.c_str())) {
    FUZZ_CHECK(nfc.empty() || (nfc.size() >= 8 && nfc.size() <= MCP_WIFI_PASS_MAX_LEN));
  }
  return 0;
}
