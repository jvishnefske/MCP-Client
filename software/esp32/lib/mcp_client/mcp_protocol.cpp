#include "mcp_protocol.h"

#include <stdio.h>
#include <string.h>

#include "cJSON.h"

namespace {

bool is_hex(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
}

bool is_host_char(char c) {
    return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           c == '-' || c == '.';
}

// Length of url without one trailing '/'.
size_t base_length(const char* url) {
    size_t n = strlen(url);
    if (n > 0 && url[n - 1] == '/') {
        n--;
    }
    return n;
}

bool format_checked(char* out, size_t out_size, int written) {
    if (written < 0 || static_cast<size_t>(written) >= out_size) {
        if (out_size > 0) {
            out[0] = '\0';
        }
        return false;
    }
    return true;
}

}  // namespace

bool mcp_format_uid(const uint8_t* uid, size_t uid_len, char* out, size_t out_size) {
    static const char digits[] = "0123456789abcdef";
    if (uid == nullptr || out == nullptr || uid_len == 0 || uid_len > MCP_UID_MAX_BYTES ||
        out_size < 2 * uid_len + 1) {
        return false;
    }
    for (size_t i = 0; i < uid_len; i++) {
        out[2 * i] = digits[uid[i] >> 4];
        out[2 * i + 1] = digits[uid[i] & 0x0F];
    }
    out[2 * uid_len] = '\0';
    return true;
}

bool mcp_valid_nfc_id(const char* nfc_id) {
    if (nfc_id == nullptr) {
        return false;
    }
    size_t n = 0;
    for (; nfc_id[n] != '\0'; n++) {
        if (n >= MCP_NFC_ID_MAX_LEN || !is_hex(nfc_id[n])) {
            return false;
        }
    }
    return n > 0;
}

bool mcp_valid_server_url(const char* url) {
    if (url == nullptr || strlen(url) >= MCP_URL_MAX_LEN) {
        return false;
    }
    const char* p;
    if (strncmp(url, "https://", 8) == 0) {
        p = url + 8;
    } else if (strncmp(url, "http://", 7) == 0) {
        p = url + 7;
    } else {
        return false;
    }
    const char* host = p;
    while (is_host_char(*p)) {
        p++;
    }
    size_t host_len = static_cast<size_t>(p - host);
    if (host_len == 0 || host[0] == '.' || host[0] == '-' || host[host_len - 1] == '.' ||
        host[host_len - 1] == '-') {
        return false;
    }
    if (*p == ':') {
        p++;
        unsigned long port = 0;
        size_t digits = 0;
        while (*p >= '0' && *p <= '9' && digits < 5) {
            port = port * 10 + static_cast<unsigned long>(*p - '0');
            p++;
            digits++;
        }
        if (digits == 0 || port == 0 || port > 65535) {
            return false;
        }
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
    int n = snprintf(out, out_size, "%.*s/api/clients/%lu/verify/%s",
                     static_cast<int>(base_length(server_url)), server_url,
                     static_cast<unsigned long>(client_id), nfc_id);
    return format_checked(out, out_size, n);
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
    int n = snprintf(out, out_size, "%.*s/api/clients/%lu/deauthorize",
                     static_cast<int>(base_length(server_url)), server_url,
                     static_cast<unsigned long>(client_id));
    return format_checked(out, out_size, n);
}

mcp_auth_result mcp_parse_verify_response(const char* body, size_t len) {
    if (body == nullptr || len == 0 || len > MCP_RESPONSE_MAX_LEN) {
        return MCP_AUTH_INVALID;
    }
    // cJSON 1.7.15 (the version ESP-IDF 4.4 ships) reads one byte past len
    // when an object ends right after a ',' (found by fuzz_verify_response),
    // so always hand it a NUL-terminated copy.
    char text[MCP_RESPONSE_MAX_LEN + 1];
    memcpy(text, body, len);
    text[len] = '\0';
    cJSON* root = cJSON_ParseWithLength(text, len);
    if (root == nullptr) {
        return MCP_AUTH_INVALID;
    }
    mcp_auth_result result = MCP_AUTH_INVALID;
    const cJSON* authorized = cJSON_IsObject(root)
        ? cJSON_GetObjectItemCaseSensitive(root, "authorized")
        : nullptr;
    if (cJSON_IsBool(authorized)) {
        result = cJSON_IsTrue(authorized) ? MCP_AUTH_GRANTED : MCP_AUTH_DENIED;
    } else if (cJSON_IsString(authorized) && authorized->valuestring != nullptr) {
        if (strcmp(authorized->valuestring, "true") == 0) {
            result = MCP_AUTH_GRANTED;
        } else if (strcmp(authorized->valuestring, "false") == 0) {
            result = MCP_AUTH_DENIED;
        }
    }
    cJSON_Delete(root);
    return result;
}

bool mcp_valid_wifi_ssid(const char* ssid) {
    if (ssid == nullptr) {
        return false;
    }
    size_t n = strlen(ssid);
    return n > 0 && n <= MCP_WIFI_SSID_MAX_LEN;
}

bool mcp_valid_wifi_password(const char* password) {
    if (password == nullptr) {
        return false;
    }
    size_t n = strlen(password);
    if (n == 0) {
        return true;
    }
    if (n == MCP_WIFI_PASS_MAX_LEN) {
        for (size_t i = 0; i < n; i++) {
            if (!is_hex(password[i])) {
                return false;
            }
        }
        return true;
    }
    if (n < 8 || n > 63) {
        return false;
    }
    for (size_t i = 0; i < n; i++) {
        if (password[i] < 0x20 || password[i] > 0x7E) {
            return false;
        }
    }
    return true;
}
