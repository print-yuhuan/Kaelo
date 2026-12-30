#pragma once
#include "controls.hpp"
#include "assessment.hpp"
#include "illustrations.hpp"
#include "preview_text.hpp"
#include "preview_audio.hpp"

namespace desktop {
inline void closePreview() {
    if(session.busy() && session.job!=Job::Preview) return;
    viewer::player.stop();
    auto& r=session.result;
    if(session.preview) {
        const auto item=*session.preview;
        const auto previous=r.position(item);
        if(r.selectionDirty) {
            const float pos=r.scrollY;
            r.filter();
            r.scrollY=pos;
        }
        if(!r.visible.empty()) {
            r.revealRow=r.matches[item]?r.position(item):std::min(previous,r.visible.size()-1);
            nextFocus="file."+to_string(r.visible[*r.revealRow]);
        }
    }
    session.leavePreview();
    imageStream.reset();
    session.go(Results);
}

inline void stepPreview(int direction) {
    if(!session.preview || (session.busy() && session.job!=Job::Preview)) return;
    auto& r=session.result;
    const size_t current=r.position(*session.preview);
    if(current>=r.visible.size() || (!current && direction<0)) return;
    const auto next=direction<0?current-1:current+1;
    if(next>=r.visible.size()) return;
    r.revealRow=next;
    session.inspect(r.visible[next]);
}

namespace viewer {
struct View {
    size_t revision=0, current=0;
    float zoom=1, x=0, y=0;
    float downX=0, downY=0, logicalScale=1;
    float mouseX=0, mouseY=0;
    int rotation=0;
    bool raw=false, partial=false;
    ReaderView reader;

    void reset(float factor=1) { zoom=factor; x=y=0; }
    void scale(float multiplier,float anchorX=0,float anchorY=0) {
        const float target=std::clamp(zoom*multiplier,.001f,32.f);
        const float ratio=target/zoom;
        x=anchorX+(x-anchorX)*ratio;
        y=anchorY+(y-anchorY)*ratio;
        zoom=target;
    }
    void showRaw(bool value) {
        raw=value;
        reader.copied=false;
        player.stop();
    }
};
// One preview is shared by the toolbar, keyboard actions and the scroll view.
inline View view;
inline bool sidebar=true;

inline void turnPage(int direction) {
    const auto& p=session.contents;
    if(session.busy() || view.raw || !session.preview || p.kind!=PreviewKind::Pdf) return;
    if(!view.partial && atRisk(session.result.health(*session.preview))) return;
    if(direction<0 ? p.page>0 : p.page+1<p.pageCount)
        session.inspect(*session.preview,direction<0?p.page-1:p.page+1);
}

inline string dimensions(int w,int h) {
    return to_string(w)+" × "+to_string(h)+" px";
}

inline void image(Ui& u,View& v,float x,float y,float w,float h) {
    const auto& p=session.contents;
    const bool swapped=v.rotation%2;
    const float dpi=hwnd?std::max(1.f,GetDpiForWindow(hwnd)/96.f):1.f;
    const float fitScale=swapped?std::min(h/p.width,w/p.height):std::min(w/p.width,h/p.height);
    const float scale=fitScale*v.zoom;
    const float iw=p.width*scale,ih=p.height*scale;
    const float dx=std::max(0.f,((swapped?ih:iw)-w)/2),dy=std::max(0.f,((swapped?iw:ih)-h)/2);
    v.x=std::clamp(v.x,-dx,dx);
    v.y=std::clamp(v.y,-dy,dy);
    u.stack("preview.viewport").position(x,y).size(w,h).clip().content([&]{
        box(u,"preview.mat",0,0,w,h,"#EFF4FA",8);
        u.image("preview.image").stream(imageStream).position((w-iw)/2+v.x,(h-ih)/2+v.y)
            .size(iw,ih).contain().rotate(v.rotation*1.570796327f).build();
        // EUI dispatches pointer motion in logical units and press/drag in pixels.
        u.rect("preview.pan").size(w,h).color(clear)
            .onMove([&v](const core::PointerEvent& e,const core::Rect& b){
                v.mouseX=float(e.x-b.x)-b.width/2;
                v.mouseY=float(e.y-b.y)-b.height/2;
                return false;
            })
            .onScroll([&v](const core::ScrollEvent& e){
                if(!modalOpen()) v.scale(std::pow(1.25f,std::clamp(float(e.y),-5.f,5.f)),v.mouseX,v.mouseY);
            })
            .onPress([&v,w](const core::PointerEvent&,const core::Rect& b){
                v.downX=v.x;
                v.downY=v.y;
                v.logicalScale=w/std::max(1.f,b.width);
            })
            .onDrag([&v](const core::dsl::DragEvent& e){
                if(modalOpen()) return;
                v.x=v.downX+float(e.totalX)*v.logicalScale;
                v.y=v.downY+float(e.totalY)*v.logicalScale;
            })
            .cursor(dx>.5f||dy>.5f?core::CursorShape::Hand:core::CursorShape::Arrow).build();
    }).build();

    const float tools=y+h+10,right=x+w;
    const bool pdf=p.kind==PreviewKind::Pdf;
    if(pdf) {
        const string pages=to_string(p.page+1)+" / "+to_string(p.pageCount)+" 页";
        const float labelWidth=std::clamp(w-358,70.f,114.f);
        button(u,"preview.pagePrev","left","",x,tools,34,34,[]{turnPage(-1);},Plain,!p.page);
        label(u,"preview.page",fit(pages,labelWidth,13),x+34,tools,labelWidth,34,13,ink,false,true);
        button(u,"preview.pageNext","right","",x+34+labelWidth,tools,34,34,[]{turnPage(1);},Plain,p.page+1>=p.pageCount);
        hoverTip(u,"preview.pagePrev","上一页  Page Up",x+17,tools);
        hoverTip(u,"preview.pageNext","下一页  Page Down",x+51+labelWidth,tools);
    } else {
        label(u,"preview.tip",w>555?"滚轮缩放  ·  拖动平移":"滚轮缩放",x,tools,w-320,34,13,sub);
    }
    const float fitWidth=w<535?40.f:102.f;
    const float z=right-fitWidth-159;
    button(u,"preview.rotate","rotate","",z-46,tools,36,34,[&v]{
        v.rotation=(v.rotation+1)%4;
        v.reset();
    });
    button(u,"preview.zoomOut","zoomOut","",z,tools,36,34,[&v]{v.scale(.8f);},Plain,v.zoom<=.001f);
    const string percent=to_string(std::max(1,int(std::round(scale*dpi*100))))+"%";
    button(u,"preview.actual","",percent,z+38,tools,72,34,[&v,fitScale,dpi]{v.reset(1/(fitScale*dpi));},Quiet);
    button(u,"preview.zoomIn","zoomIn","",z+112,tools,36,34,[&v]{v.scale(1.25f);},Plain,v.zoom>=32);
    button(u,"preview.fit","fit",fitWidth<50?"":"适应窗口",right-fitWidth,tools,fitWidth,34,[&v]{v.reset();},v.zoom==1?Soft:Plain);
    hoverTip(u,"preview.rotate","顺时针旋转 90°",z-28,tools);
    hoverTip(u,"preview.zoomOut","缩小预览",z+18,tools);
    hoverTip(u,"preview.actual","按预览图的实际像素显示",z+74,tools);
    hoverTip(u,"preview.zoomIn","放大预览",z+130,tools);
    hoverTip(u,"preview.fit","适应窗口",right-fitWidth/2,tools);
}

inline string caption(const Preview& p) {
    switch(p.kind) {
        case PreviewKind::Image: return "图片预览";
        case PreviewKind::Audio: return "音频试听";
        case PreviewKind::Pdf: return "PDF 预览";
        case PreviewKind::Text: return "文本预览";
        case PreviewKind::Archive: return p.format==L"ZIP"?"文件目录":"文档正文";
        case PreviewKind::Binary:
        case PreviewKind::Error:
        case PreviewKind::Empty: return "检测结果";
        default: return "文件预览";
    }
}

inline Assessment currentCheck(size_t i) {
    // Never paint a previous file's evidence while the worker is still reading.
    if(session.job==Job::Preview || i>=session.result.assessments.size()) return {};
    return session.result.assessments[i];
}

inline string positions(Byte mask) {
    string text;
    for(int j=0;j<3;++j) if(mask&(1<<j)) {
        if(!text.empty()) text+="、";
        text+=j==0?"开头":j==1?"中段":"末尾";
    }
    return text;
}

inline void fileDetails(size_t i) {
    if(session.busy() || session.preview!=i) return;
    const auto& f=session.result.files.at(i);
    const auto& p=session.contents;
    const auto a=currentCheck(i);
    auto body=f.name+L"\n\n检测结果　"+healthName(a.health)+L"\n"+assessmentReason(a);
    if(a.sampled) {
        body+=wstring(a.complete?L"\n完整读取　":L"\n抽样读取　")+std::to_wstring(a.sampled)+L" 字节";
        const auto zeros=Byte(a.parts&a.zeroParts), data=Byte(a.parts&~a.zeroParts);
        if(a.complete && a.parts==1)
            body+=zeros?L"\n整个文件的字节均为零。":L"\n文件中含有非零字节。";
        else {
            if(zeros) body+=L"\n全部为零　"+wide(positions(zeros));
            if(data) body+=L"\n包含非零字节　"+wide(positions(data));
        }
        body+=a.complete?L"\n完整读取不保证内容完好，请核对恢复后的副本。":
                         L"\n抽样仅反映已检查的位置，不能判断整个文件是否完好。";
    }
    if(!p.message.empty() && a.health!=Health::Zero && p.message!=assessmentReason(a))
        body+=L"\n\n预览说明　"+p.message;
    body+=L"\n\n文件大小　"+std::to_wstring(f.size)+L" 字节";
    body+=L"\n识别格式　"+(p.format.empty()?wstring(L"未识别"):p.format);
    if(p.kind==PreviewKind::Image)
        body+=L"\n原图尺寸　"+wide(dimensions(p.originalWidth,p.originalHeight));
    if(p.width) body+=L"\n预览尺寸　"+wide(dimensions(p.width,p.height));
    if(!p.encoding.empty()) body+=L"\n内容编码　"+p.encoding;
    if(p.kind==PreviewKind::Pdf) body+=L"\n总页数　"+std::to_wstring(p.pageCount);
    if(p.kind==PreviewKind::Audio) body+=L"\n试听时长　"+wide(duration(p.sound.seconds()));
    body+=L"\n\n识别方式　";
    body+=f.origin==Origin::Signature?L"文件特征":f.origin==Origin::Fat?L"FAT 目录项":L"NTFS 记录";
    if(!f.extents.empty()) body+=L"\n起始偏移　"+std::to_wstring(f.extents.front().offset)+L" 字节";
    body+=L"\n数据段数　"+std::to_wstring(f.extents.size());
    if(!f.note.empty()) body.append(L"\n\n扫描说明　").append(f.note);
    details(L"文件详情",body);
}

inline void evidence(Ui& u,const Assessment& a,float x,float y,float w,float h,bool loading) {
    const bool risk=a.health==Health::Suspect || a.health==Health::Zero;
    const bool error=a.health==Health::ReadError;
    const bool positive=a.health==Health::Previewable || a.health==Health::Matched;
    const auto color=loading?sub:healthColor(a.health);
    const auto fill=error?"#FBF0FA":a.health==Health::Zero?"#FFF0F1":risk?"#FFF6E9":positive?"#ECF9F6":"#F0F5FC";
    box(u,"preview.health.box",x,y,w,h,fill,10);
    x+=11; w-=22;
    const float t=y+std::round((h-57)/2);
    icon(u,"preview.health.icon",loading?"clock":error||risk?"warning":positive?"check":"scan",
         x,t+3,18,color);
    label(u,"preview.health",loading?"检测中":utf8(healthName(a.health)),x+24,t,84,24,14,color,true);
    if(loading || !a.sampled || !a.parts) {
        const auto hint=loading?"正在读取文件数据…":error?"未能完成读取。":"暂无检测数据。";
        label(u,"preview.sample",hint,x,t+30,w,24,13,sub);
        return;
    }
    const auto scope=string(a.complete?"完整读取 ":"抽样 ")+to_string(a.sampled)+" B";
    const float sw=std::ceil(measure(scope,12))+3;
    label(u,"preview.sample",scope,x+w-sw,t,sw,24,12,sub);

    const unsigned count=(a.parts&1)+((a.parts>>1)&1)+((a.parts>>2)&1);
    const float cell=(w-7*(count-1))/count;
    int pos=0;
    for(int j=0;j<3;++j) {
        if(!(a.parts&(1<<j))) continue;
        const auto id="preview.sample."+to_string(j);
        const bool zero=(a.zeroParts&(1<<j))!=0;
        const float left=x+pos++*(cell+7);
        const auto tone=zero?amber:green;
        string value=positions(Byte(1<<j))+(zero?"全零":"非零");
        if(a.complete && count==1) value=zero?"全文件为零":"含非零字节";
        box(u,id+".bar",left,t+30,cell,4,zero?"#EDA755":"#25B39D",2);
        label(u,id,value,left,t+37,cell,21,12,tone,false,true);
    }
}

inline void information(Ui& u,float x,float y,float w,float h,float header) {
    const size_t i=*session.preview;
    const auto& file=session.result.files[i];
    const auto& p=session.contents;
    const auto a=currentCheck(i);
    const bool loading=session.job==Job::Preview;
    const auto offset=file.extents.empty()?"—":to_string(file.extents.front().offset)+" B";
    const auto origin=file.origin==Origin::Signature?"文件特征":file.origin==Origin::Fat?"FAT 目录项":"NTFS 记录";
    const bool pic=p.kind==PreviewKind::Image;
    const bool compact=h<405;
    const float inset=compact?14.f:18.f, bottom=y+h;
    panel(u,"preview.side",x,y,w,h);
    x+=inset; w-=inset*2;
    title(u,"preview.info","info","文件信息",x,header);
    button(u,"preview.detail","external","详情",x+w-74,header,78,36,[i]{fileDetails(i);},Quiet,session.busy());
    float at=header+(compact?43:49);
    const float eh=compact?74.f:86.f;
    evidence(u,a,x,at,w,eh,loading);
    at+=eh+(compact?7:12);

    const bool runs=!pic || bottom-at>=174;
    const bool hasMeta=p.kind==PreviewKind::Pdf || p.kind==PreviewKind::Audio || !p.encoding.empty();
    const int extra=pic?2:hasMeta?1:0;
    const float row=std::clamp(std::floor((bottom-at-10)/(4+extra+int(runs))),22.f,compact?30.f:37.f);
    auto field=[&](const string& key,const string& name,const string& value) {
        label(u,key+".label",name,x,at,70,row,14,sub);
        const float font=measure(value,14)>w-73?12.f:14.f;
        label(u,key+".value",fit(value,w-73,font),x+73,at,w-73,row,font,ink);
        at+=row;
    };
    // Filename categories alone cannot identify the actual bytes in a deleted record.
    field("preview.format","识别格式",loading?"检测中":p.format.empty()?"未识别":utf8(p.format));
    field("preview.size","文件大小",bytes(file.size));
    if(pic) {
        field("preview.pixels","原图尺寸",dimensions(p.originalWidth,p.originalHeight));
        field("preview.raster","预览尺寸",dimensions(p.width,p.height));
    } else if(p.kind==PreviewKind::Pdf) field("preview.pages","文档页数",to_string(p.pageCount)+" 页");
    else if(p.kind==PreviewKind::Audio) field("preview.seconds","试听时长",duration(p.sound.seconds()));
    else if(!p.encoding.empty()) field("preview.encoding","文本编码",utf8(p.encoding));
    field("preview.mode","识别方式",origin);
    field("preview.offset","起始偏移",offset);
    if(runs) field("preview.runs","数据段数",to_string(file.extents.size())+" 段");
    if(loading) return;

    // Smaller windows keep the full report one click away instead of
    // partially clipping a paragraph at the bottom of the panel.
    at+=9;
    const auto reason=a.health==Health::Zero ?
        "文件名和大小来自扫描记录。即使记录仍在，原始内容也可能已被清除。":
        a.health==Health::Suspect && p.malformed && !p.message.empty() ? utf8(p.message) :
        utf8(assessmentReason(a));
    auto note=[&](const string& id,const string& text) {
        if(text.empty() || text.find_first_of("\n\r")!=string::npos) return;
        const float height=(1+std::ceil(measure(text,13)/(w-16)))*22;
        if(at+height+19>bottom) return;
        box(u,id+".line",x,at,w,1,line);
        para(u,id,text,x,at+11,w,height,13,sub);
        at+=height+10;
    };
    if(!p.message.empty() && p.kind!=PreviewKind::Error && p.kind!=PreviewKind::Binary)
        note("preview.hint",utf8(p.message));
    note("preview.evidence",reason);
    note("preview.note",utf8(file.note));
}

inline const string& zeroArt() {
    static const string art=R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="144" height="132" viewBox="0 0 144 132">
 <defs>
  <linearGradient id="cover" x1="0%" y1="0%" x2="60%" y2="100%">
   <stop stop-color="#6FCBFF"/><stop offset="1" stop-color="#295BDD"/>
  </linearGradient>
  <linearGradient id="paper" x1="15%" y1="0%" x2="55%" y2="100%">
   <stop stop-color="#FFFFFF"/><stop offset="1" stop-color="#DAEDFF"/>
  </linearGradient>
 </defs>
 <ellipse cx="72" cy="107" rx="63" ry="14" fill="#E3EFFF"/>
 <ellipse cx="70" cy="106" rx="43" ry="8" fill="#C9E1FF"/>
 <path d="M10 46h10m-5-5v10M118 23h10m-5-5v10" fill="none" stroke="#88B8FE" stroke-width="3" stroke-linecap="round"/>
 <circle cx="25" cy="80" r="3" fill="#2DCCBE"/><circle cx="132" cy="77" r="2" fill="#66ACFC"/>
 <g transform="translate(26 22) rotate(-8)">
  <rect y="3" width="73" height="91" rx="10" fill="url(#cover)"/>
  <path d="M17 0H61L82 21V79Q82 88 73 88H17Q8 88 8 79V9Q8 0 17 0Z" fill="url(#paper)" stroke="#91C5FF" stroke-width="2"/>
  <path d="M61 0V15Q61 21 67 21H82Z" fill="#80BAFF"/>
  <g fill="none" stroke="#70A8F7" stroke-width="4">
   <rect x="23" y="30" width="11" height="18" rx="5.5"/>
   <rect x="43" y="30" width="11" height="18" rx="5.5"/>
   <rect x="23" y="58" width="11" height="18" rx="5.5" opacity=".45"/>
   <rect x="43" y="58" width="11" height="18" rx="5.5" opacity=".45"/>
  </g>
 </g>
 <circle cx="101" cy="90" r="26" fill="#204CC1"/>
 <circle cx="101" cy="87" r="26" fill="url(#cover)" stroke="white" stroke-width="2.5"/>
 <path d="M90 87H112" stroke="white" stroke-width="6.5" stroke-linecap="round"/>
</svg>)svg";
    return art;
}

inline void status(Ui& u,float x,float y,float w,float h,bool loading) {
    const size_t i=*session.preview;
    const auto& p=session.contents;
    const auto a=currentCheck(i);
    const float middle=x+w/2;
    box(u,"preview.status.field",x,y,w,h,"#F7FAFE",10);
    if(loading) {
        icon(u,"preview.status.icon","clock",middle-16,y+h/2-42,32,blue);
        label(u,"preview.status","正在读取并检测文件…",x,y+h/2,w,30,15,sub,false,true);
        return;
    }
    const bool retry=p.kind==PreviewKind::Error || a.health==Health::ReadError;
    const bool zero=a.health==Health::Zero, suspect=a.health==Health::Suspect;
    const string& art=retry || suspect?illustration("error"):zero?zeroArt():illustration("nothing");
    const string coverage=a.sampled?(a.complete?"已完整读取 "+to_string(a.sampled)+" 字节。":
        "已抽查"+positions(a.parts)+"，共 "+to_string(a.sampled)+" 字节。"):"";
    string heading,description,tip;
    if(retry) {
        heading=a.sampled?"部分数据读取失败":"暂时无法读取文件";
        description=a.issue==Issue::Extents?utf8(assessmentReason(a)):"请检查磁盘连接和读取权限后重试。";
    } else if(zero) {
        heading=a.complete?"文件内容全部为零":"抽样数据全部为零";
        description=coverage;
        tip=a.complete?"如需找回原有内容，请检查其他副本或备份。":
                       "未抽查的位置仍可能保留数据。";
    } else if(suspect) {
        heading="文件内容可能已损坏";
        description=a.issue==Issue::Header?
            (a.zeroParts&1?"文件头全为零，其他位置仍有数据。":"文件头与扩展名不符，也可能是扩展名有误。"):
            utf8(assessmentReason(a));
        tip=p.kind==PreviewKind::Binary?coverage:"可切换到「查看内容」，核对仍能读取的部分。";
    } else if(p.kind==PreviewKind::Empty) {
        heading="文件为空";
        description="此文件大小为零，没有可预览的内容。";
    } else {
        heading="暂时无法预览此文件";
        if(a.issue==Issue::OutsideSample) description="抽样位置全为零，其他位置仍有数据。";
        else if(a.issue==Issue::BlankTail) description="文件头符合格式特征，末尾采样全为零。";
        else description=p.format.empty() && a.sampled?coverage:utf8(p.message);
        tip="无法预览并不代表文件已损坏。";
    }
    const bool compact=h<302;
    const float size=std::clamp(std::round(h*.37f),76.f,166.f);
    const float font=compact?13.f:14.f, lineHeight=compact?23.f:27.f;
    if(description.empty() || description.find_first_of("\r\n")!=string::npos ||
       measure(description,font)>w-36)
        description=suspect?"文件数据可能不完整，请查看检测详情。":"请查看文件详情，了解预览限制。";
    const bool canHide=zero && !session.result.hideZero;
    const float extra=retry||!sidebar||canHide?44:0;
    const float block=size+36+lineHeight*(tip.empty()?1:2)+extra;
    float top=y+std::floor((h-block)/2);
    u.svg("preview.status.icon").source(art).position(middle-size/2,top).size(size,size).contain().build();
    top+=size;
    label(u,"preview.status",heading,x,top,w,32,compact?18:21,ink,true,true);
    top+=36;
    label(u,"preview.status.reason",description,x,top,w,lineHeight,font,sub,false,true);
    top+=lineHeight;
    if(!tip.empty()) {
        label(u,"preview.tip",tip,x,top,w,lineHeight,font,sub,false,true);
        top+=lineHeight;
    }
    if(retry) button(u,"preview.retry","refresh","重新读取",middle-58,top+10,116,34,
                     []{session.inspect(*session.preview);},Soft);
    else if(canHide) button(u,"preview.hideZero","filter","隐藏疑似清除并返回",middle-96,top+10,192,34,[]{
        auto& r=session.result;
        r.hideZero=true;
        if(r.healthFilter==Health::Zero) r.healthFilter=Health::Count;
        r.selectionDirty=true;
        closePreview();
    },Soft);
    else if(!sidebar) button(u,"preview.report","info","查看详情",middle-58,top+10,116,34,
                             [i]{fileDetails(i);},Soft);
}
} // namespace viewer

inline void previewPage(Ui& u,float w,float vh) {
    auto& s=session;
    const auto& r=s.result;
    const size_t i=*s.preview;
    const auto& file=r.files[i];
    const auto& p=s.contents;
    const bool loading=s.job==Job::Preview, compact=vh<490;
    const float h=std::max(vh,358.f),side=std::clamp(w*.285f,260.f,355.f);
    const float pw=viewer::sidebar?w-side-16:w;
    const float top=compact?60.f:74.f, bottom=h-(compact?12.f:19.f), head=top+(compact?10:16);
    const float nav=(top-38)/2, content=head+(compact?45:50),pad=compact?14.f:18.f;
    auto& v=viewer::view;
    if(v.revision!=s.previewRevision) {
        const auto position=r.position(i);
        const bool keepPartial=v.partial && position==v.current;
        v={};
        v.partial=keepPartial;
        v.revision=s.previewRevision;
        v.current=position;
    }
    const auto current=v.current;
    const bool unsupported=p.kind==PreviewKind::Binary || p.kind==PreviewKind::Error || p.kind==PreviewKind::Empty;
    // A mismatched file can still have a readable fragment (e.g. plain
    // text under a JPEG name). Keep it accessible without hiding the warning.
    const bool partial=!loading && !unsupported && atRisk(r.health(i));
    const bool report=unsupported || (partial && !v.partial);
    const bool raw=v.raw && !p.header.empty();
    u.stack("preview").size(w,h).content([&]{
        button(u,"preview.return","back","返回列表",0,nav,118,38,closePreview,Plain);
        fileIcon(u,"preview.file",r.types[i],138,nav+5,28);
        label(u,"preview.name",fitFilename(utf8(file.name),w-395,17,true),176,nav,w-395,38,17,ink,true);
        button(u,"preview.sidebar","sidebar","",w-196,nav,40,38,[]{viewer::sidebar=!viewer::sidebar;},
               viewer::sidebar?Soft:Plain);
        hoverTip(u,"preview.sidebar",viewer::sidebar?"收起文件信息":"展开文件信息",w-176,nav,true);
        button(u,"preview.select",r.marks[i]?"check":"selection",r.marks[i]?"取消勾选":"勾选此文件",w-146,nav,146,38,
               [i]{auto& r=session.result;r.mark(i,!r.marks[i]);},r.marks[i]?Soft:Primary,loading);
        panel(u,"preview.main",0,top,pw,bottom-top);
        const string counter=to_string(current+1)+" / "+to_string(r.visible.size());
        const float cw=std::max(72.f,std::ceil(measure(counter,14))+20), bw=pw-cw<510?36.f:88.f;
        const float prev=pw-pad-2*bw-cw;
        if(!loading && !p.header.empty()) {
            const int tabs=partial?3:2;
            const float bw1=std::min(112.f,std::floor((prev-pad-8)/tabs)-4);
            const bool narrow=bw1<108;
            const bool check=partial || unsupported;
            button(u,"preview.content",narrow?"":check?"scan":"eye",check?"检测结果":viewer::caption(p),
                   pad,head,bw1,36,[&v]{v.partial=false;v.showRaw(false);},raw || (partial && v.partial)?Quiet:Soft);
            if(partial) button(u,"preview.partial",narrow?"":"eye","查看内容",pad+bw1+4,head,bw1,36,
                               [&v]{v.partial=true;v.showRaw(false);},!raw && v.partial?Soft:Quiet);
            button(u,"preview.raw",narrow?"":"list","十六进制",pad+(bw1+4)*(tabs-1),head,bw1,36,
                   [&v]{v.showRaw(true);},raw?Soft:Quiet);
        } else title(u,"preview.body","eye",viewer::caption(p),pad,head);
        button(u,"preview.prev","left",bw<50?"":"上一项",prev,head,bw,36,
               []{stepPreview(-1);},Plain,!current);
        label(u,"preview.counter",counter,prev+bw,head,cw,36,14,sub,false,true);
        button(u,"preview.next","right",bw<50?"":"下一项",pw-pad-bw,head,bw,36,
               []{stepPreview(1);},Plain,current+1>=r.visible.size());
        const float ph=bottom-content-(compact?54:60),width=pw-2*pad;
        if(loading || p.header.empty() || (report && !raw)) viewer::status(u,pad,content,width,ph+40,loading);
        else if(raw) viewer::hex(u,v.reader,pad,content,width,ph);
        else if(imageStream && p.width>0 && p.height>0) viewer::image(u,v,pad,content,width,ph);
        else if(p.kind==PreviewKind::Audio) viewer::audio(u,pad,content,width,ph);
        else viewer::text(u,v.reader,pad,content,width,ph);
        hoverTip(u,"preview.prev","上一项  ←",prev+bw/2,head);
        hoverTip(u,"preview.next","下一项  →",pw-pad-bw/2,head);
        if(viewer::sidebar) viewer::information(u,pw+16,top,side,bottom-top,head);
    }).build();
}
} // namespace desktop
