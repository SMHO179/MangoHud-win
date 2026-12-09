#pragma once

namespace mh {

struct GpuStats {
    double usage_percent = 0.0;
    bool available = false;
};

// Vendor-neutral GPU engine utilization from PDH; never fails the caller.
const GpuStats& gpuStats() noexcept;
void shutdownGpuMetrics() noexcept;

} // namespace mh
