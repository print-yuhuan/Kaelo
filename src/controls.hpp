#pragma once
#include "windows_ui.hpp"
#include "components/button.h"
#include "components/checkbox.h"
#include "components/progress.h"
#include "components/radio.h"
#include "components/segmented.h"
#include "components/switch.h"
#include <cmath>
#include <map>

namespace desktop {
using eui::Ui;
constexpr auto blue="#235CE2", ink="#132D50", sub="#536B8D", green="#007D70", light="#EAF2FF",
    pale="#F1F5FB", white="#FFFFFF", line="#DCE6F4", amber="#A45B0F", muted="#7186A5", clear="#FFFFFF00";
constexpr float bar=70, foot=64;
inline const char* healthColor(Health code) {
    switch(code) {
        case Health::Previewable: return green;
        case Health::Matched: return "#087E80";
        case Health::Data: return blue;
        case Health::Suspect: return amber;
        case Health::Zero: return "#B4404B";
        case Health::ReadError: return "#994B87";
        default: return sub;
    }
}
inline const string& glyph(const string& name) {
    static const auto icons = []{
        std::map<string,string> m{
            {"drive","M3 13L6 5Q6 4 8 4H16Q18 4 18 5L21 13M3 14Q3 12 5 12H19Q21 12 21 14V18Q21 20 19 20H5Q3 20 3 18ZM7 16h.4M11 16h.4"},
            {"check","M5 12l4.5 4.5L19 7"},
            {"home","M3 10a9 9 0 1 1 1.2 7M3 4v6h6M12 9a3 3 0 1 1-.1 0Z"},
            {"list","M3 6h2M3 12h2M3 18h2M9 6h11M9 12h11M9 18h11"},
            {"grid","M3 3H10V10H3ZM14 3H21V10H14ZM3 14H10V21H3ZM14 14H21V21H14Z"},
            {"history","M3 10a9 9 0 1 1 .8 6M3 4v6h6M12 7v5l3.5 2"},
            {"help","M12 20Q7 17 2 19V5Q7 3 12 6Q17 3 22 5V19Q17 17 12 20V6"},
            {"info","M12 3a9 9 0 1 0 .1 0ZM12 8v.3M12 11.5V16"},
            {"shield","M12 2L20 5V11Q20 17 12 22Q4 17 4 11V5ZM8.5 11.5l2.5 2.5 4.5-5"},
            {"file","M5 4Q5 2 7 2H14L20 8V20Q20 22 18 22H7Q5 22 5 20ZM14 2V8H20M9 12h7m-7 4h5"},
            {"folder","M3 17V6Q3 4 5 4H10L13 7H19Q21 7 21 9V10M3 19L5.5 11H22L19 20H4Z"},
            {"refresh","M4 10A8.3 8.3 0 0 1 20 9M20 4V9H15M20 14A8.3 8.3 0 0 1 4 15M4 20V15H9"},
            {"mode","M3 6H8M12 6H21M3 12H14M18 12H21M3 18H6M10 18H21 M10 4a2 2 0 1 0 .1 0ZM16 10a2 2 0 1 0 .1 0ZM8 16a2 2 0 1 0 .1 0Z"},
            {"search","M10 3a7 7 0 1 0 .1 0ZM15 15l6 6"},
            {"scan","M3 8V4Q3 3 4 3H8M16 3H20Q21 3 21 4V8M21 16V20Q21 21 20 21H16M8 21H4Q3 21 3 20V16M2 12H22"},
            {"save","M12 3V16M6 10L12 16L18 10M3 15V19Q3 21 5 21H19Q21 21 21 19V15"},
            {"pause","M8 5V19M16 5V19"},
            {"play","M6 4L20 12L6 20Z"},
            {"stop","M5 5H19V19H5Z"},
            {"eye","M2 12Q12-3 22 12Q12 27 2 12ZM12 8.5a3.5 3.5 0 1 0 .1 0Z"},
            {"sort","M7 20V4M3 8L7 4L11 8M17 4V20L13 16M17 20L21 16"},
            {"down","M6 9L12 15L18 9"},
            {"collapse","M6 15L12 9L18 15"},
            {"speed","M3 18a10 10 0 1 1 18 0M12 15l5-6M12 6v2M5.6 10l1.6 1M11 15a1 1 0 1 0 2 0 1 1 0 1 0-2 0"},
            {"hourglass","M5 3H19M5 21H19M7 3V6C7 10 17 14 17 18V21M17 3V6C17 10 7 14 7 18V21M9 18H15"},
            {"ascending","M12 20V4M6 10L12 4L18 10"},
            {"descending","M12 4V20M6 14L12 20L18 14"},
            {"filter","M3 4H21L14 12V18L10 21V12Z"},
            {"filterOff","M3 4H21L14 12V18L10 21V12ZM17 16L22 21M22 16L17 21"},
            {"zoomIn","M10 3a7 7 0 1 0 .1 0ZM15 15l6 6M7 10H13M10 7V13"},
            {"zoomOut","M10 3a7 7 0 1 0 .1 0ZM15 15l6 6M7 10H13"},
            {"rotate","M4 10a8 8 0 1 0 2-4L3 9M3 3V9H9"},
            {"sidebar","M3 4H21V20H3ZM14 4V20"},
            {"sound","M3 9H7L12 5V19L7 15H3ZM16 8Q20 12 16 16M19 5Q25 12 19 19"},
            {"fit","M3 9V4H8M16 4H21V9M21 15V20H16M8 20H3V15M7 9H17V15H7Z"},
            {"clock","M12 3a9 9 0 1 0 .1 0ZM12 7V12L15 14"},
            {"external","M10 5H4V20H19V14M14 4H20V10M10 14L20 4"},
            {"keyboard","M2 5H22V19H2ZM5.5 9H6M10 9H10.5M14 9H14.5M18 9H18.5M5.5 12H6M10 12H10.5M14 12H14.5M18 12H18.5M8 15H16"},
            {"copy","M8 8H20V21H8ZM4 16H3V3H15V4"},
            {"selection","M15 4H5Q3 4 3 6V19Q3 21 5 21H18Q20 21 20 19V12M8 11L12 15L21 5"},
            {"diskImage","M4 3H14L20 9V21H4ZM14 3V9H20M12 12a3 3 0 1 0 .1 0Z"},
            {"photo","M3 4H21V20H3ZM3 16L9 10L15 16L18 13L21 16M16 7a1.5 1.5 0 1 0 .1 0Z"},
            {"close","M5 5L19 19M5 19L19 5"},
            {"desktop","M3 4H21V17H3ZM8 21H16M12 17V21"},
            {"up","M5 11L12 4L19 11M12 4V21"},
            {"enter","M4 12H20M14 6L20 12L14 18"},
            {"chevron","M9 6L15 12L9 18"},
            {"left","M15 6L9 12L15 18"},
            {"right","M9 6L15 12L9 18"},
            {"minimize","M4 12H20"},
            {"maximize","M5 5H19V19H5Z"},
            {"unmaximize","M8 7V4H20V16H17M4 8H16V20H4Z"},
            {"warning","M11 4Q12 2 13 4L22 19Q22 21 20 21H4Q2 21 2 19ZM12 9V13M12 16.5V17"},
            {"back","M10 5L3 12L10 19M3 12H21"}
        };
        for (auto& [key,d] : m)
            d="<svg xmlns='http://www.w3.org/2000/svg' width='24' height='24'><path fill='none' stroke='white' stroke-width='1.8' stroke-linecap='round' stroke-linejoin='round' d='"+d+"'/></svg>";
        return m;
    }();
    return icons.at(name);
}
inline const string& boldFace() {
    static const auto path = (fonts()/L"msyhbd.ttc").u8string();
    return path;
}
// EUI caches text metrics for memory fonts. Kaelo uses Windows font files,
// so short, recurring labels would otherwise be shaped again on every row.
// Only the UI thread measures text. Slots have a hard size and count limit.
struct MeasureSlot {
    string text;
    float size=0,width=0;
    bool bold=false;
};
inline std::array<MeasureSlot,1024> widths;
struct FilenameSlot {
    string name, label;
    float size=0, width=0;
    bool bold=false;
};
// Bound the cache independently of the number of rows or visited folders.
inline std::array<FilenameSlot,256> filenames;
inline void resetWidths() {
    for(auto& item:widths) item={};
    for(auto& item:filenames) item={};
}
inline float measure(const string& value, float size, bool bold=false) {
    if(value.empty()) return 0;
    auto shape=[&]{return core::TextPrimitive::measureTextWidth(value,bold?boldFace():string{},size*1.24f,bold?600:400);};
    if(value.size()>256) return shape();
    auto& slot=widths[(std::hash<string>{}(value)^size_t(size*64)^size_t(bold))%widths.size()];
    if(slot.size==size && slot.bold==bold && slot.text==value) return slot.width;
    const float width=shape();
    if(width>0) slot={value,size,width,bold};
    return width;
}
inline string fit(string value, float width, float size=14, bool bold=false) {
    if (measure(value,size,bold) <= width-1) return value;
    size_t left = 0, right = value.size();
    while (left+1 < right) {
        size_t n = (left+right)/2;
        while (n && (value[n]&0xc0)==0x80) --n;
        if (n <= left) break;
        if (measure(value.substr(0,n)+"…",size,bold) > width-1) right=n;
        else left=n;
    }
    return value.substr(0,left)+"…";
}
inline string fitFilename(const string& name,float width,float size=14,bool bold=false) {
    if(name.empty() || width<=0) return {};
    auto& slot=filenames[std::hash<string>{}(name)%filenames.size()];
    if(slot.width==width && slot.size==size && slot.bold==bold && slot.name==name) return slot.label;
    // EUI exposes UTF-8 caret boundaries. Shape once instead of measuring
    // successively shorter prefixes of each name as the list scrolls.
    const auto m=core::TextPrimitive::measureTextMetrics(name,bold?boldFace():string{},size*1.24f,bold?600:400);
    string label;
    if(m.width<width) label=name;
    else {
        string suffix="…";
        const auto dot=name.rfind('.');
        if(dot && dot!=string::npos && name.size()-dot<=12) {
            const string extension=name.substr(dot);
            if(width-measure(extension,size,bold)>size*3) suffix+=extension;
        }
        const float room=width-measure(suffix,size,bold)-1;
        if(room<0 || m.caretX.empty()) return {};
        const auto it=std::upper_bound(m.caretX.begin(),m.caretX.end(),room);
        const size_t cut=it==m.caretX.begin()?0:m.byteIndices[it-m.caretX.begin()-1];
        label=name.substr(0,cut)+suffix;
    }
    if(m.width>0 && name.size()<=1024) slot={name,label,size,width,bold};
    return label;
}
inline void label(Ui& u, const string& id, const string& value, float x,float y,float w,float h,
                  float size=14,const char* color=ink,bool bold=false,bool centered=false) {
    u.text(id).position(x,y).size(w,h).fontSize(size*1.24f).fontWeight(bold?600:400)
        .fontFamily(bold?boldFace():string{}).color(color).lineHeight(size*1.24f+3).text(value)
        .horizontalAlign(centered?eui::HorizontalAlign::Center:eui::HorizontalAlign::Left)
        .verticalAlign(eui::VerticalAlign::Center).clip().build();
}
inline void para(Ui& u,const string& id,const string& value,float x,float y,float w,float h,float size=14,const char* color=sub) {
    u.text(id).position(x,y).size(w,h).text(value).fontSize(size*1.24f).lineHeight(size*1.65f)
        .wrap().maxWidth(w).clip().color(color).build();
}
inline void box(Ui& u,const string& id,float x,float y,float w,float h,const char* color,float radius=0) {
    u.rect(id).position(x,y).size(w,h).radius(radius).color(color).build();
}
inline void icon(Ui& u,const string& id,const string& name,float x,float y,float size,const char* color=blue) {
    u.svg(id).position(x,y).size(size,size).source(glyph(name)).contain().tint(eui::Color(color)).build();
}
inline void panel(Ui& u,const string& id,float x,float y,float w,float h) {
    u.rect(id).position(x,y).size(w,h).color(white).radius(13).border(1,line).shadow(10,3,eui::Color("#234F8A0C")).build();
}
inline const char* typeName(ResultsModel::Type type) {
    static constexpr const char* names[]={"全部","图片","文档","音视频","压缩包","其他"};
    return names[type];
}
inline const char* typeColor(ResultsModel::Type type) {
    static constexpr const char* colors[]={blue,"#2874E3","#079B84","#8356D7","#DB8121","#667E9C"};
    return colors[type];
}
inline void fileIcon(Ui& u,const string& id,ResultsModel::Type type,float x,float y,float size) {
    // Color and silhouette are shared by the filter, file rows and legend.
    static const auto symbols=[]{
        std::array<string,ResultsModel::TypeCount> icons;
        const string shapes[]={
            "<path d='M6 7H12V13H6ZM16 7H22V13H16ZM6 17H12V23H6ZM16 17H22V23H16Z'/>",
            "<circle cx='17' cy='13' r='2.3'/><path d='M6 22L11 15L15 20L18 17L22 22Z'/>",
            "<path d='M7 12H15V14H7ZM7 17H21V19H7ZM7 22H18V24H7Z'/>",
            "<path d='M11 11L21 17L11 23Z'/>",
            "<path d='M9 2H12V5H9ZM12 5H15V8H12ZM9 8H12V11H9ZM12 11H15V14H12ZM9 14H12V17H9Z'/><rect x='9' y='18' width='7' height='6' rx='1.6' fill='none' stroke='white' stroke-width='2'/>",
            "<path d='M7 14H21V16H7ZM7 19H16V21H7Z'/>"
        };
        for(int i=0;i<ResultsModel::TypeCount;++i) {
            const string fill=typeColor(ResultsModel::Type(i));
            icons[i]="<svg xmlns='http://www.w3.org/2000/svg' width='32' height='32'>"
                "<path fill='"+fill+"' d='M7 1H18L27 10V27Q27 31 23 31H7Q3 31 3 27V5Q3 1 7 1Z'/>"
                "<path fill='white' opacity='.65' d='M17 1V7Q17 11 21 11H27Z'/>"
                "<g transform='translate(1 0)' fill='white'>"+shapes[i]+"</g></svg>";
        }
        return icons;
    }();
    u.svg(id).source(symbols[type]).position(x,y).size(size,size).contain().build();
}
inline void focusKey(Ui& u,const string& id,bool off=false) {
    auto* node=u.find(id);
    node->focusable=!off;
    node->disabled=off;
    node->onKeyEvent=[click=node->onClick,off](const eui::KeyEvent& k){
        if(off || k.action!=core::KeyAction::Press ||
           (k.key!=eui::InputKey::Enter && k.key!=eui::InputKey::Space && k.key!=eui::InputKey::NumpadEnter)) return false;
        if(click) click();
        return true;
    };
}
inline Action guarded(Action fn,bool disabled=false) {
    return [fn=std::move(fn),disabled,layer=layerId]{if(!disabled && layer==layerId) invokeAction(fn);};
}
inline void hit(Ui& u,const string& id,float x,float y,float w,float h,Action fn,
                const char* fill=clear,const char* hover="#2461E80C",float radius=8,
                const char* edge=clear,float weight=0,bool disabled=false) {
    bool focus=keyboardFocus && !disabled && u.isFocused(id);
    u.rect(id).position(x,y).size(w,h).radius(radius)
        .states(eui::Color(fill),eui::Color(disabled?fill:hover),eui::Color(disabled?fill:"#CFE0FF"))
        .border(focus?2:weight,focus?"#174CB9":edge).transition(.12f)
        .onClick(guarded(std::move(fn),disabled)).build();
    focusKey(u,id,disabled);
}
inline string controlTarget(Ui& u,const string& id) {
    if(auto* bg=u.find(id+".bg");bg && bg->onClick) return id+".bg";
    return id;
}
inline void hoverTip(Ui& u,const string& sourceId,const string& caption,float centerX,float anchorY,bool below=false) {
    const string id=sourceId+".tip";
    const float w=std::ceil(measure(caption,13))+24;
    u.stack(id).position(std::max(3.f,centerX-w*.5f),below?anchorY+6:anchorY-38)
        .size(w,32).zIndex(90).hoverOpacityFrom(controlTarget(u,sourceId)).content([&]{
            u.rect(id+".bg").size(w,32).color("#193453F7").radius(7).shadow(7,2,eui::Color("#1633532B")).build();
            label(u,id+".text",caption,0,0,w,32,13,white,false,true);
        }).build();
}
enum Tone { Plain, Primary, Quiet, Soft, StopTone };
inline void button(Ui& u,const string& id,const string& mark,const string& title,
                   float x,float y,float w,float h,Action fn,Tone tone=Plain,bool off=false) {
    const bool primary=tone==Primary,warn=tone==StopTone;
    const auto bg=off?"#ECF1F7":primary?blue:tone==Plain?white:tone==Soft?light:warn?"#FFF0F0":clear;
    const auto fg=off?"#7184A0":primary?white:tone==Plain?ink:warn?"#B83240":blue;
    const auto hover=off?bg:primary?"#1E53D0":warn?"#FFDFDF":"#E5EFFF";
    const auto pressed=off?bg:primary?"#163FAF":warn?"#FFCCCC":"#D6E6FF";
    const bool focus=keyboardFocus && !off && u.isFocused(id+".bg");
    const float size=h>40?15.f:14.f;
    auto style=components::ButtonStyle(components::theme::light(),primary);
    style.shadow={};
    if(primary&&!off) style.shadow={true,{0,3},9,0,eui::Color("#2259D52C")};
    components::button(u,id).position(x,y).size(w,h).style(style).pressScale(.985f)
        .radius(8).transition(.12f).text(mark.empty()?title:"").fontSize(size*1.24f)
        .textColor(eui::Color(fg)).colors(eui::Color(bg),eui::Color(hover),eui::Color(pressed))
        .border(focus?2.f:tone==Plain&&!off?1.f:0.f,eui::Color(focus?"#174CB9":"#CFDDF0"))
        .disabled(off).onClick(guarded(std::move(fn),off)).build();
    focusKey(u,id+".bg",off);
    if(mark.empty()) return;
    const float tw=title.empty()?0:std::ceil(measure(title,size))+3;
    const float side=title.empty()?19:18;
    const float start=std::round((w-tw-side-(tw?7:0))/2);
    u.stack(id+".face").position(x,y).size(w,h).visualStateFrom(id+".bg",.985f).content([&]{
        icon(u,id+".symbol",mark,start,std::round((h-side)*.5f),side,fg);
        if(tw) label(u,id+".caption",title,start+side+7,0,tw,h,size,fg);
    }).build();
}
// A card or a whole table row is one keyboard stop. Clicking the indicator
// runs the same action and restores focus to that parent.
inline void selector(Ui& u,const string& owner,float x,float y,bool checked,bool multi=false,bool partial=false) {
    const auto theme=components::theme::light();
    const float inset=theme.metrics.spacing.control,side=20+2*inset;
    const auto id=owner+".indicator";
    const auto* control=u.find(owner);
    const auto choose=[click=control->onClick,owner](bool){click();nextFocus=owner;};
    const bool disabled=control->disabled;
    u.stack(id+".slot").position(x-inset,y-6).size(side,32).content([&]{
        if(multi) {
            components::CheckboxStyle style(theme);
            style.checked=eui::Color(blue); style.box=eui::Color(disabled?pale:white);
            style.mark=eui::Color(partial?clear:white); style.border=eui::Color("#ADC1DC"); style.radius=5;
            components::checkbox(u,id).size(side,32).boxSize(20).theme(theme).style(style)
                .checked(checked||partial).onChange(choose).build();
            if(partial) box(u,id+".mixed",inset+4,14.5f,12,3,white,1.5f);
        } else {
            components::RadioStyle style(theme);
            style.selected=eui::Color(blue);style.border=eui::Color("#AEC2DD");
            components::radio(u,id).size(side,32).dotSize(20).theme(theme).style(style)
                .selected(checked).onChange(choose).build();
        }
        u.find(id+".hit")->disabled=disabled;
    }).build();
}
inline void meter(Ui& u,const string& id,float x,float y,float w,float h,float value,const char* fill=blue) {
    auto style=components::ProgressStyle(components::theme::light());
    style.track=eui::Color("#E2ECF8");style.fill=eui::Color(fill);
    u.stack(id+".slot").position(x,y).size(w,h).content([&]{
        components::progress(u,id).size(w,h).value(value).style(style).transition(.16f).build();
    }).build();
}
// Two spare rows per side keep wheel motion buffered without constructing
// multiple full screens of controls on every scroll or resize.
inline float listOverscan(float rowHeight,float viewport) {
    return std::min(1.f,2*rowHeight/std::max(1.f,viewport));
}
inline void switchField(Ui& u,const string& id,const string& caption,float x,float y,float w,bool on,Action change) {
    auto theme=components::theme::light();
    auto style=components::SwitchStyle(theme);
    style.on=eui::Color(blue);style.off=eui::Color("#A4B5CC");style.knob=eui::Color(white);
    style.text=eui::Color(on?blue:ink);
    u.stack(id+".slot").position(x,y).size(w,38).content([&]{
        components::toggleSwitch(u,id).size(w,38).trackSize(36,20).checked(on).text(caption)
            .theme(theme).style(style).fontSize(17)
            .onChange([act=guarded(std::move(change))](bool){act();}).build();
        focusKey(u,id+".hit");
        if(keyboardFocus && u.isFocused(id+".hit")) u.rect(id+".ring").size(w,38).color(clear).radius(8).border(2,blue).build();
    }).build();
}
inline void segments(Ui& u,const string& id,float x,float y,float w,float h,
                     std::vector<string> items,int current,std::function<void(int)> action) {
    const int count=int(items.size());
    if(!count) return;
    const auto theme=components::theme::light();
    auto style=components::SegmentedStyle(theme);
    style.background=eui::Color("#EEF3FA");
    style.border=eui::Color(line);
    style.text=eui::Color(sub);
    style.selected=eui::Color(blue);
    style.selectedText=eui::Color(white);
    auto select=[layer=layerId,action=std::move(action)](int i){
        if(layer==layerId) invokeAction([&]{action(i);});
    };
    u.stack(id+".slot").position(x,y).size(w,h).content([&]{
        components::segmented(u,id).size(w,h).items(std::move(items)).theme(theme).style(style)
            .fontSize(16.5f).selected(current).transition(.14f).onChange(select).build();
        const auto prefix=id+".hit.";
        for(int i=0;i<count;++i) {
            const auto key=prefix+to_string(i);
            focusKey(u,key);
            auto* segment=u.find(key);
            segment->onKeyEvent=[i,select,prefix,count,activate=segment->onKeyEvent](const eui::KeyEvent& k){
                using K=eui::InputKey;
                if(k.action==core::KeyAction::Press && !k.modifiers.alt && (k.key==K::Left || k.key==K::Right)) {
                    const int n=(i+(k.key==K::Left?-1:1)+count)%count;
                    select(n);
                    nextFocus=prefix+to_string(n);
                    return true;
                }
                return activate(k);
            };
            if(keyboardFocus && u.isFocused(key)) u.rect(key+".ring").position(w/count*i,0).size(w/count,h)
                                  .color(clear).border(1.5f,"#154DBB").radius(8).build();
        }
    }).build();
}
inline void badge(Ui& u,const string& id,const string& text,float x,float y,float w,const char* color=blue) {
    box(u,id+".bg",x,y,w,26,color==blue?light:color==green?"#DFF7F1":"#FFF2DF",7);
    label(u,id+".label",text,x,y,w,26,13,color,false,true);
}
inline void title(Ui& u,const string& id,const string& name,const string& text,float x,float y) {
    icon(u,id+".icon",name,x,y+7,21);
    label(u,id+".title",text,x+29,y,205,36,17,ink,true);
}
}
