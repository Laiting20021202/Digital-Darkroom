// Generate the six RGB profiles with the same LittleCMS code as the desktop
// build. Neither LittleCMS nor desktop file I/O is needed in the web worker.
#ifdef DD_BUILD_PROFILES
#include "../core/codecs.cpp"
int main() {
    for (int linear : {0,1}) {
        for (int space : {0,1,2}) {
            auto profile = dd::make_profile(dd::Space(space), linear);
            auto bytes = dd::profile_bytes(profile.get());
            // ICC creation date. Keep builds reproducible, leave the ID unset.
            const unsigned char stamp[]{7,234,0,1,0,1,0,0,0,0,0,0};
            std::copy_n(stamp, sizeof(stamp), bytes.begin()+24);
            std::fill_n(bytes.begin()+84, 16, 0);
            std::printf("static const unsigned char profile%d[] = {", linear*3+space);
            for (auto value : bytes) std::printf("%u,", unsigned(value));
            std::puts("};");
        }
    }
}
#else
#include "../core/image.hpp"
#include "../ipad/Engine/include/Darkroom.h"
#include <emscripten.h>
#include <csetjmp>
#include <cstdio>
#include <jpeglib.h>
#include "profiles.inc"

struct DDPhoto { dd::Image image; }; // Shared with ipad/Engine/Bridge.cpp.
#include "wide_jpeg.hpp"

EM_JS(void, rawInfo, (int w, int h, int fw, int fh, const char* make,
                     const char* model, const char* lens, float iso, float shutter,
                     float aperture, float focal, int reference, int profile, int wb), {
    Module['rawInfo'] = {width:w, height:h, fullWidth:fw, fullHeight:fh,
        make:UTF8ToString(make), model:UTF8ToString(model), lens:UTF8ToString(lens),
        iso:iso, shutter:shutter, aperture:aperture, focal:focal, reference:!!reference, dngProfile:profile, rawWB:wb};
})
EM_JS(void, rawError, (const char* reason), {
    Module['rawError'] = UTF8ToString(reason);
})
EM_JS(void, jpegChunk, (const unsigned char* ptr, int size), {
    Module['jpegChunk'](HEAPU8.subarray(ptr,ptr + size));
})

namespace {
struct Encoder {
    jpeg_compress_struct c{};
    jpeg_error_mgr error{};
    jpeg_destination_mgr dest{};
    std::jmp_buf jump;
    JOCTET bytes[65536];

    ~Encoder() { jpeg_destroy_compress(&c); }
};

void reset(j_compress_ptr c) {
    auto& e = *static_cast<Encoder*>(c->client_data);
    e.dest.next_output_byte = e.bytes;
    e.dest.free_in_buffer = sizeof e.bytes;
}

void drain(j_compress_ptr c) {
    auto& e = *static_cast<Encoder*>(c->client_data);
    if (e.dest.free_in_buffer < sizeof e.bytes)
        jpegChunk(e.bytes, sizeof e.bytes - e.dest.free_in_buffer);
}
} // namespace

extern "C" {
EMSCRIPTEN_KEEPALIVE DDPhoto* dd_web_raw(void* bytes, size_t size, int edge, int recover) {
    try {
        auto source = dd::open_raw_buffer(bytes,size);
        auto& m = source.metadata;
        auto p = std::make_unique<DDPhoto>();
        // Full-size exports keep the compact mosaic. render_float_row reads
        // sensor tiles on demand, preserving highlight recovery and orientation.
        if (edge>0) p->image = dd::raw_preview(source,edge,true,recover);
        rawInfo(edge>0?p->image.width:source.width,edge>0?p->image.height:source.height,
                source.width,source.height,m.make.c_str(),m.model.c_str(),m.lens.c_str(),
                m.iso,m.shutter,m.aperture,m.focal,source.camera.reference.valid,
                source.camera.dng_profile,source.camera.wb_applied?2:source.camera.as_shot?1:0);
        if (!edge) p->image=std::move(source);
        return p.release();
    } catch (const std::exception& e) { rawError(e.what()); }
      catch (...) { rawError("RAW 解碼失敗"); }
    return nullptr;
}

// Keep the decoded mosaic available for 1:1 tiles. The caller owns both
// handles and can replace the small preview when highlight recovery changes.
EMSCRIPTEN_KEEPALIVE DDPhoto* dd_web_raw_preview(const DDPhoto* source,int edge,int recover,int* dimensions) {
    if (!source || !source->image.raw || !dimensions || edge<1 || edge>4096) return nullptr;
    try {
        auto preview=std::make_unique<DDPhoto>();
        preview->image=dd::raw_preview(source->image,edge,true,recover);
        dimensions[0]=preview->image.width;
        dimensions[1]=preview->image.height;
        return preview.release();
    } catch (const std::exception& e) { rawError(e.what()); }
      catch (...) { rawError("RAW 預覽失敗"); }
    return nullptr;
}

EMSCRIPTEN_KEEPALIVE const unsigned char* dd_web_icc(int space, int linear) {
    static const unsigned char* profiles[]{profile0,profile1,profile2,profile3,profile4,profile5};
    return space>=0 && space<=2 ? profiles[space+(linear?3:0)] : nullptr;
}

EMSCRIPTEN_KEEPALIVE Encoder* dd_jpeg_open(int w,int h,int quality,int space) {
    auto* profile = dd_web_icc(space,0);
    if (!profile || w<=0 || h<=0 || w>JPEG_MAX_DIMENSION || h>JPEG_MAX_DIMENSION)
        return nullptr;
    std::unique_ptr<Encoder> e(new(std::nothrow) Encoder);
    if (!e) return nullptr;
    auto* c = &e->c;
    c->client_data=e.get();
    c->err=jpeg_std_error(&e->error);
    e->error.error_exit=[](j_common_ptr j){
        std::longjmp(static_cast<Encoder*>(j->client_data)->jump,1);
    };
    if (setjmp(e->jump)) return nullptr;
    jpeg_create_compress(c);
    c->dest=&e->dest;
    e->dest.init_destination=reset;
    e->dest.empty_output_buffer=[](j_compress_ptr j) -> boolean {
        // The Huffman writer tracks free space locally. Only term_destination
        // may use dest.free_in_buffer to measure a partial block.
        auto& out = *static_cast<Encoder*>(j->client_data);
        jpegChunk(out.bytes, sizeof out.bytes);
        reset(j);
        return TRUE;
    };
    e->dest.term_destination=drain;
    c->image_width=w;
    c->image_height=h;
    c->input_components=3;
    c->in_color_space=JCS_RGB;
    jpeg_set_defaults(c);
    jpeg_set_quality(c,quality,TRUE);
    // Preserve fine color transitions, especially selective color edits.
    c->comp_info[0].h_samp_factor=c->comp_info[0].v_samp_factor=1;
    jpeg_start_compress(c,TRUE);
    jpeg_write_icc_profile(c,profile,(profile[2]<<8)|profile[3]);
    return e.release();
}

EMSCRIPTEN_KEEPALIVE int dd_jpeg_rows(Encoder* e,JSAMPLE* rgb,int count) {
    if (!e || !rgb || count<=0) return 0;
    if (setjmp(e->jump)) return 0;
    for (int y=0;y<count;++y,rgb+=e->c.image_width*3)
        if (!jpeg_write_scanlines(&e->c,&rgb,1)) return 0;
    return 1;
}

EMSCRIPTEN_KEEPALIVE int dd_jpeg_finish(Encoder* e) {
    if (!e) return 0;
    if (setjmp(e->jump)) return 0;
    jpeg_finish_compress(&e->c);
    return 1;
}

EMSCRIPTEN_KEEPALIVE void dd_jpeg_close(Encoder* e) { delete e; }
}
#endif
