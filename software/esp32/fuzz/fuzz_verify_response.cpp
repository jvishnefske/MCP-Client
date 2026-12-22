// Arbitrary HTTP bodies for the verify endpoint. Must never crash, read past
// len (ASan), or grant access unless "authorized" is exactly "true" or true.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

#include "cJSON.h"
#include "fuzz_check.h"
#include "mcp_protocol.h"

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  // Exact-size heap copy without a terminator, so over-reads are caught.
  char* body = new char[size == 0 ? 1 : size];
  if (size > 0) {
    std::memcpy(body, data, size);
  }
  mcp_auth_result result = mcp_parse_verify_response(body, size);
  FUZZ_CHECK(result == MCP_AUTH_GRANTED || result == MCP_AUTH_DENIED || result == MCP_AUTH_INVALID);

  if (size > MCP_RESPONSE_MAX_LEN) {
    FUZZ_CHECK(result == MCP_AUTH_INVALID);
  } else if (result == MCP_AUTH_GRANTED) {
    // Independent check with cJSON's own parser on a terminated copy.
    std::string text(body, size);
    cJSON* root = cJSON_ParseWithLength(text.c_str(), text.size());
    FUZZ_CHECK(root != nullptr && cJSON_IsObject(root));
    const cJSON* item = cJSON_GetObjectItemCaseSensitive(root, "authorized");
    FUZZ_CHECK(cJSON_IsTrue(item) ||
               (cJSON_IsString(item) && std::strcmp(item->valuestring, "true") == 0));
    cJSON_Delete(root);
  }
  delete[] body;
  return 0;
}
