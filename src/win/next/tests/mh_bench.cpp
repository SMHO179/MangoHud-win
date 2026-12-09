#include <cstdio>

#include "mh_config.h"
#include "mh_metrics.h"
#include "mh_runtime.h"

int main() {
    constexpr int kIterations = 1000000;

    mh::Runtime& runtime = mh::Runtime::instance();
    runtime.initialize(mh::Config{});

    const std::uint64_t start = mh::nowTicks();
    for (int i = 0; i < kIterations; ++i)
        runtime.onPresent();
    const std::uint64_t end = mh::nowTicks();

    const double ns_per_call = mh::ticksToMs(end - start) * 1000000.0 / kIterations;
    std::printf("onPresent: %.1f ns/call (%d iterations)\n", ns_per_call, kIterations);
    std::printf("frame stats: %.1f fps, %.3f ms avg\n", runtime.frameStats().fps,
                runtime.frameStats().avg_ms);
    runtime.shutdown();
    return 0;
}
