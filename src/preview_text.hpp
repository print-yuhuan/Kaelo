#pragma once
#include "controls.hpp"
#include "core/window/window_backend.h"
#include <numeric>

namespace desktop::viewer {
struct ReaderView {
    struct Line { size_t start, length, number; };
    std::vector<Line> lines;
    std::vector<size_t> matches;
    std::vector<float> advances;
    size_t current=0;
    size_t queryLength=0;
    string query;
    wstring folded;
    int fontSize=15, measuredSize=0, hexColumns=8;
    float width=0, offset=0, hexOffset=0;
    bool copied=false;
    float height() const { return float(fontSize+12); }

    void reveal() {
        if(matches.empty() || lines.empty()) return;
        auto it=std::upper_bound(lines.begin(),lines.end(),matches[current],
            [](size_t at,const Line& row){return at<row.start;});
        offset=std::max(0.f,float(it-lines.begin())-2)*height();
    }
    void find(const string& value) {
        query=value;
        matches.clear();
        current=0;
        const auto key=lower(wide(value));
        queryLength=key.size();
        if(key.empty()) return;
        if(folded.empty()) folded=lower(session.contents.text);
        for(size_t at=0;(at=folded.find(key,at))!=wstring::npos;at+=key.size()) matches.push_back(at);
        reveal();
    }
    void next(int direction) {
        if(matches.empty()) return;
        current=(current+matches.size()+direction)%matches.size();
        reveal();
    }

    // EUI provides a caret stop per Unicode scalar. Measure a bounded run
    // once at each font size, then reflow using UTF-16 offsets. Small runs
    // also keep accumulated floating point error below a pixel.
    void measureRuns(std::wstring_view text) {
        advances.assign(text.size(),0);
        for(size_t start=0;start<text.size();) {
            size_t end=std::min(text.size(),start+512);
            if(end<text.size() && IS_LOW_SURROGATE(text[end])) --end;
            auto part=utf8(text.substr(start,end-start));
            std::replace(part.begin(),part.end(),'\n',' ');
            const auto m=core::TextPrimitive::measureTextMetrics(part,{},fontSize*1.24f,400);
            for(size_t i=start,k=1;i<end && k<m.caretX.size();++i,++k) {
                advances[i]=m.caretX[k]-m.caretX[k-1];
                if(i+1<end && IS_LOW_SURROGATE(text[i+1])) ++i;
            }
            start=end;
        }
    }

    // Keep character ranges in the original text so matches can span a wrap.
    void wrap(float space) {
        const auto& text=session.contents.text;
        if(width==space && measuredSize==fontSize && advances.size()==text.size()) return;
        const size_t first=lines.empty()?0:lines[std::min(lines.size()-1,
            size_t(std::max(0.f,offset)/(measuredSize+12)))].start;
        if(measuredSize!=fontSize || advances.size()!=text.size()) measureRuns(text);
        width=space;
        measuredSize=fontSize;
        lines.clear();
        for(size_t begin=0,number=1;begin<=text.size();++number) {
            const auto end=std::min(text.size(),text.find(L'\n',begin));
            size_t at=begin;
            do {
                size_t next=at, word=at;
                float used=0;
                while(next<end && next-at<512) {
                    if(next>at && used+advances[next]>width) break;
                    used+=advances[next++];
                    if(next<end && IS_LOW_SURROGATE(text[next])) ++next;
                    if(text[next-1]==L' ' || text[next-1]==L'\t') word=next;
                }
                // Prefer a nearby word boundary for Latin text. Never drop
                // the whitespace or divide a UTF-16 surrogate pair.
                if(next<end && text[next]<128 && std::iswalnum(text[next]) &&
                   word>at && next-word<(next-at)/4) next=word;
                lines.push_back({at,next-at,at==begin?number:0});
                if(at<=first) offset=(lines.size()-1)*height();
                at=next;
            } while(at<end);
            begin=end+1;
        }
        reveal();
    }
};

inline void copyButton(Ui& u,ReaderView& v,float x,float y,size_t columns=0) {
    button(u,"preview.copy",v.copied?"check":"copy",v.copied?"已复制":"复制预览",x,y,110,34,[&v,columns]{
        const auto& p=session.contents;
        core::window::setClipboardText(columns?hexDump(p.header,columns):utf8(p.text));
        v.copied=true;
    },Soft);
    if(v.copied) u.rect("preview.copy.timer").size(1,1).color(clear)
        .onTimer(1.6f,[&v]{v.copied=false;}).build();
}

inline void hex(Ui& u,ReaderView& v,float x,float y,float w,float h) {
    const auto& p=session.contents;
    const int columns=w>=678?16:8;
    if(v.hexColumns!=columns) {
        v.hexOffset=std::floor(v.hexOffset/25*v.hexColumns/columns)*25;
        v.hexColumns=columns;
    }
    const float ascii=w-(columns==16?164:98);
    const float legend=34;
    u.rect("preview.paper").position(x,y).size(w,h).color("#F8FAFE").border(1,line).radius(9).build();
    label(u,"preview.hex.offset","偏移",x+15,y+3,54,27,12,sub,true);
    label(u,"preview.hex.bytes","十六进制",x+76,y+3,160,27,12,sub,true);
    label(u,"preview.hex.ascii","ASCII",x+ascii,y+3,85,27,12,sub,true);
    box(u,"preview.hex.line",x+14,y+32,w-28,1,line);
    components::virtualList(u,"preview.hexList").position(x,y+legend+4).size(w-6,h-legend-10)
        .itemCount((p.header.size()+columns-1)/columns).rowHeight(25).step(75)
        .overscanViewports(listOverscan(25,h-legend-10))
        .theme(components::theme::light()).scrollbarWidth(6).scrollbarGap(5).offset(v.hexOffset)
        .onChange([&v](float offset){v.hexOffset=offset;})
        .row([columns,ascii](Ui& ui,const string& id,std::int64_t j,float width,float rh){
            static const auto mono=(fonts()/L"consola.ttf").u8string();
            const auto row=hexRow(session.contents.header,size_t(j)*columns,columns);
            if(row.empty()) return;
            auto cell=[&](const string& suffix,const string& value,float left,float width,const char* color) {
                ui.text(id+suffix).position(left,0).size(width,rh).text(value).fontFamily(mono)
                    .fontSize(16).lineHeight(rh).color(color).clip().build();
            };
            cell(".offset",row.substr(0,4),15,54,sub);
            cell(".data",row.substr(6,columns*3-1),76,ascii-79,ink);
            cell(".ascii",row.substr(7+columns*3),ascii,width-ascii,blue);
        }).build();
    const string summary="文件开头  "+to_string(p.header.size())+" 字节";
    label(u,"preview.tip",fit(summary,w-120,13),x,y+h+10,w-120,34,13,sub);
    copyButton(u,v,x+w-110,y+h+10,columns);
}

inline void text(Ui& u,ReaderView& v,float x,float y,float w,float h) {
    const float right=x+w, tools=y+h+10;
    const auto& p=session.contents;
    const float input=std::min(262.f,w-200);
    const auto theme=components::theme::light();
    auto style=components::InputStyle(theme);
    style.text=eui::Color(ink); style.border=eui::Color("#D2DEF0"); style.focusBorder=eui::Color(blue);
    style.placeholder=eui::Color(muted); style.shadow={};
    components::input(u,"preview.search").position(x,y).size(input,34).value(v.query)
        .placeholder(w>=540?"查找预览文字    Ctrl + F":"查找文字").fontSize(16).inset(12)
        .theme(theme).style(style).onChange([&v](const string& value){v.find(value);})
        .onEnter([&v]{v.next(1);}).build();
    // EUI's single-line input normally commits on both Enter and Escape.
    // Forward Escape to the preview-level navigation handler instead.
    auto* search=u.find("preview.search.hit");
    search->onKeyEvent=[handle=search->onKeyEvent](const eui::KeyEvent& event){
        return event.key!=eui::InputKey::Escape && handle(event);
    };
    const float left=x+input+6;
    if(!v.query.empty()) {
        const string count=v.matches.empty()?"无匹配":to_string(v.current+1)+" / "+to_string(v.matches.size());
        label(u,"preview.count",count,left,y,94,34,12,sub,false,true);
        button(u,"preview.matchPrev","left","",left+94,y,32,34,[&v]{v.next(-1);},Quiet,v.matches.empty());
        button(u,"preview.matchNext","right","",left+126,y,32,34,[&v]{v.next(1);},Quiet,v.matches.empty());
        button(u,"preview.searchClear","close","",left+158,y,32,34,[&v]{v.find("");},Quiet);
        hoverTip(u,"preview.matchPrev","上一处",left+110,y);
        hoverTip(u,"preview.matchNext","下一处  Enter",left+142,y);
    }
    if(w>598 || v.query.empty()) {
        const auto summary=(p.truncated?"已截取  ":"")+to_string(p.text.size())+" 字符";
        label(u,"preview.summary",summary,right-125,y,125,34,13,p.truncated?amber:sub,false,true);
    }
    y+=44; h-=44;
    u.rect("preview.paper").position(x,y).size(w,h).color("#FAFCFF").border(1,line).radius(8).build();
    box(u,"preview.gutter",x+52,y+1,1,h-2,line);
    v.wrap(w-90);
    components::virtualList(u,"preview.lines").position(x+1,y+8).size(w-8,h-16)
        .itemCount(v.lines.size()).rowHeight(v.height()).step(3*v.height())
        .overscanViewports(listOverscan(v.height(),h-16))
        .theme(components::theme::light()).scrollbarWidth(6).scrollbarGap(4).offset(v.offset)
        .onChange([&v](float offset){v.offset=offset;})
        .row([&v](Ui& ui,const string& id,std::int64_t j,float width,float rh){
            const auto& text=session.contents.text;
            const auto& row=v.lines[size_t(j)];
            if(row.number) label(ui,id+".number",to_string(row.number),0,0,51,rh,12,muted,false,true);
            if(!v.matches.empty()) {
                const size_t pos=v.matches[v.current], start=std::max(row.start,pos);
                const size_t end=std::min(row.start+row.length,pos+v.queryLength);
                if(start<end) {
                    const float dx=std::accumulate(v.advances.begin()+row.start,v.advances.begin()+start,0.f);
                    const float length=std::accumulate(v.advances.begin()+start,v.advances.begin()+end,0.f);
                    box(ui,id+".mark",66+dx,1,length,rh-2,"#FFE8A3",3);
                }
            }
            label(ui,id+".text",utf8(std::wstring_view(text).substr(row.start,row.length)),66,0,width-66,rh,float(v.fontSize),ink);
        }).build();
    button(u,"preview.smaller","","A−",x,tools,38,34,[&v]{--v.fontSize;},Plain,v.fontSize<=12);
    label(u,"preview.sizeHint",to_string(v.fontSize),x+38,tools,44,34,14,sub,false,true);
    button(u,"preview.larger","","A+",x+82,tools,38,34,[&v]{++v.fontSize;},Plain,v.fontSize>=24);
    hoverTip(u,"preview.smaller","缩小字号",x+19,tools);
    hoverTip(u,"preview.larger","放大字号",x+101,tools);
    if(p.truncated) label(u,"preview.cut","仅显示部分内容",x+134,tools,w-250,34,13,amber);
    copyButton(u,v,right-110,tools);
}
} // namespace desktop::viewer
