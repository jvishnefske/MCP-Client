#include "mcp_protocol.h"

#include <array>
#include <string.h>

#include "cJSON.h"

namespace {

constexpr size_t literal_length(const char* text) {
    return *text == '\0' ? 0 : 1 + literal_length(text + 1);
}

constexpr const char* HTTPS_PREFIX = "https://";
constexpr size_t HTTPS_PREFIX_LEN = literal_length(HTTPS_PREFIX);
constexpr const char* BEARER_PREFIX = "Bearer ";
constexpr size_t BEARER_PREFIX_LEN = literal_length(BEARER_PREFIX);
static_assert(BEARER_PREFIX_LEN + MCP_API_TOKEN_MAX_LEN + 1 == MCP_AUTH_HEADER_MAX_LEN, "header size");
constexpr unsigned long MAX_PORT = 65535;

bool is_digit(char c) {
    return c >= '0' && c <= '9';
}

bool is_hex(char c) {
    return is_digit(c) || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

bool is_alnum(char c) {
    return is_digit(c) || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z');
}

bool is_host_char(char c) {
    return is_alnum(c) || c == '-' || c == '.';
}

bool is_token_char(char c) {
    return is_alnum(c) || c == '-' || c == '_';
}

// A host name may not start or end with '.' or '-'.
bool valid_host(const char* host, size_t len) {
    return len > 0 && host[0] != '.' && host[0] != '-' && host[len - 1] != '.' && host[len - 1] != '-';
}

// Skips ":<port>" (1-65535) when p points at ':'; returns nullptr for a bad port.
const char* skip_port(const char* p) {
    if (*p != ':') {
        return p;
    }
    p++;
    unsigned long port = 0;
    size_t digits = 0;
    while (is_digit(*p) && digits < 5) {
        port = port * 10 + static_cast<unsigned long>(*p - '0');
        p++;
        digits++;
    }
    if (digits == 0 || port == 0 || port > MAX_PORT) {
        return nullptr;
    }
    return p;
}

// Length of a validated server URL without its optional trailing '/'.
size_t base_length(const char* url) {
    size_t n = strnlen(url, MCP_URL_MAX_LEN);
    if (n > 0 && url[n - 1] == '/') {
        n--;
    }
    return n;
}

// Appends text to a fixed buffer, always NUL-terminated; any overflow makes
// the whole result fail (and empties the buffer) instead of truncating it.
class text_builder {
public:
    text_builder(char* out, size_t size) : out_(out), size_(size), ok_(size > 0) {
        if (ok_) {
            out_[0] = '\0';
        }
    }

    void append(const char* text, size_t len) {
        if (!ok_ || len >= size_ - used_) {
            ok_ = false;
            return;
        }
        memcpy(out_ + used_, text, len);
        used_ += len;
        out_[used_] = '\0';
    }

    void append(const char* text) {
        append(text, strnlen(text, size_));
    }

    void append_decimal(uint32_t value) {
        std::array<char, 10> digits{};   // 4294967295 has 10 digits
        size_t n = 0;
        do {
            digits[digits.size() - 1 - n] = static_cast<char>('0' + value % 10);
            value /= 10;
            n++;
        } while (value != 0);
        append(digits.data() + digits.size() - n, n);
    }

    bool finish() {
        if (!ok_ && size_ > 0) {
            out_[0] = '\0';
        }
        return ok_;
    }

private:
    char* out_;
    size_t size_;
    size_t used_ = 0;
    bool ok_;
};

bool client_url(char* out, size_t out_size, const char* server_url, uint32_t client_id,
                const char* suffix, const char* nfc_id) {
    text_builder url(out, out_size);
    url.append(server_url, base_length(server_url));
    url.append("/api/clients/");
    url.append_decimal(client_id);
    url.append(suffix);
    if (nfc_id != nullptr) {
        url.append(nfc_id);
    }
    return url.finish();
}

// Whether every character of a NUL-terminated string (whose length the caller
// has already bounded with strnlen) satisfies allowed.
template <typename Predicate>
bool all_chars(const char* text, Predicate allowed) {
    for (; *text != '\0'; ++text) {
        if (!allowed(*text)) {
            return false;
        }
    }
    return true;
}

mcp_auth_result verdict(bool granted) {
    return granted ? mcp_auth_result::granted : mcp_auth_result::denied;
}

bool is_printable_ascii(char c) {
    return c >= 0x20 && c <= 0x7E;
}

}  // namespace

bool mcp_format_uid(const uint8_t* uid, size_t uid_len, char* out, size_t out_size) {
    static const std::array<char, 16> digits = {
        {'0', '1', '2', '3', '4', '5', '6', '7', '8', '9', 'a', 'b', 'c', 'd', 'e', 'f'}};
    if (uid == nullptr || out == nullptr || uid_len == 0 || uid_len > MCP_UID_MAX_BYTES ||
        out_size < 2 * uid_len + 1) {
        return false;
    }
    for (size_t i = 0; i < uid_len; i++) {
        out[2 * i] = digits[uid[i] / 16];
        out[2 * i + 1] = digits[uid[i] % 16];
    }
    out[2 * uid_len] = '\0';
    return true;
}

bool mcp_valid_nfc_id(const char* nfc_id) {
    if (nfc_id == nullptr) {
        return false;
    }
    size_t n = strnlen(nfc_id, MCP_NFC_ID_MAX_LEN + 1);
    return n > 0 && n <= MCP_NFC_ID_MAX_LEN && all_chars(nfc_id, is_hex);
}

bool mcp_valid_server_url(const char* url) {
    if (url == nullptr || strnlen(url, MCP_URL_MAX_LEN) >= MCP_URL_MAX_LEN ||
        strncmp(url, HTTPS_PREFIX, HTTPS_PREFIX_LEN) != 0) {
        return false;
    }
    const char* host = url + HTTPS_PREFIX_LEN;
    const char* p = host;
    while (is_host_char(*p)) {
        p++;
    }
    if (!valid_host(host, static_cast<size_t>(p - host))) {
        return false;
    }
    p = skip_port(p);
    if (p == nullptr) {
        return false;
    }
    if (*p == '/') {
        p++;
    }
    return *p == '\0';
}

bool mcp_verify_url(char* out, size_t out_size, const char* server_url,
                    uint32_t client_id, const char* nfc_id) {
    if (out == nullptr || out_size == 0) {
        return false;
    }
    out[0] = '\0';
    if (!mcp_valid_server_url(server_url) || !mcp_valid_nfc_id(nfc_id)) {
        return false;
    }
    return client_url(out, out_size, server_url, client_id, "/verify/", nfc_id);
}

bool mcp_deauthorize_url(char* out, size_t out_size, const char* server_url,
                         uint32_t client_id) {
    if (out == nullptr || out_size == 0) {
        return false;
    }
    out[0] = '\0';
    if (!mcp_valid_server_url(server_url)) {
        return false;
    }
    return client_url(out, out_size, server_url, client_id, "/deauthorize", nullptr);
}

bool mcp_valid_api_token(const char* token) {
    if (token == nullptr) {
        return false;
    }
    size_t n = strnlen(token, MCP_API_TOKEN_MAX_LEN + 1);
    return n >= MCP_API_TOKEN_MIN_LEN && n <= MCP_API_TOKEN_MAX_LEN && all_chars(token, is_token_char);
}

bool mcp_bearer_header(char* out, size_t out_size, const char* token) {
    if (out == nullptr || out_size == 0) {
        return false;
    }
    out[0] = '\0';
    if (!mcp_valid_api_token(token)) {
        return false;
    }
    text_builder header(out, out_size);
    header.append(BEARER_PREFIX, BEARER_PREFIX_LEN);
    header.append(token, strnlen(token, MCP_API_TOKEN_MAX_LEN));
    return header.finish();
}

mcp_auth_result mcp_parse_verify_response(const char* body, size_t len) {
    const mcp_auth_result invalid = mcp_auth_result::invalid;
    if (body == nullptr || len == 0 || len > MCP_RESPONSE_MAX_LEN) {
        return invalid;
    }
    // cJSON 1.7.15 (the version ESP-IDF 4.4 ships) reads one byte past len
    // when an object ends right after a ',' (found by fuzz_verify_response),
    // so always hand it a NUL-terminated copy.
    std::array<char, MCP_RESPONSE_MAX_LEN + 1> text{};
    memcpy(text.data(), body, len);
    text[len] = '\0';
    cJSON* root = cJSON_ParseWithLength(text.data(), len);
    if (root == nullptr) {
        return invalid;
    }
    mcp_auth_result result = invalid;
    const cJSON* authorized = cJSON_IsObject(root)
        ? cJSON_GetObjectItemCaseSensitive(root, "authorized")
        : nullptr;
    if (cJSON_IsBool(authorized)) {
        result = verdict(cJSON_IsTrue(authorized));
    } else if (cJSON_IsString(authorized) && authorized->valuestring != nullptr) {
        if (strcmp(authorized->valuestring, "true") == 0) {
            result = verdict(true);
        } else if (strcmp(authorized->valuestring, "false") == 0) {
            result = verdict(false);
        }
    }
    cJSON_Delete(root);
    return result;
}

bool mcp_valid_wifi_ssid(const char* ssid) {
    if (ssid == nullptr) {
        return false;
    }
    size_t n = strnlen(ssid, MCP_WIFI_SSID_MAX_LEN + 1);
    return n > 0 && n <= MCP_WIFI_SSID_MAX_LEN;
}

bool mcp_valid_wifi_password(const char* password) {
    if (password == nullptr) {
        return false;
    }
    size_t n = strnlen(password, MCP_WIFI_PASS_MAX_LEN + 1);
    if (n == 0) {
        return true;
    }
    if (n == MCP_WIFI_PASS_MAX_LEN) {
        return all_chars(password, is_hex);
    }
    return n >= 8 && n < MCP_WIFI_PASS_MAX_LEN && all_chars(password, is_printable_ascii);
}
