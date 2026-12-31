#include "metadata.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <glib.h>
#include <libexif/exif-data.h>
#include <stdexcept>

namespace dd::metadata {
namespace {
using Data=std::unique_ptr<ExifData,decltype(&exif_data_unref)>;
std::string utf8(const char* data,size_t size) {
    if(!data || !size) return {};
    auto* valid=g_utf8_make_valid(data,strnlen(data,std::min<size_t>(size,8192)));
    std::string text=valid;
    g_free(valid);
    return text;
}
std::array<double,3> dms(double v) {
    double degree=std::floor(std::abs(v)),fraction=(std::abs(v)-degree)*60;
    return {degree,std::floor(fraction),(fraction-std::floor(fraction))*60};
}
bool coordinates(double lat,double lon) {
    return std::abs(lat)<=90 && std::abs(lon)<=180;
}
void validate(const std::string& value) {
    if(value.size()>8192 || value.find('\0')!=std::string::npos ||
       !g_utf8_validate(value.c_str(),value.size(),nullptr))
        throw std::runtime_error("中繼資料過長或字元無效");
}
} // namespace

Metadata selected(const Image& image,const ExportOptions& options) {
    const auto& src=options.metadata ? *options.metadata:image.metadata;
    Metadata m;
    if(options.include_description) {
        m.title=src.title; m.description=src.description; m.keywords=src.keywords;
    }
    if(options.include_copyright) m.copyright=src.copyright;
    if(options.include_capture) {
        m.make=src.make; m.model=src.model; m.lens=src.lens; m.date=src.date;
        m.aperture=src.aperture; m.focal=src.focal; m.iso=src.iso; m.shutter=src.shutter;
        for(float v:{m.aperture,m.focal,m.iso,m.shutter})
            if(!(v>=0 && v<=1000000)) throw std::runtime_error("拍攝資訊無效");
        if(!m.date.empty() && m.date.size()!=19) throw std::runtime_error("拍攝日期無效");
    }
    for(const auto* value:{&m.title,&m.description,&m.keywords,&m.copyright,&m.make,&m.model,&m.lens,&m.date})
        validate(*value);
    if(options.include_gps && src.gps) {
        if(!coordinates(src.latitude,src.longitude)) throw std::runtime_error("位置座標無效");
        m.gps=true; m.latitude=src.latitude; m.longitude=src.longitude;
    }
    return m;
}

Metadata read_exif(const unsigned char* bytes,unsigned size,int* orientation) {
    Metadata m;
    Data d(exif_data_new(),exif_data_unref);
    if(!d || !bytes || !size) return m;
    exif_data_unset_option(d.get(),EXIF_DATA_OPTION_FOLLOW_SPECIFICATION);
    exif_data_unset_option(d.get(),EXIF_DATA_OPTION_IGNORE_UNKNOWN_TAGS);
    exif_data_load_data(d.get(),bytes,size);
    auto order=exif_data_get_byte_order(d.get());
    auto entry=[&](int tag,ExifIfd ifd){return exif_content_get_entry(d->ifd[ifd],ExifTag(tag));};
    auto text=[&](int tag,ExifIfd ifd=EXIF_IFD_0) {
        auto p=entry(tag,ifd);
        if(!p || !p->data || !p->size) return std::string{};
        if(tag==EXIF_TAG_XP_TITLE || tag==EXIF_TAG_XP_KEYWORDS) {
            auto* s=g_convert(reinterpret_cast<const char*>(p->data),p->size,"UTF-8","UTF-16LE",nullptr,nullptr,nullptr);
            auto value=utf8(s,s?std::strlen(s):0);
            g_free(s); return value;
        }
        return utf8(reinterpret_cast<const char*>(p->data),p->size);
    };
    auto number=[&](int tag,ExifIfd ifd=EXIF_IFD_EXIF,int i=0) {
        auto p=entry(tag,ifd);
        if(!p || !p->data) return 0.;
        if(p->format==EXIF_FORMAT_SHORT && p->size>=2) return double(exif_get_short(p->data,order));
        if(p->format!=EXIF_FORMAT_RATIONAL || p->size<unsigned((i+1)*8)) return 0.;
        auto v=exif_get_rational(p->data+8*i,order);
        return v.denominator ? double(v.numerator)/v.denominator:0.;
    };
    int rotate=int(number(EXIF_TAG_ORIENTATION,EXIF_IFD_0));
    if(orientation && rotate>=1 && rotate<=8) *orientation=rotate;
    m.make=text(EXIF_TAG_MAKE); m.model=text(EXIF_TAG_MODEL);
    m.description=text(EXIF_TAG_IMAGE_DESCRIPTION); m.copyright=text(EXIF_TAG_COPYRIGHT);
    m.title=text(EXIF_TAG_XP_TITLE); m.keywords=text(EXIF_TAG_XP_KEYWORDS);
    m.lens=text(EXIF_TAG_LENS_MODEL,EXIF_IFD_EXIF);
    m.date=text(EXIF_TAG_DATE_TIME_ORIGINAL,EXIF_IFD_EXIF);
    m.iso=number(EXIF_TAG_ISO_SPEED_RATINGS); m.aperture=number(EXIF_TAG_FNUMBER);
    m.shutter=number(EXIF_TAG_EXPOSURE_TIME); m.focal=number(EXIF_TAG_FOCAL_LENGTH);
    auto lat=text(EXIF_TAG_GPS_LATITUDE_REF,EXIF_IFD_GPS),lon=text(EXIF_TAG_GPS_LONGITUDE_REF,EXIF_IFD_GPS);
    auto value=[&](int tag) {
        return number(tag,EXIF_IFD_GPS)+number(tag,EXIF_IFD_GPS,1)/60+number(tag,EXIF_IFD_GPS,2)/3600;
    };
    if((lat=="N" || lat=="S") && (lon=="E" || lon=="W") &&
       entry(EXIF_TAG_GPS_LATITUDE,EXIF_IFD_GPS) && entry(EXIF_TAG_GPS_LONGITUDE,EXIF_IFD_GPS)) {
        m.latitude=value(EXIF_TAG_GPS_LATITUDE)*(lat=="N"?1:-1);
        m.longitude=value(EXIF_TAG_GPS_LONGITUDE)*(lon=="E"?1:-1);
        m.gps=coordinates(m.latitude,m.longitude);
    }
    return m;
}

std::vector<unsigned char> exif(const Metadata& m) {
    Data d(exif_data_new(),exif_data_unref);
    if(!d) throw std::bad_alloc();
    constexpr auto order=EXIF_BYTE_ORDER_INTEL;
    exif_data_set_byte_order(d.get(),order);
    auto add=[&](int tag,ExifIfd ifd,ExifFormat format,unsigned count) {
        std::unique_ptr<ExifEntry,decltype(&exif_entry_unref)> p(exif_entry_new(),exif_entry_unref);
        if(!p) throw std::bad_alloc();
        p->tag=ExifTag(tag); p->format=format; p->components=count;
        p->size=count*exif_format_get_size(format);
        p->data=static_cast<unsigned char*>(std::calloc(p->size,1));
        if(!p->data) throw std::bad_alloc();
        exif_content_add_entry(d->ifd[ifd],p.get());
        return p->data;
    };
    auto text=[&](int tag,const std::string& s,ExifIfd ifd=EXIF_IFD_0) {
        if(s.empty()) return;
        if(tag==EXIF_TAG_XP_TITLE || tag==EXIF_TAG_XP_KEYWORDS) {
            gsize n=0;
            auto* u=g_convert(s.data(),s.size(),"UTF-16LE","UTF-8",nullptr,&n,nullptr);
            if(!u) throw std::runtime_error("文字中繼資料無效");
            std::memcpy(add(tag,ifd,EXIF_FORMAT_BYTE,n+2),u,n);
            g_free(u);
        } else std::memcpy(add(tag,ifd,EXIF_FORMAT_ASCII,s.size()+1),s.data(),s.size());
    };
    auto ratio=[&](unsigned char* p,double value) {
        unsigned scale=value<=4000 ? 1000000:1000;
        exif_set_rational(p,order,{unsigned(std::lround(value*scale)),scale});
    };
    auto number=[&](int tag,float v) {
        if(v>0) ratio(add(tag,EXIF_IFD_EXIF,EXIF_FORMAT_RATIONAL,1),v);
    };
    text(EXIF_TAG_MAKE,m.make); text(EXIF_TAG_MODEL,m.model);
    text(EXIF_TAG_COPYRIGHT,m.copyright); text(EXIF_TAG_IMAGE_DESCRIPTION,m.description);
    text(EXIF_TAG_XP_TITLE,m.title); text(EXIF_TAG_XP_KEYWORDS,m.keywords);
    text(EXIF_TAG_LENS_MODEL,m.lens,EXIF_IFD_EXIF); text(EXIF_TAG_DATE_TIME_ORIGINAL,m.date,EXIF_IFD_EXIF);
    number(EXIF_TAG_FNUMBER,m.aperture); number(EXIF_TAG_FOCAL_LENGTH,m.focal);
    number(EXIF_TAG_EXPOSURE_TIME,m.shutter);
    if(m.iso>0) exif_set_short(add(EXIF_TAG_ISO_SPEED_RATINGS,EXIF_IFD_EXIF,EXIF_FORMAT_SHORT,1),
                              order,std::min(m.iso,65535.f));
    if(m.gps) {
        auto location=[&](int tag,double v){
            auto* p=add(tag,EXIF_IFD_GPS,EXIF_FORMAT_RATIONAL,3);
            for(double part:dms(v)) {ratio(p,part);p+=8;}
        };
        text(EXIF_TAG_GPS_LATITUDE_REF,m.latitude>=0?"N":"S",EXIF_IFD_GPS);
        text(EXIF_TAG_GPS_LONGITUDE_REF,m.longitude>=0?"E":"W",EXIF_IFD_GPS);
        location(EXIF_TAG_GPS_LATITUDE,m.latitude);
        location(EXIF_TAG_GPS_LONGITUDE,m.longitude);
    }
    if(!d->ifd[EXIF_IFD_0]->count && !d->ifd[EXIF_IFD_EXIF]->count && !d->ifd[EXIF_IFD_GPS]->count) return {};
    unsigned char* data=nullptr;
    unsigned count=0;
    exif_data_save_data(d.get(),&data,&count);
    std::unique_ptr<unsigned char,decltype(&std::free)> owned(data,std::free);
    if(!data || !count || count>65533) throw std::runtime_error("JPEG 中繼資料過大或無法編碼");
    return {data,data+count};
}

void write_tiff(TIFF* t,const Metadata& m) {
    auto set=[&](auto tag,auto... values) {
        if(!TIFFSetField(t,tag,values...)) throw std::runtime_error("TIFF 中繼資料寫入失敗");
    };
    auto text=[&](auto tag,const std::string& s){if(!s.empty()) set(tag,s.c_str());};
    std::uint64_t exif=0,gps=0;
    if(!m.lens.empty() || !m.date.empty() || m.focal || m.aperture || m.shutter || m.iso) {
        TIFFCreateEXIFDirectory(t);
        text(EXIFTAG_LENSMODEL,m.lens);
        text(EXIFTAG_DATETIMEORIGINAL,m.date);
        if(m.focal) set(EXIFTAG_FOCALLENGTH,m.focal);
        if(m.aperture) set(EXIFTAG_FNUMBER,m.aperture);
        if(m.shutter) set(EXIFTAG_EXPOSURETIME,m.shutter);
        auto iso=std::uint16_t(std::min(65535.f,m.iso));
        if(iso) set(EXIFTAG_ISOSPEEDRATINGS,1,&iso);
        if(!TIFFWriteCustomDirectory(t,&exif)) throw std::runtime_error("TIFF 拍攝資料寫入失敗");
    }
    if(m.gps) {
        TIFFCreateGPSDirectory(t);
        auto lat=dms(m.latitude),lon=dms(m.longitude);
        set(GPSTAG_LATITUDEREF,m.latitude>=0?"N":"S");
        set(GPSTAG_LONGITUDEREF,m.longitude>=0?"E":"W");
        set(GPSTAG_LATITUDE,lat.data()); set(GPSTAG_LONGITUDE,lon.data());
        if(!TIFFWriteCustomDirectory(t,&gps)) throw std::runtime_error("TIFF 位置寫入失敗");
    }
    if(exif || gps) TIFFCreateDirectory(t);
    if(exif) set(TIFFTAG_EXIFIFD,exif);
    if(gps) set(TIFFTAG_GPSIFD,gps);
    text(TIFFTAG_DOCUMENTNAME,m.title); text(TIFFTAG_IMAGEDESCRIPTION,m.description);
    text(TIFFTAG_COPYRIGHT,m.copyright); text(TIFFTAG_MAKE,m.make); text(TIFFTAG_MODEL,m.model);
    if(!m.keywords.empty()) {
        auto* escaped=g_markup_escape_text(m.keywords.c_str(),-1);
        auto packet=std::string("<x:xmpmeta xmlns:x=\"adobe:ns:meta/\"><rdf:RDF xmlns:rdf=\"http://www.w3.org/1999/02/22-rdf-syntax-ns#\">"
            "<rdf:Description xmlns:dc=\"http://purl.org/dc/elements/1.1/\"><dc:subject><rdf:Bag><rdf:li>")+
            escaped+"</rdf:li></rdf:Bag></dc:subject></rdf:Description></rdf:RDF></x:xmpmeta>";
        g_free(escaped);
        set(TIFFTAG_XMLPACKET,unsigned(packet.size()),packet.data());
    }
}

void read_tiff(TIFF* t,Metadata& m) {
    auto text=[&](auto tag) {
        char* p=nullptr;
        return TIFFGetField(t,tag,&p) && p ? utf8(p,8192):std::string{};
    };
    m.make=text(TIFFTAG_MAKE); m.model=text(TIFFTAG_MODEL); m.copyright=text(TIFFTAG_COPYRIGHT);
    m.title=text(TIFFTAG_DOCUMENTNAME); m.description=text(TIFFTAG_IMAGEDESCRIPTION);
    void* packet=nullptr;
    std::uint32_t length=0;
    if(TIFFGetField(t,TIFFTAG_XMLPACKET,&length,&packet) && packet && length<1024*1024) {
        struct State {bool subject=false,item=false; std::string value;} state;
        GMarkupParser parser{};
        parser.start_element=[](GMarkupParseContext*,const gchar* name,const gchar**,const gchar**,gpointer data,GError**) {
            auto& s=*static_cast<State*>(data);
            if(!std::strcmp(name,"dc:subject")) s.subject=true;
            if(s.subject && !std::strcmp(name,"rdf:li")) {
                if(!s.value.empty()) s.value+=", ";
                s.item=true;
            }
        };
        parser.text=[](GMarkupParseContext*,const gchar* text,gsize n,gpointer data,GError**) {
            auto& s=*static_cast<State*>(data);
            if(s.item && s.value.size()+n<=8192) s.value.append(text,n);
        };
        parser.end_element=[](GMarkupParseContext*,const gchar* name,gpointer data,GError**) {
            auto& s=*static_cast<State*>(data);
            if(!std::strcmp(name,"dc:subject")) s.subject=false;
            if(!std::strcmp(name,"rdf:li")) s.item=false;
        };
        auto* ctx=g_markup_parse_context_new(&parser,GMarkupParseFlags(0),&state,nullptr);
        if(g_markup_parse_context_parse(ctx,static_cast<const char*>(packet),length,nullptr) &&
           g_markup_parse_context_end_parse(ctx,nullptr)) m.keywords=std::move(state.value);
        g_markup_parse_context_free(ctx);
    }
    std::uint64_t exif=0,gps=0;
    TIFFGetField(t,TIFFTAG_EXIFIFD,&exif);
    TIFFGetField(t,TIFFTAG_GPSIFD,&gps);
    if(exif && TIFFReadEXIFDirectory(t,exif)) {
        m.date=text(EXIFTAG_DATETIMEORIGINAL); m.lens=text(EXIFTAG_LENSMODEL);
        TIFFGetField(t,EXIFTAG_FOCALLENGTH,&m.focal);
        TIFFGetField(t,EXIFTAG_FNUMBER,&m.aperture);
        TIFFGetField(t,EXIFTAG_EXPOSURETIME,&m.shutter);
        std::uint16_t n=0,*iso=nullptr;
        if(TIFFGetField(t,EXIFTAG_ISOSPEEDRATINGS,&n,&iso) && n && iso) m.iso=*iso;
    }
    if(gps && TIFFReadGPSDirectory(t,gps)) {
        auto lat=text(GPSTAG_LATITUDEREF),lon=text(GPSTAG_LONGITUDEREF);
        double *a=nullptr,*b=nullptr;
        if((lat=="N" || lat=="S") && (lon=="E" || lon=="W") &&
           TIFFGetField(t,GPSTAG_LATITUDE,&a) && TIFFGetField(t,GPSTAG_LONGITUDE,&b) && a && b) {
            m.latitude=(a[0]+a[1]/60+a[2]/3600)*(lat=="N"?1:-1);
            m.longitude=(b[0]+b[1]/60+b[2]/3600)*(lon=="E"?1:-1);
            m.gps=coordinates(m.latitude,m.longitude);
        }
    }
}
} // namespace dd::metadata
