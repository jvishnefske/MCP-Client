#ifndef MCP_PROTOCOL_H
#define MCP_PROTOCOL_H

// Pure helpers for talking to the Master Control Program server: UID
// formatting, URL and header building, configuration validation and response
// parsing. No ESP-IDF dependencies, so they are unit tested and fuzzed on a
// host. C++11, the language level ESP-IDF v4.4 builds with.

#include <stddef.h>
#include <stdint.h>

constexpr size_t MCP_UID_MAX_BYTES = 10;       // ISO 14443A UIDs are 4, 7 or 10 bytes
constexpr size_t MCP_NFC_ID_MAX_LEN = 20;      // server limit for nfc_id
constexpr size_t MCP_URL_MAX_LEN = 160;
constexpr size_t MCP_RESPONSE_MAX_LEN = 512;
constexpr size_t MCP_WIFI_SSID_MAX_LEN = 32;
constexpr size_t MCP_WIFI_PASS_MAX_LEN = 64;
// The server's client API tokens: 32 to 128 characters of [A-Za-z0-9_-].
constexpr size_t MCP_API_TOKEN_MIN_LEN = 32;
constexpr size_t MCP_API_TOKEN_MAX_LEN = 128;
// "Bearer " + token + NUL.
constexpr size_t MCP_AUTH_HEADER_MAX_LEN = 7 + MCP_API_TOKEN_MAX_LEN + 1;

enum class mcp_auth_result {
    denied,
    granted,
    invalid,   // body is not a verify response
};

// Lower-case hex of uid[0..uid_len). Fails when uid_len is 0 or more than
// MCP_UID_MAX_BYTES, or out cannot hold 2 * uid_len + 1 bytes.
bool mcp_format_uid(const uint8_t* uid, size_t uid_len, char* out, size_t out_size);

// 1 to MCP_NFC_ID_MAX_LEN hex digits.
bool mcp_valid_nfc_id(const char* nfc_id);

// "https://", a host of letters, digits, '-' and '.', an optional ":port"
// (1-65535) and an optional trailing '/'; nothing else. Plain http is refused:
// requests carry the client's API token.
bool mcp_valid_server_url(const char* url);

// <server_url>/api/clients/<client_id>/verify/<nfc_id>
bool mcp_verify_url(char* out, size_t out_size, const char* server_url,
                    uint32_t client_id, const char* nfc_id);

// <server_url>/api/clients/<client_id>/deauthorize
bool mcp_deauthorize_url(char* out, size_t out_size, const char* server_url,
                         uint32_t client_id);

// MCP_API_TOKEN_MIN_LEN to MCP_API_TOKEN_MAX_LEN characters of [A-Za-z0-9_-].
bool mcp_valid_api_token(const char* token);

// "Bearer <token>", the Authorization header value for every server request.
bool mcp_bearer_header(char* out, size_t out_size, const char* token);

// Parses {"authorized": "true"|"false"} (a JSON boolean is accepted too).
// body need not be NUL-terminated; at most MCP_RESPONSE_MAX_LEN bytes.
mcp_auth_result mcp_parse_verify_response(const char* body, size_t len);

// 1 to 32 bytes.
bool mcp_valid_wifi_ssid(const char* ssid);

// Empty (open network), 8 to 63 printable ASCII characters, or 64 hex digits.
bool mcp_valid_wifi_password(const char* password);

#endif
