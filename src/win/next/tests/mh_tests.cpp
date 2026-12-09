#include <windows.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "mh_config.h"
#include "mh_gpu_metrics.h"
#include "mh_hook.h"
#include "mh_metrics.h"
#include "mh_present.h"
#include "mh_runtime.h"

namespace {

int failures = 0;

#define CHECK(condition)                                                              \
    do {                                                                              \
        if (!(condition)) {                                                           \
            std::printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #condition);         \
            ++failures;                                                               \
        }                                                                             \
    } while (false)

void testConfig() noexcept {
    SetEnvironmentVariableA("MANGOHUD", "1");
    SetEnvironmentVariableA("MANGOHUD_CONFIG",
                            "fps=0, frametime, cpu_stats=1,gpu_stats=0,fps_limit=144");
    const mh::Config config = mh::loadConfig();
    CHECK(config.enabled);
    CHECK(!config.fps);
    CHECK(config.frametime);
    CHECK(config.cpu);
    CHECK(!config.gpu);
    CHECK(config.fps_limit == 144);

    SetEnvironmentVariableA("MANGOHUD", "0");
    CHECK(!mh::loadConfig().enabled);
    SetEnvironmentVariableA("MANGOHUD", nullptr);
    SetEnvironmentVariableA("MANGOHUD_CONFIG", nullptr);
}

void testMetrics() noexcept {
    mh::FrameRing ring;
    for (int i = 0; i < 600; ++i)
        ring.push(mh::FrameSample{static_cast<std::uint64_t>(i), 10.0});
    CHECK(ring.count() == mh::FrameRing::kCapacity);

    mh::FrameSample samples[mh::FrameRing::kCapacity];
    const std::size_t count = ring.snapshot(samples, mh::FrameRing::kCapacity);
    CHECK(count == mh::FrameRing::kCapacity);
    const mh::FrameStats stats = mh::computeStats(samples, count);
    CHECK(stats.frames == mh::FrameRing::kCapacity);
    CHECK(stats.avg_ms == 10.0);
    CHECK(stats.min_ms == 10.0);
    CHECK(stats.max_ms == 10.0);
    CHECK(stats.fps == 100.0);
    CHECK(ring.count() == 0);

    mh::FrameSample mixed[4] = {{0, 8.0}, {1, 16.0}, {2, 12.0}, {3, 4.0}};
    const mh::FrameStats mixed_stats = mh::computeStats(mixed, 4);
    CHECK(mixed_stats.min_ms == 4.0);
    CHECK(mixed_stats.max_ms == 16.0);
    CHECK(mixed_stats.avg_ms == 10.0);
    CHECK(mixed_stats.p95_ms == 16.0);
}

void testRuntime() noexcept {
    mh::Config config;
    config.enabled = true;
    mh::Runtime& runtime = mh::Runtime::instance();
    runtime.initialize(config);
    CHECK(runtime.enabled());

    for (int i = 0; i < 20; ++i) {
        Sleep(2);
        runtime.onPresent();
    }
    Sleep(300);
    runtime.onPresent();

    CHECK(runtime.frameStats().frames > 0);
    CHECK(runtime.frameStats().avg_ms > 0.0);
    CHECK(runtime.systemStats().ram_total > 0);
    CHECK(runtime.systemStats().cpu_percent >= 0.0);
    CHECK(runtime.systemStats().cpu_percent <= 100.0);
    runtime.shutdown();
}

void testFrameLogging() noexcept {
    char directory[MAX_PATH]{};
    if (!GetTempPathA(sizeof(directory), directory)) {
        CHECK(false);
        return;
    }
    char path[MAX_PATH]{};
    std::snprintf(path, sizeof(path), "%smh_log_test.csv", directory);
    DeleteFileA(path);

    mh::Config config;
    config.enabled = true;
    std::snprintf(config.log_path, sizeof(config.log_path), "%s", path);
    mh::Runtime& runtime = mh::Runtime::instance();
    runtime.initialize(config);
    for (int i = 0; i < 5; ++i) {
        Sleep(3);
        runtime.onPresent();
    }
    runtime.shutdown();

    std::FILE* file = std::fopen(path, "r");
    CHECK(file != nullptr);
    int lines = 0;
    if (file) {
        char buffer[64];
        while (std::fgets(buffer, sizeof(buffer), file))
            ++lines;
        std::fclose(file);
    }
    CHECK(lines > 0);
    DeleteFileA(path);
}

void testGpuMetrics() noexcept {
    const mh::GpuStats& gpu = mh::gpuStats();
    CHECK(gpu.usage_percent >= 0.0);
    CHECK(gpu.usage_percent <= 100.0);
    // availability depends on the machine; absence must still be graceful.
    std::printf("GPU metrics: %s (%.1f%%)\n", gpu.available ? "available" : "unavailable",
                gpu.usage_percent);
}

void testFpsLimit() noexcept {
    mh::Config config;
    config.enabled = true;
    config.fps_limit = 60;
    mh::Runtime& runtime = mh::Runtime::instance();
    runtime.initialize(config);

    const std::uint64_t start = mh::nowTicks();
    for (int i = 0; i < 4; ++i)
        runtime.onPresent();
    const double elapsed_ms = mh::ticksToMs(mh::nowTicks() - start);
    CHECK(elapsed_ms >= 45.0);
    runtime.shutdown();
}

struct FakeObject {
    struct VTable {
        void (*first)(FakeObject*, int);
        void (*second)(FakeObject*, int);
    };
    const VTable* vtable;
};

int original_calls = 0;
int detour_calls = 0;

void WINAPI originalSecond(FakeObject*, int value) noexcept {
    original_calls += value;
}

void WINAPI detourSecond(FakeObject*, int value) noexcept {
    detour_calls += value;
}

void WINAPI originalFirst(FakeObject*, int) noexcept {}

void testVTableHook() noexcept {
    static const FakeObject::VTable vtable{&originalFirst, &originalSecond};
    FakeObject object{&vtable};

    mh::VTableHook hook;
    CHECK(hook.install(&object, 1, reinterpret_cast<void*>(&detourSecond)));
    CHECK(hook.installed());
    object.vtable->second(&object, 3);
    CHECK(detour_calls == 3);
    CHECK(original_calls == 0);

    hook.uninstall();
    CHECK(!hook.installed());
    object.vtable->second(&object, 5);
    CHECK(detour_calls == 3);
    CHECK(original_calls == 5);
}

HRESULT WINAPI fakePresent(IDXGISwapChain*, UINT, UINT) noexcept {
    return S_OK;
}

void testPresentHook() noexcept {
    void* vtable[20];
    for (void*& entry : vtable)
        entry = reinterpret_cast<void*>(&fakePresent);
    void* object[1] = {vtable};

    mh::installPresentHook(reinterpret_cast<IDXGISwapChain*>(object));
    CHECK(mh::presentHooked());
    CHECK(vtable[8] != reinterpret_cast<void*>(&fakePresent));

    using PresentFn = HRESULT(WINAPI*)(IDXGISwapChain*, UINT, UINT);
    const auto hooked = reinterpret_cast<PresentFn>(vtable[8]);
    CHECK(SUCCEEDED(hooked(reinterpret_cast<IDXGISwapChain*>(object), 0, 0)));

    mh::shutdownPresentHook();
    CHECK(!mh::presentHooked());
    CHECK(vtable[8] == reinterpret_cast<void*>(&fakePresent));
}

void testIatLookup() noexcept {
    void** slot = mh::IATHook::findIatSlot(GetModuleHandleA(nullptr), "kernel32.dll",
                                          "SetEnvironmentVariableA");
    CHECK(slot != nullptr);
    CHECK(mh::IATHook::findIatSlot(GetModuleHandleA(nullptr), "kernel32.dll",
                                  "NoSuchFunctionInKernel32") == nullptr);
}

} // namespace

int main() {
    testConfig();
    testMetrics();
    testRuntime();
    testFrameLogging();
    testGpuMetrics();
    testFpsLimit();
    testVTableHook();
    testPresentHook();
    testIatLookup();
    mh::shutdownGpuMetrics();

    if (failures == 0)
        std::printf("mh_tests: all checks passed\n");
    else
        std::printf("mh_tests: %d check(s) failed\n", failures);
    return failures == 0 ? 0 : 1;
}
