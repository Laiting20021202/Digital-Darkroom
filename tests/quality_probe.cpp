// Manual acceptance probe for local photos. Recipes and outputs stay isolated.
#include "session.hpp"
#include <glib.h>
#include <sys/resource.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>
#include <optional>

namespace fs=std::filesystem;
static long peak() {
    rusage r{};
    getrusage(RUSAGE_SELF,&r);
    return r.ru_maxrss/1024; // Ubuntu reports KiB.
}

int main(int argc,char** argv) {
    if(argc<2) { std::puts("Usage: quality_probe [--memory] PHOTO..."); return 2; }
    auto* tmp=g_dir_make_tmp("dd-qa-XXXXXX",nullptr);
    if(!tmp) return 2;
    fs::path dir=tmp;
    g_setenv("XDG_DATA_HOME",tmp,TRUE);
    g_free(tmp);
    bool memory=std::string_view(argv[1])=="--memory";
    std::optional<Session> current;
    int failed=0;
    for(int i=memory?2:1;i<argc;++i) try {
        current=open_photo(argv[i],current?&*current:nullptr);
        auto& s=*current;
        const auto& im=s.original;
        std::printf("%s %dx%d %.2fEV peak=%ldMiB",argv[i],im.width,im.height,s.edits.exposure,peak());
        if(memory) { std::puts(""); continue; }
        std::array<unsigned long,2> zero{}, ceiling{};
        std::vector<uint16_t> a(im.width*3),b(a.size());
        for(int y=0;y<im.height;++y) {
            dd::render_row(im,s.edits,y,a.data());
            for(int m=0;m<2;++m) {
                auto settings=s.edits;
                settings.saturation=20*(m+1);
                dd::render_row(im,settings,y,b.data());
                for(int x=0;x<im.width*3;x+=3) {
                    auto lo=[](const auto* p){return std::min({p[0],p[1],p[2]});};
                    auto hi=[](const auto* p){return std::max({p[0],p[1],p[2]});};
                    zero[m]+=lo(&a[x])>0 && !lo(&b[x]);
                    ceiling[m]+=hi(&a[x])<65535 && hi(&b[x])==65535;
                }
            }
        }
        for(int m=0;m<2;++m) {
            double factor=100./(im.width*im.height);
            std::printf(" sat+%d new_zero=%.4f%% new_max=%.4f%%",20*(m+1),zero[m]*factor,ceiling[m]*factor);
        }
        std::puts("");
    } catch(const std::exception& e) {++failed; std::fprintf(stderr,"%s %s\n",argv[i],e.what());}
    current.reset();
    fs::remove_all(dir);
    return failed?1:0;
}
