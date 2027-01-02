#include "image.hpp"
#include "camera.hpp"

#include <tiffio.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>

namespace fs = std::filesystem;

static void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

// An uncompressed DNG with no preview: a dark upper half and a brighter lower
// half. A camera whose ColorMatrix1 maps XYZ to sRGB simplifies the oracle.
static void write_dng(const fs::path& path, int phase, bool linear, bool matrix_tag = true, bool chart=false,
                      float clipped=0, dd::camera::Triplet color={1,1,1},bool as_shot=true, bool trail=false) {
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
    if(as_shot) set(TIFFTAG_ASSHOTNEUTRAL, 3, neutral);
    std::vector<std::uint16_t> row(width*(linear?3:1));
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < int(row.size()); ++x) {
            const int site = y % 2 * 2 + x % 2;
            const int ch = linear ? x % 3 : cfa[site];
            const float floor = linear ? 0 : black[site];
            // A smooth achromatic slanted grating crosses 128- and 256-pixel tile edges.
            const float intensity = trail && (y<15 || y>=48) ? .055f :
                                    clipped ? std::min(clipped*color[ch],1.f/neutral[ch]) : chart ? .32f+.24f*std::cos((x+.26f*y)*.88f)
                                          : (y < 32 ? .125f : .25f) * (ch + 1);
            // Missing-WB reference scene with a neutral area and two hues.
            constexpr float patches[][3]={{.33f,.30f,.27f},{.55f,.30f,.10f},{.11f,.30f,.44f}};
            float sample=!as_shot && !clipped ? patches[x/(int(row.size())/3)][ch]:intensity*neutral[ch];
            row[x] = std::lround(floor + (white - floor) * sample);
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
    // A neutral light trail clips green and blue. Test both sides of the
    // boundary, including the 2/4/8/16-pixel recovery sampling distances.
    for(int phase=0;phase<4;++phase) {
        write_dng(path,phase,false,true,false,1.7f,{1,1,1},true,true);
        auto raw=dd::open_raw(path);
        auto preview=dd::raw_preview(raw,100,true,true);
        dd::Edits e; e.process=11; e.recover=false;
        require(dd::auto_light_color(preview,e) && e.recover && e.raw_standard,"Auto skipped RAW defaults");
        auto again=e;
        require(dd::auto_light_color(preview,again) && again==e,"second Auto changed the recovered result");
        std::vector<std::uint16_t> row(3*raw.width),small(row.size());
        dd::render_row(raw,e,30,row.data());
        dd::render_row(preview,e,30,small.data());
        require(row==small,"light trail preview differs from full resolution");
        for(int x=0;x<raw.width;++x) {
            auto p=row.data()+3*x;
            auto [lo,hi]=std::minmax_element(p,p+3);
            require(*hi-*lo<4*257,"colour fringe across a clipped RAW edge");
            require((x>=16 && x<49) ? *lo>210*257 : *hi<180*257,"lost the light trail edge");
        }
    }
    // The last red site approaches saturation at 1.96 and clips at 2.0.
    for(bool linear:{false,true}) for(float level:{1.2f,1.305f,1.308f,1.6f,1.959f,1.961f,1.978f,1.999f,2.2f}) {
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
    // Bright red and blue are both valid. A clipped green site should not
    // inherit the stronger red channel when there is no valid green nearby.
    using dd::camera::Triplet;
    for(bool linear:{false,true}) for(auto light:{Triplet{2.2f,0,0},Triplet{0,2.2f,0},
                                                   Triplet{0,0,2.2f},Triplet{1.8f,1.5f,1.2f}}) {
        write_dng(path,0,linear,true,false,1,light);
        auto raw=dd::open_raw(path);
        auto preview=dd::raw_preview(raw,1,true,true);
        dd::Edits e;
        e.process=11; e.raw_base=true;
        auto p=dd::camera::Balance(raw.camera,e).apply(dd::sample_linear(preview,0,0,true));
        if(light[0] && light[2]) {
            require(std::abs(preview.rgb[1]-std::sqrt(light[0]*light[2]))<.004f,"single-channel colour overshoot");
        } else for(int k=0;k<3;++k) {
            require(std::abs(p[k]-std::min(light[k],raw.camera.white[k]))<.004f,"saturated light lost its hue");
        }
    }
}

static void check_raw_base() {
    using dd::camera::Balance;
    using dd::camera::Triplet;
    dd::Camera camera;
    camera.to_rgb={{{1.6f,-.6f,0},{-.1f,1.2f,-.1f},{0,-.2f,1.2f}}};
    camera.valid=dd::camera::invert(camera.to_rgb,camera.from_rgb);
    camera.white={2,1,1.5f};
    dd::Edits e;
    e.process=11;
    const Triplet shadow{.003f,.002f,.004f}, pale{1.08f,.98f,1.04f};
    require(Balance(camera,e).apply(shadow)==shadow,"legacy RAW recipe changed");
    e.raw_base=true;
    Balance base(camera,e);
    auto luma=[](Triplet p) { return .2126f*p[0]+.7152f*p[1]+.0722f*p[2]; };
    for(auto p:{shadow,pale}) {
        auto q=base.apply(p);
        require(std::abs(luma(q)-luma(p))<1.e-6f,"RAW profile shifted luminance");
        require(q[0]-q[1]<p[0]-p[1] && q[0]>q[1],"RAW profile lost chroma ordering or failed to fade");
    }
    for(auto p:{Triplet{.45f,.23f,.16f},Triplet{2,.1f,.01f},Triplet{.18f,.18f,.18f},Triplet{2,2,2}})
        require(base.apply(p)==p,"skin, neon or neutral altered by RAW profile");
    require(Balance({},e).apply(shadow)==shadow,"RAW profile applied to non-camera image");
    e.recover=false;
    require(Balance(camera,e).apply(pale)==pale,"disabled highlight recovery changed pale light");
    e.temperature=10;
    auto wb=Balance(camera,e).apply({.18f,.18f,.18f});
    e.raw_base=false;
    require(wb==Balance(camera,e).apply({.18f,.18f,.18f}) && wb[0]>wb[2],"manual camera WB changed");
}

static void check_reference(const fs::path& path) {
    if(!TIFFIsCODECConfigured(COMPRESSION_JPEG)) return;
    for(bool rotated:{false,true}) {
        write_dng(path,0,false);
        auto original=dd::open_raw(path);
        require(!original.camera.reference.valid,"missing preview accepted");
        // Append a single, self-contained JPEG strip. The RAW orientation
        // rotates the dark upper half to the right in the upright rendition.
        std::unique_ptr<TIFF,decltype(&TIFFClose)> file(TIFFOpen(path.string().c_str(),"a"),TIFFClose);
        require(bool(file),"cannot append preview");
        int w=rotated?512:768,h=rotated?768:512;
        auto set=[&](std::uint32_t tag,int value) {
            require(TIFFSetField(file.get(),tag,value)!=0,"cannot set preview field");
        };
        set(TIFFTAG_SUBFILETYPE,FILETYPE_REDUCEDIMAGE);
        set(TIFFTAG_IMAGEWIDTH,w); set(TIFFTAG_IMAGELENGTH,h);
        set(TIFFTAG_ROWSPERSTRIP,h); set(TIFFTAG_SAMPLESPERPIXEL,3);
        set(TIFFTAG_BITSPERSAMPLE,8); set(TIFFTAG_PHOTOMETRIC,PHOTOMETRIC_RGB);
        set(TIFFTAG_PLANARCONFIG,PLANARCONFIG_CONTIG);
        set(TIFFTAG_COMPRESSION,COMPRESSION_JPEG); set(TIFFTAG_JPEGTABLESMODE,0);
        std::vector<unsigned char> row(3*w);
        for(int y=0;y<h;++y) {
            for(int x=0;x<w;++x) {
                bool low=rotated ? x>=w/2:y<h/2;
                row[3*x]=low?120:159; row[3*x+1]=low?173:218; row[3*x+2]=low?211:249;
            }
            require(TIFFWriteScanline(file.get(),row.data(),y)==1,"cannot write preview");
        }
        file.reset();
        auto fitted=dd::open_raw(path);
        require(fitted.camera.reference.valid,"aligned JPEG reference rejected");
        std::ifstream stream(path,std::ios::binary);
        std::vector<unsigned char> bytes(std::istreambuf_iterator<char>(stream),{});
        const unsigned char soi[]={0xff,0xd8,0xff};
        auto jpeg=std::search(bytes.begin(),bytes.end(),std::begin(soi),std::end(soi));
        require(bytes.end()-jpeg>6,"missing JPEG signature");
        jpeg[4]=0; jpeg[5]=1; // invalid segment length
        auto damaged=dd::open_raw_buffer(bytes.data(),bytes.size());
        require(!damaged.camera.reference.valid && dd::raw_preview(damaged,64,true).rgb==
                dd::raw_preview(original,64,true).rgb,"damaged preview affected the RAW");
    }
}

static void check_missing_wb(const fs::path& path) {
    for(bool linear:{false,true}) {
        write_dng(path,0,linear,true,false,0,{1,1,1},false);
        auto raw=dd::open_raw(path);
        auto [t,g]=raw.camera.fallback_wb;
        require(!raw.camera.as_shot && std::abs(raw.camera.white[0]-1)<.001f,"estimated WB overwrote daylight");
        require(std::abs(std::exp2((t+g)*.01f)-.30f/.33f)<.002f &&
                std::abs(std::exp2((g-t)*.01f)-.30f/.27f)<.002f,"missing WB estimate");
        auto preview=dd::raw_preview(raw,24,true,true);
        require(preview.camera.fallback_wb==raw.camera.fallback_wb,"preview WB estimate");
        dd::Edits e;
        e.process=11;
        dd::raw_defaults(preview,e);
        require(e.temperature==t && e.tint==g,"new RAW ignored fallback WB");
        e.temperature=5; e.tint=0; e.raw_base=false;
        require(dd::auto_light_color(preview,e) && e.temperature==5 && !e.tint,"auto overwrote manual WB");
        e.temperature=0;
        require(dd::auto_light_color(preview,e) && !e.temperature && !e.tint,"auto reapplied fallback WB");
        for(float scale:{.001f,.3f,1.f}) {
            write_dng(path,0,linear,true,false,scale,{2.2f,1,1.2f},false);
            require(dd::open_raw(path).camera.fallback_wb==std::array<float,2>{},"unreliable single-colour WB");
        }
    }
}

static void check_linear_levels(const fs::path& path) {
    using dd::camera::Triplet;
    const Triplet patches[]={{.5f,.5f,.5f},{.25f,.5f,.125f},{.75f,.125f,.5f}};
    enum class Case { plain, repeat, daylight, bad_white, missing_plane, singular };
    for(auto test:{Case::plain,Case::repeat,Case::daylight,Case::bad_white,Case::missing_plane,Case::singular}) {
        const bool daylight=test==Case::daylight,repeat=test==Case::repeat || test==Case::bad_white;
        write_dng(path,0,true,true,false,0,{1,1,1},!daylight);
        std::unique_ptr<TIFF,decltype(&TIFFClose)> file(TIFFOpen(path.string().c_str(),"r+"),TIFFClose);
        require(bool(file),"cannot edit Linear DNG fixture");
        std::uint16_t n=repeat?2:1,dim[]{n,n};
        float black[]{64,32,16, 96,48,24, 128,64,32, 80,40,20};
        std::uint32_t white[]{4096,2048,1024};
        if(daylight) std::swap(white[0],white[1]);
        if(test==Case::bad_white) white[1]=64; // valid at some sites, invalid for the whole plane
        if(test==Case::missing_plane) white[2]=0;
        require(TIFFSetField(file.get(),TIFFTAG_BLACKLEVELREPEATDIM,dim) &&
                TIFFSetField(file.get(),TIFFTAG_BLACKLEVEL,n*n*3,black) &&
                TIFFSetField(file.get(),TIFFTAG_WHITELEVEL,3,white),"cannot write Linear DNG levels");
        if(test==Case::singular) {
            float rank_two[]{1,0,0, 0,1,0, 1,0,0};
            require(TIFFSetField(file.get(),TIFFTAG_COLORMATRIX1,9,rank_two),"cannot write singular matrix");
        }
        Triplet neutral=daylight?Triplet{1,1,1}:Triplet{.5f,1,.75f};
        std::vector<std::uint16_t> pixels(96*64*3);
        for(int y=0;y<64;++y) for(int x=0;x<96;++x) for(int k=0;k<3;++k) {
            float floor=black[3*(y%n*n+x%n)+k];
            float span=std::max(0.f,float(white[k])-black[(repeat?6:0)+k]);
            pixels[3*(y*96+x)+k]=std::lround(floor+span*neutral[k]*patches[x/32][k]);
        }
        require(TIFFWriteEncodedStrip(file.get(),0,pixels.data(),pixels.size()*2)>0 &&
                TIFFRewriteDirectory(file.get()),"cannot rewrite Linear DNG");
        file.reset();
        if(test==Case::bad_white || test==Case::missing_plane || test==Case::singular) {
            bool rejected=false;
            try { dd::open_raw(path); } catch(const std::runtime_error&) { rejected=true; }
            require(rejected,"invalid Linear DNG calibration accepted");
            continue;
        }
        auto raw=dd::open_raw(path);
        auto full=dd::raw_preview(raw,96,true,true);
        for(int k=0;k<3;++k) {
            require(std::abs(raw.camera.white[k]*neutral[k]-1)<.001f,"white point counted twice in WB");
            for(int x=0;x<64;++x) for(int y=0;y<96;++y)
                require(std::abs(full.rgb[3*(64*y+x)+k]-patches[y/32][k])<.001f,"Linear DNG plane scale");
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
        check_raw_base();
        check_missing_wb(path);
        check_linear_levels(path);
        check_reference(path);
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
