#pragma once
#include "bitmap.hpp"
#include <algorithm>
#include <stdexcept>

namespace {
// Contain libjpeg's longjmp inside one call, never across C++ owners.
struct JpegDecoder {
    jpeg_decompress_struct c{};
    jpeg_error_mgr err{};
    std::jmp_buf jump;
    JpegDecoder() {
        c.err=jpeg_std_error(&err);
        c.client_data=this;
        err.error_exit=[](j_common_ptr j) {
            std::longjmp(static_cast<JpegDecoder*>(j->client_data)->jump,1);
        };
        err.emit_message=[](j_common_ptr j,int level) {
            if (level<0) j->err->error_exit(j); // truncated scan or bogus data
        };
    }
    ~JpegDecoder() { jpeg_destroy_decompress(&c); }
    template<class F> void call(F f) {
        if (setjmp(jump)) throw std::runtime_error("JPEG decode");
        f();
    }
};
}

// The worker verifies the embedded matrix RGB profile before entering here.
// dims receives upright preview and original dimensions, in that order.
extern "C" EMSCRIPTEN_KEEPALIVE DDPhoto* dd_web_wide_jpeg(const unsigned char* data,size_t len,
                                                   int edge,int orientation,int space,int *dims) {
    if (!data || !len || !dims || edge<0 || edge>4096 ||
        orientation<1 || orientation>8 || (space!=1 && space!=2)) return nullptr;
    try {
        JpegDecoder d;
        auto& c=d.c;
        d.call([&]{ jpeg_create_decompress(&c); });
        c.mem->max_memory_to_use=384L*1024*1024; // bound multi-scan coefficient storage
        d.call([&]{ jpeg_mem_src(&c,data,len); jpeg_read_header(&c,TRUE); });
        int fw=c.image_width,fh=c.image_height;
        if (fw<1 || fh<1 || fw>120000000/fh || c.data_precision!=8 ||
            (c.jpeg_color_space!=JCS_RGB && c.jpeg_color_space!=JCS_YCbCr)) return nullptr;
        int longest=std::max(fw,fh);
        double scale=edge ? std::min(1.,double(edge)/longest) : 1.;
        int w=std::max(1,int(std::lround(fw*scale))),h=std::max(1,int(std::lround(fh*scale)));
        c.scale_num=unsigned(std::ceil(8*scale));
        c.scale_denom=8;
        c.out_color_space=JCS_RGB;
        d.call([&]{ jpeg_start_decompress(&c); });
        int sw=c.output_width,sh=c.output_height;
        if (sw<w || sh<h || (!edge && (sw!=w || sh!=h))) return nullptr;
        auto photo=std::make_unique<DDPhoto>();
        auto& im=photo->image;
        bool transpose=orientation>=5;
        dims[0]=im.width=transpose?h:w; dims[1]=im.height=transpose?w:h;
        dims[2]=transpose?fh:fw; dims[3]=transpose?fw:fh;
        auto index=[&](int x,int y) {
            if (orientation==2 || orientation==3 || orientation==7 || orientation==8) x=w-1-x;
            if (orientation==3 || orientation==4 || orientation==6 || orientation==7) y=h-1-y;
            return 3*(transpose ? x*h+y : y*w+x);
        };
        std::shared_ptr<BitmapSource> bitmap;
        if (edge) im.rgb.resize(size_t(w)*h*3);
        else im.tiles=bitmap=std::make_shared<BitmapSource>(im.width,im.height,dd::Space(space));
        std::vector<JSAMPLE> row(sw*3);
        JSAMPROW pixels=row.data();
        // After scaled IDCT, integrate the remaining fractional coverage in
        // linear light. Each source pixel crosses at most one edge per axis.
        auto distribute=[](int i,int src,int dst,auto emit) {
            int start=i*dst, j=start/src, first=std::min(dst,(j+1)*src-start);
            emit(j,float(first)/src);
            if (first<dst) emit(j+1,float(dst-first)/src);
        };
        for(int y=0;y<sh;y++) {
            d.call([&]{ jpeg_read_scanlines(&c,&pixels,1); });
            for(int x=0;x<sw;x++) {
                if (!edge) {
                    std::copy_n(pixels+3*x,3,bitmap->bytes.get()+index(x,y));
                    continue;
                }
                auto linear=wideLinear(pixels+3*x,dd::Space(space));
                distribute(y,sh,h,[&](int j,float wy) {
                    distribute(x,sw,w,[&](int i,float wx) {
                        auto *dst=im.rgb.data()+index(i,j);
                        for(int k=0;k<3;k++) dst[k]+=linear[k]*(wx*wy);
                    });
                });
            }
        }
        d.call([&]{ jpeg_finish_decompress(&c); });
        return photo.release();
    } catch (...) { return nullptr; }
}
