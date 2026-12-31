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

struct Hsl {
    float hue=0, saturation=0, luminance=0;
    bool operator==(const Hsl&) const = default;
};
using Curve = std::array<float,5>;
inline constexpr Curve identity_curve{0,.25f,.5f,.75f,1};

// Bounds are fractions of the upright, straightened frame, before final cropping.
struct Geometry {
    int turns=0;
    float angle=0;
    double left=0, top=0, right=1, bottom=1;
    bool operator==(const Geometry&) const = default;
};
struct Size { int width, height; };

struct Edits {
    float exposure = 0, contrast = 0, highlights = 0, shadows = 0;
    float temperature = 0, tint = 0, vibrance = 0, saturation = 0;
    bool modern=true;
    std::array<Curve,4> curves{identity_curve,identity_curve,identity_curve,identity_curve};
    std::array<Hsl,8> hsl{};
    Geometry geometry;
    bool operator==(const Edits&) const = default;
};

enum class Format { jpeg, tiff16 };

Image load_raw(const std::filesystem::path& path);
Image load_jpeg(const std::filesystem::path& path);
Image preview(const Image& source, int longest_edge);

float sample_curve(const Curve& curve, float x);
float auto_exposure(const Image& image);
void develop_span(const float* src, int width, const Edits& e, std::uint16_t* out);
Size output_size(const Image& image, const Geometry& g);
Geometry rotate(Geometry g, int quarter_turns);
void render_span(const Image& image, const Edits& edits, int x, int y, int count,
                 std::uint16_t* out);

// Writes output_size(image, edits.geometry).width * 3 unsigned 16-bit sRGB samples to a caller-owned row.
void render_row(const Image& image, const Edits& edits, int y, std::uint16_t* out);

// The destination must not exist.
void export_image(const Image& image, const Edits& edits,
                  const std::filesystem::path& path, Format format);

} // namespace dd
