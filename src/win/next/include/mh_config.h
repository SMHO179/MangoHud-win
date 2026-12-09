#pragma once

#include <cstdint>

namespace mh {

struct Config {
    bool enabled = true;
    bool fps = true;
    bool frametime = true;
    bool cpu = false;
    bool gpu = false;
    bool ram = false;
    std::uint32_t fps_limit = 0;
    char log_path[260]{};
    char config_file[260]{};
};

// Reads MANGOHUD, MANGOHUD_CONFIG and MANGOHUD_CONFIGFILE.
Config loadConfig() noexcept;

} // namespace mh
