#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <vector>

namespace dd {

// Interleaved, scene-linear sRGB (D65). Keep highlight headroom until output.
struct Image {
    int width = 0, height = 0;
    std::vector<float> rgb;
};

struct Edits {
    float exposure = 0, contrast = 0, highlights = 0, shadows = 0;
    float temperature = 0, tint = 0, vibrance = 0, saturation = 0;
    bool operator==(const Edits&) const = default;
};

enum class Format { jpeg, tiff16 };

Image load_raw(const std::filesystem::path& path);
Image load_jpeg(const std::filesystem::path& path);
Image preview(const Image& source, int longest_edge);

// Writes width * 3 unsigned 16-bit sRGB samples to a caller-owned row.
void render_row(const Image& image, const Edits& edits, int y, std::uint16_t* out);

// The destination must not exist.
void export_image(const Image& image, const Edits& edits,
                  const std::filesystem::path& path, Format format);

} // namespace dd
