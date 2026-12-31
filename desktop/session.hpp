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
void prepare_preview(Session& photo, bool v3);
void prepare_preview(Session& photo, const dd::Edits& edits);
Session open_photo(const std::filesystem::path& path, const Session* current=nullptr);
bool save_edits(const Session& photo);
bool save_camera_default(const Session&);

std::vector<std::string> preset_names();
void save_preset(const std::string& name,const dd::Edits& src);
dd::Edits load_preset(const std::string& name);
void delete_preset(const std::string& name,const dd::Edits& expected);

inline dd::Edits apply_look(dd::Edits src,const dd::Edits& dst) {
    src.geometry=dst.geometry;
    src.locals=dst.locals;
    src.defringe=dst.defringe;
    src.shading=dst.shading;
    return src;
}
