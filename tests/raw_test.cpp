#include "image.hpp"

#include <tiffio.h>

#include <algorithm>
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
static void write_dng(const fs::path& path, int phase, bool linear, bool matrix_tag = true, bool chart=false, float clipped=0) {
    const int width=chart?336:96, height=chart?272:64;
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
    set(TIFFTAG_IMAGEWIDTH, width);
    set(TIFFTAG_IMAGELENGTH, height);
    set(TIFFTAG_ROWSPERSTRIP, height);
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
    std::vector<std::uint16_t> row(width*(linear?3:1));
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < int(row.size()); ++x) {
            const int site = y % 2 * 2 + x % 2;
            const int ch = linear ? x % 3 : cfa[site];
            const float floor = linear ? 0 : black[site];
            // A smooth achromatic slanted grating crosses 128- and 256-pixel tile edges.
            const float intensity = clipped ? std::min(clipped,1.f/neutral[ch]) : chart ? .32f+.24f*std::cos((x+.26f*y)*.88f)
                                          : (y < 32 ? .125f : .25f) * (ch + 1);
            row[x] = std::lround(floor + (white - floor) * intensity * neutral[ch]);
        }
        require(TIFFWriteScanline(file.get(), row.data(), y) == 1, "could not write DNG scanline");
    }
}

static void test_chart(const fs::path& path, int phase) {
    write_dng(path,phase,false,true,true);
    auto raw=dd::open_raw(path);
    require(raw.raw && raw.rgb.empty(),"opened RAW must not own a complete float image");
    auto old=dd::raw_preview(raw,336,false);
    auto full=dd::raw_preview(raw,336,true);
    auto measure=[](const dd::Image& image) {
        double residual=0,contrast=0;
        for(int y=4;y<image.height-4;++y) for(int x=4;x<image.width-4;++x) {
            auto* p=image.rgb.data()+3*(y*image.width+x);
            residual+=std::abs(p[0]-p[1])+std::abs(p[2]-p[1]);
            contrast+=std::abs(p[1]-p[1-3*image.width]);
        }
        return std::array{residual,contrast};
    };
    auto a=measure(old), b=measure(full);
    require(b[0]<.75*a[0],"v3 false color regression");
    require(b[1]>=.95*a[1],"v3 edge contrast regression");
    require(dd::raw_preview(raw,1,true).rgb.size()==3,"single-pixel preview");
    auto preview=dd::raw_preview(raw,123,false);
    require(preview.rgb==dd::preview(old,123).rgb,"legacy preview changed");
    // Raw tiles (including their filter halos) must agree with independently
    // materialized float input at all phases, after rotation, crop and zoom.
    for(int mode=0;mode<3;++mode) {
        dd::Edits e;
        e.v3=mode!=0;
        if(mode==2) {
            e.sharpen_detail=75; e.luma_contrast=20; e.luma_detail=65; e.color_detail=72; e.color_smooth=90;
            e.color_noise=65; e.denoise=35; e.sharpening=47; e.masking=27; e.radius=2.4f;
            e.geometry={phase,-11.2f,.03,.06,.97,.95};
        }
        const auto& reference=e.v3?full:old;
        auto size=dd::output_size(raw,e.geometry);
        std::vector<std::uint16_t> actual(size.width*3),expected(size.width*3);
        for(int y=0;y<size.height;++y) {
            dd::render_row(raw,e,y,actual.data());
            dd::render_row(reference,e,y,expected.data());
            for(std::size_t i=0;i<actual.size();++i)
                require(std::abs(int(actual[i])-expected[i])<=1,"RAW tile boundary or stale cache");
        }
    }
    for(int x:{0,128,271}) for(int y:{0,127,256,335}) {
        auto sample=dd::sample_linear(raw,x,y,true);
        for(int c=0;c<3;++c)
            require(std::abs(sample[c]-full.rgb[3*(y*full.width+x)+c])<1.e-6f,"RAW sampling alignment");
    }
}

static void check_highlights(const fs::path& path) {
    for(bool linear:{false,true}) for(float level:{1.2f,1.6f,2.2f}) {
        write_dng(path,0,linear,true,false,level);
        auto raw=dd::open_raw(path);
        require(raw.camera.valid && raw.camera.as_shot && !raw.camera.model.empty(),"camera metadata");
        dd::Edits e;
        e.process=10;
        std::vector<float> on(raw.width*3),off(on.size()),again(on.size());
        dd::render_hdr_row(raw,e,2,on.data());
        e.recover=false;
        dd::render_hdr_row(raw,e,2,off.data());
        e.recover=true;
        dd::render_hdr_row(raw,e,2,again.data());
        require(on==again && off[1]<1.01f && on[1]>1.1f,"highlight tile invalidation");
        auto preview=dd::raw_preview(raw,100,true,true);
        for(int i=0;i<raw.width*3;++i) {
            require(std::abs(on[i]-std::min(level,2.f))<.004f,"one, two or fully clipped channels");
            require(std::abs(on[i]-preview.rgb[raw.width*6+i])<.00001f,"preview mismatch");
        }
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
            auto source=dd::open_raw(path);
            auto v3=dd::raw_preview(source,96,true);
            require(dd::raw_preview(source,96,false).rgb==img.rgb,"legacy RAW path");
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
                        if(x<28 || x>35)
                            require(std::abs(v3.rgb[(64*y+x)*3+c]-expected)<.001f,"incorrect v3 color");
                    }
        }
        for(int phase=0;phase<4;++phase) test_chart(path,phase);
        check_highlights(path);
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
