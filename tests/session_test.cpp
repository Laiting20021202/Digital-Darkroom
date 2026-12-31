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
        dd::LocalEdit mask{};
        mask.kind=dd::LocalKind::brush; mask.exposure=-1; mask.radius=.002f;
        mask.path={{.2f,.4f},{.6f,.2f}};
        first.edits.locals.push_back(mask);
        first.edits.whites=44;
        first.edits.texture=-55; first.edits.dehaze=12; first.edits.clarity=45;
        first.edits.grain=8; first.edits.vignette=-26; first.edits.defringe=55; first.edits.shading=21;
        first.edits.denoise=20;
        first.edits.grades[1]={245,50,-15};
        first.edits.points[4]={{0,0},{.3f,.7f},{1,1}};
        first.edits.geometry={1,3.5f,.01,.1,.89,.7};
        first.edits.geometry.distortion=-23;
        first.edits.curves[2][3]=.55f;
        first.edits.hsl[7]={10,-33,23};
        require(save_edits(first));
        try { open_photo(copy); return 1; } catch(const std::runtime_error&) {}
        auto same=open_photo(copy,&first);
        require(same.edits==first.edits);
        same.edits.locals[0].path.resize(513);
        require(!save_edits(same));
        same.edits=first.edits;
        same.edits.points[4][1].x=1e-7f;
        require(!save_edits(same));
        require(open_photo(source,&first).edits==first.edits);
        same.edits=first.edits; same.edits.contrast=101;
        require(!save_edits(same));
        std::ofstream(first.recipe,std::ios::app)<<"path4_1x=1e-7\n";
        try { open_photo(copy,&first); return 1; } catch(const std::runtime_error&) {}
        require(save_edits(first));
        std::ofstream(first.recipe,std::ios::app)<<"version=3\n";
        auto v3=open_photo(copy,&first);
        require(v3.edits.v3 && v3.edits.locals.empty() && v3.edits.grades==first.edits.grades);
        std::ofstream(first.recipe,std::ios::app)<<"version=2\n";
        auto v2=open_photo(copy,&first);
        require(!v2.edits.v3 && v2.edits.modern && v2.edits.hsl==first.edits.hsl &&
                v2.edits.points[4].empty() && v2.edits.geometry.turns==first.edits.geometry.turns && v2.edits.geometry.distortion==0);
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
        require(!old.edits.v3 && !old.edits.modern && old.edits.contrast==1 && old.edits.geometry==dd::Geometry{});
        require(save_edits(old));
        auto restored=open_photo(copy,&old);
        require(restored.edits==old.edits);
        for(auto invalid:{"distortion=-101","defringe=-1","grain=101","layers=33","path0_count=50","grade1_s=101","radius=0","turns=0.5","bottom=0","color7_hue=101","curve3_3=nan","version=999"}) {
            require(save_edits(old));
            std::ofstream(old.recipe,std::ios::app)<<invalid<<"\n";
            try { open_photo(source,&old); return 1; } catch(const std::runtime_error&) {}
        }
    }
    try { open_photo(source); return 1; } catch(const std::runtime_error&) {}
    fs::remove_all(dir);
}
