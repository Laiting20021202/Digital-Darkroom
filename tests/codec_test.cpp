#include "image.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string>

#include <jpeglib.h>
#include <lcms2.h>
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


static void check_profile(const void* bytes, unsigned length, dd::Space space, bool hdr) {
    std::unique_ptr<void, decltype(&cmsCloseProfile)> profile(cmsOpenProfileFromMem(bytes, length), cmsCloseProfile);
    check(profile && cmsGetColorSpace(profile.get()) == cmsSigRgbData, "RGB ICC");
    auto* red = static_cast<cmsCIEXYZ*>(cmsReadTag(profile.get(), cmsSigRedColorantTag));
    auto* trc = static_cast<cmsToneCurve*>(cmsReadTag(profile.get(), cmsSigRedTRCTag));
    // D50-adapted red primary X distinguishes these spaces even for linear profiles.
    const double red_x = space == dd::Space::srgb ? .4361 : space == dd::Space::p3 ? .5151 : .6098;
    check(red && std::abs(red->X - red_x) < .001, "incorrect ICC primaries");
    const double mid = hdr ? .5 : space == dd::Space::adobe ? std::pow(.5, 563./256) : .214041;
    check(trc && std::abs(cmsEvalToneCurveFloat(trc, .5f) - mid) < .0001, "incorrect ICC transfer");
}

static void check_profile(TIFF* tiff, dd::Space space, bool hdr) {
    std::uint32_t length = 0;
    void* bytes = nullptr;
    check(TIFFGetField(tiff, TIFFTAG_ICCPROFILE, &length, &bytes) && length && bytes, "missing ICC");
    check_profile(bytes,length,space,hdr);
}

// Read the stored samples without color management, then reopen through the
// app. A mislabeled file or two mutually cancelling conversion bugs must fail.
static void check_film_exports(const fs::path& dir) {
    using namespace dd;
    using RGB=std::array<float,3>;
    const RGB patches[]{{.18f,.42f,.20f},{.46f,.23f,.14f},{.18f,.18f,.18f},{-.03f,.45f,.20f}};
    Image input{64,16,{}};
    for(int y=0;y<input.height;++y)
        for(auto& patch:patches) for(int x=0;x<16;++x)
            input.rgb.insert(input.rgb.end(),patch.begin(),patch.end());
    Edits e;
    e.process=11; e.look=Look::velvia50;
    std::array<float,64*3> source{};
    render_float_row(input,e,0,source.data(),false);
    check(source[3*56]<0,"test requires an Adobe RGB green outside sRGB");
    for(auto space:{Space::srgb,Space::adobe}) for(auto format:{Format::jpeg,Format::tiff16}) {
        bool jpeg=format==Format::jpeg,adobe=space==Space::adobe;
        auto path=dir/("film-"+std::to_string(int(space))+(jpeg?".jpg":".tif"));
        export_image(input,e,path,{.format=format,.space=space,.quality=100});
        std::array<std::uint16_t,64*3> samples{};
        if(jpeg) {
            std::unique_ptr<FILE,decltype(&std::fclose)> file(std::fopen(path.c_str(),"rb"),std::fclose);
            check(bool(file),"open film JPEG");
            jpeg_decompress_struct c{};
            jpeg_error_mgr error{};
            c.err=jpeg_std_error(&error);
            jpeg_create_decompress(&c);
            jpeg_stdio_src(&c,file.get());
            jpeg_save_markers(&c,JPEG_APP0+2,65535);
            jpeg_read_header(&c,TRUE);
            JOCTET* icc=nullptr;
            unsigned length=0;
            check(jpeg_read_icc_profile(&c,&icc,&length),"JPEG ICC APP2");
            check_profile(icc,length,space,false);
            std::free(icc);
            c.out_color_space=JCS_RGB;
            jpeg_start_decompress(&c);
            check(c.output_width==64 && c.output_height==16 && c.data_precision==8,"film JPEG dimensions");
            std::array<JSAMPLE,64*3> row{};
            JSAMPROW data=row.data();
            check(jpeg_read_scanlines(&c,&data,1)==1,"film JPEG scanline");
            jpeg_destroy_decompress(&c);
            for(size_t i=0;i<row.size();++i) samples[i]=257*row[i];
        } else {
            std::unique_ptr<TIFF,decltype(&TIFFClose)> tif(TIFFOpen(path.c_str(),"r"),TIFFClose);
            check(tif && TIFFScanlineSize(tif.get())==sizeof(samples),"film TIFF16 scanline");
            check_profile(tif.get(),space,false);
            check(TIFFReadScanline(tif.get(),samples.data(),0)==1,"film TIFF16 readback");
        }
        auto reopened=load_image(path);
        check(reopened.width==64 && reopened.height==16,"reopened film dimensions");
        for(int x:{8,24,40,56}) {
            if(x==56 && !adobe) continue; // outside the smaller destination
            int i=3*x;
            auto r=source[i],g=source[i+1],b=source[i+2];
            // D65 linear sRGB -> Adobe RGB (1998), independent of LittleCMS.
            RGB linear=adobe?RGB{.7151256f*r+.2848744f*g,g,.04116195f*g+.95883805f*b}:RGB{r,g,b};
            for(int k=0;k<3;++k) {
                double v=linear[k];
                double code=adobe?std::pow(v,256./563):v<.0031308?12.92*v:1.055*std::pow(v,1./2.4)-.055;
                check(std::abs(code-samples[i+k]/65535.)<(jpeg?.012:.0002),"film pixel encoding");
                check(std::abs(reopened.rgb[i+k]-source[i+k])<(jpeg?.022:.0002),"film ICC round trip");
            }
        }
    }
}

static void check_exports(const fs::path& dir, const dd::Image& input) {
    using namespace dd;
    std::unique_ptr<TIFF, decltype(&TIFFClose)> tif(nullptr, TIFFClose);
    Image bright{2, 1, {2.f, 2.f, 2.f, 1.f, 0.f, 0.f}};
    float reference[6]{};
    render_hdr_row(bright, {}, 0, reference);
    check(reference[0] > 1.1f, "test needs superwhite reference");

    for (auto space : {Space::srgb, Space::p3, Space::adobe}) {
        const auto stem = std::to_string(int(space));
        auto jpg = dir / (stem + ".jpg");
        export_image(input, {}, jpg, {.space=space, .quality=100, .max_edge=65535});
        auto decoded = load_jpeg(jpg);
        check(decoded.width == 32 && decoded.height == 16, "must not upscale");
        for (int i : {0, 1, 2, 72, 73, 74})
            check(std::abs(decoded.rgb[i] - input.rgb[i]) < .025f, "JPEG RGB/ICC round trip");

        // One fractional-width pixel straddles the red edge exactly halfway.
        auto path = dir / (stem + ".tif");
        export_image(input, {}, path, {.format=Format::tiff16, .space=space, .max_edge=9});
        tif.reset(TIFFOpen(path.c_str(), "r"));
        std::uint32_t w = 0, h = 0;
        std::uint16_t compression = 0, type = 0, bits = 0;
        check(tif && TIFFGetField(tif.get(), TIFFTAG_IMAGEWIDTH, &w) && w == 9 &&
              TIFFGetField(tif.get(), TIFFTAG_IMAGELENGTH, &h) && h == 5, "aspect-preserving downscale");
        check(TIFFGetField(tif.get(), TIFFTAG_COMPRESSION, &compression) &&
              compression == COMPRESSION_ADOBE_DEFLATE, "lossless compression");
        check_profile(tif.get(), space, false);
        std::uint16_t row[27]{};
        check(TIFFReadScanline(tif.get(), row, 0) == 1, "TIFF16 decoded");
        // Independent D65 linear red coefficients of the sRGB-to-target matrices.
        const double r = space == Space::p3 ? .822462 : space == Space::adobe ? .715125 : 1.;
        const double mid = r * .405 + (1-r) * .21;
        const double encoded = space == Space::adobe ? std::pow(mid, 256./563) : 1.055*std::pow(mid, 1./2.4)-.055;
        check(std::abs(row[12] / 65535. - encoded) < .002, "incorrect color conversion or linear resize");

        auto hdr = dir / (stem + "-hdr.tif");
        export_image(bright, {}, hdr, {.format=Format::tiff32, .space=space});
        tif.reset(TIFFOpen(hdr.c_str(), "r"));
        check(tif && TIFFGetField(tif.get(), TIFFTAG_BITSPERSAMPLE, &bits) && bits == 32 &&
              TIFFGetField(tif.get(), TIFFTAG_SAMPLEFORMAT, &type) && type == SAMPLEFORMAT_IEEEFP,
              "TIFF32 sample type");
        check_profile(tif.get(), space, true);
        float pixels[6]{};
        check(TIFFScanlineSize(tif.get()) == sizeof(pixels) &&
              TIFFReadScanline(tif.get(), pixels, 0) == 1, "float TIFF row");
        check(std::abs(pixels[0] - reference[0]) < .001f, "HDR highlights clipped");
        check(std::abs(pixels[3] - (r*reference[3] + (1-r)*reference[4])) < .001,
              "linear HDR primary conversion");
        expect_error([&] { export_image(input, {}, hdr, {.format=Format::tiff32}); });
    }

    auto compressed = dir / "low.jpg";
    export_image(input, {}, compressed, {.quality=1, .max_edge=1});
    auto decoded = load_jpeg(compressed);
    check(decoded.width == 1 && decoded.height == 1, "minimum size");
    auto first_quantizer = [](const std::string& data) {
        const auto pos = data.find("\xff\xdb");
        check(pos != std::string::npos, "missing quantization table");
        return static_cast<unsigned char>(data.at(pos+5));
    };
    check(first_quantizer(read(compressed)) > first_quantizer(read(dir / "0.jpg")), "JPEG quality ignored");
    const auto bad = dir / "invalid.tif";
    expect_error([&] { export_image(input, {}, bad, {.quality=0}); });
    expect_error([&] { export_image(input, {}, bad, {.quality=101}); });
    expect_error([&] { export_image(input, {}, bad, {.max_edge=-1}); });
    expect_error([&] { export_image(input, {}, bad, {.max_edge=65536}); });
    check(!fs::exists(bad), "invalid request left a file");

    Edits crop;
    crop.geometry = {1,0,.25,.25,.75,.75};
    auto hdr = dir / "crop-hdr.tif";
    export_image(input, crop, hdr, {.format=Format::tiff32, .max_edge=2, .compress=false});
    tif.reset(TIFFOpen(hdr.c_str(), "r"));
    std::uint16_t compression = 0;
    float pixel[3]{};
    check(tif && TIFFGetField(tif.get(), TIFFTAG_COMPRESSION, &compression) &&
          compression == COMPRESSION_NONE && TIFFScanlineSize(tif.get()) == sizeof(pixel),
          "uncompressed HDR crop");
    check(TIFFReadScanline(tif.get(), pixel, 0) == 1 && pixel[0] < .2f &&
          TIFFReadScanline(tif.get(), pixel, 1) == 1 && pixel[0] > .6f, "resize after geometry");
}

static void check_wide(const fs::path& dir) {
    using namespace dd;
    using Triplet=std::array<float,3>;
    // Independent D65 P3 -> XYZ colorimetry. Both saturated primaries
    // require negative linear-sRGB channels, even well below white.
    auto lab=[](Triplet c) {
        auto [r,g,b]=c;
        cmsCIEXYZ xyz{.48657095*r+.26566769*g+.19821729*b,
                      .22897456*r+.69173852*g+.07928691*b,
                                     .04511338*g+1.04394437*b};
        cmsCIEXYZ d65{.95045593,1.,1.08905775};
        cmsCIELab result;
        cmsXYZ2Lab(&d65,&result,&xyz);
        return result;
    };
    const Triplet patches[]{{1,0,0},{0,1,0},{.85f,.025f,.01f},{.18f,.18f,.18f}};
    Image im{4,1,{}};
    for(auto [r,g,b]:patches) im.rgb.insert(im.rgb.end(),
        {1.22494018f*r-.22494018f*g, -.04205695f*r+1.04205695f*g,
         -.01963755f*r-.07863605f*g+1.09827360f*b});
    Edits e;
    e.process=11;
    float row[12]{};
    render_float_row(im,e,0,row,false);
    check(row[0]>1.2f && row[1]<-.04f && row[3]<-.22f,"wide-gamut input clipped");
    for(int mode=0;mode<3;++mode) {
        auto path=dir/("wide"+std::to_string(mode)+".tif");
        if(mode==1) e.points[0]={{0,0},{.5f,.5f},{1,1}};
        if(mode==2) {e.hdr=true; e.exposure=1;}
        export_image(im,e,path,{.format=mode==2 ? Format::tiff32:Format::tiff16,.space=Space::p3});
        std::unique_ptr<TIFF,decltype(&TIFFClose)> tif(TIFFOpen(path.c_str(),"r"),TIFFClose);
        check(bool(tif),"P3 file");
        check_profile(tif.get(),Space::p3,mode==2);
        if(mode==2) {
            check(TIFFReadScanline(tif.get(),row,0)==1,"P3 float readback");
            for(float& v:row) v*=.5f;
        } else {
            std::uint16_t encoded[12]{};
            check(TIFFReadScanline(tif.get(),encoded,0)==1,"P3 16-bit readback");
            for(int i=0;i<12;++i) {
                float s=encoded[i]/65535.f;
                row[i]=s<=.04045f ? s/12.92f:std::pow((s+.055f)/1.055f,2.4f);
            }
        }
        for(int i=0;i<4;++i) {
            auto a=lab(patches[i]),b=lab({row[3*i],row[3*i+1],row[3*i+2]});
            check(cmsCIE2000DeltaE(&a,&b,1,1,1)<=2,"P3 patch delta-E exceeds two");
        }
    }
    // A tagged JPEG must keep its signed linear channels after import.
    Image patch{16,16,{}};
    for(int i=0;i<256;++i) patch.rgb.insert(patch.rgb.end(),im.rgb.begin(),im.rgb.begin()+3);
    e.hdr=false; e.exposure=0;
    auto jpeg=dir/"wide.jpg";
    export_image(patch,e,jpeg,{.format=Format::jpeg,.space=Space::p3,.quality=100});
    auto decoded=load_jpeg(jpeg);
    check(decoded.rgb[0]>1.15f && decoded.rgb[1]<-.02f,"tagged P3 JPEG clipped to sRGB");
    auto path=dir/"wide-srgb.tif";
    export_image(im,e,path,{.format=Format::tiff16});
    std::unique_ptr<TIFF,decltype(&TIFFClose)> tif(TIFFOpen(path.c_str(),"r"),TIFFClose);
    std::uint16_t actual[12],display[12];
    render_row(im,e,0,display);
    check(tif && TIFFReadScanline(tif.get(),actual,0)==1,"wide sRGB readback");
    for(int i=0;i<12;++i) check(std::abs(int(actual[i])-display[i])<=1,"preview mismatch");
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

    check_exports(dir, input);
    check_film_exports(dir);
    check_wide(dir);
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
