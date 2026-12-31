#include "image.hpp"

#include <algorithm>
#include <cerrno>
#include <csetjmp>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <system_error>

#include <fcntl.h>
#include <unistd.h>
#include <jpeglib.h>
#include <lcms2.h>
#include <tiffio.h>

namespace dd {
namespace {
using File = std::unique_ptr<FILE, decltype(&std::fclose)>;
using Profile = std::unique_ptr<void, decltype(&cmsCloseProfile)>;
using Transform = std::unique_ptr<void, decltype(&cmsDeleteTransform)>;

[[noreturn]] void io_error(const char* message) {
    throw std::system_error(errno, std::generic_category(), message);
}

// Keep each libjpeg jump inside one C call, never across C++ resources.
struct JpegError {
    jpeg_error_mgr base{};
    std::jmp_buf jump;
    char text[JMSG_LENGTH_MAX]{};

    JpegError() {
        jpeg_std_error(&base);
        base.error_exit = [](j_common_ptr info) {
            auto* self = reinterpret_cast<JpegError*>(info->err);
            info->err->format_message(info, self->text);
            std::longjmp(self->jump, 1);
        };
        base.emit_message = [](j_common_ptr info, int level) {
            if (level < 0) info->err->error_exit(info); // includes premature EOF
        };
    }

    template<class Fn> void call(Fn fn) {
        if (setjmp(jump)) throw std::runtime_error(std::string("JPEG：") + text);
        fn();
    }
};

template<class T>
struct Jpeg {
    T info{};
    JpegError error;
    Jpeg() { info.err = &error.base; }
    ~Jpeg() { jpeg_destroy(reinterpret_cast<j_common_ptr>(&info)); }
};

Profile srgb() {
    Profile result(cmsCreate_sRGBProfile(), cmsCloseProfile);
    if (!result) throw std::runtime_error("無法建立 sRGB 描述檔");
    return result;
}

std::vector<unsigned char> srgb_bytes() {
    auto profile = srgb();
    cmsUInt32Number size = 0;
    if (!cmsSaveProfileToMem(profile.get(), nullptr, &size) || !size)
        throw std::runtime_error("無法取得 sRGB 描述檔大小");
    std::vector<unsigned char> data(size);
    if (!cmsSaveProfileToMem(profile.get(), data.data(), &size))
        throw std::runtime_error("無法儲存 sRGB 描述檔");
    return data;
}

Transform to_linear(cmsHPROFILE input, bool gray) {
    const cmsCIExyY white{0.3127, 0.3290, 1};
    const cmsCIExyYTRIPLE primaries{{0.64, 0.33, 1}, {0.30, 0.60, 1}, {0.15, 0.06, 1}};
    std::unique_ptr<cmsToneCurve, decltype(&cmsFreeToneCurve)> linear(
        cmsBuildGamma(nullptr, 1.0), cmsFreeToneCurve);
    if (!linear) throw std::runtime_error("無法建立線性色彩曲線");
    cmsToneCurve* curves[]{linear.get(), linear.get(), linear.get()};
    Profile output(cmsCreateRGBProfile(&white, &primaries, curves), cmsCloseProfile);
    if (!output) throw std::runtime_error("無法建立線性 sRGB 描述檔");
    Transform transform(cmsCreateTransform(input, gray ? TYPE_GRAY_8 : TYPE_RGB_8,
        output.get(), TYPE_RGB_FLT, INTENT_RELATIVE_COLORIMETRIC, 0), cmsDeleteTransform);
    if (!transform) throw std::runtime_error("JPEG 的 ICC 色彩空間不受支援");
    return transform;
}

// Only read the inline SHORT orientation in IFD0. Never follow thumbnail offsets.
int orientation(jpeg_saved_marker_ptr marker) {
    for (auto* m = marker; m; m = m->next) {
        if (m->marker != JPEG_APP0 + 1 || m->data_length < 14 ||
            std::memcmp(m->data, "Exif\0\0", 6)) continue;
        const auto* t = m->data + 6;
        const std::size_t size = m->data_length - 6;
        const bool le = t[0] == 'I' && t[1] == 'I';
        if (!le && !(t[0] == 'M' && t[1] == 'M')) continue;
        auto word = [&](std::size_t i) -> std::uint32_t {
            return le ? (t[i] | t[i + 1] << 8) : (t[i] << 8 | t[i + 1]);
        };
        if (word(2) != 42) continue;
        std::size_t offset = le ? (word(4) | word(6) << 16) : (word(4) << 16 | word(6));
        if (offset < 8 || offset > size - 2) continue;
        auto count = word(offset);
        offset += 2;
        for (unsigned i = 0; i < count && offset + 12 <= size; ++i, offset += 12) {
            if (word(offset) != 0x0112 || word(offset + 2) != 3 ||
                word(offset + 4) != (le ? 1u : 0u) || word(offset + 6) != (le ? 0u : 1u)) continue;
            int value = word(offset + 8);
            if (value >= 1 && value <= 8) return value;
        }
    }
    return 1;
}

void write_jpeg(FILE* file, const Image& image, const Edits& edits,
                const std::vector<unsigned char>& profile) {
    const auto size = output_size(image, edits.geometry);
    Jpeg<jpeg_compress_struct> enc;
    auto& c = enc.info;
    enc.error.call([&] { jpeg_create_compress(&c); });
    enc.error.call([&] { jpeg_stdio_dest(&c, file); });
    c.image_width = size.width;
    c.image_height = size.height;
    c.input_components = 3;
    c.in_color_space = JCS_RGB;
    enc.error.call([&] { jpeg_set_defaults(&c); });
    enc.error.call([&] { jpeg_set_quality(&c, 95, TRUE); });
    c.comp_info[0].h_samp_factor = c.comp_info[0].v_samp_factor = 1;
    enc.error.call([&] { jpeg_start_compress(&c, TRUE); });
    enc.error.call([&] { jpeg_write_icc_profile(&c, profile.data(), static_cast<unsigned>(profile.size())); });
    std::vector<std::uint16_t> row(size.width * 3u);
    std::vector<JSAMPLE> bytes(row.size());
    JSAMPROW pixels = bytes.data();
    for (int y = 0; y < size.height; ++y) {
        render_row(image, edits, y, row.data());
        std::transform(row.begin(), row.end(), bytes.begin(), [](auto v) { return (v + 128) / 257; });
        enc.error.call([&] { jpeg_write_scanlines(&c, &pixels, 1); });
    }
    enc.error.call([&] { jpeg_finish_compress(&c); });
}

void write_tiff(int fd, const Image& image, const Edits& edits,
                const std::vector<unsigned char>& profile) {
    const auto size = output_size(image, edits.geometry);
    // TIFFCleanup releases the encoder but leaves the descriptor with the caller.
    std::unique_ptr<TIFF, decltype(&TIFFCleanup)> t(TIFFFdOpen(fd, "export", "w"), TIFFCleanup);
    if (!t) throw std::runtime_error("無法建立 TIFF");
    auto set = [&](auto tag, auto... value) {
        if (!TIFFSetField(t.get(), tag, value...)) throw std::runtime_error("TIFF 標籤寫入失敗");
    };
    set(TIFFTAG_IMAGEWIDTH, static_cast<std::uint32_t>(size.width));
    set(TIFFTAG_IMAGELENGTH, static_cast<std::uint32_t>(size.height));
    set(TIFFTAG_BITSPERSAMPLE, 16);
    set(TIFFTAG_SAMPLESPERPIXEL, 3);
    set(TIFFTAG_PHOTOMETRIC, PHOTOMETRIC_RGB);
    set(TIFFTAG_PLANARCONFIG, PLANARCONFIG_CONTIG);
    set(TIFFTAG_ROWSPERSTRIP, TIFFDefaultStripSize(t.get(), 0));
    set(TIFFTAG_ICCPROFILE, static_cast<std::uint32_t>(profile.size()), profile.data());
    std::vector<std::uint16_t> row(size.width * 3u);
    for (int y = 0; y < size.height; ++y) {
        render_row(image, edits, y, row.data());
        if (TIFFWriteScanline(t.get(), row.data(), y) < 0)
            throw std::runtime_error("TIFF 像素寫入失敗");
    }
    if (!TIFFWriteDirectory(t.get()) || !TIFFFlush(t.get()))
        throw std::runtime_error("TIFF 檔案寫入失敗");
}
} // namespace

Image load_jpeg(const std::filesystem::path& path) {
    File file(std::fopen(path.c_str(), "rb"), std::fclose);
    if (!file) io_error("無法讀取 JPEG");
    Jpeg<jpeg_decompress_struct> dec;
    auto& c = dec.info;
    dec.error.call([&] { jpeg_create_decompress(&c); });
    dec.error.call([&] { jpeg_stdio_src(&c, file.get()); });
    dec.error.call([&] { jpeg_save_markers(&c, JPEG_APP0 + 1, 65535); });
    dec.error.call([&] { jpeg_save_markers(&c, JPEG_APP0 + 2, 65535); });
    dec.error.call([&] { jpeg_read_header(&c, TRUE); });
    const int w = c.image_width, h = c.image_height;
    if (w <= 0 || h <= 0 || std::uint64_t(w) * h > 120'000'000)
        throw std::runtime_error("JPEG 尺寸無效或超過 120 MP");
    if (c.jpeg_color_space == JCS_CMYK || c.jpeg_color_space == JCS_YCCK)
        throw std::runtime_error("尚不支援 CMYK JPEG");
    const int rotation = orientation(c.marker_list);
    JOCTET* icc = nullptr;
    unsigned length = 0;
    dec.error.call([&] { jpeg_read_icc_profile(&c, &icc, &length); });
    std::unique_ptr<JOCTET, decltype(&std::free)> data(icc, std::free);
    auto input = icc ? Profile(cmsOpenProfileFromMem(icc, length), cmsCloseProfile) : srgb();
    if (!input) throw std::runtime_error("JPEG 的 ICC 描述檔無效");
    const bool gray = c.jpeg_color_space == JCS_GRAYSCALE && cmsGetColorSpace(input.get()) == cmsSigGrayData;
    auto transform = to_linear(input.get(), gray);
    c.out_color_space = gray ? JCS_GRAYSCALE : JCS_RGB;
    dec.error.call([&] { jpeg_start_decompress(&c); });
    Image image{w, h, {}};
    if (rotation >= 5) std::swap(image.width, image.height);
    image.rgb.resize(std::size_t(w) * h * 3);
    std::vector<JSAMPLE> bytes(w * c.output_components);
    std::vector<float> row(w * 3);
    JSAMPROW pixels = bytes.data();
    for (int y = 0; y < h; ++y) {
        dec.error.call([&] { jpeg_read_scanlines(&c, &pixels, 1); });
        cmsDoTransform(transform.get(), bytes.data(), row.data(), w);
        for (int x = 0; x < w; ++x) {
            int dx = (rotation == 2 || rotation == 3 || rotation == 7 || rotation == 8) ? w - 1 - x : x;
            int dy = (rotation == 3 || rotation == 4 || rotation == 6 || rotation == 7) ? h - 1 - y : y;
            if (rotation >= 5) std::swap(dx, dy);
            std::copy_n(row.data() + x * 3, 3, image.rgb.data() + (dy * image.width + dx) * 3);
        }
    }
    dec.error.call([&] { jpeg_finish_decompress(&c); });
    return image;
}

void export_image(const Image& image, const Edits& edits,
                  const std::filesystem::path& path, Format format) {
    if (image.width <= 0 || image.height <= 0 ||
        (!image.raw && std::uint64_t(image.width) * image.height * 3 != image.rgb.size()))
        throw std::runtime_error("影像資料不完整");
    if (std::filesystem::exists(path)) throw std::runtime_error("檔案已存在，請另選檔名");
    const auto profile = srgb_bytes();
    auto temp = (path.parent_path() / ".dd-export-XXXXXX").string();
    const int fd = mkstemp(temp.data());
    if (fd < 0) io_error("無法建立暫存檔");
    struct Cleanup {
        const char* name;
        ~Cleanup() { unlink(name); }
    } cleanup{temp.c_str()};
    File file(fdopen(fd, "wb"), std::fclose);
    if (!file) {
        close(fd);
        io_error("無法開啟暫存檔");
    }
    if (format == Format::jpeg) write_jpeg(file.get(), image, edits, profile);
    else write_tiff(fd, image, edits, profile);
    if (std::fflush(file.get()) || fsync(fd) || std::fclose(file.release()))
        io_error("無法完整儲存檔案");
    // Enforce no-replace at publication time, including concurrent exports and dangling links.
#if defined(__linux__)
    if (renameat2(AT_FDCWD, temp.c_str(), AT_FDCWD, path.c_str(), RENAME_NOREPLACE))
#elif defined(__APPLE__)
    if (renamex_np(temp.c_str(), path.c_str(), RENAME_EXCL))
#else
    if (link(temp.c_str(), path.c_str()))
#endif
        io_error("無法建立輸出檔案");
}
} // namespace dd
