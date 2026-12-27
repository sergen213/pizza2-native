#pragma once
#include "formats/bc7.h"

namespace pc2::art {
// All levels, each half the size of the one before: a mean over the area of premultiplied colours. Then blocks.
formats::Bc7 encode_bc7(const formats::Image&);

// How far the first level is from the picture, premultiplied, over the pixels that are not fully transparent in both.
struct Difference {
    double psnr = 99;       // decibels, 99 = none
    double worst_block = 0; // root mean square of the worst 4x4 block, in steps of 255
};
Difference compare(const formats::Image&, const formats::Bc7&);
} // namespace pc2::art
