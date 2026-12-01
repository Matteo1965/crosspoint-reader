#pragma once
#include <HalStorage.h>
#include <cstdint>
#include <memory>

namespace ProgressiveJpeg {
struct Deleter { void operator()(uint8_t* p) const; };
using Pixels = std::unique_ptr<uint8_t[], Deleter>;
// Full-resolution grayscale, allocated exclusively in PSRAM.
Pixels decode(HalFile& file, int width, int height);
}
