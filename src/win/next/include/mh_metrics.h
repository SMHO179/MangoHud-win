#pragma once

#include <atomic>
#include <cstddef>
#include <cstdint>

namespace mh {

struct FrameSample {
    std::uint64_t tick = 0;
    double ms = 0.0;
};

struct FrameStats {
    double fps = 0.0;
    double avg_ms = 0.0;
    double min_ms = 0.0;
    double max_ms = 0.0;
    double p95_ms = 0.0;
    std::uint32_t frames = 0;
};

// Single-producer/single-consumer fixed ring. No allocations, no locks.
class FrameRing {
public:
    static constexpr std::size_t kCapacity = 512;

    void push(const FrameSample& sample) noexcept;
    std::size_t snapshot(FrameSample* out, std::size_t max) noexcept;
    void clear() noexcept;
    std::size_t count() const noexcept;

private:
    std::atomic<std::uint32_t> head_{0};
    std::atomic<std::uint32_t> tail_{0};
    FrameSample data_[kCapacity]{};
};

FrameStats computeStats(const FrameSample* samples, std::size_t count) noexcept;

std::uint64_t nowTicks() noexcept;
std::uint64_t ticksPerSecond() noexcept;
double ticksToMs(std::uint64_t ticks) noexcept;

} // namespace mh
