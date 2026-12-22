// UID bytes to hex: output must decode back to the input and fit the buffer.
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "fuzz_check.h"
#include "mcp_protocol.h"

static int hex_value(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  if (size < 1) {
    return 0;
  }
  size_t out_size = data[0] % 32;
  const uint8_t* uid = data + 1;
  size_t uid_len = size - 1;
  char out[33];
  std::memset(out, 'X', sizeof(out));
  bool ok = mcp_format_uid(uid, uid_len, out, out_size);
  bool expect = uid_len > 0 && uid_len <= MCP_UID_MAX_BYTES && out_size >= 2 * uid_len + 1;
  FUZZ_CHECK(ok == expect);
  if (!ok) {
    return 0;
  }
  FUZZ_CHECK(std::strlen(out) == 2 * uid_len);
  FUZZ_CHECK(mcp_valid_nfc_id(out) == (2 * uid_len <= MCP_NFC_ID_MAX_LEN));
  for (size_t i = 0; i < uid_len; i++) {
    int hi = hex_value(out[2 * i]);
    int lo = hex_value(out[2 * i + 1]);
    FUZZ_CHECK(hi >= 0 && lo >= 0);
    FUZZ_CHECK(static_cast<uint8_t>(hi << 4 | lo) == uid[i]);
  }
  for (size_t i = out_size; i < sizeof(out); i++) {
    FUZZ_CHECK(out[i] == 'X');
  }
  return 0;
}
