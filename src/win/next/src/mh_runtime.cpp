#include "mh_runtime.h"

namespace mh {

Runtime& Runtime::instance() noexcept {
    static Runtime runtime;
    return runtime;
}

void Runtime::initialize(const Config& config) noexcept {
    config_ = config;
    ring_.clear();
    frame_stats_ = {};
    system_stats_ = {};
    last_frame_tick_ = 0;
    last_stats_tick_ = 0;
    last_system_tick_ = 0;
    has_system_baseline_ = false;
    if (log_file_) {
        std::fclose(log_file_);
        log_file_ = nullptr;
    }
    if (config_.log_path[0])
        log_file_ = std::fopen(config_.log_path, "w");
    updateSystemStats(nowTicks());
}

void Runtime::onPresent() noexcept {
    if (!config_.enabled)
        return;

    std::uint64_t now = nowTicks();
    if (config_.fps_limit > 0 && last_frame_tick_ != 0) {
        const double target = 1000.0 / static_cast<double>(config_.fps_limit);
        const double elapsed = ticksToMs(now - last_frame_tick_);
        if (elapsed > 0.0 && elapsed < target) {
            Sleep(static_cast<DWORD>(target - elapsed));
            now = nowTicks();
        }
    }

    if (last_frame_tick_ != 0) {
        const double elapsed = ticksToMs(now - last_frame_tick_);
        if (elapsed > 0.0 && elapsed < 1000.0) {
            ring_.push(FrameSample{now, elapsed});
            if (log_file_)
                std::fprintf(log_file_, "%.3f\n", elapsed);
        }
    }
    last_frame_tick_ = now;

    const std::uint64_t stats_interval = ticksPerSecond() / 4;
    if (now - last_stats_tick_ >= stats_interval) {
        FrameSample samples[FrameRing::kCapacity];
        const std::size_t count = ring_.snapshot(samples, FrameRing::kCapacity);
        frame_stats_ = computeStats(samples, count);
        last_stats_tick_ = now;
    }

    const std::uint64_t system_interval = ticksPerSecond() / 2;
    if (now - last_system_tick_ >= system_interval)
        updateSystemStats(now);
}

void Runtime::updateSystemStats(std::uint64_t now) noexcept {
    FILETIME idle_file, kernel_file, user_file;
    if (GetSystemTimes(&idle_file, &kernel_file, &user_file)) {
        ULARGE_INTEGER idle, kernel, user;
        idle.LowPart = idle_file.dwLowDateTime;
        idle.HighPart = idle_file.dwHighDateTime;
        kernel.LowPart = kernel_file.dwLowDateTime;
        kernel.HighPart = kernel_file.dwHighDateTime;
        user.LowPart = user_file.dwLowDateTime;
        user.HighPart = user_file.dwHighDateTime;

        if (has_system_baseline_) {
            const std::uint64_t idle_delta = idle.QuadPart - last_idle_.QuadPart;
            const std::uint64_t total_delta =
                (kernel.QuadPart - last_kernel_.QuadPart) +
                (user.QuadPart - last_user_.QuadPart);
            if (total_delta > idle_delta && total_delta != 0) {
                system_stats_.cpu_percent =
                    100.0 * static_cast<double>(total_delta - idle_delta) /
                    static_cast<double>(total_delta);
            }
        }
        last_idle_ = idle;
        last_kernel_ = kernel;
        last_user_ = user;
        has_system_baseline_ = true;
    }

    MEMORYSTATUSEX memory;
    memory.dwLength = sizeof(memory);
    if (GlobalMemoryStatusEx(&memory)) {
        system_stats_.ram_total = memory.ullTotalPhys;
        system_stats_.ram_used = memory.ullTotalPhys - memory.ullAvailPhys;
    }
    last_system_tick_ = now;
}

void Runtime::shutdown() noexcept {
    ring_.clear();
    if (log_file_) {
        std::fclose(log_file_);
        log_file_ = nullptr;
    }
}

} // namespace mh
