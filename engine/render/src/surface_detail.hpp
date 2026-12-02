#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

namespace ski::render {

// A periodic linear-data texture. RG encodes a tangent-space slope, B grain,
// A packed-snow ridges. Mips are averaged before upload on every Vulkan device.
struct SurfaceDetail {
    static constexpr unsigned size = 512, levels = 10;
    std::vector<std::uint8_t> pixels;
    std::array<std::size_t, levels> offsets{};

    SurfaceDetail() {
        std::vector<float> height(size * size);
        auto hash = [](unsigned x, unsigned y) {
            unsigned h = x * 1597334677u ^ y * 3812015801u;
            h = (h ^ (h >> 16)) * 2246822519u;
            return float(h >> 8) / 16777216.f;
        };
        auto noise = [&](unsigned x, unsigned y, unsigned cell) {
            unsigned period = size / cell;
            unsigned a = x/cell, b = y/cell;
            float u = float(x%cell)/cell, v = float(y%cell)/cell;
            u *= u*(3-2*u); v *= v*(3-2*v);
            return std::lerp(std::lerp(hash(a,b),hash((a+1)%period,b),u),
                             std::lerp(hash(a,(b+1)%period),hash((a+1)%period,(b+1)%period),u),v);
        };
        for (unsigned y=0; y<size; ++y)
            for (unsigned x=0; x<size; ++x)
                height[y*size+x] = .34f*noise(x,y,64)+.25f*noise(x,y,16)+.27f*noise(x,y,4)+.14f*hash(x,y);
        pixels.resize(size*size*4);
        const auto pack = [](float f) { return std::uint8_t(std::clamp(f,0.f,1.f)*255.f+.5f); };
        for (unsigned y=0; y<size; ++y) {
            for (unsigned x=0; x<size; ++x) {
                unsigned i=y*size+x;
                pixels[4*i]=pack(.5f+height[i]-height[y*size+(x+1)%size]);
                pixels[4*i+1]=pack(.5f+height[i]-height[((y+1)%size)*size+x]);
                pixels[4*i+2]=pack(height[i]);
                pixels[4*i+3]=pack(.5f+.5f*std::cos(.19634954f*y+.28f*height[i]));
            }
        }
        for (unsigned level=1; level<levels; ++level) {
            const unsigned n=size>>level;
            offsets[level]=pixels.size();
            pixels.resize(pixels.size()+4*n*n);
            for (unsigned y=0; y<n; ++y)
                for (unsigned x=0; x<n; ++x)
                    for (unsigned c=0; c<4; ++c) {
                        auto i=offsets[level-1]+4*(2*y*2*n+2*x)+c;
                        pixels[offsets[level]+4*(y*n+x)+c]=(pixels[i]+pixels[i+4]+pixels[i+8*n]+pixels[i+8*n+4]+2)/4;
                    }
        }
    }
};
} // namespace ski::render
