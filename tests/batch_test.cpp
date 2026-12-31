#include "batch.hpp"
#include <glib.h>
#include <fstream>
#include <stdexcept>

namespace fs=std::filesystem;

static void check(bool ok) {if(!ok) throw std::runtime_error("batch regression");}
static std::string bytes(const fs::path& p) {
    std::ifstream f(p,std::ios::binary);
    return {std::istreambuf_iterator<char>(f),{}};
}

int main() {
    auto* name=g_dir_make_tmp("dd-batch-XXXXXX",nullptr);
    if(!name) return 1;
    fs::path dir=name;
    g_setenv("XDG_DATA_HOME",name,TRUE);
    g_free(name);
    auto a=dir/"photo.jpg",b=dir/"other.tif";
    {
        dd::Image im{32,32,std::vector<float>(32*32*3,.18f)};
        im.metadata.gps=true; im.metadata.latitude=30; im.metadata.longitude=121;
        dd::ExportOptions o;
        o.include_gps=true; o.include_copyright=true;
        dd::export_image(im,{},a,o);
        o.format=dd::Format::tiff16;
        dd::export_image(im,{},b,o);
        auto current=open_photo(a);
        Batch batch;
        check(batch.filename(a,0,dd::Format::jpeg)=="0001-photo.jpg");
        batch.naming={"旅行",19,false};
        o.include_gps=false;
        int calls=0;
        batch.enrich=[&](const fs::path& path,dd::Metadata& metadata) {
            check(metadata.gps);
            metadata.copyright=path.stem().string();
            ++calls;
        };
        auto result=batch.run({a,b},current,dir,o,false);
        check(result.done==2 && calls==2 && !result.failed && batch.completed==2);
        auto first=dd::load_image(dir/"旅行-0019.tif");
        auto second=dd::load_image(dir/"旅行-0020.tif");
        check(first.metadata.copyright=="photo" && second.metadata.copyright=="other");
        check(!first.metadata.gps && !second.metadata.gps);
        result=batch.run({a,b},current,dir,o,false);
        check(!result.done && result.failed==2 && result.failures.size()==2);
        batch.naming={"copy",1,true};
        auto copies=batch.run({a,b},current,dir,o,true);
        check(copies.done==2 && bytes(a)==bytes(dir/"copy-0001.jpg") && bytes(b)==bytes(dir/"copy-0002.tif"));
        check(calls==4);
        check(batch.run({a},current,dir,o,false).failed==1);
        batch.naming={"../escape",1,true};
        check(batch.run({a},current,dir,o,false).failed==1);
        batch.naming={"bad",0,true};
        check(batch.run({a},current,dir,o,false).failed==1);
        batch.cancel=true;
        check(batch.run({a},current,dir,o,false).done==0 && batch.completed==0);
    }
    fs::remove_all(dir);
}
