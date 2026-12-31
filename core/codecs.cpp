#include "image.hpp"
#include "metadata.hpp"
#include "tone.hpp"

#include <algorithm>
#include <cerrno>
#include <cmath>
#include <type_traits>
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

// All three spaces have D65 media white. Display P3 shares the sRGB transfer
// function. Adobe RGB (1998) uses the exact 563/256 exponent.
Profile make_profile(Space space, bool linear) {
    if (space == Space::srgb && !linear) return srgb();
    const cmsCIExyY white{0.3127, 0.3290, 1};
    cmsCIExyYTRIPLE primaries{{0.64, 0.33, 1}, {0.30, 0.60, 1}, {0.15, 0.06, 1}};
    const char* name = "sRGB";
    if (space == Space::p3) {
        primaries.Red = {0.68, 0.32, 1};
        primaries.Green = {0.265, 0.69, 1};
        name = "Display P3";
    } else if (space == Space::adobe) {
        primaries.Green = {0.21, 0.71, 1};
        name = "Adobe RGB (1998) compatible";
    } else if (space != Space::srgb) {
        throw std::runtime_error("不支援此輸出色彩空間");
    }
    std::unique_ptr<cmsToneCurve, decltype(&cmsFreeToneCurve)> curve(nullptr, cmsFreeToneCurve);
    if (!linear && space == Space::p3) {
        auto ref = srgb();
        auto* trc = static_cast<cmsToneCurve*>(cmsReadTag(ref.get(), cmsSigRedTRCTag));
        if (trc) curve.reset(cmsDupToneCurve(trc));
    } else {
        curve.reset(cmsBuildGamma(nullptr, linear ? 1.0 : 563.0 / 256.0));
    }
    if (!curve) throw std::runtime_error("無法建立色彩曲線");
    cmsToneCurve* curves[]{curve.get(), curve.get(), curve.get()};
    Profile profile(cmsCreateRGBProfile(&white, &primaries, curves), cmsCloseProfile);
    std::unique_ptr<cmsMLU, decltype(&cmsMLUfree)> description(cmsMLUalloc(nullptr, 1), cmsMLUfree);
    auto label = std::string(linear ? "Linear " : "") + name;
    if (!profile || !description || !cmsMLUsetASCII(description.get(), "en", "US", label.c_str()) ||
        !cmsWriteTag(profile.get(), cmsSigProfileDescriptionTag, description.get()))
        throw std::runtime_error("無法建立輸出色彩描述檔");
    return profile;
}

std::vector<unsigned char> profile_bytes(cmsHPROFILE profile) {
    cmsUInt32Number size = 0;
    if (!cmsSaveProfileToMem(profile, nullptr, &size) || !size)
        throw std::runtime_error("無法取得色彩描述檔大小");
    std::vector<unsigned char> data(size);
    if (!cmsSaveProfileToMem(profile, data.data(), &size))
        throw std::runtime_error("無法儲存色彩描述檔");
    return data;
}

Transform to_linear(cmsHPROFILE input, bool gray,bool wide) {
    auto output = make_profile(Space::srgb, true);
    auto format=wide ? (gray ? TYPE_GRAY_FLT:TYPE_RGB_FLT) : (gray ? TYPE_GRAY_8:TYPE_RGB_8);
    Transform transform(cmsCreateTransform(input,format,
        output.get(), TYPE_RGB_FLT, INTENT_RELATIVE_COLORIMETRIC, wide ? cmsFLAGS_NOOPTIMIZE:0), cmsDeleteTransform);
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

// The output cell covers [i*src/dst, (i+1)*src/dst). Intersect it with
// source pixels in integer units, so odd sizes include both boundaries.
template<class Fn>
void box(int i, int src, int dst, Fn consume) {
    const auto a = std::int64_t(i) * src, b = a + src;
    for (auto j = a / dst; j * dst < b; ++j) {
        auto coverage = std::min(b, (j + 1) * dst) - std::max(a, j * dst);
        consume(int(j), double(coverage) / src);
    }
}

double inverse_srgb(std::uint16_t sample) {
    static const auto lut = [] {
        std::array<float, 65536> table{};
        for (std::size_t i = 0; i < table.size(); ++i) {
            double s = i / 65535.;
            table[i] = float(s <= .04045 ? s / 12.92 : std::pow((s + .055) / 1.055, 2.4));
        }
        return table;
    }();
    return lut[sample];
}

std::uint16_t encode_srgb(double v) {
    double s = v <= .0031308 ? 12.92*v : 1.055*std::pow(v, 1./2.4) - .055;
    return std::uint16_t(std::clamp(s, 0., 1.) * 65535 + .5);
}

struct Export {
    const Image& image;
    const Edits& edits;
    const ExportOptions& options;
    Size source, size;
    std::vector<unsigned char> profile;
    Transform transform{nullptr, cmsDeleteTransform};
    Metadata fields;
    WatermarkOverlay overlay;

    Export(const Image& image, const Edits& edits, const ExportOptions& options)
        : image(image), edits(edits), options(options), source(output_size(image, edits.geometry)), size(source) {
        if (options.quality < 1 || options.quality > 100 || options.max_edge < 0 || options.max_edge > 65535)
            throw std::runtime_error("JPEG 品質應為 1–100，最長邊應為 0–65535");
        const bool linear = options.format == Format::tiff32;
        if (!linear && options.format != Format::jpeg && options.format != Format::tiff16)
            throw std::runtime_error("不支援此輸出格式");
        const int longest = std::max(source.width, source.height);
        if (options.max_edge && options.max_edge < longest) {
            auto scale = [&](int n) {
                return std::max(1, int((std::int64_t(n) * options.max_edge + longest / 2) / longest));
            };
            size = {scale(source.width), scale(source.height)};
        }
        if(options.sharpen<0 || options.sharpen>3) throw std::runtime_error("輸出銳利化強度無效");
        fields=metadata::selected(image,options);
        overlay=watermark_overlay(size.width,size.height,options.watermark);
        auto dest = make_profile(options.space, linear);
        profile = profile_bytes(dest.get());
        if (options.space != Space::srgb) {
            const bool floating=linear || edits.process>=11;
            auto input = make_profile(Space::srgb, floating);
            if(floating && !linear) dest=make_profile(options.space,true);
            auto format = floating ? TYPE_RGB_FLT : TYPE_RGB_16;
            transform.reset(cmsCreateTransform(input.get(), format, dest.get(), format,
                INTENT_RELATIVE_COLORIMETRIC, cmsFLAGS_NOOPTIMIZE));
            if (!transform) throw std::runtime_error("無法建立輸出色域轉換");
        }
    }

    template<class T, class Emit>
    void rows(Emit emit) const {
        constexpr bool hdr = std::is_same_v<T, float>;
        if(edits.process>=11) {
            // Convert only after linear-light resizing. A valid P3 red can
            // have a negative green and over-white red in the sRGB basis.
            std::vector<T> encoded(size.width*3u);
            float ceiling=hdr ? std::exp2(edits.headroom):1.f;
            auto render=[&](int y,float* p) {render_float_row(image,edits,y,p,hdr);};
            auto write=[&](int y,float* pixels) {
                if(transform) cmsDoTransform(transform.get(),pixels,pixels,size.width);
                for(int i=0;i<size.width*3;i+=3) {
                    auto c=tone::destination({pixels[i],pixels[i+1],pixels[i+2]},options.space,ceiling);
                    auto convert=[&](float v)->T {
                        if constexpr(hdr) return v;
                        if(options.space==Space::adobe)
                            return std::uint16_t(std::pow(tone::unit(v),256./563.)*65535+.5);
                        return encode_srgb(v);
                    };
                    encoded[i]=convert(c.r); encoded[i+1]=convert(c.g); encoded[i+2]=convert(c.b);
                }
                emit(y,encoded.data());
            };
            return finish<float>(render,write);
        }
        auto render = [&](int y,T* p) {
            if constexpr (hdr) render_hdr_row(image, edits, y, p);
            else render_row(image, edits, y, p);
        };
        auto write = [&](int y, T* pixels) {
            if (transform) cmsDoTransform(transform.get(), pixels, pixels, size.width);
            emit(y, pixels);
        };
        finish<T>(render,write);
    }

    // Four-neighbour output sharpening uses only three retained scanlines.
    // Blend the watermark after sharpening, in linear light, before ICC.
    template<class T,class Render,class Write>
    void finish(Render render,Write write) const {
        if(!options.sharpen && overlay.rgba.empty()) return resize<T>(render,write);
        constexpr bool linear=std::is_same_v<T,float>;
        auto decode=[](T v)->float {
            if constexpr(linear) return v;
            else return inverse_srgb(v);
        };
        auto encode=[](float v)->T {
            if constexpr(linear) return v;
            else return encode_srgb(v);
        };
        std::vector<T> previous,current,adjusted(3*size.width);
        auto row=[&](int y,const T* top,const T* p,const T* bottom) {
            for(int x=0;x<size.width;++x) {
                auto* dst=adjusted.data()+3*x;
                const std::uint8_t* ink=nullptr;
                if(x>=overlay.x && x<overlay.x+overlay.width && y>=overlay.y && y<overlay.y+overlay.height)
                    ink=&overlay.rgba[4*((y-overlay.y)*overlay.width+x-overlay.x)];
                for(int k=0;k<3;++k) {
                    int i=3*x+k;
                    float v=decode(p[i]);
                    if(options.sharpen) {
                        float mean=.25f*(decode(top[i])+decode(bottom[i])+decode(p[x?i-3:i])+
                            decode(p[x+1<size.width?i+3:i]));
                        float delta=v-mean;
                        v+=.23f*options.sharpen*delta/(1+std::abs(delta)*5);
                    }
                    if(ink) v=std::lerp(v,float(inverse_srgb(257*ink[k])),ink[3]/255.f);
                    dst[k]=encode(v);
                }
            }
            write(y,adjusted.data());
        };
        resize<T>(render,[&](int y,T* next) {
            if(!options.sharpen) {row(y,next,next,next);return;}
            if(y) row(y-1,y>1?previous.data():current.data(),current.data(),next);
            previous.swap(current);
            current.assign(next,next+size.width*3);
        });
        if(options.sharpen) row(size.height-1,previous.empty()?current.data():previous.data(),current.data(),current.data());
    }

    template<class T,class Render,class Write>
    void resize(Render render,Write write) const {
        constexpr bool linear=std::is_same_v<T,float>;
        std::vector<T> row(source.width * 3u);
        if (size.width == source.width && size.height == source.height) {
            for (int y = 0; y < size.height; ++y) {
                render(y,row.data());
                write(y, row.data());
            }
            return;
        }

        // Average in linear light. Cache one horizontally reduced row when
        // a source row straddles two output rows, rendering each source row once.
        std::vector<double> line(size.width * 3u), sum(line.size());
        std::vector<T> result(line.size());
        int last = -1;
        for (int y = 0; y < size.height; ++y) {
            std::fill(sum.begin(), sum.end(), 0.);
            box(y, source.height, size.height, [&](int sy, double wy) {
                if (sy != last) {
                    render(sy,row.data());
                    std::fill(line.begin(), line.end(), 0.);
                    for (int x = 0; x < size.width; ++x) {
                        box(x, source.width, size.width, [&](int sx, double wx) {
                            for (int k = 0; k < 3; ++k) {
                                auto v = row[3*sx+k];
                                if constexpr (linear) line[3*x+k] += wx * v;
                                else line[3*x+k] += wx * inverse_srgb(v);
                            }
                        });
                    }
                    last = sy;
                }
                for (std::size_t i = 0; i < sum.size(); ++i) sum[i] += wy * line[i];
            });
            for (std::size_t i = 0; i < sum.size(); ++i) {
                if constexpr (linear) result[i] = float(sum[i]);
                else result[i] = encode_srgb(sum[i]);
            }
            write(y, result.data());
        }
    }
};

void write_jpeg(FILE* file, const Export& job) {
    const auto& profile = job.profile;
    const auto size = job.size;
    Jpeg<jpeg_compress_struct> enc;
    auto& c = enc.info;
    enc.error.call([&] { jpeg_create_compress(&c); });
    enc.error.call([&] { jpeg_stdio_dest(&c, file); });
    c.image_width = size.width;
    c.image_height = size.height;
    c.input_components = 3;
    c.in_color_space = JCS_RGB;
    enc.error.call([&] { jpeg_set_defaults(&c); });
    enc.error.call([&] { jpeg_set_quality(&c, job.options.quality, TRUE); });
    c.comp_info[0].h_samp_factor = c.comp_info[0].v_samp_factor = 1;
    enc.error.call([&] { jpeg_start_compress(&c, TRUE); });
    auto metadata_bytes=metadata::exif(job.fields);
    if(!metadata_bytes.empty()) enc.error.call([&] {
        jpeg_write_marker(&c,JPEG_APP0+1,metadata_bytes.data(),unsigned(metadata_bytes.size()));
    });
    enc.error.call([&] { jpeg_write_icc_profile(&c, profile.data(), static_cast<unsigned>(profile.size())); });
    std::vector<JSAMPLE> bytes(size.width * 3u);
    JSAMPROW pixels = bytes.data();
    job.rows<std::uint16_t>([&](int, const std::uint16_t* row) {
        std::transform(row, row + bytes.size(), bytes.begin(), [](auto v) { return (v + 128) / 257; });
        enc.error.call([&] { jpeg_write_scanlines(&c, &pixels, 1); });
    });
    enc.error.call([&] { jpeg_finish_compress(&c); });
}

void write_tiff(int fd, const Export& job) {
    const auto& profile = job.profile;
    const auto size = job.size;
    const bool hdr = job.options.format == Format::tiff32;
    // TIFFCleanup releases the encoder but leaves the descriptor with the caller.
    std::unique_ptr<TIFF, decltype(&TIFFCleanup)> t(TIFFFdOpen(fd, "export", "w"), TIFFCleanup);
    if (!t) throw std::runtime_error("無法建立 TIFF");
    metadata::write_tiff(t.get(),job.fields);
    auto set = [&](auto tag, auto... value) {
        if (!TIFFSetField(t.get(), tag, value...)) throw std::runtime_error("TIFF 標籤寫入失敗");
    };
    set(TIFFTAG_IMAGEWIDTH, static_cast<std::uint32_t>(size.width));
    set(TIFFTAG_IMAGELENGTH, static_cast<std::uint32_t>(size.height));
    set(TIFFTAG_BITSPERSAMPLE, hdr ? 32 : 16);
    set(TIFFTAG_SAMPLEFORMAT, hdr ? SAMPLEFORMAT_IEEEFP : SAMPLEFORMAT_UINT);
    if (job.options.compress) {
        set(TIFFTAG_COMPRESSION, COMPRESSION_ADOBE_DEFLATE);
        set(TIFFTAG_PREDICTOR, hdr ? PREDICTOR_FLOATINGPOINT : PREDICTOR_HORIZONTAL);
    }
    set(TIFFTAG_SAMPLESPERPIXEL, 3);
    set(TIFFTAG_PHOTOMETRIC, PHOTOMETRIC_RGB);
    set(TIFFTAG_PLANARCONFIG, PLANARCONFIG_CONTIG);
    set(TIFFTAG_ROWSPERSTRIP, TIFFDefaultStripSize(t.get(), 0));
    set(TIFFTAG_ICCPROFILE, static_cast<std::uint32_t>(profile.size()), profile.data());
    auto write = [&](int y, auto* row) {
        if (TIFFWriteScanline(t.get(), row, y) < 0)
            throw std::runtime_error("TIFF 像素寫入失敗");
    };
    if (hdr) job.rows<float>(write);
    else job.rows<std::uint16_t>(write);
    if (!TIFFWriteDirectory(t.get()) || !TIFFFlush(t.get()))
        throw std::runtime_error("TIFF 檔案寫入失敗");
}
} // namespace

Image load_jpeg(const std::filesystem::path& path,bool wide) {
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
    auto transform = to_linear(input.get(), gray,wide);
    c.out_color_space = gray ? JCS_GRAYSCALE : JCS_RGB;
    dec.error.call([&] { jpeg_start_decompress(&c); });
    Image image{w, h, {}};
    image.wide_decode=wide;
    image.input=Input::jpeg;
    for(auto* m=c.marker_list;m;m=m->next) if(m->marker==JPEG_APP0+1 && m->data_length>=6 &&
        !std::memcmp(m->data,"Exif\0\0",6)) {
        image.metadata=metadata::read_exif(m->data,m->data_length);
        break;
    }
    image.camera.model=image.metadata.model; image.camera.lens=image.metadata.lens;
    image.camera.focal=image.metadata.focal; image.camera.aperture=image.metadata.aperture;
    if (rotation >= 5) std::swap(image.width, image.height);
    image.rgb.resize(std::size_t(w) * h * 3);
    std::vector<JSAMPLE> bytes(w * c.output_components);
    std::vector<float> row(w * 3),samples(wide ? bytes.size():0);
    JSAMPROW pixels = bytes.data();
    for (int y = 0; y < h; ++y) {
        dec.error.call([&] { jpeg_read_scanlines(&c, &pixels, 1); });
        if(wide) {
            std::transform(bytes.begin(),bytes.end(),samples.begin(),[](auto v){return v/255.f;});
            cmsDoTransform(transform.get(),samples.data(),row.data(),w);
        } else cmsDoTransform(transform.get(), bytes.data(), row.data(), w);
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
    export_image(image, edits, path, ExportOptions{.format = format, .compress = false});
}

template<class Write>
static void publish(const std::filesystem::path& path,Write write) {
    if(std::filesystem::exists(path)) throw std::runtime_error("檔案已存在，請另選檔名");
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
    write(file.get(),fd);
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
void copy_original(const std::filesystem::path& source,const std::filesystem::path& path) {
    if(!std::filesystem::is_regular_file(source)) throw std::runtime_error("請選擇本機原始檔案");
    File input(std::fopen(source.c_str(),"rb"),std::fclose);
    if(!input) io_error("無法讀取來源檔");
    publish(path,[&](FILE* out,int) {
        std::array<unsigned char,65536> bytes;
        while(auto n=std::fread(bytes.data(),1,bytes.size(),input.get()))
            if(std::fwrite(bytes.data(),1,n,out)!=n) io_error("無法完整寫入複本");
        if(std::ferror(input.get())) io_error("無法完整讀取原始檔");
    });
}

void export_image(const Image& image, const Edits& edits,
                  const std::filesystem::path& path, const ExportOptions& options) {
    if (image.width <= 0 || image.height <= 0 ||
        (!image.raw && std::uint64_t(image.width) * image.height * 3 != image.rgb.size()))
        throw std::runtime_error("影像資料不完整");
    publish(path,[&](FILE* file,int fd) {
        const Export job(image,edits,options);
        if(options.format==Format::jpeg) write_jpeg(file,job);
        else write_tiff(fd,job);
    });
}
} // namespace dd
