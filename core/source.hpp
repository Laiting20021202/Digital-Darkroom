#pragma once

#include "image.hpp"

namespace dd {

// Read an upright region in linear sRGB. Edge extensions for demosaic are
// taken from the sensor, irrespective of where this region starts or ends.
void read_raw_block(const Image& image, bool v3, int left, int top, int w, int h, float* out,bool recover=false);

} // namespace dd
