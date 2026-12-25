#include "BackgroundImage.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <vector>

int main()
{
    const int width = 1600, height = 900, samples = 30;
    std::vector<FXColor> pixels(width * height);
    for (int y = 0; y < height; ++y)
        for (int x = 0; x < width; ++x)
            pixels[y * width + x] = FXRGBA(x % 256, y % 256, (x + y) % 256, 255);
    FXApp app("overlay-benchmark", "swordfish");
    FXImage source(&app, pixels.data(), IMAGE_KEEP, width, height);
    for (const char* mode : {"fit", "fill", "tile"})
    {
        BackgroundOverlay overlay;
        std::vector<double> times;
        for (int i = 0; i < samples + 3; ++i)
        {
            const auto start = std::chrono::steady_clock::now();
            overlay.render(source, width, height, mode, 100);
            const auto end = std::chrono::steady_clock::now();
            if (overlay.pixels != pixels)
            {
                std::fprintf(stderr, "%s: rendered pixels differ from input\n", mode);
                return 1;
            }
            if (i >= 3)
                times.push_back(std::chrono::duration<double, std::milli>(end - start).count());
        }
        std::sort(times.begin(), times.end());
        std::printf("%s: n=%d median=%.3f ms p95=%.3f ms max=%.3f ms\n",
                    mode, samples, (times[14] + times[15]) / 2, times[28], times.back());
    }
}
