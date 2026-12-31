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
        require(save_edits(first));
        try { open_photo(copy); return 1; } catch(const std::runtime_error&) {}
        auto same=open_photo(copy,&first);
        require(same.edits==first.edits);
    }
    {
        auto second=open_photo(copy);
        require(second.edits.exposure==1.5f);
        std::ofstream(second.recipe)<<"[edit]\nversion=999\n";
    }
    try { open_photo(source); return 1; } catch(const std::runtime_error&) {}
    fs::remove_all(dir);
}
