// Manual acceptance probe for local photos. Recipes and outputs stay isolated.
#include "session.hpp"
#include <glib.h>
#include <sys/resource.h>
#include <algorithm>
#include <cmath>
#include <chrono>
#include <cstdio>
#include <stdexcept>
#include <optional>

namespace fs=std::filesystem;
static long peak() {
    rusage r{};
    getrusage(RUSAGE_SELF,&r);
    return r.ru_maxrss/1024; // Ubuntu reports KiB.
}

// Evaluate the same bounded input as the UI. Count pixels where at least
// one channel reaches either endpoint, including pixels clipped originally.
static void natural_report(const Session& s) {
    auto& im=s.small;
    auto target=dd::natural_target(im,s.edits);
    std::array<double,20> times{};
    for(auto& elapsed:times) {
        auto t=std::chrono::steady_clock::now();
        auto repeat=dd::natural_target(im,s.edits);
        elapsed=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-t).count();
        if(repeat!=target) throw std::runtime_error("unstable natural enhancement");
    }
    std::sort(times.begin(),times.end());
    auto [w,h]=dd::output_size(im,s.edits.geometry);
    std::printf(" meter-p95=%.3fms preview=%dx%d\n",times[18],w,h);
    std::vector<uint16_t> row(3*w);
    for(int percent:{0,50,100}) {
        auto edit=dd::natural_amount(s.edits,target,float(percent));
        int low=0, high=0;
        for(int y=0;y<h;++y) {
            dd::render_row(im,edit,y,row.data());
            for(int x=0;x<w*3;x+=3) {
                auto mm=std::minmax_element(row.begin()+x,row.begin()+x+3);
                low+=*mm.first==0;
                high+=*mm.second==65535;
            }
        }
        std::printf("  natural=%d zero=%.4f%% white=%.4f%%\n",percent,100.*low/(w*h),100.*high/(w*h));
    }
}

int main(int argc,char** argv) {
    bool memory=argc>1 && std::string_view(argv[1])=="--memory";
    bool natural=argc>1 && std::string_view(argv[1])=="--natural";
    int first=memory || natural ? 2 : 1;
    if(argc<=first) { std::puts("Usage: quality_probe [--memory|--natural] PHOTO..."); return 2; }
    auto* tmp=g_dir_make_tmp("dd-qa-XXXXXX",nullptr);
    if(!tmp) return 2;
    fs::path dir=tmp;
    g_setenv("XDG_DATA_HOME",tmp,TRUE);
    g_free(tmp);
    std::optional<Session> current;
    int failed=0;
    for(int i=first;i<argc;++i) try {
        current=open_photo(argv[i],current?&*current:nullptr);
        auto& s=*current;
        const auto& im=s.original;
        std::printf("%s %dx%d %.2fEV peak=%ldMiB",argv[i],im.width,im.height,s.edits.exposure,peak());
        if(memory) { std::puts(""); continue; }
        if(natural) { natural_report(s); continue; }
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
