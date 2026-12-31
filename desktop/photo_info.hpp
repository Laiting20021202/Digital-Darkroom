#pragma once
#include <glib.h>
#include <cstring>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

struct PhotoInfo {
    std::string title,caption,rights,keywords,latitude,longitude,date,camera,lens,exposure,identity;
    bool operator==(const PhotoInfo&) const=default;
    static constexpr std::array<const char*,11> keys{"title","caption","rights","keywords","latitude","longitude","date","camera","lens","exposure","identity"};
    static constexpr std::array<std::string PhotoInfo::*,11> fields{&PhotoInfo::title,&PhotoInfo::caption,&PhotoInfo::rights,
        &PhotoInfo::keywords,&PhotoInfo::latitude,&PhotoInfo::longitude,&PhotoInfo::date,&PhotoInfo::camera,
        &PhotoInfo::lens,&PhotoInfo::exposure,&PhotoInfo::identity};

    bool valid() const {
        for(auto field:fields) {
            const auto& s=this->*field;
            if(s.size()>4096 || !g_utf8_validate(s.data(),s.size(),nullptr)) return false;
        }
        auto coord=[](const std::string& s,double limit) {
            char* end=nullptr;
            double v=g_ascii_strtod(s.c_str(),&end);
            return !s.empty() && end==s.c_str()+s.size() && std::isfinite(v) && std::abs(v)<=limit;
        };
        return (latitude.empty() && longitude.empty()) || (coord(latitude,90) && coord(longitude,180));
    }
};

// Read only the initial TIFF directory and its EXIF directory, without decoding
// the image. A malformed entry must not block a photo from being catalogued.
inline PhotoInfo read_photo_info(const std::filesystem::path& file) {
    PhotoInfo info;
    std::ifstream input(file,std::ios::binary);
    if(!input) return info;
    std::vector<unsigned char> bytes(128*1024);
    input.read(reinterpret_cast<char*>(bytes.data()),std::streamsize(bytes.size()));
    bytes.resize(size_t(input.gcount()));
    size_t start=0, end=bytes.size();
    if(end<8) return info;
    if(bytes[0]==0xff && bytes[1]==0xd8) {
        start=2;
        while(start+10<=end && bytes[start]==0xff) {
            auto marker=bytes[start+1];
            if(marker==0xda || marker==0xd9) return info;
            size_t size=(bytes[start+2]<<8)+bytes[start+3];
            if(size<2 || size>end-start-2) return info;
            if(marker==0xe1 && size>=8 && !std::memcmp(bytes.data()+start+4,"Exif\0\0",6)) {
                end=start+2+size;
                start+=10;
                break;
            }
            start+=size+2;
        }
    }
    if(start+8>end) return info;
    const auto* p=bytes.data()+start;
    size_t len=end-start;
    bool little=p[0]=='I';
    if(p[0]!=p[1] || (!little && p[0]!='M')) return info;
    auto read=[&](size_t i,unsigned n)->uint32_t {
        if(i>len || n>len-i) return 0;
        uint32_t result=0;
        for(unsigned k=0;k<n;++k) result=result*256+p[i+(little?n-k-1:k)];
        return result;
    };
    if(read(2,2)!=42) return info;
    size_t dir=read(4,4), gps=0;
    std::string make,model;
    auto append=[&](const std::string& extra) {
        if(!info.exposure.empty()) info.exposure+="  ";
        if(info.exposure.size()<200) info.exposure+=extra;
    };
    for(int pass=0;pass<2 && dir;++pass) {
        size_t next=0, count=read(dir,2);
        if(count>1024 || dir+2+count*12>len) break;
        for(size_t i=0;i<count;++i) {
            size_t offset=dir+2+12*i;
            auto tag=read(offset,2), type=read(offset+2,2), n=read(offset+4,4);
            size_t data=read(offset+8,4);
            if(!pass && tag==0x8825 && type==4 && n==1) gps=data;
            if(!pass && tag==0x8769 && type==4 && n==1) next=data;
            if(tag==0x8827 && type==3 && n==1) append("ISO "+std::to_string(read(offset+8,2)));
            if(type==5 && n==1 && data+8<=len) {
                auto a=read(data,4),b=read(data+4,4);
                if(!a || !b) continue;
                char text[48];
                if(tag==0x829a) g_snprintf(text,sizeof text,"%u/%u s",a,b);
                else if(tag==0x829d) g_snprintf(text,sizeof text,"f/%.1f",double(a)/b);
                else if(tag==0x920a) g_snprintf(text,sizeof text,"%.1f mm",double(a)/b);
                else continue;
                append(text);
            }
            if(type!=2 || !n || n>1024) continue;
            if(n<=4) data=offset+8;
            if(data+n>len) continue;
            std::string value(reinterpret_cast<const char*>(p+data),n);
            if(auto last=value.find('\0');last!=std::string::npos) value.resize(last);
            if(!g_utf8_validate(value.c_str(),-1,nullptr)) continue;
            while(!value.empty() && value.back()==' ') value.pop_back();
            if(tag==0x010f) make=value;
            if(tag==0x0110) model=value;
            if(tag==0x0132 || tag==0x9003) info.date=value;
            if(tag==0xa434) info.lens=value;
            if(tag==0x8298) info.rights=value;
            if(tag==0x010e) info.caption=value;
        }
        dir=next;
    }
    // Read only GPS latitude and longitude. Never contact a geocoding service.
    if(gps && gps+2<=len) {
        size_t count=read(gps,2);
        char ns=0,ew=0;
        double lat=1000,lon=1000;
        if(count<=128 && gps+2+12*count<=len) for(size_t i=0;i<count;++i) {
            size_t off=gps+2+i*12;
            auto tag=read(off,2),type=read(off+2,2),n=read(off+4,4);
            if(type==2 && n==2 && tag==1) ns=p[off+8];
            if(type==2 && n==2 && tag==3) ew=p[off+8];
            size_t data=read(off+8,4);
            if((tag!=2 && tag!=4) || type!=5 || n!=3 || data+24>len) continue;
            double coordinate=0;
            for(int j=0;j<3;++j) {
                auto a=read(data+8*j,4),b=read(data+8*j+4,4);
                if(!b || (j && double(a)/b>=60)) {coordinate=1000; break;}
                coordinate+=double(a)/b/(j==0?1:j==1?60:3600);
            }
            if(tag==2) lat=coordinate;
            else lon=coordinate;
        }
        if((ns=='N' || ns=='S') && (ew=='E' || ew=='W') && lat<=90 && lon<=180) {
            char buf[G_ASCII_DTOSTR_BUF_SIZE];
            info.latitude=g_ascii_formatd(buf,sizeof buf,"%.7f",ns=='N'?lat:-lat);
            info.longitude=g_ascii_formatd(buf,sizeof buf,"%.7f",ew=='E'?lon:-lon);
        }
    }
    info.camera=make.empty() || model.starts_with(make)?model:make+(model.empty()?"":" "+model);
    return info;
}
