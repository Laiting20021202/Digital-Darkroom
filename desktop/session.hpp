#pragma once

#include "image.hpp"
#include <string>
#include <memory>

struct RecipeLock;

struct Session {
    std::filesystem::path source;
    std::filesystem::path recipe;
    dd::Image original, small, draft;
    dd::Edits edits, baseline;
    bool jpeg = false;
    std::shared_ptr<RecipeLock> lock;
};

struct Control {
    const char* key;
    const char* label;
    float dd::Edits::*field;
};

inline constexpr Control controls[] = {
    {"exposure", "曝光", &dd::Edits::exposure}, {"contrast", "對比", &dd::Edits::contrast},
    {"highlights", "高光", &dd::Edits::highlights}, {"shadows", "陰影", &dd::Edits::shadows},
    {"temperature", "色溫", &dd::Edits::temperature}, {"tint", "色調", &dd::Edits::tint},
    {"vibrance", "自然飽和度", &dd::Edits::vibrance}, {"saturation", "飽和度", &dd::Edits::saturation}
};

Session open_photo(const std::filesystem::path& path, const Session* current=nullptr);
bool save_edits(const Session& photo);
