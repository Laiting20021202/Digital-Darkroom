#include "metadata.hpp"
#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <lcms2.h>
#include <png.h>
#include <stdexcept>

namespace dd {
namespace {
using Profile=std::unique_ptr<void,decltype(&cmsCloseProfile)>;
using Transform=std::unique_ptr<void,decltype(&cmsDeleteTransform)>;

void dimensions(unsigned width,unsigned height) {
    if(!width || !height || std::uint64_t(width)*height>120000000)
        throw std::runtime_error("影像尺寸無效或超過 120 MP");
}
Profile linear_profile() {
    const cmsCIExyY white{.3127,.329,1};
    const cmsCIExyYTRIPLE rgb{{.64,.33,1},{.30,.60,1},{.15,.06,1}};
    std::unique_ptr<cmsToneCurve,decltype(&cmsFreeToneCurve)> gamma(cmsBuildGamma(nullptr,1),cmsFreeToneCurve);
    if(!gamma) throw std::runtime_error("無法建立線性轉換");
    cmsToneCurve* curves[]{gamma.get(),gamma.get(),gamma.get()};
    return Profile(cmsCreateRGBProfile(&white,&rgb,curves),cmsCloseProfile);
}

// Decode one row at a time. Integer RGB without an ICC uses the sRGB TRC.
// Float TIFF without an ICC is assumed to contain linear RGB.
struct Rows {
    Image out;
    int w,h,orientation;
    Transform transform{nullptr,cmsDeleteTransform};
    std::vector<float> color,rgb,alpha;
    bool gray=false,linear;
    Rows(int w,int h,int orientation,const void* profile,unsigned length,bool linear)
      : w(w),h(h),orientation(orientation),color(w*3),rgb(w*3),alpha(w,1),linear(linear) {
        if(orientation<1 || orientation>8) throw std::runtime_error("不支援的影像方向");
        if(profile) {
            if(!length || length>16*1024*1024) throw std::runtime_error("ICC 描述檔大小無效");
            Profile input(cmsOpenProfileFromMem(profile,length),cmsCloseProfile);
            if(!input) throw std::runtime_error("無效的 ICC 描述檔");
            gray=cmsGetColorSpace(input.get())==cmsSigGrayData;
            auto output=linear_profile();
            if(!output) throw std::runtime_error("無法建立線性工作空間");
            transform.reset(cmsCreateTransform(input.get(),gray?TYPE_GRAY_FLT:TYPE_RGB_FLT,
                output.get(),TYPE_RGB_FLT,INTENT_RELATIVE_COLORIMETRIC,cmsFLAGS_NOOPTIMIZE));
            if(!transform) throw std::runtime_error("不支援的 ICC 色彩模式");
        }
        out.width=orientation>=5?h:w; out.height=orientation>=5?w:h;
        out.rgb.resize(3*size_t(w)*h);
    }
    void decode(const unsigned char* bytes,int y,int channels,int bits,bool mono,bool associated=false,bool invert=false,int pass=-1) {
        auto read=[&](int i) {
            if(bits==8) return bytes[i]/255.f;
            if(bits==16) {
                std::uint16_t n;
                std::memcpy(&n,bytes+2*i,2);
                return n/65535.f;
            }
            float n;
            std::memcpy(&n,bytes+4*i,4);
            if(!std::isfinite(n)) throw std::runtime_error("浮點影像含非有限值");
            return n;
        };
        for(int x=0;x<w;++x) {
            int base=x*channels;
            if(channels==(mono?2:4)) alpha[x]=std::clamp(read(base+channels-1),0.f,1.f);
            for(int k=0;k<(gray?1:3);++k) {
                float v=read(base+(mono?0:k));
                if(associated && alpha[x]>0) v/=alpha[x];
                if(invert) v=1-v;
                if(!transform && !linear) v=v<=.04045f ? v/12.92f:std::pow((v+.055f)/1.055f,2.4f);
                color[(gray?1:3)*x+k]=v;
            }
        }
        if(transform) cmsDoTransform(transform.get(),color.data(),rgb.data(),w);
        auto& row=transform?rgb:color;
        for(int x=0;x<w;++x) {
            if(pass>=0 && !PNG_COL_IN_INTERLACE_PASS(x,pass)) continue;
            int u=(orientation==2 || orientation==3 || orientation==7 || orientation==8)?w-1-x:x;
            int v=(orientation==3 || orientation==4 || orientation==6 || orientation==7)?h-1-y:y;
            if(orientation>=5) std::swap(u,v);
            auto dst=out.rgb.data()+3*(size_t(v)*out.width+u);
            for(int k=0;k<3;++k) {
                dst[k]=std::lerp(1.f,row[3*x+k],alpha[x]);
                if(!std::isfinite(dst[k])) throw std::runtime_error("無效的影像色彩");
            }
        }
    }
};

struct PngReader {
    png_structp png=png_create_read_struct(PNG_LIBPNG_VER_STRING,nullptr,nullptr,nullptr);
    png_infop info=png ? png_create_info_struct(png):nullptr;
    ~PngReader(){if(png) png_destroy_read_struct(&png,&info,nullptr);}
    template<class F> void call(F operation) {
        if(!info || setjmp(png_jmpbuf(png))) throw std::runtime_error("PNG 資料不完整或損壞");
        operation();
    }
};
} // namespace

Image load_png(const std::filesystem::path& path) {
    std::unique_ptr<FILE,decltype(&std::fclose)> file(std::fopen(path.c_str(),"rb"),std::fclose);
    if(!file) throw std::runtime_error("無法開啟 PNG");
    PngReader r;
    auto p=r.png;
    auto info=r.info;
    r.call([&] {png_init_io(p,file.get()); png_read_info(p,info);});
    unsigned w=png_get_image_width(p,info),h=png_get_image_height(p,info);
    dimensions(w,h);
    int passes=0;
    r.call([&] {
        png_set_expand(p);
        if constexpr(std::endian::native==std::endian::little) png_set_swap(p);
        passes=png_set_interlace_handling(p);
        png_read_update_info(p,info);
    });
    png_charp name=nullptr;
    png_bytep icc=nullptr;
    png_uint_32 length=0;
    int compression=0;
    png_get_iCCP(p,info,&name,&compression,&icc,&length);
    int bits=png_get_bit_depth(p,info),channels=png_get_channels(p,info);
    auto stride=png_get_rowbytes(p,info);
    if((bits!=8 && bits!=16) || stride!=size_t(w)*channels*(bits/8))
        throw std::runtime_error("不支援的 PNG 像素格式");
    int orientation=1;
    Metadata metadata_fields;
#ifdef PNG_eXIf_SUPPORTED
    png_bytep bytes_exif=nullptr;
    png_uint_32 exif_length=0;
    if(png_get_eXIf_1(p,info,&exif_length,&bytes_exif) && exif_length<1024*1024) {
        std::vector<unsigned char> exif{'E','x','i','f',0,0};
        exif.insert(exif.end(),bytes_exif,bytes_exif+exif_length);
        metadata_fields=metadata::read_exif(exif.data(),exif.size(),&orientation);
    }
#endif
    Rows rows(w,h,orientation,icc,length,false);
    rows.out.input=Input::png;
    rows.out.metadata=std::move(metadata_fields);
    // Adam7 only writes the pixels belonging to its current pass. Keeping
    // those decoded pixels avoids a second full-size interlaced raster.
    std::vector<unsigned char> bytes(stride);
    for(int pass=0;pass<passes;++pass) for(unsigned y=0;y<h;++y) {
        r.call([&]{png_read_row(p,bytes.data(),nullptr);});
        if(passes==1 || PNG_ROW_IN_INTERLACE_PASS(y,pass))
            rows.decode(bytes.data(),y,channels,bits,channels<=2,false,false,passes==1?-1:pass);
    }
    r.call([&]{png_read_end(p,info);});
    png_textp entries=nullptr;
    int count=0;
    png_get_text(p,info,&entries,&count);
    for(int i=0;i<count;++i) {
        std::string key=entries[i].key;
        auto& m=rows.out.metadata;
        if(key=="Title") m.title=entries[i].text;
        else if(key=="Description") m.description=entries[i].text;
        else if(key=="Copyright") m.copyright=entries[i].text;
        else if(key=="Keywords") m.keywords=entries[i].text;
    }
    rows.out.camera.model=rows.out.metadata.model; rows.out.camera.lens=rows.out.metadata.lens;
    rows.out.camera.focal=rows.out.metadata.focal; rows.out.camera.aperture=rows.out.metadata.aperture;
    return std::move(rows.out);
}

Image load_tiff(const std::filesystem::path& path) {
    std::unique_ptr<TIFF,decltype(&TIFFClose)> file(TIFFOpen(path.c_str(),"rm"),TIFFClose);
    if(!file) throw std::runtime_error("無法開啟 TIFF");
    auto t=file.get();
    std::uint32_t w=0,h=0,subfile=0;
    std::uint16_t bits=0,channels=0,format=0,photo=0,planar=0,orientation=1;
    TIFFGetField(t,TIFFTAG_IMAGEWIDTH,&w); TIFFGetField(t,TIFFTAG_IMAGELENGTH,&h);
    dimensions(w,h);
    TIFFGetFieldDefaulted(t,TIFFTAG_BITSPERSAMPLE,&bits);
    TIFFGetFieldDefaulted(t,TIFFTAG_SAMPLESPERPIXEL,&channels);
    TIFFGetFieldDefaulted(t,TIFFTAG_SAMPLEFORMAT,&format);
    TIFFGetFieldDefaulted(t,TIFFTAG_PLANARCONFIG,&planar);
    TIFFGetFieldDefaulted(t,TIFFTAG_ORIENTATION,&orientation);
    TIFFGetField(t,TIFFTAG_PHOTOMETRIC,&photo);
    TIFFGetField(t,TIFFTAG_SUBFILETYPE,&subfile);
    std::uint8_t* dng=nullptr;
    if(TIFFGetField(t,TIFFTAG_DNGVERSION,&dng) || (subfile&FILETYPE_REDUCEDIMAGE))
        return open_raw(path);
    bool mono=photo==PHOTOMETRIC_MINISBLACK || photo==PHOTOMETRIC_MINISWHITE;
    if(TIFFIsTiled(t) || planar!=PLANARCONFIG_CONTIG || (!mono && photo!=PHOTOMETRIC_RGB) ||
       (mono ? channels!=1 && channels!=2:channels!=3 && channels!=4) ||
       !((format==SAMPLEFORMAT_UINT && (bits==8 || bits==16)) || (format==SAMPLEFORMAT_IEEEFP && bits==32)))
        throw std::runtime_error("僅支援連續掃描列的 RGB／灰階 8、16 位元或浮點 32 位元 TIFF");
    std::uint32_t length=0;
    void* icc=nullptr;
    TIFFGetField(t,TIFFTAG_ICCPROFILE,&length,&icc);
    std::uint16_t extras=0,*type=nullptr;
    bool associated=TIFFGetField(t,TIFFTAG_EXTRASAMPLES,&extras,&type) && extras && type[0]==EXTRASAMPLE_ASSOCALPHA;
    if(TIFFScanlineSize64(t)!=std::uint64_t(w)*channels*(bits/8))
        throw std::runtime_error("TIFF 掃描列大小錯誤");
    Rows rows(w,h,orientation,icc,length,bits==32);
    rows.out.input=Input::tiff;
    std::vector<unsigned char> bytes(TIFFScanlineSize64(t));
    for(unsigned y=0;y<h;++y) {
        if(TIFFReadScanline(t,bytes.data(),y)!=1) throw std::runtime_error("TIFF 資料損壞");
        rows.decode(bytes.data(),y,channels,bits,mono,associated,photo==PHOTOMETRIC_MINISWHITE);
    }
    metadata::read_tiff(t,rows.out.metadata);
    rows.out.camera.model=rows.out.metadata.model; rows.out.camera.lens=rows.out.metadata.lens;
    rows.out.camera.focal=rows.out.metadata.focal; rows.out.camera.aperture=rows.out.metadata.aperture;
    return std::move(rows.out);
}

Image load_image(const std::filesystem::path& path,bool wide) {
    std::array<unsigned char,8> sig{};
    std::ifstream file(path,std::ios::binary);
    if(!file.read(reinterpret_cast<char*>(sig.data()),sig.size())) throw std::runtime_error("相片資料不完整");
    if(sig[0]==0xff && sig[1]==0xd8) return load_jpeg(path,wide);
    if(!png_sig_cmp(sig.data(),0,8)) return load_png(path);
    auto ext=path.extension().string();
    for(auto& c:ext) if(c>='A' && c<='Z') c+=32;
    // Many RAWs are TIFF containers whose first IFD is only a thumbnail.
    if(ext==".tif" || ext==".tiff") return load_tiff(path);
    return open_raw(path);
}
} // namespace dd
