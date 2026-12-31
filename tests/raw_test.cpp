#include "image.hpp"

#include <tiffio.h>

#include <chrono>
#include <cmath>
#include <iostream>
#include <memory>
#include <stdexcept>

namespace fs = std::filesystem;

static void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

// An uncompressed DNG with no preview: a dark upper half and a brighter lower
// half. A camera whose ColorMatrix1 maps XYZ to sRGB simplifies the oracle.
static void write_dng(const fs::path& path, int phase, bool linear, bool matrix_tag = true) {
    std::unique_ptr<TIFF, decltype(&TIFFClose)> file(TIFFOpen(path.string().c_str(), "w"), TIFFClose);
    require(bool(file), "could not create test DNG");
    auto set = [&](std::uint32_t tag, auto... args) {
        require(TIFFSetField(file.get(), tag, args...) != 0, "could not set DNG field");
    };
    std::uint8_t version[]{1, 4, 0, 0};
    std::uint16_t dim[]{2, 2};
    std::uint8_t rggb[]{0, 1, 1, 2}, cfa[4]{};
    for (int i = 0; i < 4; ++i) cfa[i] = rggb[i ^ phase];
    float black[]{32, 64, 128, 256};
    std::uint32_t white = 4096;
    float neutral[]{.5f, 1.f, .75f};
    float matrix[]{3.24045f, -1.5371f, -.49853f, -.96927f, 1.876f, .04156f,
                   .05564f, -.20403f, 1.0572f};
    set(TIFFTAG_DNGVERSION, version);
    set(TIFFTAG_UNIQUECAMERAMODEL, "Darkroom Test");
    set(TIFFTAG_MAKE, "Darkroom");
    set(TIFFTAG_MODEL, "Test");
    set(TIFFTAG_IMAGEWIDTH, 96);
    set(TIFFTAG_IMAGELENGTH, 64);
    set(TIFFTAG_ROWSPERSTRIP, 64);
    set(TIFFTAG_PHOTOMETRIC, linear ? 34892 : PHOTOMETRIC_CFA);
    set(TIFFTAG_SAMPLESPERPIXEL, linear ? 3 : 1);
    set(TIFFTAG_BITSPERSAMPLE, 16);
    set(TIFFTAG_PLANARCONFIG, PLANARCONFIG_CONTIG);
    set(TIFFTAG_ORIENTATION, ORIENTATION_RIGHTTOP);
    if (!linear) {
        // libtiff 4.5.1 defines TIFF/EP tag IDs but may not register the fields.
        static char repeat_name[] = "CFARepeatPatternDim", pattern_name[] = "CFAPattern";
        const TIFFFieldInfo fields[]{
            {TIFFTAG_CFAREPEATPATTERNDIM, 2, 2, TIFF_SHORT, FIELD_CUSTOM, 1, 0, repeat_name},
            {TIFFTAG_CFAPATTERN, TIFF_VARIABLE, TIFF_VARIABLE, TIFF_BYTE, FIELD_CUSTOM, 1, 1,
             pattern_name}};
        for (const auto& field : fields)
            if (!TIFFFindField(file.get(), field.field_tag, TIFF_ANY))
                require(TIFFMergeFieldInfo(file.get(), &field, 1) == 0, "could not add CFA tag");
        set(TIFFTAG_CFAREPEATPATTERNDIM, dim);
        set(TIFFTAG_CFAPATTERN, 4, cfa);
        set(TIFFTAG_BLACKLEVELREPEATDIM, dim);
        set(TIFFTAG_BLACKLEVEL, 4, black);
    }
    set(TIFFTAG_WHITELEVEL, 1, &white);
    if (matrix_tag) set(TIFFTAG_COLORMATRIX1, 9, matrix);
    set(TIFFTAG_CALIBRATIONILLUMINANT1, 21);
    set(TIFFTAG_ASSHOTNEUTRAL, 3, neutral);
    for (int y = 0; y < 64; ++y) {
        std::uint16_t row[96 * 3]{};
        for (int x = 0; x < (linear ? 288 : 96); ++x) {
            const int site = y % 2 * 2 + x % 2;
            const int ch = linear ? x % 3 : cfa[site];
            const float floor = linear ? 0 : black[site];
            const float intensity = (y < 32 ? .125f : .25f) * (ch + 1);
            row[x] = std::lround(floor + (white - floor) * intensity * neutral[ch]);
        }
        require(TIFFWriteScanline(file.get(), row, y) == 1, "could not write DNG scanline");
    }
}

int main() {
    const auto id = std::chrono::steady_clock::now().time_since_epoch().count();
    auto dir = fs::temp_directory_path() / ("dd-raw-" + std::to_string(id));
    if (!fs::create_directory(dir)) return 1;
    const auto path = dir / "sensor.dng";
    int result = 0;
    try {
        for (int test = 0; test < 5; ++test) {
            write_dng(path, test % 4, test == 4);
            const auto img = dd::load_raw(path);
            require(img.width == 64 && img.height == 96, "RAW orientation or size");
            require(img.rgb.size() == 64 * 96 * 3, "RAW pixel count");
            for (int y = 0; y < 96; ++y)
                for (int x = 0; x < 64; ++x)
                    for (int c = 0; c < 3; ++c) {
                        const float value = img.rgb[(64 * y + x) * 3 + c];
                        require(std::isfinite(value), "non-finite RAW result");
                        if (x == 31 || x == 32) continue; // demosaic across the step
                        const float expected = (x < 32 ? .25f : .125f) * (c + 1);
                        require(std::abs(value - expected) < .001f, "incorrect RAW color");
                    }
        }
        const auto rejected = [&] {
            try { dd::load_raw(path); }
            catch (const std::runtime_error&) { return true; }
            return false;
        };
        write_dng(path, 0, false, false);
        require(rejected(), "unknown sensor without calibration accepted");
        fs::resize_file(path, 32);
        require(rejected(), "truncated RAW accepted");
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        result = 1;
    }
    fs::remove_all(dir);
    return result;
}
