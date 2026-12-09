#include "mh_metrics.h"

#include <algorithm>
#include <windows.h>

namespace mh {

std::uint64_t nowTicks() noexcept {
    LARGE_INTEGER counter;
    QueryPerformanceCounter(&counter);
    return static_cast<std::uint64_t>(counter.QuadPart);
}

std::uint64_t ticksPerSecond() noexcept {
    static const std::uint64_t frequency = []() noexcept {
        LARGE_INTEGER value;
        if (QueryPerformanceFrequency(&value) && value.QuadPart > 0)
            return static_cast<std::uint64_t>(value.QuadPart);
        return std::uint64_t{10000000};
    }();
    return frequency;
}

double ticksToMs(std::uint64_t ticks) noexcept {
    return static_cast<double>(ticks) * 1000.0 / static_cast<double>(ticksPerSecond());
}

void FrameRing::push(const FrameSample& sample) noexcept {
    const std::uint32_t head = head_.load(std::memory_order_relaxed);
    data_[head % kCapacity] = sample;
    head_.store(head + 1, std::memory_order_release);
}

std::size_t FrameRing::snapshot(FrameSample* out, std::size_t max) noexcept {
    std::uint32_t tail = tail_.load(std::memory_order_acquire);
    const std::uint32_t head = head_.load(std::memory_order_acquire);
    std::uint32_t available = head - tail;
    if (available > kCapacity) {
        tail = head - static_cast<std::uint32_t>(kCapacity);
        available = static_cast<std::uint32_t>(kCapacity);
    }
    if (available < max)
        max = available;

    for (std::size_t i = 0; i < max; ++i)
        out[i] = data_[(tail + i) % kCapacity];
    tail_.store(tail + static_cast<std::uint32_t>(max), std::memory_order_release);
    return max;
}

void FrameRing::clear() noexcept {
    head_.store(0, std::memory_order_relaxed);
    tail_.store(0, std::memory_order_relaxed);
}

std::size_t FrameRing::count() const noexcept {
    const std::uint32_t head = head_.load(std::memory_order_acquire);
    const std::uint32_t tail = tail_.load(std::memory_order_acquire);
    const std::uint32_t available = head - tail;
    return available > kCapacity ? kCapacity : available;
}

FrameStats computeStats(const FrameSample* samples, std::size_t count) noexcept {
    FrameStats stats;
    if (!samples || count == 0)
        return stats;

    double values[FrameRing::kCapacity];
    const std::size_t n = count > FrameRing::kCapacity ? FrameRing::kCapacity : count;
    double sum = 0.0;
    for (std::size_t i = 0; i < n; ++i) {
        values[i] = samples[i].ms;
        sum += values[i];
    }
    std::sort(values, values + n);

    stats.frames = static_cast<std::uint32_t>(n);
    stats.min_ms = values[0];
    stats.max_ms = values[n - 1];
    stats.avg_ms = sum / static_cast<double>(n);
    // Nearest-rank percentile: ceil(0.95 * n) - 1.
    stats.p95_ms = values[(n * 95 + 99) / 100 - 1];
    stats.fps = stats.avg_ms > 0.0 ? 1000.0 / stats.avg_ms : 0.0;
    return stats;
}

} // namespace mh
