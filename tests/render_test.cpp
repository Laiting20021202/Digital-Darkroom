#include "image.hpp"
#include "looks.hpp"
#include "tone.hpp"
#include "camera.hpp"
#include "reference.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

void require(bool ok) { if (!ok) throw std::runtime_error("render regression"); }

void check_tone() {
    // Pinned v1 output with all eight legacy sliders engaged, including highlights.
    dd::Image old{3,1,{.02f,.03f,.01f, .5f,.14f,.05f, .22f,.37f,1.5f}};
    dd::Edits saved{.exposure=-1, .contrast=14, .highlights=-55, .shadows=35,
                    .temperature=15, .tint=-10, .vibrance=10, .saturation=20, .modern=false};
    std::uint16_t row[12]{};
    dd::render_row(old,saved,0,row);
    const int expected[]{7458,9933,2684,39253,19103,4302,22147,30515,59147};
    for (int i=0; i<9; ++i) require(std::abs(row[i]-expected[i])<=1);

    dd::Image ramp{4,1,{.03f,.03f,.03f, 1,1,1, 2,2,2, 4,4,4}};
    dd::render_row(ramp,{.highlights=-100},0,row);
    require(row[3]<row[6] && row[6]<row[9] && row[9]<65535);
    auto dark=row[0];
    dd::render_row(ramp,{},0,row);
    require(row[0]==dark && row[3]==65535);
    dd::render_row(ramp,{.shadows=80},0,row);
    require(row[0]>dark && row[0]==row[1] && row[1]==row[2]);

    dd::Image frame{200,1,std::vector<float>(600,.045f)};
    float ev=dd::auto_exposure(frame);
    require(ev>1.4f && ev<1.5f);
    frame.rgb[0]=1;
    require(dd::auto_exposure(frame)==ev); // Ignore a lone specular reflection.
    frame.rgb[3]=1;
    require(dd::auto_exposure(frame)==0); // Protect broad highlights in any channel.
    require(dd::auto_exposure({1,1,{0,0,0}})==0);
    require(dd::auto_exposure({1,1,{1,1,1}})==-1);
    require(dd::auto_exposure({1,1,{.001f,.001f,.001f}})==2);
}

void check_curves() {
    const dd::Curve c{.05f,.7f,.7f,.25f,1};
    for (int i=0; i<4; ++i) {
        require(dd::sample_curve(c,i*.25f)==c[i]);
        for (int j=1; j<100; ++j) {
            float y=dd::sample_curve(c,i*.25f+j*.0025f);
            require(y>=std::min(c[i],c[i+1]) && y<=std::max(c[i],c[i+1]));
        }
    }
    dd::Image gray{1,1,{.18f,.18f,.18f}};
    std::uint16_t base[3], row[3];
    dd::Edits e;
    e.curves[0][2]=.65f;
    dd::render_row(gray,e,0,base);
    require(base[0]>38000 && base[0]==base[1] && base[1]==base[2]);
    for (int i=0; i<3; ++i) {
        dd::Edits channel=e;
        channel.curves[i+1][2]=.35f;
        dd::render_row(gray,channel,0,row);
        for (int j=0; j<3; ++j)
            require(i==j ? row[j]<base[j] : row[j]==base[j]);
    }
}

void check_mixer() {
    // Centers are specified in display RGB. Linear 0.21404 and 0.40198
    // correspond to sRGB 1/2 and 2/3.
    dd::Image colors{9,1,{1,0,0, 1,.21404f,0, 1,1,0, 0,1,0, 0,1,1,
                         0,0,1, .21404f,0,1, 1,0,.40198f, .18f,.18f,.18f}};
    std::uint16_t base[27], row[27];
    dd::render_row(colors,{},0,base);
    for (int i=0; i<8; ++i) {
        dd::Edits e; e.v3=false;
        e.hsl[i].saturation=-100;
        dd::render_row(colors,e,0,row);
        for (int j=0; j<27; ++j)
            require(std::abs(row[j]-(j/3==i ? 32768 : base[j]))<=1);
    }
    dd::Edits e; e.v3=false;
    e.hsl[0].hue=100;
    dd::render_row(colors,e,0,row);
    require(row[0]==65535 && std::abs(row[1]-32768)<=1 && row[2]==0);
    e.hsl[0]={0,0,-100};
    dd::render_row(colors,e,0,row);
    require(std::abs(row[0]-32768)<=1 && row[1]==0 && row[2]==0);
    require(row[24]==base[24] && row[25]==base[25] && row[26]==base[26]);
    // A red adjustment crosses 0° in both directions, without a visible seam.
    dd::Image reds{2,1,{1,.00001f,0, 1,0,.00001f}};
    e.hsl[0]={-70,0,15};
    dd::render_row(reds,e,0,row);
    for (int i=0; i<3; ++i) require(std::abs(row[i]-row[i+3])<20);
}

using RGB=std::array<std::uint16_t,3>;
RGB pixel(std::array<float,3> linear,const dd::Edits& e={}) {
    RGB out{};
    dd::develop_span(linear.data(),1,e,out.data());
    return out;
}

float linear(float v) {
    return v<=.04045f ? v/12.92f : std::pow((v+.055f)/1.055f,2.4f);
}

void check_v3_tone() {
    // Every slider combination at its endpoints must preserve gray order.
    for(int i=0;i<32;++i) {
        dd::Edits e;
        e.contrast=i&1?100:-100;
        e.highlights=i&2?100:-100;
        e.shadows=i&4?100:-100;
        e.whites=i&8?100:-100;
        e.blacks=i&16?100:-100;
        int last=0;
        for(int k=0;k<=1024;++k) {
            float x=k/512.f;
            auto c=pixel({x,x,x},e);
            require(c[0]>=last && c[0]==c[1] && c[1]==c[2]);
            last=c[0];
        }
    }
    dd::Edits e;
    e.highlights=-15;
    int last=0;
    for(float x:{.18f,.5f,.75f,1.f,2.f,4.f}) {
        auto c=pixel({x,x,x},e);
        require(c[0]>last && c[0]<65535);
        last=c[0];
    }
    require(pixel({-.02f,.001f,.002f},e)[2]>0);
    e.highlights=100;
    require(pixel({.75f,.75f,.75f},e)[0]<65535);
    e={};
    e.shadows=100;
    require(pixel({.18f,.18f,.18f},e)[0]-pixel({.18f,.18f,.18f})[0]<400);
    e={};
    e.whites=-50;
    require(pixel({.9f,.9f,.9f},e)[0]<pixel({.9f,.9f,.9f})[0]);
    e.blacks=30;
    require(pixel({0,0,0},e)[0]>0);

    std::array<float,3> patch{.22f,.16f,.14f};
    e={};
    require(dd::white_balance(patch,e));
    auto match=pixel(patch,e);
    require(match[0]==match[1] && match[1]==match[2]);
    auto saved=e;
    require(!dd::white_balance({0,.2f,.12f},e));
    require(!dd::white_balance({1,.2f,.2f},e));
    require(!dd::white_balance({.02f,.2f,.8f},e));
    require(e==saved);
    e={}; e.temperature=100; e.tint=-100;
    auto shifted=pixel({.18f,.18f,.18f},e);
    float y=.2126f*linear(shifted[0]/65535.f)+.7152f*linear(shifted[1]/65535.f)+.0722f*linear(shifted[2]/65535.f);
    require(std::abs(y-.18f)<.00005f);
}

void check_v3_color() {
    dd::Edits e;
    for(int i=0;i<8;++i) for(float shift:{-100.f,-80.f,80.f,100.f}) for(bool opposite:{false,true}) {
        std::array<dd::Hsl,8> bands{};
        bands[i].hue=shift;
        if(opposite) bands[(i+1)%8].hue=-shift;
        dd::tone::Mixer mixer(bands);
        float last=-1;
        for(int h=0;h<=360;++h) {
            auto c=mixer.apply(dd::tone::wheel(h),false,0);
            float next=dd::tone::hue(c,1);
            if(next<last) next+=360;
            if(h) require(next>last && next-last<5);
            if(i==1 && shift==80 && !opposite && h==30) require(next>=50 && next<=54);
            last=next;
        }
    }
    // Formerly the red slider folded a 0..30 degree ramp back on itself.
    e.hsl[0].hue=100;
    int last=-1;
    for(int i=0;i<=120;++i) {
        auto c=pixel({1,linear(i/240.f),0},e);
        require(c[0]==65535 && c[1]>last && c[2]==0);
        last=c[1];
    }
    require(dd::hue_band({1,0,0},e)==0);
    require(dd::hue_band({0,0,1},e)==5);
    require(dd::hue_band({.5f,.5f,.5f},e)==-1);
    e.hsl[0]={0,100,0};
    last=-1;
    for(float t:{.35f,.55f,.70f,.85f,.95f}) {
        auto c=pixel({linear(.5f+.5f*t),linear(.5f-.5f*t),linear(.5f-.5f*t)},e);
        require(c[0]>last && c[0]<65535 && c[1]>0);
        last=c[0];
    }
    e={};
    std::array<float,3> color{.46f,.22f,.16f};
    auto normal=pixel(color);
    for(int i:{25,50,75,100}) {
        e.vibrance=i;
        auto vivid=pixel(color,e);
        require(vivid[0]>normal[0] && vivid[2]<normal[2] && vivid[2]>0);
        normal=vivid;
    }
    e={}; e.saturation=100;
    auto saturated=pixel({.54f,.18f,.06f},e);
    require(saturated[0]>pixel({.54f,.18f,.06f})[0] && saturated[2]>0);
    e={}; e.monochrome=true;
    auto red=pixel({1,0,0},e);
    e.hsl[0].luminance=45;
    auto bright=pixel({1,0,0},e);
    require(bright[0]>red[0] && bright[0]==bright[1] && bright[1]==bright[2]);
    require(pixel({0,1,0},e)==pixel({0,1,0},{.monochrome=true}));
    e={};
    for(int i=0;i<4;++i) {
        e.grades={};
        e.grades[i]={0,35,0};
        float x=i==0?.025f:i==2?.67f:.214f;
        auto c=pixel({x,x,x},e);
        require(c[0]>c[1] && c[1]==c[2]);
    }
    // Picking a hue without tint strength must not compress saturated colors.
    e.grades={}; e.grades[1]={133,0,0};
    require(pixel({1,0,0},e)==pixel({1,0,0}));
    e.grades={}; e.grades[0]={240,60,0};
    require(pixel({1,1,0},e)==pixel({1,1,0})); // Outside the shadow range.
    auto blue=pixel({.025f,.025f,.025f},e);
    require(blue[2]>blue[0]);
    auto light=pixel({.6f,.6f,.6f},e);
    require(light[0]==light[2]);
}

void check_free_curves() {
    dd::Points p{{0,0},{.10f,.23f},{.34f,.23f},{.61f,.77f},{.9f,.48f},{1,1}};
    for(size_t i=1;i<p.size();++i) {
        require(dd::sample_points(p,p[i].x)==p[i].y);
        for(int j=1;j<100;++j) {
            float v=dd::sample_points(p,std::lerp(p[i-1].x,p[i].x,j*.01f));
            require(v>=std::min(p[i-1].y,p[i].y) && v<=std::max(p[i-1].y,p[i].y));
        }
    }
    try { dd::sample_points({{0,0},{0,.8f},{1,1}},.5f); require(false); }
    catch(const std::invalid_argument&) {}
    std::array<float,3> gray{linear(.61f),linear(.61f),linear(.61f)};
    for(int i=0;i<5;++i) {
        dd::Edits e;
        e.points[i]=p;
        if(i==0) e.curves[0][2]=0;
        auto c=pixel(gray,e);
        for(int j=0;j<3;++j) {
            float expected=(i==0 || i==4 || i==j+1) ? .77f:.61f;
            require(std::abs(c[j]/65535.f-expected)<.00005f);
        }
    }
}

static void check_camera() {
    dd::Image im{8,8,{}};
    auto& camera=im.camera;
    camera.to_rgb={{{1.6f,-.6f,0},{-.1f,1.2f,-.1f},{0,-.2f,1.2f}}};
    camera.valid=dd::camera::invert(camera.to_rgb,camera.from_rgb);
    require(camera.valid);
    auto sample=dd::camera::multiply(camera.to_rgb,{.175f,.20f,.235f});
    for(int i=0;i<64;++i) im.rgb.insert(im.rgb.end(),sample.begin(),sample.end());
    dd::Edits e; e.process=10;
    require(dd::white_balance(im,sample,e));
    std::uint16_t row[24];
    dd::render_row(im,e,0,row);
    require(std::abs(int(row[0])-row[1])<=1 && std::abs(int(row[1])-row[2])<=1);
    auto film=e;
    film.process=11; film.look=dd::Look::velvia50;
    dd::render_row(im,film,0,row);
    require(std::abs(int(row[0])-row[1])<=1 && std::abs(int(row[1])-row[2])<=1);
    float temperature=e.temperature;
    im.rgb[0]=1; im.rgb[1]=im.rgb[2]=0;
    require(dd::auto_white_balance(im,e) && std::abs(e.temperature-temperature)<.51f);
    require(!dd::white_balance(im,{1,1,1},e));
    require(!dd::auto_white_balance({4,4,std::vector<float>(48,0)},e));
    camera.wb_applied=true;
    require(dd::white_balance(im,sample,e));
    dd::render_row(im,e,1,row);
    require(std::abs(int(row[0])-row[2])<=1);
    e.temperature=e.tint=0;
    auto neutral=pixel(sample,e);
    e.look=dd::Look::color;
    require(pixel(sample,e)!=neutral);
    e.look_amount=0;
    require(pixel(sample,e)==neutral);
    e.look=dd::Look::mono;
    auto mono=pixel(sample,e);
    require(mono[0]==mono[1] && mono[1]==mono[2]);
    e.process=7;
    require(pixel(sample,e)==neutral);
}

static void check_wide_process() {
    dd::Edits e;
    e.process=11;
    dd::Image ramp{4097,1,{}};
    for(int i=0;i<ramp.width;++i) ramp.rgb.insert(ramp.rgb.end(),3,i/2048.f);
    std::vector<std::uint16_t> row(ramp.rgb.size());
    for(float strength:{-100.f,-50.f,0.f,50.f,100.f}) {
        e.parametric={strength,-strength,strength,-strength};
        e.splits={10,36,82};
        e.highlights=strength; e.shadows=-strength; e.whites=strength;
        e.contrast=strength; e.blacks=-strength;
        require(dd::sample_parametric(e,0)==0 && dd::sample_parametric(e,1)==1);
        float previous=0;
        for(int i=0;i<ramp.width;++i) {
            float v=dd::sample_parametric(e,i/4096.f);
            require(v>=previous && v<=1);
            previous=v;
        }
        for(bool hdr:{false,true}) {
            e.hdr=hdr;
            dd::render_row(ramp,e,0,row.data());
            for(size_t i=3;i<row.size();i+=3)
                require(row[i]>=row[i-3] && row[i]==row[i+1] && row[i]==row[i+2]);
        }
    }
    e={}; e.process=11; e.parametric[1]=100;
    float mapped=dd::sample_parametric(e,.37f);
    require(mapped>.37f);
    e.points[4]={{0,0},{.5f,.59f},{1,1}};
    auto result=pixel({linear(.37f),linear(.37f),linear(.37f)},e);
    require(std::abs(result[0]/65535.f-dd::sample_points(e.points[4],mapped))<.0001f);
    e.splits[1]=e.splits[0];
    try {dd::sample_parametric(e,.5f);require(false);} catch(const std::invalid_argument&) {}
    e={}; e.process=11;
    auto gray=dd::hue_weights({}, {.2f,.2f,.2f},e);
    require(gray==std::array<float,8>{});
    auto weights=dd::hue_weights({}, {.43f,.15f,.045f},e);
    float sum=0; int active=0;
    for(float w:weights) {sum+=w; active+=w>0;}
    require(std::abs(sum-1)<1e-6f && active==2);
    dd::Image scene{2,2,{.025f,.02f,.01f, .22f,.19f,.17f, .03f,.025f,.026f, .45f,.35f,.32f}};
    e.temperature=10; e.geometry.turns=1; e.recover=false;
    require(dd::auto_light_color(scene,e));
    require(!e.recover); // A normal bitmap has no camera channels to reconstruct.
    require(e.exposure && e.contrast && e.whites && e.blacks && e.shadows && e.highlights &&
            e.saturation && e.vibrance && e.temperature==10 && e.geometry.turns==1);
    auto again=e;
    require(dd::auto_light_color(scene,again) && again==e);
    require(!dd::auto_light_color({1,1,{0,0,0}},again) && again==e);
}

static void check_camera_reference() {
    dd::Camera camera;
    camera.valid=true;
    camera.to_rgb=camera.from_rgb={{{1,0,0},{0,1,0},{0,0,1}}};
    std::vector<dd::camera::Triplet> scene,reference;
    dd::Edits e; e.process=11; e.raw_base=true;
    dd::tone::Basic natural(e);
    for(int i=0;i<1024;++i) {
        float x=.002f+i*.00045f;
        scene.push_back({x,x,x});
        float y=natural.tone(x,1);
        float encoded=1.055f*std::pow(std::min(1.f,y*1.2f),1/2.4f)-.055f;
        reference.push_back({encoded,encoded,encoded});
    }
    dd::camera::fit_reference(camera,scene,reference);
    require(camera.reference.valid);
    for(const auto& curve:camera.reference.curves) {
        require(curve.front()==0 && curve.back()==1 && curve[8]>.52f);
        for(int i=1;i<=16;++i) require(curve[i]>curve[i-1] && curve[i]-curve[i-1]<.101f);
    }
    e.camera_match=true;
    dd::tone::Basic match(e,true,true,&camera.reference);
    auto p=scene[320].data();
    require(match.apply(p).r>natural.apply(p).r && match.apply(p,4).r==natural.apply(p,4).r);
    std::reverse(reference.begin(),reference.end());
    dd::camera::fit_reference(camera,scene,reference);
    require(!camera.reference.valid);
    for(auto& s:scene) s[0]*=1.5f;
    std::reverse(reference.begin(),reference.end());
    dd::camera::fit_reference(camera,scene,reference);
    require(!camera.reference.valid);
}

static void check_raw_rendering() {
    dd::Image im{100,1,std::vector<float>(300)};
    im.camera.to_rgb=im.camera.from_rgb={{{1,0,0},{0,1,0},{0,0,1}}};
    im.camera.valid=true;
    for(int i=0;i<100;++i) {
        float y=i>=98?1.3f+.5f*(i-98):.004f+.0005f*i;
        im.rgb[3*i]=y*1.15f; im.rgb[3*i+1]=y; im.rgb[3*i+2]=y*.9f;
    }
    dd::Edits base; base.process=11;
    im.camera.reference.valid=true;
    dd::raw_defaults(im,base);
    require(!base.camera_match);
    require(base.raw_base && base.raw_standard && base.highlight_curve && !base.exposure && base.look==dd::Look::neutral);
    auto natural=dd::tone::Basic(base);
    require(natural.tone(.01f,1)<.01f && natural.tone(.12f,1)>.25f);
    require(natural.tone(2,4)==2);
    for(float highlight:{-100.f,-40.f,0.f,75.f}) {
        auto e=base; e.highlights=highlight;
        dd::tone::Basic t(e);
        require(t.tone(.06f,1)==natural.tone(.06f,1));
        e.highlight_curve=false;
        require(t.tone(2,4)==dd::tone::Basic(e).tone(2,4));
        float prev=0;
        for(int i=1;i<=4000;++i) {
            float y=t.tone(i*.001f,1);
            require(y>prev && y<1);
            prev=y;
        }
    }
    auto automatic=base;
    require(dd::auto_light_color(im,automatic) && automatic.exposure>1 && automatic.highlights<0);
    require(automatic.vibrance==0 && automatic.saturation==0 && !automatic.camera_match);
    auto same=automatic;
    im.camera.reference.valid=false;
    require(dd::auto_light_color(im,same) && same==automatic);
    im.camera.reference.valid=true;
    auto matched=base; matched.camera_match=true;
    require(dd::auto_light_color(im,matched) && matched.camera_match);
    require(matched.vibrance!=0 || matched.saturation!=0);
    matched.hdr=true;
    auto hdr=base; hdr.hdr=true;
    require(dd::auto_light_color(im,hdr) && dd::auto_light_color(im,matched));
    hdr.camera_match=true;
    require(hdr==matched);
    for(int i=0;i<=dd::last_look;++i) {
        auto before=base, after=automatic;
        before.look=after.look=dd::Look(i);
        before.film_print=after.film_print=true;
        require(dd::auto_light_color(im,before) && before==after);
        require(dd::auto_light_color(im,before) && before==after);
    }
    const float sample[]{.15f,.08f,.045f};
    auto film=automatic; film.look=dd::Look::pro400h;
    auto styled=dd::tone::Basic(film).apply(sample);
    auto expected=dd::tone::Film(film).apply(dd::tone::Basic(automatic).apply(sample));
    require(styled.r==expected.r && styled.g==expected.g && styled.b==expected.b);
    im.camera.valid=false;
    uint16_t a[300],b[300];
    dd::render_row(im,film,0,a);
    film.raw_base=false;
    dd::render_row(im,film,0,b);
    require(std::equal(a,a+300,b));
}

static void check_standard_rendering() {
    dd::Image im{100,1,std::vector<float>(300,.025f)};
    im.camera.valid=true;
    im.camera.to_rgb=im.camera.from_rgb={{{1,0,0},{0,1,0},{0,0,1}}};
    dd::Edits standard; standard.process=11;
    dd::raw_defaults(im,standard);
    auto neutral=standard; neutral.raw_standard=false;
    dd::tone::Basic s(standard),n(neutral);
    float previous=-1;
    for(int i=0;i<=1000;++i) {
        float p[]{i*.002f,i*.002f,i*.002f};
        auto v=s.apply(p);
        require(v.r>previous && v.r<1 && std::abs(v.r-v.g)+std::abs(v.r-v.b)<1e-6f);
        require(s.apply(p,4).r==n.apply(p,4).r);
        previous=v.r;
    }
    // Dark red lettering on diffuse yellow, with a small bright light.
    const float yellow[]{.20f,.13f,.047f},red[]{.108f,.030f,.031f};
    require(s.apply(yellow).luma()-s.apply(red).luma()>n.apply(yellow).luma()-n.apply(red).luma());
    for(int x=72;x<99;++x) std::copy_n(x%2?yellow:red,3,im.rgb.data()+3*x);
    std::fill_n(im.rgb.data()+297,3,1.f);
    auto a=standard;
    require(dd::auto_light_color(im,a) && a.exposure<.65f);
    auto adjusted=dd::natural_target(im,a);
    require(adjusted.exposure==a.exposure && adjusted.highlights==a.highlights);
    require(dd::natural_target(im,adjusted)==adjusted);
    auto goal=dd::natural_target(im,standard);
    require(goal.contrast>0 && goal.texture>0 && goal.clarity>0 && goal.blacks<=0);
    require(dd::natural_target(im,goal)==goal);
    require(dd::natural_amount(standard,goal,0)==standard);
    require(dd::natural_amount(standard,goal,100)==goal);
    auto half=dd::natural_amount(standard,goal,50);
    require(2*half.texture==goal.texture && 2*half.clarity==goal.clarity && 2*half.blacks==goal.blacks);
    auto film=standard;
    film.look=goal.look=dd::Look::velvia50;
    film.film_print=goal.film_print=true;
    require(dd::natural_target(im,film)==goal);
    film.clarity=-20; film.contrast=40; film.exposure=-.35f;
    auto manual=dd::natural_target(im,film);
    require(manual.clarity==-20 && manual.contrast==40 && manual.exposure==film.exposure);
}

static void check_raw_highlights() {
    dd::Image im{100,1,std::vector<float>(300,.028f)};
    im.camera.to_rgb=im.camera.from_rgb={{{1,0,0},{0,1,0},{0,0,1}}};
    im.camera.valid=true;
    dd::Edits old; old.process=11; old.raw_base=true;
    auto dim=old;
    require(dd::auto_light_color(im,dim) && dim.exposure>.9f);
    // The subject and the sign stay put. Only the size of the window changes.
    std::fill_n(im.rgb.data()+99*3,3,2.5f);
    auto sign=old;
    require(dd::auto_light_color(im,sign) && std::abs(sign.exposure-dim.exposure)<.15f);
    std::fill_n(im.rgb.data()+85*3,14*3,.40f);
    auto window=old;
    require(dd::auto_light_color(im,window) && window.highlight_curve);
    require(window.exposure>0 && window.exposure<.65f && window.highlights<0);
    require(window.shadows>sign.shadows);
    auto again=window;
    require(dd::auto_light_color(im,again) && again==window);

    // At the previously saved +1.60 EV, the print shoulder used to leave
    // less than five display levels across the whole highlight slider.
    old.look=dd::Look::velvia50; old.film_print=true;
    old.film_halo=old.film_grain=0;
    old.exposure=1.60f;
    auto print=[&](float h,bool curve) {
        dd::Edits e=old; e.highlights=h; e.highlight_curve=curve;
        std::array<uint16_t,300> row{};
        dd::render_row(im,e,0,row.data());
        return row;
    };
    auto left=print(-100,true), center=print(0,true), right=print(100,true);
    require(center==print(0,false));
    int green=90*3+1;
    require(left[green]+12*257<center[green] && center[green]+12*257<right[green]);
    require(left[green]<left[99*3+1] && left[green]<print(-100,false)[green]);

    // One sample crossing either metering percentile must not switch scenes.
    im.height=100;
    auto meter=[&](float mid,int count,float peak) {
        im.rgb.assign(30000,mid);
        std::fill_n(im.rgb.data(),count*3,peak);
        auto e=old;
        require(dd::auto_light_color(im,e));
        return e;
    };
    auto a=meter(.005f,1000,.40f), b=meter(.005f,1001,.40f);
    require(std::abs(a.exposure-b.exposure)<.04f);
    a=meter(.23f,50,2.5f); b=meter(.23f,51,2.5f);
    require(std::abs(a.whites-b.whites)<=2 && std::abs(a.highlights-b.highlights)<=2);
}

static void check_raw_scene_contrast() {
    dd::Image im{100,1,std::vector<float>(300)};
    im.camera.valid=true;
    im.camera.to_rgb=im.camera.from_rgb={{{1,0,0},{0,1,0},{0,0,1}}};
    dd::Edits base; base.process=11;
    dd::raw_defaults(im,base);
    auto set=[&](int x,float level){std::fill_n(im.rgb.data()+3*x,3,level);};
    // Diffuse white behind a darker subject. Colored light and overrange
    // windows at the same location must still receive highlight protection.
    for(int x=0;x<100;++x) set(x,x<24?.04f:x<65?.36f:x<98?.82f:1.36f);
    auto paper=base;
    require(dd::auto_light_color(im,paper) && paper.exposure>-.05f && paper.highlights>=-1);
    std::array<uint16_t,300> row{};
    dd::render_row(im,paper,0,row.data());
    require(row[150]<row[240] && row[240]<row[297] && row[297]<65535);
    // Neutral high-key metering must not defeat the highlight shoulder if
    // one channel clips over an appreciable part of the image.
    for(int x=65;x<70;++x) {
        im.rgb[3*x]=1.4f;
        im.rgb[3*x+1]=.62f;
    }
    auto reflection=base;
    require(dd::auto_light_color(im,reflection) && reflection.highlights<paper.highlights);
    require(reflection.exposure==paper.exposure && reflection.shadows==paper.shadows);
    for(int x=65;x<70;++x) set(x,.82f);
    for(int x=65;x<98;++x) im.rgb[3*x+2]=0;
    auto lamps=base;
    require(dd::auto_light_color(im,lamps) && lamps.exposure<-.15f && lamps.highlights<0);
    for(int x=65;x<100;++x) set(x,x<98?.82f:2.5f);
    auto windows=base;
    require(dd::auto_light_color(im,windows) && windows.exposure<-.15f && windows.highlights<0);

    // Mix veiling light into the same neutral ramp. Stronger haze merits
    // more separation, but a narrow noise band has no detail to enhance.
    auto hazy=[&](float t) {
        for(int x=0;x<100;++x) set(x,std::lerp(.33f,.012f+.005f*x,t));
        return dd::natural_target(im,base);
    };
    require(hazy(1).dehaze==0);
    auto thin=hazy(.78f), fog=hazy(.58f);
    require(thin.dehaze>0 && fog.dehaze>thin.dehaze && fog.dehaze<=36);
    require(dd::natural_target(im,fog)==fog);
    require(dd::natural_amount(base,fog,50).dehaze==.5f*fog.dehaze);
    auto span=[&](const dd::Edits& e) {
        dd::render_row(im,e,0,row.data());
        return row[285]-row[15];
    };
    require(span(fog)>span(base)+10*257);
    for(float amount:{-10.f,5.f}) {
        auto manual=base; manual.dehaze=amount;
        require(dd::natural_target(im,manual).dehaze==amount);
    }
    auto neutral=base; neutral.raw_standard=false;
    require(dd::natural_target(im,neutral).dehaze==0);
    for(float level:{.12f,.56f}) {
        for(int x=0;x<100;++x) set(x,level+.001f*(x%2));
        require(dd::natural_target(im,base)==base);
    }
}

static void check_auto_meter() {
    // A bright window must not lock a flat, dark subject at zero compensation.
    dd::Image scene{100,1,std::vector<float>(300)};
    auto set=[&](int x,float level){ std::fill_n(scene.rgb.data()+3*x,3,level); };
    for(int x=0;x<98;++x) set(x,.035f+.0015f*x);
    set(98,1.2f); set(99,1.8f);
    dd::Edits e; e.process=11;
    uint16_t before[300],after[300];
    dd::render_row(scene,e,0,before);
    require(dd::auto_light_color(scene,e) && e.exposure>0 && e.highlights<0 && e.blacks<0);
    dd::render_row(scene,e,0,after);
    require(after[150]>before[150] && after[270]-after[30]>before[270]-before[30]);
    require(after[0]>0 && after[294]<after[297] && after[297]<65535);
    require(e.vibrance==0 && e.saturation==0 && after[150]==after[151] && after[151]==after[152]);
    set(98,.185f); set(99,.19f);
    require(dd::auto_light_color(scene,e));
    auto film=e;
    film.look=dd::Look::pro400h;
    film.texture=18; film.hsl[2].hue=12;
    require(dd::auto_light_color(scene,film) && film.look==dd::Look::pro400h &&
            film.texture==18 && film.hsl[2].hue==12 && film.exposure<e.exposure);
    auto second=film;
    require(dd::auto_light_color(scene,second) && second==film);

    // Reframing a split subject and sky by two pixels must not jump a stop.
    for(int x=0;x<100;++x) set(x,x<49?.05f:.68f);
    require(dd::auto_light_color(scene,e));
    auto first=e;
    set(49,.05f); set(50,.05f);
    require(dd::auto_light_color(scene,e) && std::abs(e.exposure-first.exposure)<.3f);
    e.geometry.right=.45;
    require(dd::auto_light_color(scene,e) && e.exposure>1 && e.geometry.right==.45);
    e.geometry={}; e.geometry.left=.55;
    require(dd::auto_light_color(scene,e) && e.exposure<0 && e.exposure>-1);
    e.geometry={};
    for(int x=0;x<100;++x) set(x,.001f+.00015f*x);
    require(dd::auto_light_color(scene,e) && e.exposure<=1.1f && e.blacks<=0);
    dd::render_row(scene,e,0,after);
    require(after[0]>0 && after[0]<after[3]);
}

static void check_looks() {
    dd::Edits base;
    require(dd::styled(base,0,100)==base);
    base.process=11;
    base.exposure=-.7f; base.temperature=14; base.geometry.turns=1;
    base.locals.emplace_back(); base.curves[0][2]=.43f;
    base.grades[1].hue=359; base.grades[1].saturation=12;
    require(dd::styled(base,-1,90)==base && dd::styled(base,6,90)==base);
    dd::Image colors{3,1,{.6f,.3f,.2f, .02f,.04f,.2f, .09f,.16f,.1f}};
    std::array<std::array<uint16_t,9>,dd::look_names.size()> pixels{};
    for(size_t i=0;i<pixels.size();++i) {
        require(dd::styled(base,i,0)==base && dd::styled(base,i,NAN)==base);
        auto e=dd::styled(base,i,100);
        require(e!=base && e==dd::styled(base,i,130));
        require(e.exposure==base.exposure && e.temperature==base.temperature && e.geometry==base.geometry);
        require(e.locals==base.locals && e.curves==base.curves);
        e.geometry={}; e.locals.clear();
        dd::render_row(colors,e,0,pixels[i].data());
        for(size_t j=0;j<i;++j) require(pixels[j]!=pixels[i]);
    }
    auto& mono=pixels.back();
    for(int i=0;i<9;i+=3) require(mono[i]==mono[i+1] && mono[i]==mono[i+2]);
    base.shadows=98;
    require(dd::styled(base,0,75).shadows==100);
}

static void check_natural() {
    dd::Edits base;
    base.process=11;
    dd::Image backlit{100,1,{}},night{100,1,{}};
    for(int x=0;x<100;++x) {
        backlit.rgb.insert(backlit.rgb.end(),3,x<60?.022f:x<80?.31f:1.05f);
        night.rgb.insert(night.rgb.end(),3,x<96?.004f:.95f);
    }
    auto row=[](const dd::Image& im,const dd::Edits& e) {
        std::vector<std::uint16_t> result(3*dd::output_size(im,e.geometry).width);
        dd::render_row(im,e,0,result.data());
        return result;
    };
    auto target=dd::natural_target(backlit,base);
    require(target.shadows>0 && target.highlights<0 && target.vibrance==0);
    auto half=dd::natural_amount(base,target,50);
    auto original=row(backlit,base),middle=row(backlit,half),final=row(backlit,target);
    require(original.front()<middle.front() && middle.front()<final.front());
    require(original.back()>middle.back() && middle.back()>final.back());
    for(float amount:{0.f,25.f,50.f,75.f,100.f,50.f,0.f}) {
        auto e=dd::natural_amount(base,target,amount);
        auto pixels=row(backlit,e);
        if(amount==0) require(e==base && pixels==original);
        if(amount==50) require(e==half && pixels==middle);
        if(amount==100) require(e==target && pixels==final);
        for(size_t i=0;i<pixels.size();i+=3) require(pixels[i]==pixels[i+1] && pixels[i+1]==pixels[i+2]);
        require(std::abs(e.shadows-amount*.01f*target.shadows)<.0001f);
    }
    require(dd::natural_amount(base,target,-10)==base);
    require(dd::natural_amount(base,target,110)==target);
    try {dd::natural_amount(base,target,NAN);require(false);} catch(const std::invalid_argument&) {}
    try {dd::natural_target({},base);require(false);} catch(const std::invalid_argument&) {}
    auto low=dd::natural_target(night,base);
    require(low.exposure<=.05f && row(night,low)[0]<1.10f*row(night,base)[0]);
    auto noisy=night;
    for(size_t i=0;i<noisy.rgb.size();i+=3) noisy.rgb[i]+=(i%2?1:-1)*.0008f;
    auto noise=[](const auto& p){return std::abs(int(p[0])-p[1]);};
    auto quiet=dd::natural_target(noisy,base);
    require(quiet.vibrance==0 && noise(row(noisy,quiet))<=1.1*noise(row(noisy,base)));
    require(dd::natural_target({1,1,{0,0,0}},base)==base);
    require(dd::natural_target({1,1,{1,1,1}},base)==base);

    dd::Image muted{1,1,{.11f,.16f,.19f}},warm{1,1,{.46f,.23f,.14f}},red{1,1,{.98f,.015f,.01f}};
    auto vivid=dd::natural_target(red,base),skin=dd::natural_target(warm,base),boost=dd::natural_target(muted,base);
    require(boost.vibrance>skin.vibrance && skin.vibrance>=0 && vivid.vibrance==0);
    require(boost.contrast>0 && row(red,vivid)[0]<65535);
    // The same dark foreground should get less gain in a low-key scene
    // than it gets against a bright sky. Muted daylight still gets color.
    dd::Image lowKey{5,1,{.003f,.006f,.01f}};
    for(int i=0;i<4;++i) lowKey.rgb.insert(lowKey.rgb.end(),muted.rgb.begin(),muted.rgb.end());
    auto protectedLow=dd::natural_target(lowKey,base);
    require(protectedLow.vibrance<=1 && boost.vibrance>=10);
    require(protectedLow.shadows>0 && protectedLow.shadows<=15);
    std::fill_n(lowKey.rgb.end()-3,3,1.f);
    auto brightSky=dd::natural_target(lowKey,base);
    require(brightSky.shadows>2*protectedLow.shadows && brightSky.highlights<0);
    for(auto photo:{&warm,&red}) {
        auto to=dd::natural_target(*photo,base);
        auto chroma=[](const auto& p) {return 1.f-float(p[2])/p[0];};
        for(float amount:{0.f,25.f,50.f,75.f,100.f}) {
            auto after=row(*photo,dd::natural_amount(base,to,amount));
            require(std::abs(chroma(after)-chroma(row(*photo,base)))<.01f);
        }
    }
    // Meter the visible crop and the currently rendered recipe, not just
    // the source pixels. Applying a zero amount must not reset prior work.
    auto selected=base;
    selected.geometry.right=.5;
    auto dark=dd::natural_target(backlit,selected);
    require(dark.highlights==0 && dark.shadows!=target.shadows);
    dd::Edits local=base;
    auto& mask=local.locals.emplace_back();
    mask.kind=dd::LocalKind::brush;
    mask.path={{.5f,.5f}}; mask.radius=.5f; mask.feather=0; mask.exposure=4;
    dd::Image subject{32,32,std::vector<float>(32*32*3,.13f)};
    auto metered=dd::natural_target(subject,local);
    require(metered.highlights<dd::natural_target(subject,base).highlights && metered.locals==local.locals);
    selected.exposure=1.1f; selected.contrast=-42; selected.saturation=13;
    selected.temperature=15; selected.tint=8; selected.hdr=true; selected.headroom=3;
    selected.geometry.flip_x=true;
    selected.points[4]={{0,0},{.4f,.5f},{1,1}};
    selected.hsl[1].saturation=-17;
    selected.locals.emplace_back().b={1,1};
    selected.locals[0].exposure=-.75f;
    selected.locals[0].name="Foreground";
    auto t=dd::natural_target(backlit,selected);
    require(std::abs(t.exposure-selected.exposure)<=.251f && t.contrast<0);
    auto midpoint=dd::natural_amount(selected,t,50);
    for(auto field:{&dd::Edits::exposure,&dd::Edits::contrast,&dd::Edits::highlights,
                    &dd::Edits::shadows,&dd::Edits::whites,&dd::Edits::vibrance}) {
        require(std::abs(midpoint.*field-.5f*(selected.*field+t.*field))<.0001f);
        midpoint.*field=selected.*field;
    }
    require(midpoint==selected && dd::natural_amount(selected,t,0)==selected);
    selected.v3=false; selected.modern=false; selected.process=7; selected.hdr=false;
    auto legacy=dd::natural_target(backlit,selected);
    require(!legacy.v3 && !legacy.modern && legacy.whites==selected.whites && legacy.process==7);
}

static void check_film_profiles() {
    static_assert(int(dd::Look::neutral)==0 && int(dd::Look::color)==1 && int(dd::Look::mono)==2);
    static_assert(dd::last_look==22);
    dd::Image chart{9,1,{
        .46f,.23f,.14f, .18f,.18f,.18f, .68f,.03f,.02f,
        .06f,.46f,.07f, .02f,.07f,.52f, .08f,.31f,.36f,
        .52f,.34f,.06f, .20f,.05f,.33f, .01f,.03f,.06f}};
    auto render=[&](const dd::Edits& e) {
        std::array<uint16_t,27> data{};
        dd::render_row(chart,e,0,data.data());
        return data;
    };
    dd::Image ramp{4097,1,{}};
    for(int x=0;x<ramp.width;++x) ramp.rgb.insert(ramp.rgb.end(),3,x/1024.f);
    std::vector<float> hdr(ramp.rgb.size());
    std::vector<uint16_t> sdr(ramp.rgb.size());
    dd::Edits base; base.process=11;
    auto neutral=render(base);
    std::array<decltype(neutral),20> standard{};
    for(int id=3;id<=dd::last_look;++id) {
        auto e=base;
        e.look=dd::Look(id);
        e.look_amount=0;
        require(render(e)==neutral);
        e.process=10; e.look_amount=100;
        require(render(e)==render(dd::Edits{.process=10}));
        e.process=11;
        auto saved=e;
        auto full=render(e);
        require(e==saved && full!=neutral && full==render(e));
        for(int j=3;j<id;++j) require(standard[j-3]!=full);
        standard[id-3]=full;
        e.look_amount=50;
        auto half=render(e);
        require(half!=neutral && half!=full);
        e.look_amount=200;
        auto twice=render(e);
        require(twice!=full);
        if(id>=19) {
            require(half[0]>half[2]);
            for(auto result:{full,twice})
                for(size_t i=0;i<result.size();i+=3)
                    require(result[i]==result[i+1] && result[i]==result[i+2]);
            auto band=dd::hue_band({.46f,.23f,.14f},e);
            require(band>=0);
            e.hsl[band].luminance=45;
            auto lifted=render(e);
            require(lifted[0]>twice[0] && lifted[0]==lifted[1] && lifted[0]==lifted[2]);
            e.hsl={};
            e.grades[1]={220,65,1}; e.curves[3][2]=.64f; e.grain=12;
            auto edited=render(e);
            require(edited!=twice && edited[0]==edited[1] && edited[0]==edited[2]);
        } else {
            // Warm colors stay ordered and avoid dramatic saturation jumps.
            require(full[0]>full[1] && full[1]>full[2]);
            require(std::abs(float(full[2])/full[0]-float(neutral[2])/neutral[0])<.10f);
        }
        e=saved;
        for(float amount:{50.f,100.f,200.f}) {
            e.look_amount=amount;
            dd::render_row(ramp,e,0,sdr.data());
            dd::render_hdr_row(ramp,e,0,hdr.data());
            for(size_t i=0;i<sdr.size();i+=3) {
                require(sdr[i]==sdr[i+1] && sdr[i]==sdr[i+2]);
                require(hdr[i]==hdr[i+1] && hdr[i]==hdr[i+2] && std::isfinite(hdr[i]));
                if(i) require(sdr[i]>=sdr[i-3] && hdr[i]>=hdr[i-3]);
            }
            require(hdr[3*2048]>1 && hdr.back()>hdr[3*2048]);
        }
    }
    // Zero strength also preserves a prior manual recipe through the slow path.
    base.exposure=.25f; base.temperature=15; base.contrast=-33; base.grades[1]={120,18,2};
    base.curves[2][2]=.42f; base.hsl[0].saturation=-12; base.hdr=true;
    for(auto look:{dd::Look::portra400,dd::Look::acros100}) {
        auto e=base; e.look=look; e.look_amount=0;
        require(render(e)==render(base));
    }
}

int main() {
    check_film_profiles();
    check_natural();
    check_looks();
    dd::Image im{3,1,{.18f,.18f,.18f, 1,0,0, 0,0,1.5f}};
    uint16_t a[9]{}, b[9]{};
    dd::render_row(im,{},0,a);
    require(std::abs(a[0]-30235)<3 && a[1]==a[0] && a[3]==65535 && a[4]==0 && a[8]==65535);
    dd::render_row(im,{.exposure=-1},0,b);
    require(b[0]<a[0] && b[8]<65535 && b[8]>b[3]);
    dd::render_row(im,{.temperature=30},0,b);
    require(b[0]>b[1] && b[1]>b[2]);
    dd::render_row(im,{.saturation=-100},0,b);
    require(b[3]==b[4] && b[4]==b[5] && b[3]>0);
    auto p=dd::preview(im,1);
    require(p.width==1 && p.height==1 && std::abs(p.rgb[0]-1.18f/3)<.0001f);
    require(im.rgb.back()==1.5f);
    try { dd::render_row(im,{},1,b); return 1; } catch (const std::invalid_argument&) {}
    try { dd::preview({3,3,{}},3); return 1; } catch (const std::invalid_argument&) {}
    try { dd::develop_span(nullptr,1,{},b); return 1; } catch (const std::invalid_argument&) {}
    check_wide_process();
    check_auto_meter();
    check_camera_reference();
    check_raw_rendering();
    check_standard_rendering();
    check_raw_highlights();
    check_raw_scene_contrast();
    check_camera();
    check_tone();
    check_curves();
    check_mixer();
    check_v3_tone();
    check_v3_color();
    check_free_curves();
    std::cout<<"preview, legacy rendering, tone, white balance, curves, mixer and grading passed\n";
}
