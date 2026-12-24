// SPDX-License-Identifier: GPL-3.0-only
// Copyright (C) 2026 Valentin Radu
//
// rules_patch.hpp - three more rules for iDrive's plugin pages, made at run time out of the car's own rules file.
// iDrive picks a plugin component's widget by the rules in /opt/hmi/data/ro/app/hmigenengine/hmigen_generationrules.pbg
// (protobuf: one message, field 1, of rules, field 1 each; a rule: 3 = the component with its widget (5: 1 name,
// 5 sizes, then widget properties: 10 a text, 11 an int, 16 a float), 4 = the XML tag, 8 = the model's modelType).
// Ours, for a <list> whose raListModel has that modelType:
//   "Language": a name and at the right its value in a box, as Settings > Time/date draws "Time zone". There it is the
//     widget lista1_language2d, whose columns are fixed (the box 398 right of the name, made for Settings' 678 wide
//     pages: on a plugin's 928 wide page it stood in the middle; nothing moves it). So the row is made of the plain
//     list's widget (column7listrowdyn2d), whose columns are properties: 1 the name, 2 .. 4 the box, as the three
//     pictures that widget draws it from (left, middle, right), 5 the value, which starts to the right of the box and
//     is moved back over it (Column5Offset). The car's plain list rule with the sizes' own properties left out (the
//     widths among them: -1, which the list then sets itself) and these added: Column1 / 5TextCuttingStyle 853 / 901 =
//     noCut, Column1Width .. Column5Width 857, 870, 884, 895, 905, Column3TextureWrapU 881 = default (the middle
//     picture as wide as its column), Column5Offset 898, LineHeightMin / Max 2111 / 2107 = 50 (the pictures' height).
//     On the page the box is 816 .. 1106, the value from 826 with room for about 265.
//   "Tick": a row with a tick at its left as iDrive's checkbox rows have it (column 1 a picture of iDrive's own
//     checkbox, column 2 the text). The car's plain list rule (no modelType) with two widget properties added:
//     LeftMarginWidth 2088 = 2 (the row starts where a checkbox row does) and Column1Y 861 = 0.70 (the picture at the
//     text's height).
//   "Choice": a row of two lines with a picture at its left, as Time/date > Time zone's rows (there listb2type2d,
//     whose check mark is the row's own state, which a plugin's list cannot set; listc2type2d is the same row with
//     the picture out of the list: column 1 the mark, 2 the name, 3 what it does). The "HeaderAndDetail" rule with
//     the widget's name changed, the sizes' column properties left out and the Time zone list's properties added
//     (TopTextCuttingStyle 3347 = noCut, BottomTextAlignment 521 = left-top), with BottomFontSize 481 = 32 as there
//     (about 58 letters in a line).
// And one change in the car's own rule for <terminalUI>, our page's type (seeThroughPage). It has BMW's see-through layer
//   for a video source (container "Layer"): a texture over the whole page whose alpha replaces the page's, 0 in it, so a
//   window behind iDrive's shows there and iDrive draws its popups over it. The state's property 49
//   (TERMINALUI_VIDEMODEVISIBLE) switches it. BMW's video service also "unblocks" it (LayerUnblocked 2072, else it is
//   black): on from the start here. The container "Mask" has two pictures over the page's sides ("press MENU to exit"):
//   moved out of the display, they would lie over the phone's picture.
//   BMW's own page of this type is its MirrorLink plugin's (TerminalUIApp): it loses the two pictures as well.
// The three go right after the HeaderAndDetail rule, every other byte of the file as it was. Emulator 2026-12-21 / 22: the
// rows drew that way; without the rules the same lists draw as plain columns.
// No STL (the plugin is built without exceptions). Pure, host-tested (test_rules_patch_host.cpp).
#ifndef NBT_RULES_PATCH_HPP
#define NBT_RULES_PATCH_HPP

#include <stdlib.h>
#include <string.h>

namespace rulespatch {

const char* const kBoxedHint="Language";            // the raListModels' modelType in NbtAndroidAuto.xml
const char* const kBaseHint="HeaderAndDetail";
const char* const kTickHint="Tick";
const unsigned kTickMargin=2088, kTickMarginValue=2, kTickY=861;
const unsigned char kTickYValue[4]={0x33,0x33,0x33,0x3f};   // 0.70f, little-endian
const char* const kChoiceHint="Choice";
const char* const kChoiceWidget="listc2type2d";
const char* const kBannerHint="Banner";
const unsigned kChoiceTopCut=3347, kChoiceBottomAlign=521, kChoiceBottomFont=481, kChoiceBottomFontValue=32;
const unsigned kLayerUnblocked=2072;
const unsigned kTbColHeight=941, kTbColWidth=945, kTbElemVis=1282, kTbEmptyVis=1309, kTbFirstColOff=1459, kTbLeftMargin=2087;
const unsigned char kDisplayWidthFloat[4]={0x00,0x00,0xa0,0x44};   // 1280.0f, little-endian
const int kDisplayWidth=1280, kPageBoxes=6;         // the boxes of "Layer" (2) and "Mask" (4)
const unsigned kTitleWidth=800, kMainX=146, kMainGap=8;
const unsigned kBannerW=380, kBannerH=96;
const unsigned kBoxedCut[2]={853,901};              // Column1TextCuttingStyle, Column5TextCuttingStyle
const unsigned kBoxedWrap=881;                      // Column3TextureWrapU
const struct { unsigned id; int value; } kBoxedNumbers[]={{857,612},{870,54},{884,186},{895,50},{905,10},   // Column1Width ..
                                                          {898,-278},{2111,50},{2107,50}};   // Column5Offset, LineHeightMin / Max

struct Buf { unsigned char* d; size_t n, cap; bool bad; };
inline void bufInit(Buf& b) { b.d=0;b.n=b.cap=0;b.bad=false; }
inline void bufFree(Buf& b) { free(b.d);bufInit(b); }
inline void put(Buf& b,const void* p,size_t n) {
    if(b.bad)return;
    if(b.n+n>b.cap){
        size_t c=b.cap?b.cap*2:256;
        while(c<b.n+n)c*=2;
        unsigned char* d=(unsigned char*)realloc(b.d,c);
        if(!d){b.bad=true;return;}
        b.d=d;b.cap=c;
    }
    if(n)memcpy(b.d+b.n,p,n);
    b.n+=n;
}
inline void putVarint(Buf& b,unsigned long long v) {
    unsigned char t[10];int n=0;
    do{const unsigned char c=(unsigned char)(v&0x7f);v>>=7;t[n++]=(unsigned char)(c|(v?0x80:0));}while(v);
    put(b,t,(size_t)n);
}
inline void putBytes(Buf& b,unsigned field,const void* p,size_t n) { putVarint(b,(unsigned long long)field<<3|2);putVarint(b,n);put(b,p,n); }
inline void putNum(Buf& b,unsigned field,unsigned long long v) { putVarint(b,(unsigned long long)field<<3);putVarint(b,v); }

// one field of a message: raw = its bytes with the key; data / len of a length-delimited one
struct Field { unsigned field, wire; const unsigned char* data; size_t len; const unsigned char* raw; size_t rawLen; };
inline bool varint(const unsigned char*& p,const unsigned char* end,unsigned long long& v) {
    v=0;
    for(int s=0;s<64&&p<end;s+=7){const unsigned char c=*p++;v|=(unsigned long long)(c&0x7f)<<s;if(c<0x80)return true;}
    return false;
}
inline bool next(const unsigned char*& p,const unsigned char* end,Field& f) {
    unsigned long long k,n;
    f.raw=p;f.data=0;f.len=0;
    if(!varint(p,end,k))return false;
    f.field=(unsigned)(k>>3);f.wire=(unsigned)(k&7);
    if(!f.field)return false;
    if(f.wire==0){if(!varint(p,end,n))return false;}
    else if(f.wire==2){if(!varint(p,end,n)||n>(unsigned long long)(end-p))return false;f.data=p;f.len=(size_t)n;p+=n;}
    else if(f.wire==5){if(end-p<4)return false;p+=4;}
    else if(f.wire==1){if(end-p<8)return false;p+=8;}
    else return false;
    f.rawLen=(size_t)(p-f.raw);
    return true;
}
inline bool is(const Field& f,unsigned field,const char* text) { return f.field==field&&f.wire==2&&f.len==strlen(text)&&!memcmp(f.data,text,f.len); }

// a size of the widget: only its name and box (1, 3 .. 6)
inline bool size(const unsigned char* p,size_t n,Buf& out) {
    const unsigned char* end=p+n;Field f;
    while(p<end){
        if(!next(p,end,f))return false;
        if(f.field==1||(f.field>=3&&f.field<=6))put(out,f.raw,f.rawLen);
    }
    return true;
}
inline bool sizes(const unsigned char* p,size_t n,Buf& out) {
    const unsigned char* end=p+n;Field f;
    while(p<end){
        if(!next(p,end,f))return false;
        if(f.field!=2||f.wire!=2){put(out,f.raw,f.rawLen);continue;}
        Buf s;bufInit(s);
        const bool ok=size(f.data,f.len,s);
        putBytes(out,2,s.d,s.n);
        const bool bad=s.bad;bufFree(s);
        if(!ok||bad)return false;
    }
    return true;
}
inline void propNum(Buf& out,unsigned id,unsigned long long value) {
    Buf prop;bufInit(prop);
    putNum(prop,1,id);putNum(prop,2,value);
    putBytes(out,11,prop.d,prop.n);
    if(prop.bad)out.bad=true;
    bufFree(prop);
}
inline void propText(Buf& out,unsigned id,const char* value) {
    Buf prop;bufInit(prop);
    putNum(prop,1,id);putBytes(prop,2,value,strlen(value));
    putBytes(out,10,prop.d,prop.n);
    if(prop.bad)out.bad=true;
    bufFree(prop);
}
inline void propFloat(Buf& out,unsigned id,const unsigned char le4[4]) {
    Buf prop;bufInit(prop);
    putNum(prop,1,id);putVarint(prop,2u<<3|5);put(prop,le4,4);
    putBytes(out,16,prop.d,prop.n);
    if(prop.bad)out.bad=true;
    bufFree(prop);
}
enum Kind { kBoxed, kTick, kChoice, kBanner };
// the widget with the sizes' properties left out, and its name changed where one is given; *names: how many it had
inline bool bare(const unsigned char* p,size_t n,Buf& out,const char* name,int* names) {
    const unsigned char* end=p+n;Field f;
    *names=0;
    while(p<end){
        if(!next(p,end,f))return false;
        if(f.field==1&&f.wire==2){++*names;if(name)putBytes(out,1,name,strlen(name));else put(out,f.raw,f.rawLen);}
        else if(f.field==5&&f.wire==2){
            Buf s;bufInit(s);
            const bool ok=sizes(f.data,f.len,s);
            putBytes(out,5,s.d,s.n);
            const bool bad=s.bad;bufFree(s);
            if(!ok||bad)return false;
        }else put(out,f.raw,f.rawLen);
    }
    return true;
}
inline bool boxedWidget(const unsigned char* p,size_t n,Buf& out) {
    int names;
    if(!bare(p,n,out,0,&names))return false;
    for(int i=0;i<2;++i)propText(out,kBoxedCut[i],"noCut");
    propText(out,kBoxedWrap,"default");
    for(size_t i=0;i<sizeof(kBoxedNumbers)/sizeof(kBoxedNumbers[0]);++i)
        propNum(out,kBoxedNumbers[i].id,(unsigned long long)(long long)kBoxedNumbers[i].value);
    return names==1&&!out.bad;
}
inline bool choiceWidget(const unsigned char* p,size_t n,Buf& out) {
    int names;
    if(!bare(p,n,out,kChoiceWidget,&names))return false;
    propText(out,kChoiceTopCut,"noCut");
    propText(out,kChoiceBottomAlign,"left-top");
    propNum(out,kChoiceBottomFont,kChoiceBottomFontValue);
    return names==1&&!out.bad;
}
// the plain list's widget as it is, then the two properties of a ticked row
inline bool tickWidget(const unsigned char* p,size_t n,Buf& out) {
    const unsigned char* end=p+n;Field f;int names=0;
    while(p<end){
        if(!next(p,end,f))return false;
        if(f.field==1&&f.wire==2)++names;
    }
    put(out,end-n,n);
    Buf prop;bufInit(prop);
    putNum(prop,1,kTickMargin);putNum(prop,2,kTickMarginValue);
    putBytes(out,11,prop.d,prop.n);
    prop.n=0;
    putNum(prop,1,kTickY);putVarint(prop,2u<<3|5);put(prop,kTickYValue,4);
    putBytes(out,16,prop.d,prop.n);
    const bool bad=prop.bad;bufFree(prop);
    return names==1&&!bad;
}
// image2d with its size boxes resized to kBannerW x kBannerH (the CarPlay waiting/preview page header banner)
inline bool bannerSizes(const unsigned char* p,size_t n,Buf& out) {
    const unsigned char* end=p+n;Field f;
    while(p<end){
        if(!next(p,end,f))return false;
        if(f.field!=2||f.wire!=2){put(out,f.raw,f.rawLen);continue;}
        Buf s;bufInit(s);
        const unsigned char* sp=f.data;const unsigned char* const se=sp+f.len;Field sf;
        bool ok=true;
        while(ok&&sp<se){
            if(!next(sp,se,sf)){ok=false;break;}
            if(sf.field==5&&sf.wire==0)putNum(s,5,kBannerW);
            else if(sf.field==6&&sf.wire==0)putNum(s,6,kBannerH);
            else put(s,sf.raw,sf.rawLen);
        }
        putBytes(out,2,s.d,s.n);
        const bool bad=s.bad;bufFree(s);
        if(!ok||bad)return false;
    }
    return true;
}
inline bool bannerWidget(const unsigned char* p,size_t n,Buf& out) {
    const unsigned char* end=p+n;Field f;int names=0;
    while(p<end){
        if(!next(p,end,f))return false;
        if(f.field==1&&f.wire==2){++names;put(out,f.raw,f.rawLen);}
        else if(f.field==5&&f.wire==2){
            Buf s;bufInit(s);
            const bool ok=bannerSizes(f.data,f.len,s);
            putBytes(out,5,s.d,s.n);
            const bool bad=s.bad;bufFree(s);
            if(!ok||bad)return false;
        }else put(out,f.raw,f.rawLen);
    }
    return names==1&&!out.bad;
}
inline bool component(const unsigned char* p,size_t n,Buf& out,Kind kind) {
    const unsigned char* end=p+n;Field f;int widgets=0;
    while(p<end){
        if(!next(p,end,f))return false;
        if(f.field!=5||f.wire!=2){put(out,f.raw,f.rawLen);continue;}
        Buf w;bufInit(w);
        const bool ok=kind==kBoxed?boxedWidget(f.data,f.len,w):kind==kTick?tickWidget(f.data,f.len,w):
                      kind==kChoice?choiceWidget(f.data,f.len,w):bannerWidget(f.data,f.len,w);
        putBytes(out,5,w.d,w.n);
        const bool bad=w.bad;bufFree(w);
        if(!ok||bad)return false;
        ++widgets;
    }
    return widgets==1;
}
// a rule's tag and modelType are these
inline bool ruleFor(const char* tag,const unsigned char* p,size_t n,const char* hint,bool* understood) {
    const unsigned char* end=p+n;Field f;bool tagged=false,hinted=false;
    while(p<end){
        if(!next(p,end,f)){*understood=false;return false;}
        if(is(f,4,tag))tagged=true;
        if(is(f,8,hint))hinted=true;
    }
    return tagged&&hinted;
}
inline bool listRule(const unsigned char* p,size_t n,const char* hint,bool* understood) { return ruleFor("list",p,n,hint,understood); }
inline bool imageRule(const unsigned char* p,size_t n,const char* hint,bool* understood) { return ruleFor("image",p,n,hint,understood); }
// Patch Main container in <terminalUI> to match native hmiState: left margin 146, gap 8, title2d width 800
inline bool patchMainContainer(const unsigned char* p,size_t n,Buf& out) {
    const unsigned char* end=p+n;Field f;
    while(p<end){
        if(!next(p,end,f))return false;
        if(f.field==5&&f.wire==2){   // Main container layout (f2=top, f3=left, f4=gap, f5=rowH, f6=dir)
            Buf m;bufInit(m);
            const unsigned char* mp=f.data;const unsigned char* const me=mp+f.len;Field mf;
            bool ok=true;
            while(ok&&mp<me){
                if(!next(mp,me,mf)){ok=false;break;}
                if(mf.field==3&&mf.wire==0)putNum(m,3,kMainX);
                else if(mf.field==4&&mf.wire==0)putNum(m,4,kMainGap);
                else put(m,mf.raw,mf.rawLen);
            }
            putBytes(out,5,m.d,m.n);
            const bool bad=m.bad;bufFree(m);
            if(!ok||bad)return false;
        }else if(f.field==8&&f.wire==2){   // component: widen title2d boxes from 184 to kTitleWidth (800)
            Buf c;bufInit(c);
            const unsigned char* cp=f.data;const unsigned char* const ce=cp+f.len;Field cf;
            bool ok=true;
            while(ok&&cp<ce){
                if(!next(cp,ce,cf)){ok=false;break;}
                if(cf.field!=5||cf.wire!=2){put(c,cf.raw,cf.rawLen);continue;}
                // Check if widget is title2d
                bool isTitle=false;
                {
                    const unsigned char* wp=cf.data;const unsigned char* const we=wp+cf.len;Field wf;
                    while(wp<we&&next(wp,we,wf))if(is(wf,1,"title2d")){isTitle=true;break;}
                }
                if(!isTitle){put(c,cf.raw,cf.rawLen);continue;}
                Buf w;bufInit(w);
                const unsigned char* wp=cf.data;const unsigned char* const we=wp+cf.len;Field wf;
                while(ok&&wp<we){
                    if(!next(wp,we,wf)){ok=false;break;}
                    if(wf.field!=5||wf.wire!=2){put(w,wf.raw,wf.rawLen);continue;}
                    Buf sz;bufInit(sz);
                    const unsigned char* sp=wf.data;const unsigned char* const se=sp+wf.len;Field sf;
                    while(ok&&sp<se){
                        if(!next(sp,se,sf)){ok=false;break;}
                        if(sf.field!=2||sf.wire!=2){put(sz,sf.raw,sf.rawLen);continue;}
                        Buf bx;bufInit(bx);
                        const unsigned char* bp=sf.data;const unsigned char* const be=bp+sf.len;Field bf;
                        while(ok&&bp<be){
                            if(!next(bp,be,bf)){ok=false;break;}
                            if(bf.field==5&&bf.wire==0)putNum(bx,5,kTitleWidth);
                            else put(bx,bf.raw,bf.rawLen);
                        }
                        putBytes(sz,2,bx.d,bx.n);
                        if(bx.bad)ok=false;
                        bufFree(bx);
                    }
                    putBytes(w,5,sz.d,sz.n);
                    if(sz.bad)ok=false;
                    bufFree(sz);
                }
                putBytes(c,5,w.d,w.n);
                if(w.bad)ok=false;
                bufFree(w);
            }
            putBytes(out,8,c.d,c.n);
            const bool bad=c.bad;bufFree(c);
            if(!ok||bad)return false;
        }else put(out,f.raw,f.rawLen);
    }
    return !out.bad;
}
// Hide the empty toolbarlist2d cell (EmptyElementVisible=0, ElementVisible=0, 0x0 size, FirstColumnOffset=1280.0f)
// while keeping ToolbarComponents focusable (f3=1) so HmiMain3D keeps the active iDrive controller chrome & bright page.
inline bool patchToolbarContainer(const unsigned char* p,size_t n,Buf& out) {
    const unsigned char* end=p+n;Field f;
    while(p<end){
        if(!next(p,end,f))return false;
        if(f.field==6&&f.wire==2){
            Buf b;bufInit(b);
            const unsigned char* bp=f.data;const unsigned char* const be=bp+f.len;Field bf;
            bool ok=true;
            while(ok&&bp<be){
                if(!next(bp,be,bf)){ok=false;break;}
                if((bf.field==2||bf.field==3)&&bf.wire==0)putNum(b,bf.field,kDisplayWidth);
                else if((bf.field==6||bf.field==7)&&bf.wire==0)putNum(b,bf.field,0);
                else put(b,bf.raw,bf.rawLen);
            }
            putBytes(out,6,b.d,b.n);
            const bool bad=b.bad;bufFree(b);
            if(!ok||bad)return false;
        }else if(f.field==8&&f.wire==2){
            bool isBar=false;
            {
                const unsigned char* cp=f.data;const unsigned char* const ce=cp+f.len;Field cf;
                while(cp<ce&&next(cp,ce,cf))if(is(cf,2,"defaultControlBar")){isBar=true;break;}
            }
            if(!isBar){put(out,f.raw,f.rawLen);continue;}
            Buf c;bufInit(c);
            const unsigned char* cp=f.data;const unsigned char* const ce=cp+f.len;Field cf;
            bool ok=true;
            while(ok&&cp<ce){
                if(!next(cp,ce,cf)){ok=false;break;}
                if(cf.field!=5||cf.wire!=2){put(c,cf.raw,cf.rawLen);continue;}
                Buf w;bufInit(w);
                const unsigned char* wp=cf.data;const unsigned char* const we=wp+cf.len;Field wf;
                while(ok&&wp<we){
                    if(!next(wp,we,wf)){ok=false;break;}
                    if(wf.field!=5||wf.wire!=2){put(w,wf.raw,wf.rawLen);continue;}
                    Buf sz;bufInit(sz);
                    const unsigned char* sp=wf.data;const unsigned char* const se=sp+wf.len;Field sf;
                    while(ok&&sp<se){
                        if(!next(sp,se,sf)){ok=false;break;}
                        if(sf.field==1&&sf.wire==2){putBytes(sz,1,"static",6);continue;}
                        if(sf.field!=2||sf.wire!=2){put(sz,sf.raw,sf.rawLen);continue;}
                        Buf bx;bufInit(bx);
                        const unsigned char* bp=sf.data;const unsigned char* const be=bp+sf.len;Field bf;
                        while(ok&&bp<be){
                            if(!next(bp,be,bf)){ok=false;break;}
                            if((bf.field==3||bf.field==4)&&bf.wire==0)putNum(bx,bf.field,kDisplayWidth);
                            else if((bf.field==5||bf.field==6)&&bf.wire==0)putNum(bx,bf.field,0);
                            else put(bx,bf.raw,bf.rawLen);
                        }
                        putBytes(sz,2,bx.d,bx.n);
                        if(bx.bad)ok=false;
                        bufFree(bx);
                    }
                    putBytes(w,5,sz.d,sz.n);
                    if(sz.bad)ok=false;
                    bufFree(sz);
                }
                // Override toolbarlist2d view properties so no blank gray square renders when toolbar has 0 items
                propNum(w,kTbEmptyVis,0);
                propNum(w,kTbElemVis,0);
                propNum(w,kTbColWidth,0);
                propNum(w,kTbColHeight,0);
                propNum(w,kTbLeftMargin,kDisplayWidth);
                propFloat(w,kTbFirstColOff,kDisplayWidthFloat);
                putBytes(c,5,w.d,w.n);
                if(w.bad)ok=false;
                bufFree(w);
            }
            putBytes(out,8,c.d,c.n);
            const bool bad=c.bad;bufFree(c);
            if(!ok||bad)return false;
        }else put(out,f.raw,f.rawLen);
    }
    return !out.bad;
}
// the <terminalUI> rule: "Layer" from the left edge and unblocked, "Mask" and empty "ToolbarComponents" off-screen,
// "Main" aligned to native hmiState (x=146, gap=8, title2d width=800).
inline bool seeThroughPage(const unsigned char* p,size_t n,Buf& out,int level,int x,int* boxes) {
    static const unsigned kPath[]={2,7,8,5,5,2};
    const unsigned char* end=p+n;Field f;
    while(p<end){
        if(!next(p,end,f))return false;
        if(level==6&&f.field==3){putNum(out,3,x);++*boxes;continue;}
        bool in=level<6&&f.field==kPath[level]&&f.wire==2;
        if(in&&level==1){
            Field name;const unsigned char* q=f.data;
            if(!next(q,f.data+f.len,name))return false;
            if(is(name,1,"Main")){
                Buf b;bufInit(b);
                const bool ok=patchMainContainer(f.data,f.len,b);
                putBytes(out,f.field,b.d,b.n);
                const bool bad=b.bad;bufFree(b);
                if(!ok||bad)return false;
                continue;
            }
            if(is(name,1,"ToolbarComponents")){
                Buf b;bufInit(b);
                const bool ok=patchToolbarContainer(f.data,f.len,b);
                putBytes(out,f.field,b.d,b.n);
                const bool bad=b.bad;bufFree(b);
                if(!ok||bad)return false;
                continue;
            }
            const bool layer=is(name,1,"Layer");
            in=layer||is(name,1,"Mask");x=layer?0:kDisplayWidth;
        }
        if(!in){put(out,f.raw,f.rawLen);continue;}
        Buf b;bufInit(b);
        const bool ok=seeThroughPage(f.data,f.len,b,level+1,x,boxes);
        if(level==3&&x==0)propNum(b,kLayerUnblocked,1);
        putBytes(out,f.field,b.d,b.n);
        const bool bad=b.bad;bufFree(b);
        if(!ok||bad)return false;
    }
    return true;
}
// a rules file with that change (BMW's has the property nowhere)
inline bool hasSeeThrough(const unsigned char* p,size_t n) {
    Buf b;bufInit(b);propNum(b,kLayerUnblocked,1);
    bool found=false;
    for(size_t i=0;!found&&!b.bad&&i+b.n<=n;++i)found=!memcmp(p+i,b.d,b.n);
    bufFree(b);
    return found;
}

// one of ours out of the car's rule: its component's widget changed, hint as its modelType; as an entry of the rules
inline bool derive(const Field& from,const char* hint,Kind kind,Buf& entry) {
    Buf ours;bufInit(ours);
    const unsigned char* r=from.data;const unsigned char* const re=r+from.len;
    Field f;int components=0,hints=0;bool ok=true;
    while(ok&&r<re){
        if(!next(r,re,f)){ok=false;break;}
        if(f.field==3&&f.wire==2){
            Buf c;bufInit(c);
            ok=component(f.data,f.len,c,kind)&&!c.bad;
            putBytes(ours,3,c.d,c.n);
            bufFree(c);
            ++components;
        }else if(f.field==8&&f.wire==2){putBytes(ours,8,hint,strlen(hint));++hints;}
        else put(ours,f.raw,f.rawLen);
    }
    ok=ok&&components==1&&hints==1&&!ours.bad;
    if(ok)putBytes(entry,1,ours.d,ours.n);
    bufFree(ours);
    return ok&&!entry.bad;
}

enum Result { kPatched, kAlready, kNotUnderstood };
// in: the rules file. kPatched: out = the file with our three rules after the HeaderAndDetail one and the <terminalUI>
// rule changed (as it was where it is not as expected: hasSeeThrough). kAlready: it has them (ours, read back through the
// link). kNotUnderstood: not the file this was written for, out is not to be used.
inline Result patch(const unsigned char* in,size_t n,Buf& out) {
    const unsigned char* p=in;const unsigned char* const end=in+n;
    Field top;
    if(!n||!next(p,end,top)||top.field!=1||top.wire!=2||p!=end)return kNotUnderstood;
    const unsigned char* q=top.data;const unsigned char* const qe=q+top.len;
    Field rule=Field(),base,plain,page=Field(),img=Field();
    bool haveBase=false,havePlain=false,havePage=false,haveImg=false;
    bool boxed=false,ticked=false,choice=false,banner=false,understood=true;
    while(q<qe){
        if(!next(q,qe,rule)||rule.field!=1||rule.wire!=2)return kNotUnderstood;
        if(listRule(rule.data,rule.len,kBoxedHint,&understood))boxed=true;
        if(listRule(rule.data,rule.len,kTickHint,&understood))ticked=true;
        if(listRule(rule.data,rule.len,kChoiceHint,&understood))choice=true;
        if(imageRule(rule.data,rule.len,kBannerHint,&understood))banner=true;
        if(!haveBase&&listRule(rule.data,rule.len,kBaseHint,&understood)){base=rule;haveBase=true;}
        if(!havePlain&&listRule(rule.data,rule.len,"",&understood)){plain=rule;havePlain=true;}
        if(!havePage&&ruleFor("terminalUI",rule.data,rule.len,"",&understood)){page=rule;havePage=true;}
        if(!haveImg&&imageRule(rule.data,rule.len,"",&understood)){img=rule;haveImg=true;}
        if(!understood)return kNotUnderstood;
    }
    if(boxed&&ticked&&choice&&(!haveImg||banner))return kAlready;
    if(boxed||ticked||choice||banner||!haveBase||!havePlain)return kNotUnderstood;
    Buf ours,rules;bufInit(ours);bufInit(rules);
    int boxes=0;
    const bool see=havePage&&seeThroughPage(page.data,page.len,ours,0,0,&boxes)&&boxes==kPageBoxes&&!ours.bad;
    bool ok=true;
    for(q=top.data;q<qe;){
        next(q,qe,rule);
        if(see&&rule.raw==page.raw)putBytes(rules,1,ours.d,ours.n);
        else put(rules,rule.raw,rule.rawLen);
        if(rule.raw==base.raw)ok=derive(plain,kBoxedHint,kBoxed,rules)&&derive(plain,kTickHint,kTick,rules)&&derive(base,kChoiceHint,kChoice,rules);
        if(haveImg&&rule.raw==img.raw)ok=ok&&derive(img,kBannerHint,kBanner,rules);
    }
    putBytes(out,1,rules.d,rules.n);
    ok=ok&&!rules.bad&&!out.bad;
    bufFree(ours);bufFree(rules);
    return ok?kPatched:kNotUnderstood;
}

}   // namespace rulespatch
#endif
