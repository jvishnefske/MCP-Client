// Arbitrary HTTP bodies for the verify endpoint. Must never crash, read past
// len (ASan), or grant access unless "authorized" is exactly "true" or true.
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "cJSON.h"
#include "fuzz_check.h"
#include "mcp_protocol.h"

namespace {

// Independent check with cJSON's own parser on a terminated copy.
bool cjson_grants(const std::vector<char>& body) {
  std::string text(body.data(), body.size());
  cJSON* root = cJSON_ParseWithLength(text.c_str(), text.size());
  if (root == nullptr) {
    return false;
  }
  const cJSON* item = cJSON_IsObject(root) ? cJSON_GetObjectItemCaseSensitive(root, "authorized") : nullptr;
  bool granted = cJSON_IsTrue(item) || (cJSON_IsString(item) && std::strcmp(item->valuestring, "true") == 0);
  cJSON_Delete(root);
  return granted;
}

}  // namespace

extern "C" int LLVMFuzzerTestOneInput(const uint8_t* data, size_t size) {
  // Exact-size heap copy without a terminator, so over-reads are caught.
  std::vector<char> body(data, data + size);
  mcp_auth_result result = mcp_parse_verify_response(body.data(), body.size());
  fuzz_check(result == mcp_auth_result::granted || result == mcp_auth_result::denied ||
             result == mcp_auth_result::invalid);

  if (size > MCP_RESPONSE_MAX_LEN) {
    fuzz_check(result == mcp_auth_result::invalid);
  } else if (result == mcp_auth_result::granted) {
    fuzz_check(cjson_grants(body));
  }
  return 0;
}
