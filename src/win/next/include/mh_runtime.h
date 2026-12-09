#pragma once

#include <windows.h>

#include <cstdio>

#include "mh_config.h"
#include "mh_metrics.h"

namespace mh {

struct SystemStats {
    double cpu_percent = 0.0;
    std::uint64_t ram_used = 0;
    std::uint64_t ram_total = 0;
};

class Runtime {
public:
    static Runtime& instance() noexcept;

    void initialize(const Config& config) noexcept;
    // Called once per presented frame from the graphics hook.
    void onPresent() noexcept;
    void shutdown() noexcept;

    const Config& config() const noexcept { return config_; }
    const FrameStats& frameStats() const noexcept { return frame_stats_; }
    const SystemStats& systemStats() const noexcept { return system_stats_; }
    bool enabled() const noexcept { return config_.enabled; }

private:
    Runtime() noexcept = default;
    void updateSystemStats(std::uint64_t now) noexcept;

    Config config_{};
    FrameRing ring_{};
    FrameStats frame_stats_{};
    SystemStats system_stats_{};

    std::uint64_t last_frame_tick_ = 0;
    std::uint64_t last_stats_tick_ = 0;
    std::uint64_t last_system_tick_ = 0;
    ULARGE_INTEGER last_idle_{};
    ULARGE_INTEGER last_kernel_{};
    ULARGE_INTEGER last_user_{};
    bool has_system_baseline_ = false;
    std::FILE* log_file_ = nullptr;
};

} // namespace mh
