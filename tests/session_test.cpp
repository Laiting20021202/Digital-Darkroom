#include "session.hpp"
#include <glib.h>
#include <fstream>
#include <stdexcept>

namespace fs = std::filesystem;
void require(bool ok) { if (!ok) throw std::runtime_error("session regression"); }

int main() {
    auto* path=g_dir_make_tmp("dd-session-XXXXXX",nullptr);
    if (!path) return 1;
    fs::path dir=path;
    g_setenv("XDG_DATA_HOME",path,TRUE);
    g_free(path);
    auto source=dir/"local.jpg", copy=dir/"other.jpg";
    dd::Image img{8,8,std::vector<float>(8*8*3,.25f)};
    dd::export_image(img,{},source,dd::Format::jpeg);
    fs::copy_file(source,copy);
    {
        Session first=open_photo(source);
        first.edits.exposure=1.5f;
        first.edits.geometry={1,3.5f,.01,.1,.89,.7};
        first.edits.curves[2][3]=.55f;
        first.edits.hsl[7]={10,-33,23};
        require(save_edits(first));
        try { open_photo(copy); return 1; } catch(const std::runtime_error&) {}
        auto same=open_photo(copy,&first);
        require(same.edits==first.edits);
    }
    {
        auto second=open_photo(copy);
        require(second.edits.exposure==1.5f);
        std::ofstream legacy(second.recipe);
        legacy<<"[edit]\nversion=1\n";
        for(auto& c:controls) legacy<<c.key<<"=1\n";
    }
    {
        auto old=open_photo(source);
        require(!old.edits.modern && old.edits.contrast==1 && old.edits.geometry==dd::Geometry{});
        require(save_edits(old));
        auto restored=open_photo(copy,&old);
        require(restored.edits==old.edits);
        for(auto invalid:{"turns=0.5","bottom=0","color7_hue=101","curve3_3=nan","version=999"}) {
            require(save_edits(old));
            std::ofstream(old.recipe,std::ios::app)<<invalid<<"\n";
            try { open_photo(source,&old); return 1; } catch(const std::runtime_error&) {}
        }
    }
    try { open_photo(source); return 1; } catch(const std::runtime_error&) {}
    fs::remove_all(dir);
}
