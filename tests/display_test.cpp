#include "display_profile.hpp"

#include <chrono>
#include <cmath>

namespace fs = std::filesystem;

static void check(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

int main() {
    const auto id = std::chrono::steady_clock::now().time_since_epoch().count();
    const auto dir = fs::temp_directory_path() / ("dd-display-" + std::to_string(id));
    check(fs::create_directory(dir), "create temporary directory");
    const auto path = dir / "linear.icc";
    const cmsCIExyY white{.3127, .3290, 1};
    const cmsCIExyYTRIPLE primaries{{.64,.33,1}, {.30,.60,1}, {.15,.06,1}};
    auto* curve = cmsBuildGamma(nullptr, 1.);
    check(curve, "create curve");
    cmsToneCurve* channels[]{curve, curve, curve};
    auto* profile = cmsCreateRGBProfile(&white, &primaries, channels);
    check(profile && cmsSaveProfileToFile(profile, path.c_str()), "create RGB display ICC");
    cmsSetDeviceClass(profile, cmsSigInputClass);
    check(cmsSaveProfileToFile(profile, (dir / "input.icc").c_str()), "create scanner ICC");
    cmsCloseProfile(profile);
    profile = cmsCreateGrayProfile(cmsD50_xyY(), curve);
    check(profile && cmsSaveProfileToFile(profile, (dir / "gray.icc").c_str()), "create gray ICC");
    cmsCloseProfile(profile);
    cmsFreeToneCurve(curve);

    DisplayProfile display;
    std::vector<std::uint32_t> source;
    for (unsigned i = 0; i < 256; ++i) source.push_back((i << 16) | ((255-i) << 8) | (i / 2));
    auto pixels = source;
    display.convert(pixels);
    check(pixels == source && display.name().empty(), "default must be bypassed");
    display.load(path);
    display.convert(pixels);
    check(pixels != source && display.name() == "linear.icc", "profile not applied");
    for (unsigned i = 0; i < pixels.size(); ++i) {
        check((pixels[i] >> 24) == 0, "padding changed");
        for (unsigned shift : {0, 8, 16}) {
            const double v = ((source[i] >> shift) & 255) / 255.;
            const double linear = v <= .04045 ? v / 12.92 : std::pow((v + .055) / 1.055, 2.4);
            check(std::abs(double((pixels[i] >> shift) & 255) - 255 * linear) <= 1.0, "incorrect transfer");
        }
    }

    std::ofstream(dir / "bad.icc") << "bad";
    std::ofstream(dir / "large.icc").put('x');
    fs::resize_file(dir / "large.icc", 16 * 1024 * 1024 + 1);
    fs::resize_file(path, 160);
    for (auto bad : {"bad.icc","large.icc","gray.icc","input.icc","linear.icc","missing.icc"}) {
        bool failed = false;
        try { display.load(dir / bad); } catch (const std::runtime_error&) { failed = true; }
        auto retry = source;
        display.convert(retry);
        check(failed && display.name() == "linear.icc" && retry == pixels, "bad ICC replaced active transform");
    }
    display.reset();
    pixels = source;
    display.convert(pixels);
    check(pixels == source && display.name().empty(), "reset must be bypassed");
    fs::remove_all(dir);
}
