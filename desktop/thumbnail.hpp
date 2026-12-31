#pragma once

#include "session.hpp"
#include <gdk-pixbuf/gdk-pixbuf.h>
#include <algorithm>
#include <fstream>
#include <string_view>

namespace thumbnail_cache {
namespace fs=std::filesystem;
constexpr int edge=160;

// Look up by canonical path. Decoding a grid page must never hash RAW files.
inline fs::path path(const fs::path& source) {
    auto canonical=fs::weakly_canonical(fs::absolute(source));
    g_autofree char* key=g_compute_checksum_for_string(G_CHECKSUM_SHA256,canonical.c_str(),-1);
    return fs::path(g_get_user_data_dir())/"digital-darkroom"/"thumbnails"/(std::string(key)+".ddthumb");
}
inline std::string stamp(const fs::path& file) {
    return std::to_string(fs::file_size(file))+" "+
           std::to_string(fs::last_write_time(file).time_since_epoch().count())+"\n";
}
inline std::string digest(std::string_view bytes) {
    g_autofree char* sum=g_compute_checksum_for_data(G_CHECKSUM_SHA256,
        reinterpret_cast<const guchar*>(bytes.data()),bytes.size());
    return sum;
}
inline bool valid_id(std::string_view id) {
    return id.size()==64 && id.find_first_not_of("0123456789abcdef")==std::string_view::npos;
}
} // namespace thumbnail_cache

// A disposable, bounded RGB cache. A failed thumbnail must never turn a
// successful recipe save into an error, and stale entries are ignored.
inline void save_thumbnail(const Session& s) noexcept {
    namespace cache=thumbnail_cache;
    try {
        if(s.source.empty() || s.small.rgb.empty()) return;
        auto id=s.recipe.stem().string();
        if(!cache::valid_id(id)) return;
        auto target=cache::path(s.source);
        auto stamp=cache::stamp(s.source)+cache::stamp(s.recipe);
        auto image=dd::preview(s.small,cache::edge);
        auto [w,h]=dd::output_size(image,s.edits.geometry);
        if(w<1 || h<1 || w>cache::edge || h>cache::edge) return;
        // Validate lengths before decoding. No full-size pixel buffer, image
        // parser, profile or metadata is required to display this thumbnail.
        std::string body="DDT1"+id+stamp;
        body+=char(w); body+=char(h);
        std::array<uint16_t,cache::edge*3> row;
        for(int y=0;y<h;++y) {
            dd::render_row(image,s.edits,y,row.data());
            for(int i=0;i<w*3;++i) body+=char((row[i]+128)/257);
        }
        if(stamp!=cache::stamp(s.source)+cache::stamp(s.recipe)) return;
        if(g_mkdir_with_parents(target.parent_path().c_str(),0700)) return;
        auto bytes=cache::digest(body)+body;
        g_file_set_contents_full(target.c_str(),bytes.data(),bytes.size(),
                                 G_FILE_SET_CONTENTS_CONSISTENT,0600,nullptr);
    } catch(...) {}
}

// On a hit the caller owns one reference. Missing and damaged cache files
// fall through to the ordinary embedded / JPEG thumbnail path.
inline GdkPixbuf* load_thumbnail(const std::filesystem::path& source) noexcept {
    namespace cache=thumbnail_cache;
    namespace fs=std::filesystem;
    try {
        if(source.empty()) return nullptr;
        auto target=cache::path(source);
        std::error_code ec;
        if(!fs::is_regular_file(fs::symlink_status(target,ec))) return nullptr;
        auto n=fs::file_size(target);
        if(n<134 || n>512+3*cache::edge*cache::edge) return nullptr;
        std::string bytes(n,'\0');
        std::ifstream input(target,std::ios::binary);
        if(!input.read(bytes.data(),bytes.size()) || input.peek()!=std::char_traits<char>::eof()) return nullptr;
        std::string_view body(bytes.data()+64,n-64);
        if(!body.starts_with("DDT1") || cache::digest(body)!=bytes.substr(0,64)) return nullptr;
        auto id=body.substr(4,64);
        if(!cache::valid_id(id)) return nullptr;
        auto recipe=target.parent_path().parent_path()/"edits"/(std::string(id)+".ddedit");
        auto stamp=cache::stamp(source)+cache::stamp(recipe);
        body.remove_prefix(68);
        if(!body.starts_with(stamp) || body.size()<stamp.size()+2) return nullptr;
        body.remove_prefix(stamp.size());
        auto* data=reinterpret_cast<const guchar*>(body.data());
        int w=data[0],h=data[1];
        if(w<1 || h<1 || w>cache::edge || h>cache::edge || body.size()!=size_t(2+w*h*3)) return nullptr;
        g_autoptr(GBytes) pixels=g_bytes_new(data+2,w*h*3);
        return gdk_pixbuf_new_from_bytes(pixels,GDK_COLORSPACE_RGB,FALSE,8,w,h,w*3);
    } catch(...) {return nullptr;}
}
