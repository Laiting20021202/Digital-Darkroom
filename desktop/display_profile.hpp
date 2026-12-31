#pragma once

#include <bit>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

#include <lcms2.h>

// Apply only to the final display copy. Histogram, sampling and export use the original.
struct DisplayProfile {
    void load(const std::filesystem::path& path) {
        namespace fs = std::filesystem;
        if (!fs::is_regular_file(path)) throw std::runtime_error("請選擇本機 ICC 檔案");
        const auto size = fs::file_size(path);
        if (size < 132 || size > 16 * 1024 * 1024)
            throw std::runtime_error("顯示器 ICC 大小無效或超過 16 MiB");
        std::vector<unsigned char> bytes(size);
        std::ifstream stream(path, std::ios::binary);
        if (!stream.read(reinterpret_cast<char*>(bytes.data()), bytes.size()) || stream.peek() != EOF)
            throw std::runtime_error("無法完整讀取 ICC 檔案");
        const auto declared = (std::uint32_t(bytes[0]) << 24) | (bytes[1] << 16) |
                              (bytes[2] << 8) | bytes[3];
        if (declared != size) throw std::runtime_error("ICC 檔頭長度不符");

        using Profile = std::unique_ptr<void, decltype(&cmsCloseProfile)>;
        Profile display(cmsOpenProfileFromMem(bytes.data(), static_cast<cmsUInt32Number>(size)), cmsCloseProfile);
        if (!display || cmsGetDeviceClass(display.get()) != cmsSigDisplayClass ||
            cmsGetColorSpace(display.get()) != cmsSigRgbData ||
            (cmsGetPCS(display.get()) != cmsSigXYZData && cmsGetPCS(display.get()) != cmsSigLabData))
            throw std::runtime_error("請使用 RGB 顯示器 ICC 描述檔");
        Profile srgb(cmsCreate_sRGBProfile(), cmsCloseProfile);
        if (!srgb) throw std::runtime_error("無法建立 sRGB 描述檔");
        // Cairo RGB24 words are native-endian 0x00RRGGBB.
        constexpr auto format = std::endian::native == std::endian::little ? TYPE_BGRA_8 : TYPE_ARGB_8;
        Transform next(cmsCreateTransform(srgb.get(), format, display.get(), format,
                       INTENT_RELATIVE_COLORIMETRIC, cmsFLAGS_COPY_ALPHA), cmsDeleteTransform);
        if (!next) throw std::runtime_error("無法建立顯示器色彩轉換");
        filename = path.filename().string();
        transform = std::move(next);
    }

    void reset() { transform.reset(); filename.clear(); }
    void convert(std::vector<std::uint32_t>& pixels) const {
        if (!transform || pixels.empty()) return;
        if (pixels.size() > UINT32_MAX) throw std::runtime_error("顯示影像過大");
        cmsDoTransform(transform.get(), pixels.data(), pixels.data(), static_cast<cmsUInt32Number>(pixels.size()));
    }
    std::string name() const { return filename; }

private:
    using Transform = std::unique_ptr<void, decltype(&cmsDeleteTransform)>;
    Transform transform{nullptr, cmsDeleteTransform};
    std::string filename;
};
