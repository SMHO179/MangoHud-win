#include "mh_config.h"

#include <windows.h>

#include <cctype>
#include <cstring>

namespace mh {
namespace {

bool iequals(const char* a, const char* b) noexcept {
    while (*a && *b) {
        if (std::tolower(static_cast<unsigned char>(*a)) !=
            std::tolower(static_cast<unsigned char>(*b)))
            return false;
        ++a;
        ++b;
    }
    return *a == *b;
}

bool parseBool(const char* value) noexcept {
    if (!value || !*value)
        return true;
    const char c = static_cast<char>(std::tolower(static_cast<unsigned char>(value[0])));
    return !(c == '0' || c == 'f' || c == 'n');
}

void apply(Config& config, const char* key, const char* value) noexcept {
    if (iequals(key, "enabled"))
        config.enabled = parseBool(value);
    else if (iequals(key, "fps"))
        config.fps = parseBool(value);
    else if (iequals(key, "frametime"))
        config.frametime = parseBool(value);
    else if (iequals(key, "cpu") || iequals(key, "cpu_stats"))
        config.cpu = parseBool(value);
    else if (iequals(key, "gpu") || iequals(key, "gpu_stats"))
        config.gpu = parseBool(value);
    else if (iequals(key, "ram") || iequals(key, "mem"))
        config.ram = parseBool(value);
    else if (iequals(key, "fps_limit")) {
        const unsigned long n = std::strtoul(value, nullptr, 10);
        config.fps_limit = n > 0xfffffffful ? 0xffffffffu : static_cast<std::uint32_t>(n);
    } else if (iequals(key, "log_path")) {
        std::strncpy(config.log_path, value, sizeof(config.log_path) - 1);
    }
}

// Tokens may be separated by commas, semicolons or newlines.
void parseList(Config& config, const char* text) noexcept {
    while (*text) {
        while (*text && (*text == ',' || *text == ';' || *text == '\n' || *text == '\r' ||
                         std::isspace(static_cast<unsigned char>(*text))))
            ++text;
        if (!*text)
            break;

        const char* end = text;
        while (*end && *end != ',' && *end != ';' && *end != '\n' && *end != '\r')
            ++end;

        char token[160];
        std::size_t length = static_cast<std::size_t>(end - text);
        if (length >= sizeof(token))
            length = sizeof(token) - 1;
        std::memcpy(token, text, length);
        token[length] = '\0';

        while (length && std::isspace(static_cast<unsigned char>(token[length - 1]))) {
            token[--length] = '\0';
        }

        char* equals = std::strchr(token, '=');
        if (equals) {
            *equals = '\0';
            apply(config, token, equals + 1);
        } else {
            apply(config, token, "1");
        }
        text = end;
    }
}

void parseFile(Config& config, const char* path) noexcept {
    if (!path || !*path)
        return;
    HANDLE file = CreateFileA(path, GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return;

    char buffer[8192];
    DWORD read = 0;
    if (ReadFile(file, buffer, sizeof(buffer) - 1, &read, nullptr) && read != 0) {
        buffer[read] = '\0';
        parseList(config, buffer);
    }
    CloseHandle(file);
}

} // namespace

Config loadConfig() noexcept {
    Config config;
    char value[1024];

    DWORD length = GetEnvironmentVariableA("MANGOHUD", value, sizeof(value));
    if (length > 0 && length < sizeof(value))
        config.enabled = parseBool(value);

    length = GetEnvironmentVariableA("MANGOHUD_CONFIGFILE", config.config_file,
                                     sizeof(config.config_file));
    if (length > 0 && length < sizeof(config.config_file))
        parseFile(config, config.config_file);

    length = GetEnvironmentVariableA("MANGOHUD_CONFIG", value, sizeof(value));
    if (length > 0 && length < sizeof(value))
        parseList(config, value);

    return config;
}

} // namespace mh
