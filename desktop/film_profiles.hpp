#pragma once

// Original paper sleeves. The numeric index is the Look value minus three.
struct FilmArt {
    struct Sleeve {
        const char *name,*stock,*speed;
        unsigned base,accent,ink;
    };
    static constexpr std::array<Sleeve,20> sleeves{{
        {"柔光人像 160", "Portra","160", 0xf7e4cb,0xf9a372,0x713d34},
        {"暖調人像 400", "Portra","400", 0xffdfae,0xe96554,0x702737},
        {"暮色人像 800", "Portra","800", 0x4c2f58,0xf29b81,0xffedce},
        {"清透人像 400H","Pro","400H",   0xe4f0ce,0x58cfa0,0x174c42},
        {"金色時光 200", "Gold","200",   0xffdc4d,0xf26632,0x6b2825},
        {"活力日常 400", "UltraMax","400",0x163e82,0xffad42,0xfff6d8},
        {"翠綠日常 400", "Superia","400",0x008465,0x8de8b5,0xffffff},
        {"清新日光 200", "C200","200",    0xe3f2d0,0x8ccb66,0x17493f},
        {"鮮明風景 100", "Ektar","100",  0x9e192c,0xff9460,0xfff3d8},
        {"濃彩風景 50",  "Velvia","50",  0x4a1d63,0xe8519a,0xffe6fd},
        {"晴空風景 100F","Provia","100F", 0x184ca1,0x41d0d4,0xf3fafb},
        {"柔和風景 100F","Astia","100F",  0xf6e0f1,0xbca5de,0x493953},
        {"霓虹夜色 800T","800T","800",    0x092e40,0xe75e4a,0xbdfaf5},
        {"日光電影 250D","Vision 3","250D",0x112a39,0xfbbb5d,0xffe4b0},
        {"鎢絲電影 500T","Vision 3","500T",0x182137,0x7ad2dc,0xcbe8fc},
        {"復古電影 64",  "Kodachrome","64",0x78272d,0xffb347,0xfbe4ac},
        {"經典銀鹽 400", "Tri-X","400",  0x282928,0xbfc2bf,0xffedc2},
        {"街頭黑白 400", "HP5 Plus","400",0xf2eee4,0x7da68b,0x181e20},
        {"細緻黑白 100", "Acros","100",  0x294044,0x95b5b7,0xe3efee},
        {"高感黑白 3200","Delta","3200", 0x202028,0xae9acd,0xe8e4f2}
    }};
    static void color(cairo_t* c,unsigned rgb,double alpha=1) {
        cairo_set_source_rgba(c,((rgb>>16)&255)/255.,((rgb>>8)&255)/255.,(rgb&255)/255.,alpha);
    }
    static void draw(GtkDrawingArea*,cairo_t* c,int w,int h,gpointer data) {
        int i=GPOINTER_TO_INT(data);
        const auto& s=sleeves[i];
        cairo_save(c);
        double scale=std::min(w/112.,h/192.);
        cairo_translate(c,(w-112*scale)/2,(h-192*scale)/2);
        cairo_scale(c,scale,scale);
        auto rect=[&](double x,double y,double width,double height) {
            cairo_rectangle(c,x,y,width,height);cairo_fill(c);
        };
        auto gradient=[&](double x,double width,double y,double height,bool metal){
            auto* g=cairo_pattern_create_linear(x,0,x+width,0);
            auto stop=[&](double t,double v,double a){cairo_pattern_add_color_stop_rgba(g,t,v,v,v,a);};
            if(metal) {
                stop(0,.035,1);stop(.08,.15,1);stop(.2,.058,1);stop(.48,.012,1);
                stop(.62,.115,1);stop(.68,.39,1);stop(.77,.23,1);stop(.83,.055,1);stop(1,.012,1);
            } else {
                stop(0,0,.48);stop(.08,0,.19);stop(.24,0,.04);stop(.29,1,.035);
                stop(.32,1,.15);stop(.35,1,.03);stop(.55,1,0);stop(.72,1,.18);
                stop(.82,1,.08);stop(.94,0,.18);stop(1,0,.44);
            }
            cairo_set_source(c,g);rect(x,y,width,height);cairo_pattern_destroy(g);
        };
        color(c,0,.16);rect(7,177,99,11);
        gradient(33,46,5,23,true);
        color(c,0xffffff,.16);rect(34,5,44,1);
        color(c,s.base);rect(8,29,96,148);
        cairo_save(c);
        cairo_translate(c,104,29);cairo_rotate(c,G_PI_2);
        cairo_rectangle(c,0,0,148,96);cairo_clip(c);
        auto print=[&](const char* text,double x,double y,double size,double width,const char* family,bool italic=false) {
            cairo_select_font_face(c,family,italic?CAIRO_FONT_SLANT_ITALIC:CAIRO_FONT_SLANT_NORMAL,CAIRO_FONT_WEIGHT_BOLD);
            cairo_set_font_size(c,size);
            cairo_text_extents_t ext{};cairo_text_extents(c,text,&ext);
            cairo_save(c);cairo_translate(c,x,y);
            cairo_scale(c,std::min(1.,width/std::max(1.,ext.width)),1);
            cairo_move_to(c,-ext.x_bearing,0);cairo_show_text(c,text);cairo_restore(c);
        };
        color(c,s.accent);
        switch(i/4) {
        case 0:
            for(int k=0;k<5;++k) {
                color(c,s.accent,.14+.05*k);
                cairo_arc(c,156,84,82-12*k,0,2*G_PI);cairo_fill(c);
            }
            color(c,s.accent);rect(0,86,148,10);
            break;
        case 1:
            for(int k=0;k<4;++k) {
                color(c,s.accent,1-.2*k);
                cairo_move_to(c,78+k*18,96);cairo_rel_line_to(c,51,-75);cairo_rel_line_to(c,11,0);
                cairo_rel_line_to(c,-51,75);cairo_close_path(c);cairo_fill(c);
            }
            break;
        case 2:
            for(int k=0;k<4;++k) {
                color(c,s.accent,.23+.16*k);
                cairo_move_to(c,0,82+k*4);cairo_line_to(c,55,48+k*7);cairo_line_to(c,81,67+k*6);
                cairo_line_to(c,124,33+k*12);cairo_line_to(c,148,59+k*9);cairo_line_to(c,148,96);
                cairo_line_to(c,0,96);cairo_close_path(c);cairo_fill(c);
            }
            break;
        case 3:
            rect(0,0,148,4);rect(0,82,148,14);
            color(c,s.base);for(int k=0;k<13;++k) rect(3+k*12,86,7,6);
            color(c,s.accent,.5);rect(0,21,148,1);
            break;
        case 4:
            for(int k=0;k<24;++k) rect(82+k*3,0,k%4==0?2:1,24-k%6*3);
            rect(0,84,148,3);rect(0,90,148,6);
            break;
        }
        color(c,s.ink);
        print("DD   /   35 MM",10,16,8,81,"Sans");
        print(s.stock,9,53,i/4==3?28:33,130,i<4?"Serif":"Sans",i<8);
        print(s.speed,10,77,20,70,"Sans");
        print(i/4==4?"B&W":"ISO",75,77,8,37,"Sans");
        cairo_restore(c);
        gradient(8,96,29,148,false);
        gradient(4,104,23,9,true);gradient(4,104,176,9,true);
        color(c,0xffffff,.18);rect(5,23,102,1);rect(5,176,102,1);
        color(c,0,.35);rect(8,32,96,2);rect(8,174,96,2);
        cairo_restore(c);
    }
};
