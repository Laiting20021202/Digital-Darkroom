#pragma once

#include <array>
#include <algorithm>
#include <cmath>
#include <tuple>
#include <cstdint>
#include <filesystem>
#include <vector>
#include <memory>
#include <optional>
#include <string>

namespace dd {

struct RawSource;
struct TileSource;

using Matrix = std::array<std::array<float,3>,3>;
struct CameraReference {
    bool valid=false;
    std::array<std::array<float,17>,3> curves{};
    std::array<std::array<float,3>,6> colors{};
    float map(float x,int k) const {
        float t=16*x;
        int i=std::min(15,int(t));
        return std::lerp(curves[k][i],curves[k][i+1],t-i);
    }
};
struct Camera {
    std::string model,lens;
    float focal=0,aperture=0;
    bool valid=false, as_shot=false, wb_applied=false;
    Matrix to_rgb{}, from_rgb{};
    std::array<float,3> white{1,1,1};
    std::array<float,2> fallback_wb{};
    CameraReference reference{};
    int dng_profile=0; // number of illuminants used by the embedded ForwardMatrix transform
};

struct Metadata {
    std::string title,description,copyright,keywords,make,model,lens,date;
    double latitude=0,longitude=0;
    bool gps=false;
    float focal=0,aperture=0,shutter=0,iso=0;
};

enum class Input { raw,jpeg,png,tiff };

// Interleaved, scene-linear sRGB (D65). Keep highlight headroom until output.
struct Image {
    int width = 0, height = 0;
    std::vector<float> rgb;
    std::shared_ptr<const RawSource> raw{};
    Camera camera{};
    bool wide_decode=false;
    Metadata metadata{};
    Input input=Input::raw;
    // A decoded source can supply linear regions on demand for full-size output.
    std::shared_ptr<const TileSource> tiles{};
    bool tiled() const { return raw || tiles; }
};

struct Hsl {
    float hue=0, saturation=0, luminance=0;
    bool operator==(const Hsl&) const = default;
};
using Curve = std::array<float,5>;
inline constexpr Curve identity_curve{0,.25f,.5f,.75f,1};

// Bounds are fractions of the upright, straightened frame, before final cropping.
struct Geometry {
    int turns=0;
    float angle=0;
    double left=0, top=0, right=1, bottom=1;
    float distortion=0;
    float vertical=0,horizontal=0,aspect=0;
    float scale=100,shift_x=0,shift_y=0;
    bool flip_x=false,flip_y=false,constrain=true,optics=true;
    bool operator==(const Geometry&) const = default;
};
struct Size { int width, height; };

struct Grade {
    float hue=0, saturation=0, luminance=0;
    bool operator==(const Grade&) const = default;
};
struct Point {
    float x=0, y=0;
    bool operator==(const Point&) const = default;
};
using Points=std::vector<Point>;

enum class LocalKind { linear, radial, brush, clone, heal, color, luminance };
// Geometry and samples are stored in the upright, uncropped source frame.
struct MaskPart {
    LocalKind kind=LocalKind::linear;
    Point a{}, b{}, source{};
    Points path;
    float radius=.06f,feather=.5f,flow=1,angle=0,range=.18f;
    bool subtract=false;
    std::array<float,3> sample{};
    bool operator==(const MaskPart&) const = default;
};
struct LocalEdit : MaskPart {
    static constexpr size_t part_limit=128;
    std::vector<MaskPart> parts{};
    std::string name;
    float opacity=1,exposure=0,contrast=0,saturation=0,temperature=0;
    float highlights=0,shadows=0,whites=0,blacks=0,tint=0,hue=0;
    float texture=0,clarity=0,dehaze=0,sharpness=0,noise=0,moire=0,fringe=0;
    std::array<float,3> color{1,.5f,0};
    float color_amount=0;
    size_t dynamic_bytes() const {
        size_t bytes=path.capacity()*sizeof(Point)+parts.capacity()*sizeof(MaskPart)+name.capacity();
        for(const auto& part:parts) bytes+=part.path.capacity()*sizeof(Point);
        return bytes;
    }
    bool invert=false,enabled=true;
    bool operator==(const LocalEdit&) const = default;
};
float mask_weight(const LocalEdit& edit,Point uv,int w,int h);

enum class Look {
    neutral, color, mono,
    portra160, portra400, portra800, pro400h, gold200, ultramax400, superia400, c200,
    ektar100, velvia50, provia100f, astia100f, tungsten800, vision250d, vision500t,
    kodachrome64, triX400, hp5Plus, acros100, delta3200
};
inline constexpr int last_look=int(Look::delta3200);
constexpr bool is_film_mono(Look look) { return look>=Look::triX400 && look<=Look::delta3200; }
struct Edits {
    float exposure = 0, contrast = 0, highlights = 0, shadows = 0;
    float temperature = 0, tint = 0, vibrance = 0, saturation = 0;
    bool modern=true;
    std::array<Curve,4> curves{identity_curve,identity_curve,identity_curve,identity_curve};
    std::array<Hsl,8> hsl{};
    Geometry geometry{};
    bool v3=true, monochrome=false;
    float whites=0, blacks=0, blend=50, balance=0;
    std::array<Grade,4> grades{};
    std::array<Points,5> points{};
    float color_noise=0, denoise=0, sharpening=0, radius=1, masking=0;
    std::vector<LocalEdit> locals{};
    float texture=0,clarity=0,dehaze=0,vignette=0,grain=0,defringe=0,shading=0;
    bool hdr=false;
    float headroom=2;
    int process=7;
    Look look=Look::neutral;
    float look_amount=100;
    bool recover=true;
    bool raw_base=false;
    bool highlight_curve=false; // v17 RAW light controls, opt in on new edits
    bool camera_match=false;
    bool raw_standard=false; // v18, SDR rendering independent of the film look
    bool film_print=false;
    int film_stock=0, film_paper=1;
    float film_ev=0, paper_ev=-.15f, film_grain=24, film_halo=25;
    auto print_settings() const {
        return std::tuple(film_print,film_stock,film_paper,film_ev,paper_ev,film_grain,film_halo);
    }
    void copy_print(const Edits& e) {
        std::tie(film_print,film_stock,film_paper,film_ev,paper_ev,film_grain,film_halo)=e.print_settings();
    }
    std::array<float,4> parametric{};
    std::array<float,3> splits{25,50,75};
    float sharpen_detail=25,luma_detail=50,luma_contrast=0,color_detail=50,color_smooth=0;
    float vig_mid=50,vig_round=0,vig_feather=50,vig_protect=0;
    float grain_size=25,grain_rough=50;
    float glow=0,glow_threshold=70,glow_radius=25,glow_warmth=0,glow_direction=0;
    float ca_red=0,ca_blue=0;
    bool operator==(const Edits&) const = default;
};

struct Guide { Point a,b; };
enum class Upright { automatic,level,vertical,full,guided };
bool upright(const Image& small,Geometry& g,Upright mode,const std::vector<Guide>& guides={});
bool analyze_aberration(const Image& small,Edits& e);

enum class Format { jpeg, tiff16, tiff32 };
enum class Space { srgb, p3, adobe };
struct Watermark {
    std::string text;
    int anchor=8;
    float size=5,offset_x=3,offset_y=3,opacity=70;
    std::filesystem::path image;
};

struct WatermarkOverlay {
    int x=0,y=0,width=0,height=0;
    std::vector<std::uint8_t> rgba;
};

struct HdrHistogram {
    std::array<std::uint64_t,256> bins{};
    std::uint64_t pixels=0,above_white=0,clipped=0;
    float peak=0;
};

struct ExportOptions {
    Format format = Format::jpeg;
    Space space = Space::srgb;
    int quality = 95;
    int max_edge = 0;
    bool compress = true;
    Watermark watermark{};
    int sharpen=0;
    bool include_copyright=false,include_capture=false,include_gps=false,include_description=false;
    std::optional<Metadata> metadata{};
};

Image load_image(const std::filesystem::path& path,bool wide=true);
Image load_tiff(const std::filesystem::path& path);
Image load_png(const std::filesystem::path& path);
WatermarkOverlay watermark_overlay(int width,int height,const Watermark& mark);
HdrHistogram hdr_histogram(const Image& small,const Edits& e);
void copy_original(const std::filesystem::path& source,const std::filesystem::path& dest);
Image load_raw(const std::filesystem::path& path);
Image open_raw(const std::filesystem::path& path);
Image open_raw_buffer(void* bytes, std::size_t size);
Image raw_preview(const Image& image,int longest_edge,bool v3,bool recover=false);
std::array<float,3> sample_linear(const Image& image,int x,int y,bool v3);
Image load_jpeg(const std::filesystem::path& path,bool wide=true);
Image preview(const Image& source, int longest_edge);

bool white_balance(const std::array<float,3>& rgb, Edits& e);
bool white_balance(const Image& image,const std::array<float,3>& rgb, Edits& e);
bool auto_white_balance(const Image& small,Edits& e);
bool auto_light_color(const Image& small, Edits& e);
void raw_defaults(const Image& image,Edits& e);
// Meter once, then interpolate from the original recipe on every drag.
Edits natural_target(const Image& small,const Edits& base);
Edits natural_amount(const Edits& base,const Edits& target,float percent);
std::array<float,8> hue_weights(const Image& image,const std::array<float,3>& rgb,const Edits& e);
float sample_parametric(const Edits& e,float x);
int hue_band(const std::array<float,3>& rgb, const Edits& e);
float sample_points(const Points& points, float x);
float sample_curve(const Curve& curve, float x);
float auto_exposure(const Image& image);
void develop_span(const float* src, int width, const Edits& e, std::uint16_t* out);
std::array<double,2> source_xy(const Image& image,const Geometry& geometry,double x,double y);
std::array<double,2> output_xy(const Image& image,const Geometry& geometry,double sx,double sy);
Size output_size(const Image& image, const Geometry& g);
Geometry rotate(Geometry g, int quarter_turns);
void render_span(const Image& image, const Edits& edits, int x, int y, int count,
                 std::uint16_t* out);


// Scene must contain this exact spatial edit, source and ROI when reuse is true.
void render_preview_span(const Image&,const Edits&,int x,int y,int count,
                         std::uint16_t* out,float* scene,bool reuse);
// Writes output_size(image, edits.geometry).width * 3 unsigned 16-bit sRGB samples to a caller-owned row.
void render_row(const Image& image, const Edits& edits, int y, std::uint16_t* out);

// Signed, extended linear sRGB D65. Destination gamut mapping follows resizing.
void render_float_row(const Image& image,const Edits& edits,int y,float* rgb,bool hdr_output);

// Linear sRGB D65, including values above diffuse white.
void render_hdr_row(const Image& image, const Edits& edits, int y, float* rgb);

// The destination must not exist.
void export_image(const Image& image, const Edits& edits,
                  const std::filesystem::path& path, const ExportOptions& options);
void export_image(const Image& image, const Edits& edits,
                  const std::filesystem::path& path, Format format);

} // namespace dd
