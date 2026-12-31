#include "image.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iostream>
#include <numeric>
#include <png.h>
#include <stdexcept>

namespace fs=std::filesystem;
using namespace dd;

void check(bool ok,const char* why) {
    if(!ok) throw std::runtime_error(why);
}
template<class F> void rejected(F run) {
    try {run();} catch(const std::exception&) {return;}
    throw std::runtime_error("invalid input accepted");
}
auto contents(const fs::path& p) {
    std::ifstream file(p,std::ios::binary);
    return std::string(std::istreambuf_iterator<char>(file),{});
}

void check_metadata(const fs::path& dir) {
    Image im{96,64,std::vector<float>(96*64*3,.18f)};
    auto& m=im.metadata;
    m.make="Test";m.model="Synthetic";m.lens="85mm";
    m.date="2024:07:16 10:11:12";m.focal=85;m.aperture=2.8f;m.iso=640;m.shutter=.008f;
    m.description="Fixture";m.copyright="Example";m.title="光線";m.keywords="red, sky";
    m.gps=true; m.latitude=25.123456;m.longitude=-121.456789;
    Edits e;
    e.process=11;
    for(auto format:{Format::jpeg,Format::tiff16,Format::tiff32}) {
        auto ext=format==Format::jpeg?".jpg":format==Format::tiff16?".tif":"-hdr.tif";
        ExportOptions options;
        options.format=format;
        auto clean=dir/("clean"+std::string(ext)),tagged=dir/("tagged"+std::string(ext));
        export_image(im,e,clean,options);
        auto stripped=load_image(clean);
        check(!stripped.metadata.gps && stripped.metadata.model.empty() &&
              stripped.metadata.copyright.empty() && stripped.metadata.title.empty(),"metadata leaked by default");
        options.include_gps=options.include_capture=options.include_copyright=options.include_description=true;
        export_image(im,e,tagged,options);
        auto restored=load_image(tagged);
        const auto& read=restored.metadata;
        check(read.copyright==m.copyright && read.make==m.make && read.title==m.title &&
              read.description==m.description && read.keywords==m.keywords && read.lens==m.lens && read.model==m.model,"text EXIF mismatch");
        check(read.date==m.date && std::abs(read.focal-85)<.01 &&
              std::abs(read.shutter-.008)<.00001 && std::abs(read.aperture-2.8)<.001 &&
              read.iso==m.iso,"capture EXIF mismatch");
        check(read.gps && std::abs(read.latitude-m.latitude)<.00001 &&
              std::abs(read.longitude-m.longitude)<.00001,"GPS mismatch");
        auto no_gps=dir/("no-gps"+std::string(ext));
        options.include_gps=false;
        options.metadata=m; options.metadata->copyright="Override";
        export_image(im,e,no_gps,options);
        auto chosen=load_image(no_gps);
        check(!chosen.metadata.gps && chosen.metadata.copyright=="Override","GPS selection");
        options.include_gps=true; options.metadata->latitude=91;
        auto invalid=dir/"invalid";
        rejected([&]{export_image(im,e,invalid,options);});
        check(!fs::exists(invalid),"partial export exposed");
    }
    auto source=dir/"tagged.jpg",copy=dir/"copy.jpg";
    copy_original(source,copy);
    check(contents(source)==contents(copy),"original copy changed");
    rejected([&]{copy_original(source,copy);});
    rejected([&]{copy_original(source,source);});
    fs::create_symlink(dir/"missing",dir/"dangling");
    rejected([&]{copy_original(source,dir/"dangling");});
    check(!fs::exists(dir/"missing"),"dangling link followed");
}

void check_output(const fs::path& dir) {
    Image im{128,80,std::vector<float>(128*80*3,.03f)};
    Edits e;
    e.process=11;
    ExportOptions o;
    o.format=Format::tiff16;
    o.watermark.text="Local";
    o.watermark.size=16;o.watermark.opacity=80;
    auto overlay=watermark_overlay(128,80,o.watermark);
    check(overlay.x>0 && overlay.y>0 && overlay.width>0 && overlay.height>0,"missing watermark");
    auto path=dir/"marked.tif";
    export_image(im,e,path,o);
    auto marked=load_image(path);
    check(marked.input==Input::tiff && marked.width==im.width &&
          *std::max_element(marked.rgb.begin(),marked.rgb.end())>.5f &&
          std::abs(marked.rgb[0]-.03f)<.0001,"text overlay not exported");
    png_image logo{};
    logo.version=PNG_IMAGE_VERSION;
    logo.width=2;logo.height=1;logo.format=PNG_FORMAT_RGBA;
    const unsigned char rgba[]{255,0,0,255,0,0,255,0};
    auto png=dir/"overlay.png";
    check(png_image_write_to_file(&logo,png.c_str(),0,rgba,0,nullptr)!=0,"PNG fixture");
    png_image_free(&logo);
    auto loaded=load_image(png);
    check(loaded.input==Input::png && loaded.width==2 && loaded.height==1 && loaded.rgb[0]>.99f &&
          loaded.rgb[1]<.001f && loaded.rgb[3]>.99f && loaded.rgb[4]>.99f,"PNG alpha composite");
    o.watermark.image=png;o.watermark.anchor=0;o.watermark.size=25;
    o.watermark.offset_x=o.watermark.offset_y=0;
    auto logo_overlay=watermark_overlay(128,80,o.watermark);
    check(logo_overlay.x==0 && logo_overlay.y==0 && logo_overlay.width==32,"PNG watermark positioning");
    export_image(im,e,dir/"logo.tif",o);
    auto stamp=load_image(dir/"logo.tif");
    check(stamp.rgb[(8*128+8)*3]>.5f && stamp.rgb[(8*128+8)*3+1]<.04f,"PNG watermark color");
    o.watermark={};o.sharpen=3;
    for(int y=0;y<im.height;++y) for(int x=64;x<128;++x)
        std::fill_n(im.rgb.data()+3*(y*im.width+x),3,.38f);
    o.max_edge=64;
    export_image(im,e,dir/"sharp.tif",o);
    auto sharp=load_image(dir/"sharp.tif");
    check(sharp.width==64 && sharp.height==40 && sharp.rgb[32*3]>.38f && sharp.rgb[31*3]<.03f,"resize sharpening");
    std::ofstream(dir/"broken.png",std::ios::binary)<<contents(png).substr(0,14);
    rejected([&]{load_image(dir/"broken.png");});
    o.sharpen=4;
    rejected([&]{export_image(im,e,dir/"bad.tif",o);});
    check(!fs::exists(dir/"bad.tif"),"invalid output left behind");
}

void check_interlaced(const fs::path& dir) {
    auto path=dir/"adam7.png";
    auto file=std::fopen(path.c_str(),"wb");
    auto p=png_create_write_struct(PNG_LIBPNG_VER_STRING,nullptr,nullptr,nullptr);
    auto info=png_create_info_struct(p);
    check(file && p && info,"PNG write allocation");
    png_init_io(p,file);
    png_set_IHDR(p,info,29,16,16,PNG_COLOR_TYPE_GRAY,PNG_INTERLACE_ADAM7,
                 PNG_COMPRESSION_TYPE_DEFAULT,PNG_FILTER_TYPE_DEFAULT);
    png_write_info(p,info);
    png_byte raw[16][58]{};
    png_bytep rows[16]{};
    for(int y=0;y<16;++y) {
        rows[y]=raw[y];
        for(int x=0;x<29;++x) {
            int v=y*2401+x*917;
            raw[y][2*x]=v>>8;
            raw[y][2*x+1]=v&255;
        }
    }
    png_write_image(p,rows);png_write_end(p,info);
    png_destroy_write_struct(&p,&info);std::fclose(file);
    auto im=load_image(path);
    for(int y=0;y<16;++y) for(int x=0;x<29;++x) {
        double v=(y*2401+x*917)/65535.;
        double expected=v<=.04045?v/12.92:std::pow((v+.055)/1.055,2.4);
        check(std::abs(im.rgb[3*(y*29+x)]-expected)<.00001,"16-bit interlace decoding");
    }
}

void check_hdr(const fs::path& dir) {
    Image im{4,1,{.18f,.18f,.18f, 1,1,1, 2,2,2, 8,8,8}};
    Edits e;
    e.process=11;
    auto hist=hdr_histogram(im,e);
    check(hist.pixels==4 && hist.above_white==2 && hist.clipped==1 && hist.peak==8 &&
          std::accumulate(hist.bins.begin(),hist.bins.end(),std::uint64_t(0))==4,"HDR histogram");
    auto path=dir/"hdr.tif";
    export_image(im,e,path,{.format=Format::tiff32,.space=Space::p3,.compress=false});
    auto actual=load_tiff(path);
    check(std::abs(actual.rgb[6]-2)<.001 && std::abs(actual.rgb[9]-4)<.001,"linear TIFF import clipped");
}

int main(int argc,char** argv) {
    auto id=std::chrono::steady_clock::now().time_since_epoch().count();
    auto dir=argc==2?fs::path(argv[1]):fs::temp_directory_path()/("dd-delivery-"+std::to_string(id));
    check(fs::create_directory(dir),"delivery directory");
    try {
        check_metadata(dir); check_output(dir); check_interlaced(dir); check_hdr(dir);
        if(argc!=2) fs::remove_all(dir);
    } catch(const std::exception& error) {
        std::cerr<<dir<<" "<<error.what()<<'\n';
        return 1;
    }
}
