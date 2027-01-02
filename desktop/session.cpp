#include "session.hpp"
#include <glib.h>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#include <cmath>
#include <algorithm>
#include <fstream>
#include <type_traits>
#include <memory>
#include <stdexcept>

namespace fs = std::filesystem;
using KeyFile = std::unique_ptr<GKeyFile, decltype(&g_key_file_unref)>;

// A per-photo lock survives atomic replacement of its recipe and is released on process exit.
struct RecipeLock {
    int fd;
    explicit RecipeLock(const fs::path& recipe) {
        if (g_mkdir_with_parents(recipe.parent_path().c_str(), 0700))
            throw std::runtime_error("無法建立本機編輯目錄");
        fd = open((recipe.string()+".lock").c_str(),O_CREAT|O_RDWR|O_CLOEXEC|O_NOFOLLOW,0600);
        if (fd < 0) throw std::runtime_error("無法建立編輯鎖，請檢查本機儲存權限");
        if (flock(fd, LOCK_EX|LOCK_NB)) {
            close(fd);
            throw std::runtime_error("另一個視窗正在編輯相同相片，請先關閉該視窗");
        }
    }
    ~RecipeLock() { close(fd); }
};

namespace {
constexpr int recipe_version=18,latest_process=11;
// Keep the read and write schemas together. Unknown and incomplete records are
// rejected before the editor can replace them with a partially restored recipe.
template<class Field> void print_fields(dd::Edits& e, Field field) {
    field("film_print",e.film_print,0,1);
    field("film_stock",e.film_stock,0,1); field("film_paper",e.film_paper,0,1);
    field("film_ev",e.film_ev,-2,2); field("paper_ev",e.paper_ev,-1,1);
    field("film_grain",e.film_grain,0,100); field("film_halo",e.film_halo,0,100);
}

void recipe_fields(GKeyFile* file, dd::Edits& e, int version, bool reading) {
    auto field=[&](const std::string& name, auto& value, double low, double high) {
        GError* err=nullptr;
        const double v=reading?g_key_file_get_double(file,"edit",name.c_str(),&err):double(value);
        if (err || !std::isfinite(v) || v<low || v>high ||
            (std::is_integral_v<std::remove_reference_t<decltype(value)>> && v!=std::trunc(v))) {
            g_clear_error(&err);
            throw std::runtime_error("編輯參數異常，已停止載入以保留既有紀錄");
        }
        if(reading) value=v;
        else g_key_file_set_double(file,"edit",name.c_str(),v);
    };
    for(const auto& c:controls) {
        int limit=c.field==&dd::Edits::exposure ? 5:100;
        field(c.key,e.*c.field,-limit,limit);
    }
    if(reading) e.v3=version>=3;
    if(version==1) { e.modern=false; return; }
    field("modern",e.modern,0,1);
    auto& g=e.geometry;
    field("turns",g.turns,0,3); field("angle",g.angle,-45,45);
    field("left",g.left,0,1); field("top",g.top,0,1);
    field("right",g.right,0,1); field("bottom",g.bottom,0,1);
    if(g.left>=g.right || g.top>=g.bottom) throw std::runtime_error("無效的裁切範圍");
    for(size_t i=0;i<e.curves.size();++i)
        for(size_t j=0;j<e.curves[i].size();++j)
            field("curve"+std::to_string(i)+"_"+std::to_string(j),e.curves[i][j],0,1);
    for(size_t i=0;i<e.hsl.size();++i) {
        const auto k="color"+std::to_string(i)+"_";
        field(k+"hue",e.hsl[i].hue,-100,100);
        field(k+"saturation",e.hsl[i].saturation,-100,100);
        field(k+"luminance",e.hsl[i].luminance,-100,100);
    }
    if(version<3) return;
    field("process3",e.v3,0,1);
    field("mono",e.monochrome,0,1);
    field("blend",e.blend,0,100);
    field("balance",e.balance,-100,100);
    for(int i=0;i<7;++i) {
        auto& c=extra_controls[i];
        field(c.key,e.*c.field,i<2?-100:(i==5?.5:0),i==5?3:100);
    }
    for(size_t i=0;i<e.grades.size();++i) {
        auto k="grade"+std::to_string(i)+"_";
        auto& wheel=e.grades[i];
        field(k+"h",wheel.hue,0,360);
        field(k+"s",wheel.saturation,0,100);
        field(k+"l",wheel.luminance,-100,100);
    }
    for(size_t i=0;i<e.points.size();++i) {
        auto key="path"+std::to_string(i)+"_";
        auto& pts=e.points[i];
        int n=int(pts.size());
        field(key+"count",n,0,16);
        if(reading) pts.resize(n);
        for(int j=0;j<n;++j) {
            auto k=key+std::to_string(j);
            field(k+"x",pts[j].x,0,1);
            field(k+"y",pts[j].y,0,1);
        }
        dd::sample_points(pts,0);
    }
    if(version<4) return;
    int layers=int(e.locals.size());
    field("layers",layers,0,32);
    if(reading) e.locals.resize(layers);
    for(int i=0;i<layers;++i) {
        auto& m=e.locals[i];
        auto k="mask"+std::to_string(i)+"_";
        auto shape=[&](const std::string& prefix,dd::MaskPart& part,bool child) {
            auto point=[&](std::string key,dd::Point& p) {
                field(prefix+key+"x",p.x,0,1);
                field(prefix+key+"y",p.y,0,1);
            };
            int kind=int(part.kind);
            field(prefix+"kind",kind,0,version>=12?6:4);
            if(child && (kind==3 || kind==4)) throw std::runtime_error("移除區域無法當作遮色片元件");
            part.kind=dd::LocalKind(kind);
            point("a",part.a); point("b",part.b); point("src",part.source);
            field(prefix+"radius",part.radius,.002f,.5);
            field(prefix+"feather",part.feather,0,1);
            int count=int(part.path.size());
            field(prefix+"size",count,0,512);
            if(reading) part.path.resize(count);
            for(int j=0;j<count;++j) point("p"+std::to_string(j),part.path[j]);
            if(version<12) return;
            field(prefix+"flow",part.flow,0,1);
            field(prefix+"range",part.range,.001f,1);
            field(prefix+"angle",part.angle,-180,180);
            field(prefix+"subtract",part.subtract,0,child?1:0);
            for(int c=0;c<3;++c) field(prefix+"sample"+std::to_string(c),part.sample[c],-65536,65536);
        };
        shape(k,m,false);
        field(k+"opacity",m.opacity,0,1);
        field(k+"exposure",m.exposure,-5,5);
        field(k+"contrast",m.contrast,-100,100);
        field(k+"saturation",m.saturation,-100,100);
        field(k+"temperature",m.temperature,-100,100);
        field(k+"invert",m.invert,0,1);
        field(k+"enabled",m.enabled,0,1);
        if(version<12) continue;
        int n=int(m.parts.size());
        bool patch=m.kind==dd::LocalKind::clone || m.kind==dd::LocalKind::heal;
        field(k+"parts",n,0,patch?0:dd::LocalEdit::part_limit);
        if(reading) m.parts.resize(n);
        for(int j=0;j<n;++j) shape(k+"part"+std::to_string(j)+"_",m.parts[j],true);
        if(reading) {
            auto* name=g_key_file_get_string(file,"edit",(k+"name").c_str(),nullptr);
            if(!name) throw std::runtime_error("無法讀取遮色片名稱");
            m.name=name;
            g_free(name);
        }
        if(m.name.size()>96 || !g_utf8_validate(m.name.data(),m.name.size(),nullptr) ||
           m.name.find_first_of("\r\n\t")!=std::string::npos)
            throw std::runtime_error("遮色片名稱無效");
        if(!reading) g_key_file_set_string(file,"edit",(k+"name").c_str(),m.name.c_str());
        field(k+"highlights",m.highlights,-100,100);
        field(k+"shadows",m.shadows,-100,100);
        field(k+"whites",m.whites,-100,100);
        field(k+"blacks",m.blacks,-100,100);
        field(k+"tint",m.tint,-100,100);
        field(k+"hue",m.hue,-180,180);
        field(k+"texture",m.texture,-100,100);
        field(k+"clarity",m.clarity,-100,100);
        field(k+"dehaze",m.dehaze,-100,100);
        field(k+"sharpness",m.sharpness,-100,100);
        field(k+"noise",m.noise,0,100);
        field(k+"moire",m.moire,0,100);
        field(k+"fringe",m.fringe,0,100);
        field(k+"color_amount",m.color_amount,0,100);
        for(int c=0;c<3;++c) field(k+"color"+std::to_string(c),m.color[c],0,1);
    }
    if(version<5) return;
    for(int i=0;i<int(std::size(effect_controls));++i) {
        const auto& c=effect_controls[i];
        field(c.key,e.*c.field,effect_min(i),100);
    }
    field("distortion",e.geometry.distortion,-100,100);
    if(version<7) return;
    field("perspective_v",g.vertical,-100,100);
    field("perspective_h",g.horizontal,-100,100);
    field("aspect",g.aspect,-100,100);
    field("hdr",e.hdr,0,1);
    field("headroom",e.headroom,1,4);
    if(e.hdr && (!e.modern || !e.v3)) throw std::runtime_error("HDR 需要新版顯影");
    if(version<10) return;
    field("process",e.process,7,std::min(version,latest_process));
    if(e.process!=7 && (e.process<10 || !e.v3 || !e.modern))
        throw std::runtime_error("不支援的顯影流程");
    int look=int(e.look);
    field("look",look,0,version>=14 && e.process>=11?dd::last_look:2);
    e.look=dd::Look(look);
    field("look_amount",e.look_amount,0,200);
    field("recover",e.recover,0,1);
    if(version<11) return;
    for(size_t i=0;i<e.parametric.size();++i)
        field("parametric"+std::to_string(i),e.parametric[i],-100,100);
    for(size_t i=0;i<e.splits.size();++i)
        field("split"+std::to_string(i),e.splits[i],1,99);
    dd::sample_parametric(e,0);
    if(version<13) return;
    for(auto& c:detail_tools) field(c.key,e.*c.field,c.low,c.high);
    field("scale",g.scale,50,200);
    field("shift_x",g.shift_x,-100,100);
    field("shift_y",g.shift_y,-100,100);
    field("flip_x",g.flip_x,0,1); field("flip_y",g.flip_y,0,1);
    field("constrain",g.constrain,0,1);
    field("optics",g.optics,0,1);
    if(version<15) return;
    print_fields(e,field);
    if(e.film_print && e.process<11) throw std::runtime_error("底片沖印需要新版顯影");
    if(version>=16) {
        field("raw_base",e.raw_base,0,1);
        field("camera_match",e.camera_match,0,1);
    }
    if(version>=17) field("highlight_curve",e.highlight_curve,0,1);
    if(version>=18) field("raw_standard",e.raw_standard,0,1);
}
dd::Edits read_settings(const fs::path& path) {
    dd::Edits edits;
    KeyFile data(g_key_file_new(), g_key_file_unref);
    const bool loaded=g_key_file_load_from_file(data.get(),path.c_str(),G_KEY_FILE_NONE,nullptr);
    const int version=g_key_file_get_integer(data.get(),"edit","version",nullptr);
    if(!loaded || version<1 || version==6 || version==8 || version==9 || version>recipe_version)
        throw std::runtime_error("無法讀取此相片的編輯版本，已保留原有紀錄");
    try { recipe_fields(data.get(),edits,version,true); }
    catch(const std::invalid_argument& err) { throw std::runtime_error(err.what()); }
    return edits;
}
} // namespace

static fs::path camera_file(const std::string& model) {
    auto* hash=g_compute_checksum_for_string(G_CHECKSUM_SHA256,model.c_str(),-1);
    auto path=fs::path(g_get_user_data_dir())/"digital-darkroom"/"cameras"/(std::string(hash)+".ini");
    g_free(hash);
    return path;
}

bool save_camera_default(const Session& s) {
    if(!s.original.raw || s.original.camera.model.empty() || s.edits.process<10) return false;
    auto path=camera_file(s.original.camera.model);
    if(g_mkdir_with_parents(path.parent_path().c_str(),0700)) return false;
    KeyFile f(g_key_file_new(),g_key_file_unref);
    g_key_file_set_integer(f.get(),"default","profile",int(s.edits.look));
    g_key_file_set_double(f.get(),"default","amount",s.edits.look_amount);
    g_key_file_set_boolean(f.get(),"default","camera_match",s.edits.raw_base && s.edits.camera_match);
    g_key_file_set_boolean(f.get(),"default","raw_standard",s.edits.raw_base && s.edits.raw_standard && !s.edits.camera_match);
    auto copy=s.edits;
    print_fields(copy,[&](const char* key,auto value,double,double){
        g_key_file_set_double(f.get(),"default",key,double(value));
    });
    return g_key_file_save_to_file(f.get(),path.c_str(),nullptr);
}

std::string file_identity(const fs::path& path,bool* jpeg) {
    if (!fs::is_regular_file(path)) throw std::runtime_error("請選擇本機相片檔案");
    std::ifstream input(path, std::ios::binary);
    if (!input) throw std::runtime_error("無法讀取照片，請檢查權限");
    std::unique_ptr<GChecksum, decltype(&g_checksum_free)> hash(
        g_checksum_new(G_CHECKSUM_SHA256), g_checksum_free);
    std::array<guchar, 65536> buffer;
    bool first = true;
    while (input.read(reinterpret_cast<char*>(buffer.data()), buffer.size()) || input.gcount()) {
        if (first && jpeg) *jpeg = input.gcount() >= 2 && buffer[0] == 255 && buffer[1] == 216;
        first = false;
        g_checksum_update(hash.get(), buffer.data(), input.gcount());
    }
    if (input.bad() || first) throw std::runtime_error("檔案空白或不完整");
    return g_checksum_get_string(hash.get());
}

Session open_photo(const fs::path& path, const Session* current) {
    Session s;
    s.source=path;
    s.recipe = fs::path(g_get_user_data_dir()) / "digital-darkroom" / "edits" /
               (file_identity(path,&s.jpeg) + ".ddedit");
    s.lock = current && current->recipe == s.recipe ? current->lock :
             std::make_shared<RecipeLock>(s.recipe);
    const bool saved=fs::exists(s.recipe);
    if(saved) s.edits=read_settings(s.recipe);
    else s.edits.process=latest_process;
    s.legacy=saved && s.edits.process<latest_process;
    s.original=dd::load_image(path,s.edits.process>=11);
    prepare_preview(s,s.edits);
    if(!saved && s.original.raw && !s.original.camera.model.empty()) {
        auto path=camera_file(s.original.camera.model);
        KeyFile f(g_key_file_new(),g_key_file_unref);
        if(g_key_file_load_from_file(f.get(),path.c_str(),G_KEY_FILE_NONE,nullptr)) {
            int profile=g_key_file_get_integer(f.get(),"default","profile",nullptr);
            double amount=g_key_file_get_double(f.get(),"default","amount",nullptr);
            if(profile>=0 && profile<=dd::last_look && amount>=0 && amount<=200) {
                s.baseline.look=dd::Look(profile); s.baseline.look_amount=amount;
                s.baseline.camera_match=s.original.camera.reference.valid &&
                    g_key_file_get_boolean(f.get(),"default","camera_match",nullptr);
                // Saved camera defaults without this key used neutral rendering.
                s.baseline.raw_standard=!s.baseline.camera_match &&
                    g_key_file_get_boolean(f.get(),"default","raw_standard",nullptr);
                // Older camera defaults contain just the profile and amount.
                bool complete=true;
                dd::Edits print;
                print_fields(print,[&](const char* key,auto& value,double low,double high) {
                    GError* error=nullptr;
                    double v=g_key_file_get_double(f.get(),"default",key,&error);
                    if(error || !std::isfinite(v) || v<low || v>high ||
                       (std::is_integral_v<std::remove_reference_t<decltype(value)>> && std::trunc(v)!=v))
                        complete=false;
                    else value=v;
                    g_clear_error(&error);
                });
                if(complete) s.baseline.copy_print(print);
            }
        }
    }
    if(!saved) s.edits=s.baseline;
    return s;
}

void prepare_preview(Session& s, bool v3) {
    auto edits=s.edits;
    edits.v3=v3;
    prepare_preview(s,edits);
}

void prepare_preview(Session& s,const dd::Edits& edits) {
    if(s.jpeg && s.original.wide_decode!=(edits.process>=11))
        s.original=dd::load_jpeg(s.source,edits.process>=11);
    s.small=s.original.raw ? dd::raw_preview(s.original,1600,edits.v3,edits.process>=10 && edits.recover)
                           : dd::preview(s.original,1600);
    s.baseline={};
    s.baseline.v3=edits.v3;
    s.baseline.modern=edits.modern;
    s.baseline.process=edits.process;
    if(s.original.raw && edits.process>=11 && s.original.camera.valid)
        dd::raw_defaults(s.original,s.baseline);
    else if(s.original.raw) {
        s.baseline.exposure=dd::auto_exposure(s.small);
        s.baseline.highlights=-15;
    }
}

static bool write_edits(const Session& photo,const PresetOptions* options) {
    KeyFile data(g_key_file_new(), g_key_file_unref);
    auto edits=photo.edits;
    // Keep recipes that do not use film profiles readable by 0.13–0.18.
    int version=edits.print_settings()!=dd::Edits{}.print_settings()?15:(int(edits.look)>2?14:13);
    if(edits.raw_base || edits.camera_match) version=16;
    if(edits.highlight_curve) version=17;
    if(edits.raw_standard) version=18;
    g_key_file_set_integer(data.get(),"edit","version",version);
    try { recipe_fields(data.get(),edits,version,false); }
    catch(const std::exception&) { return false; }
    if (!photo.lock) return false;
    if(options) {
        g_key_file_set_string(data.get(),"preset","group",options->group.c_str());
        g_key_file_set_integer(data.get(),"preset","sections",options->sections);
        g_key_file_set_boolean(data.get(),"preset","favorite",options->favorite);
    }
    if(photo.legacy) {
        std::error_code ec;
        fs::copy_file(photo.recipe,photo.recipe.string()+".legacy",fs::copy_options::skip_existing,ec);
        if(ec) return false;
    }
    gsize size = 0;
    auto* text = g_key_file_to_data(data.get(), &size, nullptr);
    bool ok = g_file_set_contents_full(photo.recipe.c_str(), text, size,
        GFileSetContentsFlags(G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_DURABLE),
        0600, nullptr);
    g_free(text);
    return ok;
}

bool save_edits(const Session& photo) { return write_edits(photo,nullptr); }

// Presets share the validated recipe schema. Names are single UTF-8 path
// components. A named preset is immutable until explicitly removed.
namespace {
fs::path preset_dir() {
    return fs::path(g_get_user_data_dir())/"digital-darkroom"/"presets";
}
fs::path preset_path(const std::string& name) {
    if(name.empty() || name.size()>96 || !g_utf8_validate(name.data(),name.size(),nullptr) ||
       name.find_first_of("/\\\n\r\t")!=std::string::npos || name=="." || name==".." ||
       name.find_first_not_of(' ')==std::string::npos)
        throw std::runtime_error("請輸入有效預設名稱（最多 96 位元組，不含路徑）");
    return preset_dir()/(name+".ddpreset");
}
}

std::vector<std::string> preset_names() {
    std::vector<std::string> names;
    if(fs::exists(preset_dir()))
        for(const auto& entry:fs::directory_iterator(preset_dir())) {
            if(entry.is_symlink() || !entry.is_regular_file() || entry.path().extension()!=".ddpreset") continue;
            auto name=entry.path().stem().string();
            if(g_utf8_validate(name.c_str(),-1,nullptr)) names.push_back(name);
        }
    std::sort(names.begin(),names.end());
    return names;
}

static void validate_options(const PresetOptions& options) {
    if(options.sections<=0 || options.sections>PresetOptions::all)
        throw std::runtime_error("請選取預設集要包含的項目");
    if(!options.group.empty()) preset_path(options.group);
}

void save_preset(const std::string& name,const dd::Edits& src,const PresetOptions& options) {
    validate_options(options);
    if(!src.v3 || !src.modern) throw std::runtime_error("請先升級顯影");
    Session s;
    s.recipe=preset_path(name);
    s.lock=std::make_shared<RecipeLock>(s.recipe);
    if(fs::exists(s.recipe) || fs::is_symlink(s.recipe)) throw std::runtime_error("預設已存在，請換個名稱");
    s.edits=apply_look(src,{});
    if(!write_edits(s,&options)) throw std::runtime_error("無法儲存預設集");
}

dd::Edits load_preset(const std::string& name) {
    auto path=preset_path(name);
    if(fs::is_symlink(path)) throw std::runtime_error("預設路徑無效");
    auto e=read_settings(path);
    if(!e.v3 || !e.modern) throw std::runtime_error("預設版本不相容");
    return e;
}

void delete_preset(const std::string& name,const dd::Edits& expected) {
    auto path=preset_path(name);
    RecipeLock lock(path);
    if(load_preset(name)!=expected) throw std::runtime_error("預設已變更，請重新確認");
    if(fs::is_symlink(path) || !fs::is_regular_file(path) || !fs::remove(path))
        throw std::runtime_error("無法移除預設");
}

// User measurements are local and opt-in. A missing focal length, lens or
// aperture must never be treated as a wildcard in automatic matching.
bool LensProfile::matches(const dd::Camera& c) const {
    return !model.empty() && model==c.model && !lens.empty() && lens==c.lens &&
           focal>0 && aperture>0 && std::abs(focal-c.focal)<.01f && std::abs(aperture-c.aperture)<.01f;
}

void LensProfile::apply(dd::Edits& e) const {
    e.geometry.optics=true; e.geometry.distortion=distortion;
    e.shading=shading; e.ca_red=red; e.ca_blue=blue;
}

namespace {
fs::path lens_dir() {return preset_dir().parent_path()/"lenses";}
void lens_fields(GKeyFile* file,LensProfile& lens,bool reading) {
    auto field=[&](const char* key,float& v,float low,float high) {
        GError* error=nullptr;
        if(reading) v=g_key_file_get_double(file,"lens",key,&error);
        if(error || !(v>=low && v<=high)) {
            g_clear_error(&error);
            throw std::runtime_error("鏡頭校正檔參數無效");
        }
        if(!reading) g_key_file_set_double(file,"lens",key,v);
    };
    auto text=[&](const char* key,std::string& value) {
        if(reading) {
            auto* t=g_key_file_get_string(file,"lens",key,nullptr);
            if(!t) throw std::runtime_error("鏡頭校正檔缺少資料");
            value=t; g_free(t);
        } else g_key_file_set_string(file,"lens",key,value.c_str());
        if(value.size()>256 || !g_utf8_validate(value.c_str(),-1,nullptr))
            throw std::runtime_error("鏡頭名稱無效");
    };
    text("model",lens.model); text("lens",lens.lens);
    field("focal",lens.focal,0,100000); field("aperture",lens.aperture,0,1024);
    field("distortion",lens.distortion,-100,100); field("shading",lens.shading,-100,100);
    field("red",lens.red,-100,100); field("blue",lens.blue,-100,100);
}
}

void save_lens_profile(const std::string& name,const dd::Camera& c,const dd::Edits& e) {
    auto path=lens_dir()/preset_path(name).filename().replace_extension(".ddlens");
    RecipeLock lock(path);
    if(fs::exists(path) || fs::is_symlink(path)) throw std::runtime_error("校正檔已存在，請換個名稱");
    LensProfile lens{name,c.model,c.lens,c.focal,c.aperture,e.geometry.distortion,e.shading,e.ca_red,e.ca_blue};
    KeyFile data(g_key_file_new(),g_key_file_unref);
    lens_fields(data.get(),lens,false);
    gsize size=0;
    auto* bytes=g_key_file_to_data(data.get(),&size,nullptr);
    bool ok=g_file_set_contents_full(path.c_str(),bytes,size,
        GFileSetContentsFlags(G_FILE_SET_CONTENTS_CONSISTENT | G_FILE_SET_CONTENTS_DURABLE),0600,nullptr);
    g_free(bytes);
    if(!ok) throw std::runtime_error("無法儲存鏡頭校正檔");
}

std::vector<LensProfile> lens_profiles() {
    std::vector<LensProfile> result;
    if(!fs::exists(lens_dir())) return result;
    for(const auto& entry:fs::directory_iterator(lens_dir())) {
        if(entry.is_symlink() || !entry.is_regular_file() || entry.path().extension()!=".ddlens" ||
           entry.file_size()>8192) continue;
        KeyFile file(g_key_file_new(),g_key_file_unref);
        if(!g_key_file_load_from_file(file.get(),entry.path().c_str(),G_KEY_FILE_NONE,nullptr)) continue;
        LensProfile lens;
        lens.name=entry.path().stem().string();
        if(!g_utf8_validate(lens.name.c_str(),-1,nullptr)) continue;
        try {lens_fields(file.get(),lens,true);}
        catch(const std::runtime_error&) {continue;}
        result.push_back(std::move(lens));
    }
    std::sort(result.begin(),result.end(),[](auto& a,auto& b){return a.name<b.name;});
    return result;
}
static PresetOptions read_options(const fs::path& path) {
    KeyFile data(g_key_file_new(),g_key_file_unref);
    if(fs::is_symlink(path) || !fs::is_regular_file(path) || fs::file_size(path)>4*1024*1024 ||
       !g_key_file_load_from_file(data.get(),path.c_str(),G_KEY_FILE_NONE,nullptr))
        throw std::runtime_error("無法讀取預設集資訊");
    if(!g_key_file_has_group(data.get(),"preset")) return {};
    g_autofree char* group=g_key_file_get_string(data.get(),"preset","group",nullptr);
    GError* error=nullptr;
    bool favorite=g_key_file_get_boolean(data.get(),"preset","favorite",&error);
    if(!group || error) {
        g_clear_error(&error);
        throw std::runtime_error("無法讀取預設集群組");
    }
    PresetOptions result{group,g_key_file_get_integer(data.get(),"preset","sections",nullptr),favorite};
    validate_options(result);
    return result;
}

PresetOptions preset_options(const std::string& name) {return read_options(preset_path(name));}

void import_preset(const fs::path& file,const std::string& name) {
    if(file.extension()!=".ddpreset") throw std::runtime_error("目前僅支援 .ddpreset 格式");
    auto options=read_options(file);
    save_preset(name,read_settings(file),options);
}
void export_preset(const std::string& name,const fs::path& file) {
    if(file.extension()!=".ddpreset") throw std::runtime_error("副檔名請使用 .ddpreset");
    preset_options(name);
    load_preset(name);
    if(fs::is_symlink(file) || !fs::copy_file(preset_path(name),file,fs::copy_options::none))
        throw std::runtime_error("無法匯出預設集，請使用新檔名");
}

void favorite_preset(const std::string& name,bool favorite) {
    Session s;
    s.recipe=preset_path(name);
    s.lock=std::make_shared<RecipeLock>(s.recipe);
    auto options=preset_options(name);
    options.favorite=favorite;
    s.edits=load_preset(name);
    if(!write_edits(s,&options)) throw std::runtime_error("無法更新最愛");
}

dd::Edits preset_result(const dd::Edits& src,dd::Edits dst,int sections,float amount) {
    using P=PresetOptions;
    if(!std::isfinite(amount) || amount<0 || amount>100) throw std::runtime_error("總量需介於 0 至 100");
    if(!amount) return dst;
    if((sections&P::color) && (int(src.look)>2 || src.film_print) && dst.process<11)
        throw std::runtime_error("底片描述檔需要先升級顯影");
    // Preserve the target's development process, local edits, lens calibration
    // and geometry at every amount, including 100%.
    if(amount==100 && sections==P::all && src.process==dst.process) return apply_look(src,dst);
    float t=amount*.01f;
    auto mix=[&](float& a,float b){ a=std::lerp(a,b,t); };
    for(int i=0;i<15;++i) if(sections&(i<4 || i==8 || i==9?P::light:i<8?P::color:P::detail)) {
        auto f=i<8?controls[i].field:extra_controls[i-8].field;
        mix(dst.*f,src.*f);
    }
    if(sections&P::effects) for(int i=0;i<5;++i) {
        auto f=effect_controls[i].field;
        mix(dst.*f,src.*f);
    }
    for(size_t i=0;i<std::size(detail_tools);++i) {
        auto f=detail_tools[i].field;
        if(f==&dd::Edits::ca_red || f==&dd::Edits::ca_blue) continue;
        if(sections&(i<5?P::detail:P::effects)) mix(dst.*f,src.*f);
    }
    if((sections&P::light) && t>=.5f && dst.process>=10) dst.recover=src.recover;
    if((sections&P::light) && t>=.5f && dst.process>=11) {
        dst.raw_base=src.raw_base;
        dst.camera_match=src.camera_match;
        dst.raw_standard=src.raw_standard;
        dst.highlight_curve=src.highlight_curve;
    }
    if(sections&P::color) {
        if(dst.process>=10 && src.process>=10) {
            if(src.look==dst.look) mix(dst.look_amount,src.look_amount);
            else if(dst.look==dd::Look::neutral || t>=.5f) {
                dst.look=src.look;
                dst.look_amount=src.look_amount*t;
            } else dst.look_amount*=1-t;
        }
        if(t>=.5f) { dst.monochrome=src.monochrome; dst.copy_print(src); }
        for(size_t i=0;i<src.hsl.size();++i) {
            auto& a=dst.hsl[i]; auto b=src.hsl[i];
            mix(a.hue,b.hue); mix(a.saturation,b.saturation); mix(a.luminance,b.luminance);
        }
    }
    if(sections&P::grading) {
        mix(dst.balance,src.balance); mix(dst.blend,src.blend);
        for(size_t i=0;i<src.grades.size();++i) {
            auto& a=dst.grades[i]; auto b=src.grades[i];
            if(t==1 || !a.saturation) a.hue=b.hue;
            else if(b.saturation) a.hue=std::fmod(a.hue+360+t*std::remainder(b.hue-a.hue,360.f),360.f);
            mix(a.saturation,b.saturation); mix(a.luminance,b.luminance);
        }
    }
    if(sections&P::curves) {
        if(src.process>=11 && dst.process>=11) {
            for(size_t i=0;i<src.parametric.size();++i) mix(dst.parametric[i],src.parametric[i]);
            for(size_t i=0;i<src.splits.size();++i) mix(dst.splits[i],src.splits[i]);
        }
        for(size_t i=0;i<src.curves.size();++i)
            for(size_t n=0;n<src.curves[i].size();++n) mix(dst.curves[i][n],src.curves[i][n]);
        for(size_t i=0;i<src.points.size();++i) {
            auto& a=dst.points[i]; auto& b=src.points[i];
            if(a==b) continue;
            if(t==1) { a=b; continue; }
            // Keep the denser set of knots, with the other curve sampled at each knot.
            auto result=a.size()>b.size()?a:b;
            for(auto& p:result) p.y=std::lerp(dd::sample_points(a,p.x),dd::sample_points(b,p.x),t);
            a=std::move(result);
        }
    }
    if(sections&P::hdr) {
        if(t>=.5f) dst.hdr=src.hdr;
        mix(dst.headroom,src.headroom);
    }
    return dst;
}

// Versions share the photo lock and never contain source image data.
static fs::path version_dir(const Session& photo,bool automatic) {
    if(!photo.lock || photo.recipe.empty()) throw std::runtime_error("請先開啟可編輯的相片");
    return photo.recipe.parent_path().parent_path()/"versions"/photo.recipe.stem()/(automatic?"auto":"named");
}
static fs::path version_path(const Session& photo,const EditVersion& v) {
    preset_path(v.name); // Identical, single-component name rules.
    return version_dir(photo,v.automatic)/(v.name+".ddversion");
}
std::vector<EditVersion> edit_versions(const Session& photo) {
    std::vector<EditVersion> result;
    for(bool automatic:{false,true}) {
        auto folder=version_dir(photo,automatic);
        if(!fs::exists(folder)) continue;
        for(auto& entry:fs::directory_iterator(folder)) {
            if(entry.is_symlink() || !entry.is_regular_file() || entry.path().extension()!=".ddversion") continue;
            auto name=entry.path().stem().string();
            if(g_utf8_validate(name.c_str(),-1,nullptr)) result.push_back({name,automatic});
        }
    }
    std::sort(result.begin(),result.end(),[](auto& a,auto& b){
        if(a.automatic!=b.automatic) return !a.automatic;
        return a.automatic?a.name>b.name:a.name<b.name;
    });
    return result;
}
void save_version(const Session& photo,const std::string& name,bool automatic) {
    EditVersion v{name,automatic};
    if(automatic && name.empty()) {
        g_autoptr(GDateTime) now=g_date_time_new_now_local();
        g_autofree char* timestamp=g_date_time_format(now,"%Y-%m-%d %H.%M.%S.%f");
        v.name=timestamp;
    }
    Session snapshot;
    snapshot.recipe=version_path(photo,v);
    snapshot.lock=photo.lock;
    if(fs::exists(snapshot.recipe) || fs::is_symlink(snapshot.recipe)) throw std::runtime_error("已有同名版本");
    if(g_mkdir_with_parents(snapshot.recipe.parent_path().c_str(),0700))
        throw std::runtime_error("無法建立版本目錄");
    snapshot.edits=photo.edits;
    if(!save_edits(snapshot)) throw std::runtime_error("無法建立版本");
}
dd::Edits load_version(const Session& photo,const EditVersion& v) {
    auto path=version_path(photo,v);
    if(fs::is_symlink(path) || !fs::is_regular_file(path)) throw std::runtime_error("版本已不存在");
    return read_settings(path);
}
void rename_version(const Session& photo,const EditVersion& v,const std::string& name) {
    auto from=version_path(photo,v), to=version_path(photo,{name,false});
    if(fs::exists(to) || fs::is_symlink(to)) throw std::runtime_error("已有同名版本");
    if(fs::is_symlink(from) || !fs::is_regular_file(from)) throw std::runtime_error("版本已不存在");
    fs::create_directories(to.parent_path());
    fs::rename(from,to);
}
void delete_version(const Session& photo,const EditVersion& v) {
    auto path=version_path(photo,v);
    if(fs::is_symlink(path) || !fs::is_regular_file(path) || !fs::remove(path))
        throw std::runtime_error("無法刪除版本");
}
