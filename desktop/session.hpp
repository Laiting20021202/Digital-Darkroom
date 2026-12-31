#pragma once

#include "image.hpp"
#include <string>
#include <memory>

struct RecipeLock;

struct Session {
    std::filesystem::path source;
    std::filesystem::path recipe;
    dd::Image original, small;
    dd::Edits edits, baseline;
    bool jpeg=false, legacy=false;
    std::shared_ptr<RecipeLock> lock;
};

struct Control {
    const char* key;
    const char* label;
    float dd::Edits::*field;
};

inline constexpr Control controls[] = {
    {"exposure", "曝光度", &dd::Edits::exposure}, {"contrast", "對比", &dd::Edits::contrast},
    {"highlights", "亮部", &dd::Edits::highlights}, {"shadows", "陰影", &dd::Edits::shadows},
    {"temperature", "色溫", &dd::Edits::temperature}, {"tint", "色調", &dd::Edits::tint},
    {"vibrance", "自然飽和度", &dd::Edits::vibrance}, {"saturation", "飽和度", &dd::Edits::saturation}
};

inline constexpr Control extra_controls[] = {
    {"whites","白色",&dd::Edits::whites}, {"blacks","黑色",&dd::Edits::blacks},
    {"denoise","雜訊減少",&dd::Edits::denoise}, {"color_noise","色彩雜訊減少",&dd::Edits::color_noise},
    {"sharpening","銳化",&dd::Edits::sharpening}, {"radius","半徑",&dd::Edits::radius},
    {"masking","遮色片",&dd::Edits::masking}
};
inline constexpr Control effect_controls[]{
    {"texture","紋理",&dd::Edits::texture}, {"clarity","清晰度",&dd::Edits::clarity},
    {"dehaze","去朦朧",&dd::Edits::dehaze}, {"vignette","暈映",&dd::Edits::vignette},
    {"grain","顆粒",&dd::Edits::grain}, {"defringe","移除紫綠邊",&dd::Edits::defringe},
    {"shading","鏡頭邊緣亮度",&dd::Edits::shading}
};
inline int effect_min(int i) { return i==4 || i==5 ? 0 : -100; }
struct ToolControl {
    const char *key,*label;
    float dd::Edits::*field;
    float low=0,high=100;
};
inline constexpr ToolControl detail_tools[]{
    {"sharpen_detail","銳化細節",&dd::Edits::sharpen_detail},
    {"luma_detail","明度細節",&dd::Edits::luma_detail},
    {"luma_contrast","明度對比",&dd::Edits::luma_contrast},
    {"color_detail","色彩細節",&dd::Edits::color_detail},
    {"color_smooth","色彩平滑度",&dd::Edits::color_smooth},
    {"vig_mid","暈映中點",&dd::Edits::vig_mid},
    {"vig_round","圓度",&dd::Edits::vig_round,-100},
    {"vig_feather","羽化",&dd::Edits::vig_feather},
    {"vig_protect","亮部保護",&dd::Edits::vig_protect},
    {"grain_size","顆粒大小",&dd::Edits::grain_size},
    {"grain_rough","粗糙度",&dd::Edits::grain_rough},
    {"glow","光暈總量",&dd::Edits::glow},
    {"glow_threshold","亮度門檻",&dd::Edits::glow_threshold},
    {"glow_radius","擴散範圍",&dd::Edits::glow_radius},
    {"glow_warmth","暖度",&dd::Edits::glow_warmth,-100},
    {"glow_direction","方向性",&dd::Edits::glow_direction,-100},
    {"ca_red","紅色通道位移",&dd::Edits::ca_red,-100},
    {"ca_blue","藍色通道位移",&dd::Edits::ca_blue,-100}
};
struct LensProfile {
    std::string name, model, lens;
    float focal=0,aperture=0,distortion=0,shading=0,red=0,blue=0;
    bool matches(const dd::Camera& camera) const;
    void apply(dd::Edits& e) const;
};
void save_lens_profile(const std::string& name,const dd::Camera& camera,const dd::Edits& e);
std::vector<LensProfile> lens_profiles();

void prepare_preview(Session& photo, bool v3);
void prepare_preview(Session& photo, const dd::Edits& edits);
Session open_photo(const std::filesystem::path& path, const Session* current=nullptr);
bool save_edits(const Session& photo);
bool save_camera_default(const Session&);

std::string file_identity(const std::filesystem::path& path,bool* jpeg=nullptr);
struct EditVersion {
    std::string name;
    bool automatic=false;
    bool operator==(const EditVersion&) const=default;
};
std::vector<EditVersion> edit_versions(const Session& photo);
void save_version(const Session& photo,const std::string& name,bool automatic=false);
dd::Edits load_version(const Session& photo,const EditVersion& version);
void rename_version(const Session& photo,const EditVersion& version,const std::string& name);
void delete_version(const Session& photo,const EditVersion& version);

struct PresetOptions {
    enum Section {light=1,color=2,curves=4,grading=8,detail=16,effects=32,hdr=64,all=127};
    std::string group;
    int sections=all;
    bool favorite=false;
    bool operator==(const PresetOptions&) const=default;
};
PresetOptions preset_options(const std::string& name);
void import_preset(const std::filesystem::path& file,const std::string& name);
void export_preset(const std::string& name,const std::filesystem::path& file);
void favorite_preset(const std::string& name,bool favorite);
dd::Edits preset_result(const dd::Edits& src,dd::Edits dst,int sections,float amount);
std::vector<std::string> preset_names();
void save_preset(const std::string& name,const dd::Edits& src,const PresetOptions& options={});
dd::Edits load_preset(const std::string& name);
void delete_preset(const std::string& name,const dd::Edits& expected);

inline dd::Edits apply_look(dd::Edits src,const dd::Edits& dst) {
    src.geometry=dst.geometry;
    src.locals=dst.locals;
    src.defringe=dst.defringe;
    src.shading=dst.shading;
    src.ca_red=dst.ca_red;
    src.ca_blue=dst.ca_blue;
    return src;
}
