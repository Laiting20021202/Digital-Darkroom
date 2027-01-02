#include "source.hpp"
#include "reference.hpp"
#include "dng_profile.hpp"

#include <libraw/libraw.h>
#include <jpeglib.h>

#include <algorithm>
#include <csetjmp>
#include <cmath>
#include <ctime>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>
#include <utility>

namespace dd {
namespace {

void check(int status) {
    if (status != LIBRAW_SUCCESS)
        throw std::runtime_error(std::string("RAW 解碼失敗：") + libraw_strerror(status));
}

void check_size(const libraw_image_sizes_t& s) {
    if (s.width < 2 || s.height < 2 ||
        s.width + s.left_margin > s.raw_width || s.height + s.top_margin > s.raw_height ||
        std::uint64_t(s.raw_width) * s.raw_height > 160'000'000 ||
        std::uint64_t(s.width) * s.height > 120'000'000)
        throw std::runtime_error("RAW 尺寸無效或超過 120 MP");
}

struct Calibration {
    // Copy just calibration values. No LibRaw allocation survives open_raw().
    unsigned white, rows, cols;
    float black[4]{}, matrix[3][3]{};
    std::vector<float> offsets;
    float gain[4]{}, span[3]{};

    Calibration(const libraw_colordata_t& c,bool linear)
        : white(c.maximum), rows(c.cblack[4]), cols(c.cblack[5]) {
        const auto valid = [](const float* m) {
            return m[0] > 0 && m[1] > 0 && m[2] > 0;
        };
        const float* wb = valid(c.cam_mul) ? c.cam_mul : c.pre_mul;
        if (!valid(wb) && !c.as_shot_wb_applied)
            throw std::runtime_error("無法讀取 RAW 白平衡資料");
        for (int i = 0; i < 4; ++i) {
            black[i] = float(c.black) + c.cblack[i];
            gain[i] = c.as_shot_wb_applied ? 1.f : wb[i == 3 && wb[3] <= 0 ? 1 : i] / wb[1];
        }
        if(linear) linear_levels(c,valid(c.dng_levels.asshotneutral));
        for(float v:gain) if(!std::isfinite(v) || v<=0 || v>128)
            throw std::runtime_error("RAW 白平衡資料異常");
        // An unknown camera can leave LibRaw's default identity matrix in place.
        bool identity = true;
        for (int i = 0; i < 3; ++i) {
            const auto& row = c.rgb_cam[i];
            for (int j = 0; j < 3; ++j) {
                matrix[i][j] = row[j];
                identity &= row[j] == (i == j ? 1.f : 0.f);
            }
            float strength = std::abs(row[0]) + std::abs(row[1]) + std::abs(row[2]);
            if (!std::isfinite(strength) || strength < 0.01f || strength > 128)
                throw std::runtime_error("無法取得有效的相機色彩矩陣");
        }
        if (identity && !c.cam_xyz[0][0] && !c.cmatrix[0][0])
            throw std::runtime_error("缺少相機色彩矩陣");
        if(linear) return;
        if ((rows == 0) != (cols == 0) ||
            std::uint64_t(rows) * cols > std::size(c.cblack) - 6)
            throw std::runtime_error("RAW 黑電平校正區域無效");
        offsets.assign(c.cblack+6,c.cblack+6+rows*cols);
    }

    void linear_levels(const libraw_colordata_t& c,bool neutral) {
        const auto& d=c.dng_levels;
        const auto& w=d.dng_whitelevel;
        const bool separate=w[1] || w[2];
        const auto& f=d.dng_fcblack;
        // LibRaw averages repeating Linear DNG blacks into cblack[0..2].
        // The floating-point DNG table retains the actual per-site values.
        rows=cols=0;
        if(f[4]>1 || f[5]>1) {
            if(!(f[4]>=1 && f[5]>=1 && f[4]*f[5]*3<=std::size(f)-7))
                throw std::runtime_error("DNG 黑電平校正區域無效");
            rows=unsigned(f[4]); cols=unsigned(f[5]);
            const unsigned count=3*rows*cols;
            if(d.dng_cblack[std::size(f)-1]!=count)
                throw std::runtime_error("DNG 黑電平樣本數異常");
            offsets.assign(f+6,f+6+count);
        }
        float delta[3];
        const bool float_black=rows || d.dng_fblack || f[0] || f[1] || f[2];
        for(int k=0;k<3;++k) {
            if(float_black) black[k]=d.dng_fblack+f[k];
            float peak=black[k];
            for(size_t j=k;j<offsets.size();j+=3) {
                if(!(offsets[j]>=0)) throw std::runtime_error("DNG 黑電平資料無效");
                peak=std::max(peak,black[k]+offsets[j]);
            }
            span[k]=float(separate?w[k]:white)-peak;
            if(!(black[k]>=0 && span[k]>0 && std::isfinite(span[k])))
                throw std::runtime_error("DNG 黑白電平資料無效");
            delta[k]=float(w[k])-float(d.dng_black)-float(d.dng_cblack[k]);
        }
        if(c.as_shot_wb_applied) return;
        // LibRaw may fold unequal plane ranges into both WB multipliers.
        // Prefer the original neutral. Undo that scaling for daylight fallback.
        auto [lo,hi]=std::minmax_element(delta,delta+3);
        const bool rescaled=*lo>1 && *hi<20.f * *lo;
        for(int k=0;k<3;++k) {
            if(neutral) gain[k]=d.asshotneutral[1]/d.asshotneutral[k];
            else if(rescaled) gain[k]*=delta[k]/delta[1];
        }
    }

    float normalize(unsigned sample, int channel, int x, int y) const {
        float floor=black[channel];
        if(span[0]) {
            if(rows) floor+=offsets[3*((y%rows)*cols+x%cols)+channel];
            return std::max(0.f,sample-floor)*gain[channel]/span[channel];
        }
        if (rows) floor+=offsets[(y%rows)*cols + x%cols];
        if (white <= floor) throw std::runtime_error("RAW 黑白電平資料無效");
        return std::max(0.f, sample-floor) * gain[channel] / (white-floor);
    }
};

struct Bayer {
    // LibRaw numbers the two green sites separately for split black levels.
    int site[2][2]{};
    Bayer()=default;
    int channel(int x, int y) const { return site[y & 1][x & 1]; }
    int color(int x, int y) const {
        const int index = channel(x, y);
        return index == 3 ? 1 : index;
    }

    explicit Bayer(LibRaw& raw) {
        int counts[3]{};
        for (int y = 0; y < 2; ++y)
            for (int x = 0; x < 2; ++x) {
                site[y][x] = raw.COLOR(y, x);
                if (site[y][x] < 0 || site[y][x] > 3)
                    throw std::runtime_error("無效的 Bayer 色彩排列");
                ++counts[color(x, y)];
            }
        bool repeats = true;
        for (int y = 2; y < 8; ++y)
            for (int x = 0; x < 2; ++x)
                repeats &= raw.COLOR(y, x) == channel(x, y);
        if (!repeats || counts[0] != 1 || counts[1] != 2 || counts[2] != 1 ||
            (color(0, 0) == 1) != (color(1, 1) == 1))
            throw std::runtime_error("目前僅支援標準 Bayer 色彩濾鏡排列");
    }
};

} // namespace

struct RawSource {
    int w, h, flip;
    bool linear;
    Calibration cal;
    Bayer bayer;
    std::vector<std::uint16_t> samples;

    RawSource(LibRaw& raw, bool linear)
        : w(raw.imgdata.sizes.width), h(raw.imgdata.sizes.height), flip(raw.imgdata.sizes.flip),
          linear(linear), cal(raw.imgdata.color,linear), bayer(linear ? Bayer{} : Bayer(raw)),
          samples(std::size_t(w)*h*(linear ? 3:1)) {}

    std::pair<int,int> sensor(int x,int y) const {
        if (flip&4) std::swap(x,y);
        return {flip&1 ? w-1-x:x, flip&2 ? h-1-y:y};
    }

    camera::Triplet patch(int x,int y,bool for_recovery=false) const {
        camera::Triplet p{};
        if(linear) {
            const auto* pixel=&samples[3*(y*w+x)];
            for(int k=0;k<3;++k) p[k]=cal.normalize(pixel[k],k,x,y);
        } else {
            for(int j=y;j<y+2;++j) for(int i=x;i<x+2;++i) {
                int k=bayer.channel(i,j);
                float value=cal.normalize(samples[j*w+i],k,i,j);
                if(k==3) k=1;
                // A Bayer cell straddling a light trail may pair a bright red
                // with a dark blue. Its two greens reveal the discontinuity.
                if(for_recovery && k==1 && j!=y &&
                   std::abs(value-p[1])>.12f*std::max(value,p[1])) return {};
                p[k]+=value;
            }
            p[1]*=.5f;
        }
        return p;
    }
};

// With no as-shot WB, estimate editable offsets from the daylight matrix.
// A grey-world estimate is unreliable for a single-colour or clipped scene.
static std::array<float,2> fallback_wb(const RawSource& src) {
    const int step=std::max(2,(std::max(src.w,src.h)+191)/192);
    std::array<double,3> sum{},gray{};
    int usable=0,neutral=0,coloured=0,total=0;
    for(int y=0;y<src.h-1;y+=step) for(int x=0;x<src.w-1;x+=step) {
        auto p=src.patch(x,y);
        ++total;
        auto [lo,hi]=std::minmax_element(p.begin(),p.end());
        if(*lo<.01f || p[0]>.97f*src.cal.gain[0] || p[1]>.97f*src.cal.gain[1] ||
           p[2]>.97f*src.cal.gain[2]) continue;
        ++usable;
        float ratio=*lo / *hi;
        neutral+=ratio>.72f;
        coloured+=ratio<.55f;
        for(int k=0;k<3;++k) {
            sum[k]+=p[k];
            if(ratio>.72f) gray[k]+=p[k];
        }
    }
    if(usable<128 || usable<total/4 || neutral<usable/8 || coloured<usable/16) return {};
    float r=std::log2(sum[1]/sum[0]),b=std::log2(sum[1]/sum[2]);
    if(std::max(std::abs(r),std::abs(b))>.32f) return {};
    // Mixed lighting or a dominant colour can bias the full-frame average.
    float gr=std::log2(gray[1]/gray[0]),gb=std::log2(gray[1]/gray[2]);
    if(std::max(std::abs(r-gr),std::abs(b-gb))>.25f) return {};
    r=std::lerp(r,gr,.8f); b=std::lerp(b,gb,.8f);
    return {(r-b)*50,(r+b)*50};
}

namespace {
// Keep ownership outside the libjpeg jump target. A damaged preview must
// never prevent the already unpacked sensor image from being opened.
struct PreviewJpeg : jpeg_error_mgr {
    jpeg_decompress_struct c{};
    std::jmp_buf jump;
    ~PreviewJpeg() { jpeg_destroy_decompress(&c); }
    bool read(const libraw_thumbnail_t& thumb,std::vector<unsigned char>& pixels) {
        c.err=jpeg_std_error(this);
        error_exit=[](j_common_ptr j) { std::longjmp(static_cast<PreviewJpeg*>(j->err)->jump,1); };
        emit_message=[](j_common_ptr j,int level) { if(level<0) j->err->error_exit(j); };
        if(setjmp(jump)) return false;
        jpeg_create_decompress(&c);
        jpeg_mem_src(&c,reinterpret_cast<unsigned char*>(thumb.thumb),thumb.tlength);
        // Decline APP2 (including arbitrary ICC profiles) and multi-scan
        // streams, which may allocate a full-image coefficient buffer.
        jpeg_set_marker_processor(&c,JPEG_APP0+2,[](j_decompress_ptr)->boolean { return FALSE; });
        if(jpeg_read_header(&c,TRUE)!=JPEG_HEADER_OK || jpeg_has_multiple_scans(&c) ||
           c.data_precision!=8 || (c.jpeg_color_space!=JCS_RGB && c.jpeg_color_space!=JCS_YCbCr) ||
           std::uint64_t(c.image_width)*c.image_height>120'000'000) return false;
        c.scale_num=1; c.scale_denom=8; c.out_color_space=JCS_RGB;
        if(!jpeg_start_decompress(&c) || std::min(c.output_width,c.output_height)<64 ||
           std::uint64_t(c.output_width)*c.output_height>2'000'000) return false;
        pixels.resize(3*c.output_width*c.output_height);
        while(c.output_scanline<c.output_height) {
            JSAMPROW row=pixels.data()+3*c.output_scanline*c.output_width;
            if(jpeg_read_scanlines(&c,&row,1)!=1) return false;
        }
        return jpeg_finish_decompress(&c);
    }
};

camera::Triplet preview_rgb(const unsigned char* p,bool adobe) {
    camera::Triplet rgb{p[0]/255.f,p[1]/255.f,p[2]/255.f};
    if(!adobe) return rgb;
    // Same Adobe RGB (1998) inverse as web/bitmap.hpp, then encode sRGB.
    for(float& v:rgb) v=std::pow(v,563.f/256.f);
    float g=rgb[1];
    rgb={g+(rgb[0]-g)/.715125607f,g,g+(rgb[2]-g)/.958838052f};
    for(float& v:rgb) v=tone::unit(v<=.0031308f?12.92f*v:1.055f*std::pow(v,1/2.4f)-.055f);
    return rgb;
}
} // namespace

static void read_reference(LibRaw& raw,const RawSource& source,Camera& camera) {
    auto& d=raw.imgdata;
    auto& t=d.thumbnail;
    constexpr unsigned limit=16*1024*1024;
    if(!camera.valid || !t.tlength || t.tlength>limit || !raw.is_jpeg_thumb() || !raw.thumbOK(limit)) return;
    auto space=d.color.ExifColorSpace;
    if(space==LIBRAW_COLORSPACE_Unknown || space==LIBRAW_COLORSPACE_NotFound)
        space=d.makernotes.common.ColorSpace;
    if(space!=LIBRAW_COLORSPACE_sRGB && space!=LIBRAW_COLORSPACE_AdobeRGB &&
       space!=LIBRAW_COLORSPACE_Unknown && space!=LIBRAW_COLORSPACE_NotFound) return;
    if(raw.unpack_thumb()!=LIBRAW_SUCCESS || t.tformat!=LIBRAW_THUMBNAIL_JPEG ||
       !t.thumb || !t.tlength || t.tlength>limit) return;
    PreviewJpeg jpeg;
    std::vector<unsigned char> pixels;
    if(!jpeg.read(t,pixels)) return;
    const int w=jpeg.c.output_width,h=jpeg.c.output_height;
    // Most previews share the sensor's stored orientation. Only invert the
    // EXIF transform when the camera has physically rotated the JPEG.
    bool rotated=(source.flip&4) && ((w<h)!=(source.w<source.h));
    int sw=rotated?source.h:source.w,sh=rotated?source.w:source.h;
    double sx=double(sw)/jpeg.c.image_width,sy=double(sh)/jpeg.c.image_height;
    if(std::max(sx,sy)>1.25*std::min(sx,sy)) return;
    // Full-sized JPEGs commonly crop a small active-area border.
    double scale=std::min(sx,sy);
    if(scale>=1 && std::max(sx,sy)<1.03) scale=1;
    double left=(sw-scale*jpeg.c.image_width)/2,top=(sh-scale*jpeg.c.image_height)/2;
    std::vector<camera::Triplet> scene,reference;
    int nx=std::min(192,w),ny=std::min(192,h);
    scene.reserve(nx*ny); reference.reserve(nx*ny);
    for(int j=0;j<ny;++j) for(int i=0;i<nx;++i) {
        int x=(2*i+1)*w/(2*nx),y=(2*j+1)*h/(2*ny);
        camera::Triplet patch{};
        for(int dy:{2,6}) for(int dx:{2,6}) {
            int u=std::clamp(int(left+(8*x+dx)*scale),0,sw-1);
            int v=std::clamp(int(top+(8*y+dy)*scale),0,sh-1);
            if(rotated) std::tie(u,v)=source.sensor(u,v);
            auto p=source.patch(std::min(u,source.w-2),std::min(v,source.h-2));
            for(int k=0;k<3;++k) patch[k]+=.25f*p[k];
        }
        scene.push_back(camera::multiply(camera.to_rgb,patch));
        reference.push_back(preview_rgb(pixels.data()+3*(y*w+x),space==LIBRAW_COLORSPACE_AdobeRGB));
    }
    camera::fit_reference(camera,scene,reference);
}

static Image unpack_raw(const std::unique_ptr<LibRaw>& raw) {
    auto& d = raw->imgdata;
    const auto& s = d.sizes;
    const auto& id = d.idata;
    check_size(s);
    const bool linear = id.dng_version && id.filters == 0;
    if ((!linear && id.filters < 1000) || raw->is_fuji_rotated() || id.colors != 3 ||
        raw->is_floating_point() ||
        std::string_view(id.cdesc, 3) != "RGB" || s.pixel_aspect != 1.0)
        throw std::runtime_error("目前支援標準 Bayer RAW 及三色整數 Linear DNG");

    check(raw->unpack());
    if (raw->error_count()) throw std::runtime_error("RAW 資料不完整或損壞");
    check_size(s);
    const auto& data = d.rawdata;
    const unsigned channels = linear ? (data.color3_image ? 3 : 4) : 1;
    if ((linear ? !data.color3_image && !data.color4_image : !data.raw_image) ||
        s.raw_pitch < s.raw_width * channels * sizeof(std::uint16_t) ||
        s.raw_pitch % (channels * sizeof(std::uint16_t)))
        throw std::runtime_error("不支援此 RAW 像素格式");

    auto source=std::make_shared<RawSource>(*raw,linear);
    const int w=s.width,h=s.height;
    const std::size_t stride=s.raw_pitch/(channels*sizeof(std::uint16_t));
    for (int y=0;y<h;++y) {
        auto base=(s.top_margin+y)*stride + s.left_margin;
        auto* dst=source->samples.data()+std::size_t(y)*w*(linear?3:1);
        if(!linear) std::copy_n(data.raw_image+base,w,dst);
        else for(int x=0;x<w;++x) {
            const auto* src=data.color3_image ? data.color3_image[base+x] : data.color4_image[base+x];
            std::copy_n(src,3,dst+x*3);
        }
    }
    Camera camera;
    camera.dng_profile=id.dng_version ? camera::dng_forward(d.color,source->cal.gain,source->cal.matrix) : 0;
    camera.model=id.model;
    camera.lens=d.lens.Lens[0] ? d.lens.Lens:d.lens.makernotes.Lens;
    if(std::isfinite(d.other.focal_len) && d.other.focal_len>0) camera.focal=d.other.focal_len;
    if(std::isfinite(d.other.aperture) && d.other.aperture>0) camera.aperture=d.other.aperture;
    camera.as_shot=d.color.cam_mul[0]>0 && d.color.cam_mul[1]>0 && d.color.cam_mul[2]>0;
    camera.wb_applied=d.color.as_shot_wb_applied;
    for(int i=0;i<3;++i) {
        std::copy_n(source->cal.matrix[i],3,camera.to_rgb[i].begin());
        camera.white[i]=source->cal.gain[i];
    }
    camera.valid=camera::invert(camera.to_rgb,camera.from_rgb);
    if(!camera.valid) throw std::runtime_error("相機色彩矩陣不可逆");
    if(!camera.as_shot && !camera.wb_applied) camera.fallback_wb=fallback_wb(*source);
    Metadata m;
    m.make=id.make; m.model=camera.model; m.lens=camera.lens;
    m.focal=camera.focal; m.aperture=camera.aperture;
    m.iso=d.other.iso_speed; m.shutter=d.other.shutter;
    m.description=d.other.desc;
    std::tm stamp{};
    if(d.other.timestamp && localtime_r(&d.other.timestamp,&stamp)) {
        char date[32]{};
        if(std::strftime(date,sizeof(date),"%Y:%m:%d %H:%M:%S",&stamp)) m.date=date;
    }
    const auto& gps=d.other.parsed_gps;
    if(gps.gpsparsed && (gps.latref=='S' || gps.latref=='N') && (gps.longref=='E' || gps.longref=='W')) {
        auto value=[](const float* v){return v[0]+v[1]/60.+v[2]/3600.;};
        m.latitude=value(gps.latitude)*(gps.latref=='S'?-1:1);
        m.longitude=value(gps.longitude)*(gps.longref=='W'?-1:1);
        m.gps=std::abs(m.latitude)<=90 && std::abs(m.longitude)<=180;
    }
    const bool transpose=source->flip&4;
    try { read_reference(*raw,*source,camera); }
    catch(...) { camera.reference={}; }
    return {transpose ? h:w,transpose ? w:h,{},std::move(source),std::move(camera),false,std::move(m)};
}

Image open_raw(const std::filesystem::path& path) {
    // The decoder alone can exceed the stack size of a mobile worker thread.
    auto raw = std::make_unique<LibRaw>();
    check(raw->open_file(path.string().c_str()));
    return unpack_raw(raw);
}

Image open_raw_buffer(void* bytes, std::size_t size) {
    if (!bytes || !size) throw std::invalid_argument("RAW 檔案為空");
    auto raw = std::make_unique<LibRaw>();
#ifdef __EMSCRIPTEN__
    // Cap decoder allocations independently of the worker's total Wasm heap.
    raw->imgdata.rawparams.max_raw_memory_mb = 384;
#endif
    check(raw->open_buffer(bytes, size));
    return unpack_raw(raw);
}

namespace {
int reflect(int x,int limit) {
    // The 2*(n-1) period preserves the CFA phase even for a two-pixel sensor.
    while(x<0 || x>=limit) x=x<0 ? -x:2*(limit-1)-x;
    return x;
}

// Interpolate green first. Prefer the direction with the smaller same-color
// curvature and green gradient, but avoid a hard direction switch at a tie.
float edge_green(const float* p,int stride) {
    const float c=2*p[0];
    float hx=c-p[-2]-p[2], hy=c-p[-2*stride]-p[2*stride];
    float dx=std::abs(p[-1]-p[1])+std::abs(hx)+.0005f;
    float dy=std::abs(p[-stride]-p[stride])+std::abs(hy)+.0005f;
    float gh=(p[-1]+p[1])*.5f+hx*.25f;
    float gv=(p[-stride]+p[stride])*.5f+hy*.25f;
    return std::max(0.f,(gh*dy*dy+gv*dx*dx)/(dx*dx+dy*dy));
}
// Estimate missing sensor channels from nearby *unclipped* color ratios.
// Read the original mosaic, not the current tile, so the estimate is also
// valid at crop, strip and tile boundaries. Never feed estimates back in.
void recover_channels(const RawSource& src,int x,int y,float& r,float& g,float& b) {
    const auto& cal=src.cal;
    if(r<.98f*cal.gain[0] && g<.98f*cal.gain[1] && b<.98f*cal.gain[2]) return;
    const camera::Triplet values{r,g,b};
    camera::Triplet clipped{};
    int anchor=-1;
    for(int k=0;k<3;++k) {
        float t=std::clamp((values[k]/cal.gain[k]-.98f)*50.f,0.f,1.f);
        clipped[k]=t*t*(3-2*t);
        if(t==0 && (anchor<0 || values[k]>values[anchor])) anchor=k;
    }
    if(anchor<0) {
        // A nearly full channel can still anchor its fully clipped neighbours.
        // Using the least clipped weight for all three creates a magenta band
        // as the last usable channel crosses 98% of its sensor range.
        float white=std::max({r,g,b});
        r=std::lerp(r,white,clipped[0]); g=std::lerp(g,white,clipped[1]); b=std::lerp(b,white,clipped[2]);
        return;
    }
    if(values[anchor]<=0) return;
    int other=-1;
    for(int k=0;k<3;++k) if(k!=anchor && !clipped[k]) other=k;
    camera::Triplet sum{}, weight{};
    for(int distance:{2,4,8,16}) {
        for(auto offset:std::array<std::array<int,2>,4>{{{1,0},{-1,0},{0,1},{0,-1}}}) {
            int u=x+distance*offset[0],v=y+distance*offset[1];
            if(u<0 || v<0 || u>=src.w-1 || v>=src.h-1) continue;
            auto ref=src.patch(u,v,true);
            if(ref[anchor]<.02f || ref[anchor]>.97f*cal.gain[anchor]) continue;
            // With only one surviving channel we cannot check the neighbour's
            // hue. Use the same intact samples for both missing ratios.
            if(other<0 && (ref[anchor]<.25f*values[anchor] || ref[0]>=.97f*cal.gain[0] ||
                           ref[1]>=.97f*cal.gain[1] || ref[2]>=.97f*cal.gain[2])) continue;
            for(int k=0;k<3;++k) if(clipped[k] && ref[k]<.97f*cal.gain[k]) {
                float w=ref[anchor]/distance;
                // With two surviving channels, reject ratios from a differently
                // coloured surface across an edge (half weight at 8% difference).
                if(other>=0) {
                    float d=ref[other]/ref[anchor]-values[other]/values[anchor];
                    w*=.0064f/(.0064f+d*d);
                }
                sum[k]+=w*ref[k]/ref[anchor]; weight[k]+=w;
            }
        }
        if((!clipped[0] || weight[0]) && (!clipped[1] || weight[1]) && (!clipped[2] || weight[2])) break;
    }
    auto estimate=[&](int k) {
        if(!clipped[k]) return values[k];
        float ratio=weight[k]>0 ? sum[k]/weight[k] : 1.f;
        float target=values[anchor]*ratio;
        // A geometric mean in linear light avoids copying only the brightest
        // channel when little local colour evidence survives.
        if(other>=0) {
            float both=std::sqrt(values[anchor]*values[other]);
            target=std::lerp(both,target,weight[k]/(.10f+weight[k]));
        }
        target=std::clamp(target,values[k],values[k]*3.f);
        return std::lerp(values[k],target,clipped[k]);
    };
    r=estimate(0); g=estimate(1); b=estimate(2);
}
} // namespace

void read_raw_block(const Image& image,bool v3,int left,int top,int w,int h,float* out,bool recover) {
    if(!image.raw || !out || left<0 || top<0 || w<1 || h<1 ||
       w>image.width-left || h>image.height-top)
        throw std::invalid_argument("RAW 區域無效");
    const auto& src=*image.raw;
    const bool transpose=src.flip&4;
    if(image.width!=(transpose?src.h:src.w) || image.height!=(transpose?src.w:src.h))
        throw std::invalid_argument("RAW 尺寸不一致");
    // Older Clang releases cannot capture structured bindings in lambdas.
    const auto first=src.sensor(left,top), last=src.sensor(left+w-1,top+h-1);
    int x0=first.first,y0=first.second,x1=last.first,y1=last.second;
    if(x0>x1) std::swap(x0,x1);
    if(y0>y1) std::swap(y0,y1);
    auto store=[&](int x,int y,float r,float g,float b) {
        if(recover) recover_channels(src,x,y,r,g,b);
        int i=src.flip&1 ? x1-x:x-x0;
        int j=src.flip&2 ? y1-y:y-y0;
        if(transpose) std::swap(i,j);
        auto* dst=out+3*(std::size_t(j)*w+i);
        for(const auto& m:src.cal.matrix) *dst++=m[0]*r+m[1]*g+m[2]*b;
    };
    if(src.linear) {
        for(int y=y0;y<=y1;++y) for(int x=x0;x<=x1;++x) {
            auto* p=src.samples.data()+3*(std::size_t(y)*src.w+x);
            store(x,y,src.cal.normalize(p[0],0,x,y),src.cal.normalize(p[1],1,x,y),
                  src.cal.normalize(p[2],2,x,y));
        }
        return;
    }

    const int pad=v3?3:1, stride=x1-x0+1+2*pad;
    const int size=stride*(y1-y0+1+2*pad);
    std::vector<float> mosaic(size),green(v3?size:0);
    const auto& bayer=src.bayer;
    for(int y=y0-pad;y<=y1+pad;++y) {
        int sy=reflect(y,src.h);
        auto* row=src.samples.data()+std::size_t(sy)*src.w;
        for(int x=x0-pad;x<=x1+pad;++x) {
            int sx=reflect(x,src.w);
            mosaic[(y-y0+pad)*stride+x-x0+pad]=src.cal.normalize(row[sx],bayer.channel(sx,sy),sx,sy);
        }
    }

    if(v3) {
        for(int y=y0-1;y<=y1+1;++y) for(int x=x0-1;x<=x1+1;++x) {
            int i=(y-y0+pad)*stride+x-x0+pad;
            green[i]=bayer.color(x,y)==1 ? mosaic[i]:edge_green(mosaic.data()+i,stride);
        }
    }
    for(int y=y0;y<=y1;++y) {
        const bool red=bayer.color(0,y)==0 || bayer.color(1,y)==0;
        for(int x=x0;x<=x1;++x) {
            int i=(y-y0+pad)*stride+x-x0+pad;
            const float* p=mosaic.data()+i;
            bool at_green=bayer.color(x,y)==1;
            float r,g,b;
            if(!v3) {
                // Keep the v1/2 operation order in sensor coordinates, including
                // reflected boundaries and cameras whose EXIF rotates the image.
                float hor=(p[-1]+p[1])*.5f,vert=(p[-stride]+p[stride])*.5f;
                g=at_green?p[0]:(hor+vert)*.5f;
                r=at_green?hor:p[0];
                b=at_green?vert:(p[-stride-1]+p[-stride+1]+p[stride-1]+p[stride+1])*.25f;
            } else {
                g=green[i];
                // Once green clips, R-G and B-G describe lost headroom as
                // well as colour. Do not carry it across a bright/dark edge.
                auto interpolate=[&](auto offsets) {
                    float sum=0, weight=0;
                    for(int offset:offsets) {
                        float neighbor=green[i+offset], w=1;
                        float peak=std::max(g,neighbor);
                        if(recover && peak>.90f) {
                            float d=std::max(0.f,std::abs(g-neighbor)-.05f);
                            w=std::lerp(1.f,1/(1+2500*d*d),tone::smooth((peak-.90f)/.08f));
                        }
                        sum+=w*(p[offset]-neighbor);
                        weight+=w;
                    }
                    return g+sum/std::max(1.f,weight);
                };
                if(at_green) {
                    r=interpolate(std::array{-1,1});
                    b=interpolate(std::array{-stride,stride});
                } else {
                    r=p[0];
                    b=interpolate(std::array{-stride-1,-stride+1,stride-1,stride+1});
                }
                r=std::max(0.f,r); b=std::max(0.f,b);
            }
            if(!red) std::swap(r,b);
            store(x,y,r,g,b);
        }
    }
}

Image raw_preview(const Image& source,int longest_edge,bool v3,bool recover) {
    if(!source.raw || source.width<=0 || source.height<=0 || longest_edge<1)
        throw std::invalid_argument("無效的 RAW 預覽");
    double scale=std::min(1.,double(longest_edge)/std::max(source.width,source.height));
    int w=std::max(1,int(std::lround(source.width*scale)));
    int h=std::max(1,int(std::lround(source.height*scale)));
    Image out{w,h,std::vector<float>(std::size_t(w)*h*3)};
    out.camera=source.camera;
    // Align block boundaries with preview bins so sums keep the v2 row order.
    // Tiny previews still use bounded blocks, even when one bin spans a sensor.
    std::vector<float> tile(256*256*3);
    auto end=[](int start,int src,int dst) {
        int cap=std::min(src,start+256);
        if(cap==src) return cap;
        int stop=int((std::int64_t(cap+1)*dst-1)/src);
        int aligned=int(std::int64_t(stop)*src/dst);
        return aligned>start ? aligned:cap;
    };
    for(int top=0;top<source.height;) {
        int bottom=end(top,source.height,h);
        for(int left=0;left<source.width;) {
            int right=end(left,source.width,w);
            read_raw_block(source,v3,left,top,right-left,bottom-top,tile.data(),recover);
            const float* p=tile.data();
            for(int y=top;y<bottom;++y) {
                auto oy=(std::int64_t(y+1)*h-1)/source.height;
                float* row=out.rgb.data()+oy*w*3;
                for(int x=left;x<right;++x) {
                    auto ox=(std::int64_t(x+1)*w-1)/source.width;
                    for(int k=0;k<3;++k) row[3*ox+k]+=*p++;
                }
            }
            left=right;
        }
        top=bottom;
    }
    for(int y=0;y<h;++y) {
        auto dy=std::int64_t(y+1)*source.height/h-std::int64_t(y)*source.height/h;
        for(int x=0;x<w;++x) {
            auto dx=std::int64_t(x+1)*source.width/w-std::int64_t(x)*source.width/w;
            auto* pixel=out.rgb.data()+3*(std::size_t(y)*w+x);
            for(int k=0;k<3;++k) pixel[k]/=float(dx*dy);
        }
    }
    return out;
}

Image load_raw(const std::filesystem::path& path) {
    auto source=open_raw(path);
    return raw_preview(source,std::max(source.width,source.height),false);
}

std::array<float,3> sample_linear(const Image& image,int x,int y,bool v3) {
    if(x<0 || y<0 || x>=image.width || y>=image.height)
        throw std::invalid_argument("取樣座標無效");
    std::array<float,3> sample{};
    if(image.raw) read_raw_block(image,v3,x,y,1,1,sample.data());
    else {
        if(image.rgb.size()!=std::size_t(image.width)*image.height*3)
            throw std::invalid_argument("影像資料無效");
        std::copy_n(image.rgb.data()+3*(std::size_t(y)*image.width+x),3,sample.data());
    }
    return sample;
}

} // namespace dd
