#include "image.hpp"

#include <chrono>
#include <cmath>
#include <fstream>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string>

#include <tiffio.h>

namespace fs = std::filesystem;

static void check(bool condition, const char* what) {
    if (!condition) throw std::runtime_error(what);
}

template<class F>
static void expect_error(F fn) {
    try {
        fn();
    } catch (const std::runtime_error&) {
        return;
    }
    throw std::runtime_error("expected operation to fail");
}

static std::string read(const fs::path& path) {
    std::ifstream stream(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(stream), {}};
}

int main() {
    const auto id = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto dir = fs::temp_directory_path() / ("dd-codec-" + std::to_string(id));
    check(fs::create_directory(dir), "create codec test directory");
    const auto jpeg = dir / "測試.jpg", tiff = dir / "測試.tif";
    dd::Image input{32, 16, {}};
    for (int y = 0; y < input.height; ++y)
        for (int x = 0; x < input.width; ++x)
            input.rgb.insert(input.rgb.end(), {x < 16 ? 0.08f : 0.73f, 0.21f, 0.14f});

    dd::export_image(input, {}, jpeg, dd::Format::jpeg);
    const auto data = read(jpeg);
    check(data.find("ICC_PROFILE") != std::string::npos, "missing JPEG ICC");
    auto decoded = dd::load_jpeg(jpeg);
    check(decoded.width == 32 && decoded.height == 16, "JPEG dimensions");
    check(std::abs(decoded.rgb.front() - 0.08f) < .025f &&
          std::abs(decoded.rgb[3 * 24] - .73f) < .025f, "JPEG linear RGB round trip");

    // TIFF/EXIF orientation 6 is 90 degrees clockwise. Top row must become right edge.
    const unsigned char exif[]{0xff, 0xe1, 0, 34, 'E','x','i','f',0,0, 'I','I',42,0,
        8,0,0,0, 1,0, 0x12,1,3,0,1,0,0,0,6,0,0,0, 0,0,0,0};
    auto rotated = dir / "rotated.jpg";
    std::ofstream(rotated, std::ios::binary) << data.substr(0, 2)
        << std::string(reinterpret_cast<const char*>(exif), sizeof(exif)) << data.substr(2);
    auto upright = dd::load_jpeg(rotated);
    check(upright.width == 16 && upright.height == 32 && upright.rgb.front() < .2f &&
          upright.rgb[3 * 16 * 30] > .6f, "EXIF orientation");

    const dd::Edits edits{.exposure = .25f};
    dd::export_image(input, edits, tiff, dd::Format::tiff16);
    std::unique_ptr<TIFF, decltype(&TIFFClose)> tif(TIFFOpen(tiff.c_str(), "r"), TIFFClose);
    check(bool(tif), "TIFF open");
    std::uint16_t bits = 0;
    std::uint32_t size = 0;
    void* icc = nullptr;
    check(TIFFGetField(tif.get(), TIFFTAG_BITSPERSAMPLE, &bits) && bits == 16, "TIFF bit depth");
    check(TIFFGetField(tif.get(), TIFFTAG_ICCPROFILE, &size, &icc) && size && icc, "missing TIFF ICC");
    std::vector<std::uint16_t> expected(32 * 3), actual(32 * 3);
    check(TIFFScanlineSize(tif.get()) == 32 * 3 * 2, "TIFF row size");
    for (int y = 0; y < 16; ++y) {
        dd::render_row(input, edits, y, expected.data());
        check(TIFFReadScanline(tif.get(), actual.data(), y) == 1 && actual == expected, "TIFF row");
    }

    // Rotate and crop both axes. The red transition must now run down the image.
    dd::Edits crop;
    crop.geometry = {1,0,.25,.25,.75,.75};
    const auto cropped_jpg = dir / "crop.jpg", cropped_tif = dir / "crop.tif";
    dd::export_image(input, crop, cropped_jpg, dd::Format::jpeg);
    auto cropped = dd::load_jpeg(cropped_jpg);
    check(cropped.width == 8 && cropped.height == 16 && cropped.rgb.front() < .2f &&
          cropped.rgb[3*8*15] > .6f, "cropped JPEG dimensions or orientation");
    dd::export_image(input, crop, cropped_tif, dd::Format::tiff16);
    tif.reset(TIFFOpen(cropped_tif.c_str(), "r"));
    std::uint32_t width = 0, height = 0;
    check(tif && TIFFGetField(tif.get(), TIFFTAG_IMAGEWIDTH, &width) && width == 8 &&
          TIFFGetField(tif.get(), TIFFTAG_IMAGELENGTH, &height) && height == 16,
          "cropped TIFF dimensions");
    expected.resize(8*3);
    actual.resize(8*3);
    for (int y = 0; y < 16; ++y) {
        dd::render_row(input, crop, y, expected.data());
        check(TIFFReadScanline(tif.get(), actual.data(), y) == 1 && actual == expected,
              "cropped TIFF row");
    }

    expect_error([&] { dd::export_image(input, edits, jpeg, dd::Format::jpeg); });
    check(read(jpeg) == data, "existing image changed");
    fs::create_symlink(dir / "missing", dir / "dangling");
    expect_error([&] { dd::export_image(input, edits, dir / "dangling", dd::Format::tiff16); });
    check(fs::is_symlink(dir / "dangling"), "symlink overwritten");
    for (const auto& entry : fs::directory_iterator(dir))
        check(!entry.path().filename().string().starts_with(".dd-export-"), "orphaned output");
    fs::resize_file(jpeg, data.size() - 2);
    expect_error([&] { dd::load_jpeg(jpeg); });
    fs::remove_all(dir);
}
