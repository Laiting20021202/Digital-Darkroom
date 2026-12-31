#include "session.hpp"
#include "batch.hpp"
#include <tiffio.h>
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
        require(first.edits.process==11 && first.baseline.process==11);
        first.edits.parametric={-13,10,19,-26};
        first.edits.splits={24,51,81};
        first.edits.look=dd::Look::color;
        first.edits.look_amount=131;
        first.edits.recover=false;
        first.edits.exposure=1.5f;
        dd::LocalEdit mask{};
        mask.kind=dd::LocalKind::brush; mask.exposure=-1; mask.radius=.002f;
        mask.path={{.2f,.4f},{.6f,.2f}};
        mask.name="天空與樹梢";
        mask.flow=.38f; mask.texture=12; mask.hue=18;
        dd::MaskPart tree;
        tree.kind=dd::LocalKind::color; tree.sample={.05f,.6f,.1f}; tree.subtract=true;
        tree.range=.13f;
        mask.parts.push_back(tree);
        first.edits.locals.push_back(mask);
        first.edits.whites=44;
        first.edits.texture=-55; first.edits.dehaze=12; first.edits.clarity=45;
        first.edits.grain=8; first.edits.vignette=-26; first.edits.defringe=55; first.edits.shading=21;
        first.edits.denoise=20;
        first.edits.grades[1]={245,50,-15};
        first.edits.points[4]={{0,0},{.3f,.7f},{1,1}};
        first.edits.geometry={1,3.5f,.01,.1,.89,.7};
        first.edits.geometry.distortion=-23;
        first.edits.geometry.scale=115;
        first.edits.geometry.shift_x=7;
        first.edits.geometry.flip_y=true;
        first.edits.ca_red=-44; first.edits.ca_blue=53;
        first.edits.glow=24; first.edits.glow_radius=33;
        first.edits.sharpen_detail=53; first.edits.color_smooth=80;
        dd::Camera camera;
        camera.model="Test Body";camera.lens="Fixed";camera.focal=85;camera.aperture=1.4f;
        save_lens_profile("85mm",camera,first.edits);
        auto profiles=lens_profiles();
        require(profiles.size()==1 && profiles[0].matches(camera));
        require(!profiles[0].matches({}));
        camera.focal=80;
        require(!profiles[0].matches(camera));
        dd::Edits applied;
        profiles[0].apply(applied);
        require(applied.ca_red==-44 && applied.geometry.distortion==-23 && applied.glow==0);
        try {save_lens_profile("../bad",camera,applied);return 1;} catch(const std::runtime_error&) {}
        first.edits.geometry.vertical=34; first.edits.geometry.horizontal=-22; first.edits.geometry.aspect=43;
        first.edits.hdr=true; first.edits.headroom=3.5f;
        first.edits.curves[2][3]=.55f;
        first.edits.hsl[7]={10,-33,23};
        require(save_edits(first));
        save_preset("山景",first.edits);
        auto style=load_preset("山景");
        require(style==apply_look(first.edits,{}) && style.locals.empty() && style.geometry==dd::Geometry{});
        require(preset_names()==std::vector<std::string>{"山景"});
        try { save_preset("山景",{}); return 1; } catch(const std::runtime_error&) {}
        try { save_preset("../別名",{}); return 1; } catch(const std::runtime_error&) {}
        delete_preset("山景",style);
        save_preset("山景",{});
        try { delete_preset("山景",style); return 1; } catch(const std::runtime_error&) {}
        require(load_preset("山景")==dd::Edits{});
        delete_preset("山景",{});
        require(preset_names().empty());
        Batch batch;
        auto r=batch.run({source,dir/"bad.jpg",copy},first,dir,{dd::Format::jpeg},true);
        require(r.done==2 && r.failed==1 && batch.completed==3);
        require(fs::exists(dir/"0001-local.jpg") && fs::exists(dir/"0003-other.jpg"));
        r=batch.run({source},first,dir,{dd::Format::jpeg},false);
        require(!r.done && r.failed==1);
        r=batch.run({source},first,dir,{dd::Format::tiff32,dd::Space::p3,95,3,true},false);
        require(r.done==1 && !r.failed);
        auto* tiff=TIFFOpen((dir/"0001-local.tif").c_str(),"r");
        uint32_t width=0,height=0; uint16_t bits=0;
        require(tiff && TIFFGetField(tiff,TIFFTAG_IMAGEWIDTH,&width) &&
                TIFFGetField(tiff,TIFFTAG_IMAGELENGTH,&height) && std::max(width,height)==3 &&
                TIFFGetField(tiff,TIFFTAG_BITSPERSAMPLE,&bits) && bits==32);
        TIFFClose(tiff);
        batch.cancel=true;
        r=batch.run({source},first,dir,{dd::Format::tiff16},false);
        require(!r.done && !r.failed);
        try { open_photo(copy); return 1; } catch(const std::runtime_error&) {}
        auto same=open_photo(copy,&first);
        require(same.edits==first.edits);
        same.edits.locals[0].parts[0].flow=1.01f;
        require(!save_edits(same));
        same.edits=first.edits;
        same.edits.locals[0].name=std::string(97,'a');
        require(!save_edits(same));
        same.edits=first.edits;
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
        std::ofstream(first.recipe,std::ios::app)<<"version=10\nprocess=10\n";
        auto v10=open_photo(copy,&first);
        require(v10.edits.process==10 && v10.edits.look==dd::Look::color && v10.edits.parametric==dd::Edits{}.parametric);
        std::ofstream(first.recipe,std::ios::app)<<"version=7\n";
        auto v7=open_photo(copy,&first);
        require(v7.edits.process==7 && v7.edits.look==dd::Look::neutral && v7.legacy);
        require(v7.edits.locals.front().parts.empty() && v7.edits.locals.front().flow==1);
        require(v7.baseline.process==7 && v7.edits.hdr && v7.edits.exposure==1.5f);
        std::ofstream(first.recipe,std::ios::app)<<"version=5\n";
        auto v5=open_photo(copy,&first);
        require(!v5.edits.hdr && v5.edits.geometry.vertical==0 && v5.edits.geometry.distortion==-23);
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
        for(auto invalid:{"glow=101","ca_red=-101","scale=0","color_smooth=nan","flip_y=2","split1=1","split2=100","parametric2=101","process=9","look=3","look_amount=201","recover=2","hdr=1","headroom=4.1","perspective_v=-101","version=6","distortion=-101","defringe=-1","grain=101","layers=33","path0_count=50","grade1_s=101","radius=0","turns=0.5","bottom=0","color7_hue=101","curve3_3=nan","version=999"}) {
            require(save_edits(old));
            std::ofstream(old.recipe,std::ios::app)<<invalid<<"\n";
            try { open_photo(source,&old); return 1; } catch(const std::runtime_error&) {}
        }
    }
    try { open_photo(source); return 1; } catch(const std::runtime_error&) {}
    fs::remove_all(dir);
}
