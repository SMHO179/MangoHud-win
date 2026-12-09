#include "mh_gpu_metrics.h"

#if defined(__GNUC__)
#pragma GCC diagnostic ignored "-Wcast-function-type"
#endif

#include <windows.h>

#include <algorithm>

#include "mh_metrics.h"

namespace {

using OpenQueryFn = int(WINAPI*)(const char*, void*, void**);
using AddCounterFn = int(WINAPI*)(void*, const char*, void*, void**);
using CollectQueryFn = int(WINAPI*)(void*);
using GetArrayFn = int(WINAPI*)(void*, unsigned int, unsigned int*, unsigned int*, void*);
using CloseQueryFn = int(WINAPI*)(void*);

struct CounterValue {
    unsigned int status;
    union {
        long long_value;
        double double_value;
    };
};

struct CounterItem {
    char* name;
    CounterValue value;
};

constexpr unsigned int kPdhFormatDouble = 0x00000200;
constexpr unsigned int kPdhStatusOk = 0;

HMODULE pdh_module = nullptr;
OpenQueryFn open_query = nullptr;
AddCounterFn add_counter = nullptr;
CollectQueryFn collect_query = nullptr;
GetArrayFn get_array = nullptr;
CloseQueryFn close_query = nullptr;
void* query = nullptr;
void* counter = nullptr;
bool initialized = false;
bool unavailable = false;
std::uint64_t last_update = 0;
mh::GpuStats stats;

bool loadPdh() noexcept {
    if (initialized)
        return !unavailable;
    initialized = true;
    pdh_module = LoadLibraryA("pdh.dll");
    if (!pdh_module) {
        unavailable = true;
        return false;
    }
    open_query = reinterpret_cast<OpenQueryFn>(GetProcAddress(pdh_module, "PdhOpenQueryA"));
    add_counter =
        reinterpret_cast<AddCounterFn>(GetProcAddress(pdh_module, "PdhAddEnglishCounterA"));
    collect_query =
        reinterpret_cast<CollectQueryFn>(GetProcAddress(pdh_module, "PdhCollectQueryData"));
    get_array = reinterpret_cast<GetArrayFn>(GetProcAddress(pdh_module, "PdhGetFormattedCounterArrayA"));
    close_query = reinterpret_cast<CloseQueryFn>(GetProcAddress(pdh_module, "PdhCloseQuery"));
    if (!open_query || !add_counter || !collect_query || !get_array || !close_query) {
        unavailable = true;
        return false;
    }
    if (open_query(nullptr, nullptr, &query) != 0 ||
        add_counter(query, "\\GPU Engine(*)\\Utilization Percentage", nullptr, &counter) != 0) {
        unavailable = true;
        return false;
    }
    return true;
}

void update() noexcept {
    if (unavailable || !loadPdh())
        return;
    if (collect_query(query) != 0)
        return;

    unsigned int buffer_size = 0;
    unsigned int item_count = 0;
    // First call only reports the required buffer size (PDH_MORE_DATA).
    get_array(counter, kPdhFormatDouble, &buffer_size, &item_count, nullptr);
    if (buffer_size == 0 || item_count == 0 || buffer_size > 1024 * 1024)
        return;

    unsigned char buffer[8192];
    if (buffer_size > sizeof(buffer))
        return;
    if (get_array(counter, kPdhFormatDouble, &buffer_size, &item_count, buffer) != 0)
        return;

    const auto* items = reinterpret_cast<const CounterItem*>(buffer);
    double maximum = 0.0;
    for (unsigned int i = 0; i < item_count; ++i) {
        if (items[i].value.status == kPdhStatusOk)
            maximum = std::max(maximum, items[i].value.double_value);
    }
    stats.usage_percent = std::min(100.0, std::max(0.0, maximum));
    stats.available = true;
}

} // namespace

namespace mh {

const GpuStats& gpuStats() noexcept {
    const std::uint64_t now = nowTicks();
    if (now - last_update >= ticksPerSecond() / 2) {
        update();
        last_update = now;
    }
    return stats;
}

void shutdownGpuMetrics() noexcept {
    if (query && close_query)
        close_query(query);
    query = nullptr;
    counter = nullptr;
    if (pdh_module)
        FreeLibrary(pdh_module);
    pdh_module = nullptr;
    open_query = nullptr;
    add_counter = nullptr;
    collect_query = nullptr;
    get_array = nullptr;
    close_query = nullptr;
    initialized = false;
    unavailable = false;
    stats = GpuStats{};
    last_update = 0;
}

} // namespace mh
