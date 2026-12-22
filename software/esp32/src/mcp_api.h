#ifndef MCP_API_H
#define MCP_API_H

#include "mcp_config.h"
#include "mcp_protocol.h"

// Asks the server whether the card may use this client. Blocks for at most
// a few HTTP timeouts. Transport and parse errors count as denied.
mcp_auth_result mcp_api_verify_nfc(const mcp_config_t& cfg, const char* nfc_id);

// Tells the server the machine was switched off. Returns true on HTTP 200.
bool mcp_api_deauthorize(const mcp_config_t& cfg);

#endif
