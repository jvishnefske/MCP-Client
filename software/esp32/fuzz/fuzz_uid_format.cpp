// UID bytes to hex: output must decode back to the input and fit the buffer.
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "fuzz_check.h"
#include "mcp_protocol.h"

namespace {

int hex_value(char c) {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (c >= 'a' && c <= 'f') {
    return c - 'a' + 10;
  }
  return -1;
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  if (size < 1) {
    return 0;
  }
  size_t out_size = data[0] % 32;
  const uint8_t* uid = data + 1;
  size_t uid_len = size - 1;
  std::array<char, 33> out{};
  out.fill('X');
  bool ok = mcp_format_uid(uid, uid_len, out.data(), out_size);
  bool expect = uid_len > 0 && uid_len <= MCP_UID_MAX_BYTES && out_size >= 2 * uid_len + 1;
  fuzz_check(ok == expect);
  if (!ok) {
    return 0;
  }
  fuzz_check(strnlen(out.data(), out.size()) == 2 * uid_len);
  fuzz_check(mcp_valid_nfc_id(out.data()) == (2 * uid_len <= MCP_NFC_ID_MAX_LEN));
  for (size_t i = 0; i < uid_len; i++) {
    int hi = hex_value(out[2 * i]);
    int lo = hex_value(out[2 * i + 1]);
    fuzz_check(hi >= 0 && lo >= 0);
    fuzz_check(hi * 16 + lo == uid[i]);
  }
  for (size_t i = out_size; i < out.size(); i++) {
    fuzz_check(out[i] == 'X');
  }
  return 0;
}
