#pragma once
#include "controls.hpp"
#include "home.hpp"
#include "illustrations.hpp"

namespace desktop {
inline std::shared_ptr<core::render::ImageStream> imageStream;
inline void updateImage() {
    auto& p=session.contents;
    imageStream.reset();
    if(p.rgba.empty()) return;
    imageStream=std::make_shared<core::render::ImageStream>();
    core::render::ImageFrame frame;
    frame.width=p.width; frame.height=p.height; frame.stride=4*p.width;
    frame.pixels=std::make_shared<std::vector<Byte>>(std::move(p.rgba));
    frame.sequence=1;
    imageStream->submit(std::move(frame));
}
inline void empty(Ui& u,float w,float vh,const string& id,const string& main,const string& hint,
                  const string& iconName="search",const string& actionName={},Action action={}) {
    const float h=std::max(338.f,vh);
    const auto firstLine=hint.substr(0,hint.find_first_of("\r\n"));
    const bool more=measure(firstLine,15)>w-82 || firstLine.size()!=hint.size();
    const float size=std::clamp(h*.3f,92.f,158.f);
    const auto& scene=illustration(iconName=="history"?"history":iconName=="info"?"error":id=="nothing"?"nothing":"empty");
    const float bottom=std::round((h+size-(action||more?146.f:88.f))/2);
    u.stack(id).size(w,h).content([&]{
        panel(u,id+".card",0,20,w,h-40);
        u.svg(id+".scene").source(scene).position((w-size)/2,bottom-size).size(size,size).contain().build();
        label(u,id+".heading",main,20,bottom+4,w-40,38,21,ink,true,true);
        label(u,id+".hint",fit(firstLine,w-80,15),40,bottom+47,w-80,30,15,sub,false,true);
        if(action) button(u,id+".action","drive",actionName,w/2-76-(more?66:0),bottom+98,152,40,action,Primary,session.busy());
        if(more) button(u,id+".more","info","查看详情",w/2+(action?22:-60),bottom+98,120,40,
                        [hint]{details(L"扫描详情",wide(hint));},Plain);
    }).build();
}
inline string durationText(double seconds) {
    const auto n=static_cast<long long>(std::clamp(seconds,0.,360000000.));
    char buf[32]{};
    sprintf_s(buf,"%02lld:%02lld:%02lld",n/3600,n/60%60,n%60);
    return buf;
}

inline string discoveryRate(u64 count,double elapsed) {
    if(elapsed<1 || count==0) return "—";
    const double speed=count/elapsed;
    if(speed<.1) return "< 0.1 项/秒";
    char text[48]{};
    sprintf_s(text,speed<10?"%.1f 项/秒":"%.0f 项/秒",speed);
    return text;
}

inline void taskPage(Ui& u,float w,float vh) {
    auto& s=session;
    const auto elapsed=s.activeSeconds();
    const u64 done=s.done,total=s.total,count=s.count;
    const bool scanning=s.job==Job::Scan, quick=scanning&&!s.deep;
    const auto phase=s.phase.load();
    const bool indexing=scanning && phase==ScanPhase::Index, sampling=scanning && phase==ScanPhase::Sample;
    const auto& source=scanning?*s.chosen:s.result.source;
    const string task=scanning?(quick?"快速扫描":"深度扫描"):"文件恢复";
    const auto caption=s.stop?"正在停止":indexing?"正在整理结果":s.pause?"已暂停":
        sampling?"正在抽查文件":!total?(scanning?"正在准备":"正在核对文件"):(scanning?"扫描中":"恢复中");
    const auto tone=s.stop?sub:s.pause?amber:blue;
    const float h=std::max(vh,364.f), width=std::min(w,1056.f), x=std::round((w-width)/2);
    const float card=std::clamp(std::round(h*.64f),338.f,400.f),y=std::round((h-card)/2);
    const float pad=width<900?24.f:32.f, track=width-2*pad;
    const float progress=std::round(card*.33f), metrics=progress+48;
    const double fraction=total?std::min(1.,double(done)/double(total)):0.;
    const bool timed=elapsed>=1 && done && total && !sampling && !indexing && !s.stop;
    const string percent=total ? to_string(int(fraction*100))+"%" : "准备中";
    const string note=s.stop?(scanning?"正在停止扫描，已找到的文件会保留。":"正在停止恢复，已写完的文件会保留。"):
        indexing?"正在整理文件名和筛选条件，即将显示扫描结果。":
        s.pause?"已暂停计时。点击「继续」从当前位置接着处理。":
        sampling?"正在抽查文件内容，最多检查 24 项。稍后可在扫描结果中继续检测。":
        !scanning?"同名文件会自动编号。完成后可在「恢复记录」中打开目标目录。":
        quick?"正在读取文件系统记录。请保持设备连接，避免向源盘写入数据。":
        "按文件内容识别，结果可能包含现有文件和内嵌图片。";
    u.stack("task").size(w,h).content([&]{
        u.stack("task.content").position(x,y).size(width,card).content([&]{
            panel(u,"task.bg",0,0,width,card);
            const float top=std::round((progress-64)*.5f);
            u.svg("task.art").source(scanning?scanArt(s.deep):illustration("image")).position(pad,top).size(64,64).contain().build();
            label(u,"task.title",task,pad+82,top,116,34,23,ink,true);
            badge(u,"task.stage",caption,pad+196,top+4,std::ceil(measure(caption,13))+24,s.pause?amber:blue);
            label(u,"task.source",homePage::sourceLabel(source,width-320),pad+82,top+36,width-320,26,14,sub);
            const float pw=std::ceil(measure(percent,total?30.f:20.f,true))+3;
            label(u,"task.pct",percent,width-pad-pw,top+5,pw,50,total?30.f:20.f,tone,true);
            meter(u,"task.progress",pad,progress,track,10,float(fraction),tone);
            if(!total && !s.pause && !s.stop)
                box(u,"task.indeterminate",pad+float(1-std::cos(elapsed*3))*track*.4f,progress,track*.2f,10,blue,5);
            const string info=quick?"数据源大小  "+bytes(source.capacity):!total?"正在准备…":
                (scanning?"已读取  ":"已处理  ")+bytes(done)+"  /  "+bytes(total);
            label(u,"task.volume",info,pad,progress+13,track,28,13,sub);
            const float inset=pad+18, cell=(track-36)/4;
            box(u,"task.band",pad,metrics,track,card-metrics-77,"#F5F8FE",10);
            const float middle=std::round((card-77+metrics)/2);
            auto metric=[&](int i,const string& id,const string& mark,const string& key,const string& value) {
                const float left=inset+i*cell+(i?14:0);
                if(i) box(u,id+".rule",left-14,middle-20,1,40,line);
                icon(u,id+".icon",mark,left,middle-25,18,sub);
                label(u,id+".key",key,left+25,middle-29,cell-45,25,13,sub);
                label(u,id,fit(value,cell-23,17,true),left,middle-3,cell-23,31,17,ink,true);
            };
            metric(0,"task.found","file",scanning?"已找到":"待恢复文件",to_string(count)+" 个文件");
            metric(1,"task.speed","speed",quick?"平均发现速度":"平均处理速度",
                   quick?discoveryRate(count,elapsed):timed?bytes(u64(done/elapsed))+"/s":"—");
            metric(2,"task.clock","clock","已用时间",durationText(elapsed));
            metric(3,"task.eta","hourglass","预计剩余",s.pause?"已暂停":
                   timed && fraction>0 && fraction<1?durationText(std::ceil(elapsed*(1.-fraction)/fraction)):"—");
            icon(u,"task.info",s.pause?"pause":"info",pad,card-48,19,tone);
            label(u,"task.note",fit(note,track-30),pad+29,card-57,track-30,36,14,sub);
        }).build();
    }).build();
}
} // namespace desktop
#include "viewer.hpp"
namespace desktop {
inline void focusResult(size_t row) {
    auto& r=session.result;
    if(row>=r.visible.size()) return;
    r.revealRow=row;
    nextFocus="file."+to_string(r.visible[row]);
}
inline void rowKeyboard(Ui& u,const string& id,size_t row,size_t index,float viewport,float height) {
    const size_t page=std::max<size_t>(1,size_t(viewport/height));
    u.find(id)->onKeyEvent=[row,index,page](const eui::KeyEvent& key){
        using K=eui::InputKey;
        auto& r=session.result;
        if(modalOpen() || session.preview || session.page!=Results || !key.isDown() || key.modifiers.alt ||
           row>=r.visible.size() || r.visible[row]!=index) return false;
        const size_t last=r.visible.size()-1;
        switch(key.key) {
        case K::Up: focusResult(row?row-1:0); break;
        case K::Down: focusResult(std::min(last,row+1)); break;
        case K::PageUp: focusResult(row>page?row-page:0); break;
        case K::PageDown: focusResult(std::min(last,row+page)); break;
        case K::Home: focusResult(0); break;
        case K::End: focusResult(last); break;
        case K::Enter:
        case K::NumpadEnter:
            if(key.action==core::KeyAction::Press && (!session.busy() || session.job==Job::Preview) && r.input)
                invokeAction([index]{session.inspect(index);});
            break;
        case K::Space:
            if(key.action==core::KeyAction::Press) {
                r.chooseRow(row,key.modifiers.shift);
                // In a selected-only list the row disappears on uncheck.
                if(r.onlySelected && !r.marks[index]) r.revealRow=row;
            }
            break;
        case K::A:
            if(!key.modifiers.control) return false;
            if(key.action==core::KeyAction::Press) r.markMatching(true);
            break;
        default: return false;
        }
        return true;
    };
}
inline void resetSearch() {
    auto& r=session.result;
    if(!r.query.empty()) {
        r.query.clear();
        r.filter();
    }
    nextFocus="search.hit";
}
inline void searchInput(Ui& u,float w,float y) {
    auto theme=components::theme::light();
    auto style=components::InputStyle(theme);
    style.text=eui::Color(ink); style.border=eui::Color("#D2DEF0"); style.focusBorder=eui::Color(blue);
    style.placeholder=eui::Color(muted); style.shadow={};
    u.stack("query").position(20,y).size(w,38).content([&]{
        components::input(u,"search").size(w,38).value(session.result.query).placeholder(w<210?"搜索文件名":"搜索文件名或扩展名")
          .fontSize(17).inset(38).theme(theme).style(style).onChange([](const string& val){
              auto& r=session.result;
              if (r.query!=val) {r.query=val;r.filter();}
          }).onEnter([]{focusResult(0);}).build();
        // A single-line EUI input invokes onEnter on Escape as well. Escape
        // should only clear this keyword and leave the other filters intact.
        auto* field=u.find("search.hit");
        field->onKeyEvent=[edit=field->onKeyEvent](const eui::KeyEvent& k){
            using K=eui::InputKey;
            if(k.action==core::KeyAction::Press && !k.modifiers.alt) {
                if(k.key==K::Escape) {resetSearch();return true;}
                if(k.key==K::Down || k.key==K::NumpadEnter) {focusResult(0);return true;}
            }
            return edit(k);
        };
        icon(u,"query.icon","search",11,10,18,muted);
        if(session.result.query.empty() && w>=294 && !u.isFocused("search.hit")) {
            box(u,"query.key",w-66,8,56,22,"#F1F5FB",5);
            label(u,"query.key.text","Ctrl + F",w-66,8,56,22,12,sub,false,true);
        }
        if(!session.result.query.empty())
            button(u,"query.reset","close","",w-34,4,30,30,resetSearch,Quiet);
    }).build();
}
inline void fileTypes(Ui& u,float w,float y) {
    const auto& r=session.result;
    int groups=0;
    for(const auto n:r.totals) if(n) ++groups;
    float x=20;
    const float limit=(w-40)/std::max(1,groups)-6;
    for(int k=0;k<ResultsModel::TypeCount;++k) {
        if(!r.totals[k]) continue;
        const auto type=ResultsModel::Type(k);
        const string id="type."+to_string(k);
        const bool selected=r.category==k;
        const auto count=to_string(r.hits[k]);
        const float tw=std::ceil(measure(typeName(type),14,selected))+3,cw=std::ceil(measure(count,13))+4;
        const float width=std::min(limit,tw+cw+56);
        const bool symbol=width>=tw+cw+42;
        const float left=x+std::round((width-tw-cw-6-(symbol?24:0))*.5f);
        hit(u,id,x,y,width,32,[type]{
            auto& r=session.result;
            if(r.category==type) return;
            r.category=type;
            r.filter();
        },selected?light:clear,"#F1F6FD",8,selected?"#CFE1FF":clear,selected?1:0);
        if(symbol) {
            if(!k) icon(u,id+".all","grid",left,y+7,18,selected?blue:sub);
            else fileIcon(u,id+".icon",type,left,y+6,19);
        }
        const float labelX=left+(symbol?24:0);
        label(u,id+".name",typeName(type),labelX,y,tw,32,14,selected?blue:ink,selected);
        label(u,id+".count",count,labelX+tw+6,y,cw,32,13,selected?blue:sub);
        x+=width+6;
    }
}
inline void sortable(Ui& u,const string& id,const string& name,float x,float y,float width,
                     ResultsModel::Order first,ResultsModel::Order second) {
    const auto order=session.result.order;
    const bool active=order==first || order==second;
    const bool asc=order==ResultsModel::NameAsc || order==ResultsModel::OffsetAsc || order==ResultsModel::Smallest || order==ResultsModel::BestFirst;
    hit(u,id,x-8,y+2,width,34,[first,second]{session.result.sortBy(first,second);},
        active?"#E7F0FF":clear,"#DFEAFA",6);
    label(u,id+".label",name,x,y,width-26,38,13,active?blue:sub,active);
    icon(u,id+".arrow",active?(asc?"ascending":"descending"):"sort",x+std::ceil(measure(name,13,active))+7,y+11,16,active?blue:muted);
    if(first==ResultsModel::BestFirst) {
        hoverTip(u,id,order==first?"优先显示风险项":order==second?"恢复扫描顺序":"优先显示可预览文件",x+53,y);
        return;
    }
    hoverTip(u,id,order==second?"恢复扫描顺序":order==first?(asc?"降序排列":"升序排列"):
        first==ResultsModel::Largest?"从大到小":"升序排列",x+width/2-9,y);
}
inline const char* healthFill(Health h) {
    switch(h) {
        case Health::Previewable: return "#DFF7EF";
        case Health::Matched: return "#E5F6F4";
        case Health::Data: return light;
        case Health::Suspect: return "#FFF3DA";
        case Health::Zero: return "#FFEAEC";
        case Health::ReadError: return "#FBEAF7";
        default: return "#EFF3F8";
    }
}
inline void healthFilters(Ui& u,float w,float y) {
    const auto& r=session.result;
    struct Choice { Health code; string title; float width; };
    std::vector<Choice> choices;
    float total=0;
    for(auto h:{Health::Count, Health::Previewable, Health::Matched, Health::Data, Health::Suspect,
                Health::Zero, Health::ReadError, Health::Unchecked}) {
        const bool all=h==Health::Count;
        if(!all && !r.byHealth[size_t(h)] && h!=r.healthFilter) continue;
        string value=all?"全部状态":utf8(healthName(h))+"  "+to_string(r.byHealth[size_t(h)]);
        const float width=std::ceil(measure(value,13,true))+4;
        choices.push_back({h,std::move(value),width});
        total+=width;
    }
    const float space=(w-40-total)/choices.size();
    const bool dots=space>=32;
    const float gap=std::clamp(space/6,2.f,8.f);
    const float pad=std::clamp((space-gap-(dots?14:0))*.5f,2.f,12.f);
    float x=19;
    for(const auto& c:choices) {
        const auto h=c.code;
        const string id=h==Health::Count?"state.all":"state."+to_string(int(h));
        const bool selected=r.healthFilter==h && !(r.hideZero && h==Health::Count);
        const float dot=dots && h!=Health::Count?14.f:0;
        const float width=c.width+pad*2+dot;
        const auto color=h==Health::Count?blue:healthColor(h);
        const auto bg=h==Health::Count?light:healthFill(h);
        hit(u,id,x,y,width,30,[h]{
            auto& r=session.result;
            r.healthFilter=r.healthFilter==h?Health::Count:h;
            if(r.healthFilter==Health::Zero || h==Health::Count) r.hideZero=false;
            r.filter();
        },selected?bg:clear,bg,7,selected?color:clear,selected?1:0);
        if(dot) box(u,id+".dot",x+pad,y+11,8,8,color,4);
        label(u,id+".label",c.title,x+pad+dot,y,c.width,30,13,selected||!dots?color:sub,selected,true);
        x+=width+gap;
    }
}

inline void healthCell(Ui& u,const string& id,size_t index,float x,float rh) {
    const auto h=session.result.health(index);
    const auto color=healthColor(h);
    const auto name=utf8(healthName(h));
    const bool check=h==Health::Unchecked;
    hit(u,id,x,(rh-27)/2,98,27,[index,check]{
        auto& s=session;
        if(s.busy()) return;
        if(check) { s.check(false,true,index); return; }
        const auto& file=s.result.files[index];
        const auto& a=s.result.assessments[index];
        auto text=file.name+L"\n\n"+healthName(a.health)+L"\n"+assessmentReason(a);
        if(a.sampled) text+=wstring(a.complete?L"\n\n完整读取　":L"\n\n抽样检查　")+std::to_wstring(a.sampled)+L" 字节";
        if(a.parts && !(a.complete && a.parts==1)) {
            if(a.zeroParts) text+=L"\n全部为零　"+wide(viewer::positions(a.zeroParts));
            const Byte data=Byte(a.parts & ~a.zeroParts);
            if(data) text+=L"\n含非零字节　"+wide(viewer::positions(data));
        }
        if(!a.complete && a.parts==7) text+=L"\n抽样范围外可能仍有数据。";
        if(!file.note.empty()) text.append(L"\n\n").append(file.note);
        details(L"可恢复性检测",text);
    },healthFill(h),check?"#DDE9FC":healthFill(h),7,clear,0,session.busy());
    const float left=x+(98-std::ceil(measure(name,13))-16)/2;
    if(h==Health::Previewable) icon(u,id+".icon","check",left-2,rh/2-7,15,color);
    else if(check) icon(u,id+".icon","scan",left-2,rh/2-7,15,color);
    else box(u,id+".dot",left+1,rh/2-4,8,8,color,4);
    label(u,id+".text",name,left+16,0,72,rh,13,color);
}

inline void assessmentHelp() {
    details(L"如何判断可恢复性？",
        L"扫描完成后自动检测前 24 项。点击文件行的「未检测」可检查单个文件，点击其他状态可查看依据。"
        L"「检测当前结果」检查当前筛选范围内尚未检测的文件，全部检测后可重新检测。选中文件后也可以只检测勾选项。\n\n"
        L"检测会读取文件开头、中部和末尾，每处最多 4 KiB。较短的文件会完整读取。检测只读，不写入源盘。\n\n"
        L"可预览　已成功显示内容，仍需核对恢复副本。\n"
        L"特征吻合　文件头符合已知格式，尚未验证全部内容。\n"
        L"有数据　读到了非零字节，但仅凭样本无法确认格式或完整性。\n"
        L"疑似损坏　文件头、结构或校验异常，可能仍有部分可用内容。\n"
        L"疑似清除　所查字节均为零。仅凭抽样不能断定整个文件已被清除。\n"
        L"读取失败　检查数据源连接，再尝试读取。反复出错时请停止操作。\n\n"
        L"筛选和隐藏不会取消勾选。确认恢复前可跳过有风险的文件。");
}

inline void results(Ui& u,float w,float vh) {
    auto& s=session;
    auto& r=s.result;
    if(s.job==Job::Scan || s.job==Job::Export) {taskPage(u,w,vh);return;}
    if(s.preview) {previewPage(u,w,vh);return;}
    if(r.source.path.empty()) {
        empty(u,w,vh,"empty.results","还没有扫描结果","选择丢失文件所在的分区或镜像，扫描后就能在这里筛选和预览文件。",
              "search","选择数据源",[]{session.go(Home);});
        return;
    }
    const bool error=!r.problem.empty();
    if(r.files.empty()) {
        const bool tryDeep=!r.cancelled && !r.deep && !error;
        empty(u,w,vh,"nothing",error?"扫描未能完成":r.cancelled?"已停止扫描":"未找到符合条件的文件",
            error?utf8(r.problem):r.cancelled?"停止前没有找到文件。可返回数据恢复，核对扫描方式和数据源。":
            r.deep?"未识别到支持的连续文件。请核对数据源或尝试快速扫描。":
            "没有找到可恢复的删除记录。可改用深度扫描，按文件内容继续查找。",error?"info":"search",
            tryDeep?"改用深度扫描":"检查数据源",[tryDeep]{
                if(tryDeep) {
                    session.choose(session.result.source);
                    session.deep=true;
                } else session.go(Home);
            });
        return;
    }
    const bool compact=vh<490;
    const bool checking=s.job==Job::Assess, narrow=w<910;
    const size_t hidden=r.selected-r.selectedMatching;
    const bool folded=r.filtersCollapsed, detail=hidden || error || (!compact && !folded);
    const float h=std::max(vh,365.f),top=compact?9.f:13.f,panelY=2*top+38+(detail?24:0);
    const float toolbar=panelY+(compact?9:13),typesY=toolbar+(compact?42:46);
    const float statesY=typesY+(compact?35:40);
    const float head=folded?toolbar+(compact?46:50):statesY+(compact?34:39), tableY=head+38;
    // Fill the viewport with whole rows. Keep row strides integral even at
    // the last of 250,000 files, where a float no longer has subpixel precision.
    const float available=h-tableY-(compact?15:22);
    const float rows=std::max(1.f,std::round(available/(compact?38.f:44.f)));
    const float rowHeight=std::floor(available/rows);
    const float tableHeight=rows*rowHeight;
    if(r.listRowHeight && rowHeight!=r.listRowHeight)
        r.scrollY=float(double(r.scrollY)/r.listRowHeight*rowHeight);
    r.listRowHeight=rowHeight;
    const float offsetX=w-(narrow?213:231), originX=offsetX-(narrow?0:108);
    const float statusX=originX-(narrow?119:136), left=statusX-(narrow?100:113);
    const size_t n=r.visible.size();
    const bool all=n && r.selectedMatching==n;
    if(r.revealRow) {
        const float y=rowHeight * r.revealRow.value();
        r.scrollY=std::clamp(r.scrollY,y+rowHeight-tableHeight,y);
        r.revealRow.reset();
    }
    r.scrollY=std::clamp(r.scrollY,0.f,std::max(0.f,rowHeight*n-tableHeight));
    u.stack("results").size(w,h).content([&]{
        const auto tone=error||r.cancelled?amber:green;
        label(u,"summary",r.status(),0,top,112,38,compact?20:22,ink,true);
        const string count=r.filtered()?"匹配 "+to_string(n)+" 项":to_string(n)+" 个文件";
        const float cw=std::max(92.f,std::ceil(measure(count,13))+24);
        const float badgeX=compact?96:108;
        badge(u,"summary.count",count,badgeX,top+6,cw,tone);
        const float tools=w-(narrow?310:429);
        const float sourceX=badgeX+cw+14, sourceW=tools-sourceX-(detail?15:58);
        // Keep the active scope visible after the two filter rows collapse.
        string scope;
        if(folded && r.category!=ResultsModel::All) scope=typeName(r.category);
        if(folded && r.healthFilter!=Health::Count) {
            if(!scope.empty()) scope+=" · ";
            scope+=utf8(healthName(r.healthFilter));
        }
        const string suffix="   ·   "+(scope.empty()?string(r.deep?"深度扫描":"快速扫描"):scope);
        const float room=sourceW-measure(suffix,14);
        const string source=!scope.empty() && room<74?scope:homePage::sourceLabel(r.source,room)+suffix;
        label(u,"summary.source",source,sourceX,top,sourceW,38,14,scope.empty()?sub:blue);
        const bool pending=r.pendingChecks()!=0;
        const float actionW=narrow?139:157;
        button(u,"assess","scan",checking?"正在检测":pending?"检测当前结果":"重新检测",tools,top,actionW,38,[]{
            auto& s=session;
            s.check(false,s.result.pendingChecks()!=0);
        },Primary,s.busy() || !n || !r.input);
        if(n && !s.busy()) hoverTip(u,"assess",pending?"检测筛选范围内的 "+to_string(r.pendingChecks())+" 个未检测文件":
                                    "重新抽查当前 "+to_string(n)+" 个文件",tools+actionW/2,top+36,true);
        button(u,"rescan","back","更换数据源",tools+actionW+10,top,narrow?112:129,38,[]{session.go(Home);},Plain,s.busy());
        button(u,"release","close",narrow?"":"关闭结果",w-(narrow?39:122),top,narrow?39:122,38,[]{
            if(session.busy()) return;
            confirm(L"关闭扫描结果？",L"将关闭数据源，并清空本次扫描结果和勾选。已恢复的文件会保留。",
                    "关闭结果",[]{
                if(session.busy()) return;
                session.result={};
                session.contents={};
                imageStream.reset();
                session.go(Home);
            });
        },Plain,s.busy());
        if(narrow) hoverTip(u,"release","关闭扫描结果",w-61,top+36,true);
        if(detail) {
            const string info=hidden?"已隐藏 "+to_string(hidden)+" 个勾选项，恢复时仍会包含这些文件。":
                error?utf8(r.problem.substr(0,r.problem.find_first_of(L"\r\n"))):
                checking?"正在只读检测，停止后会保留已完成的结果。":
                !s.checkSummary.empty()?s.checkSummary+"    ·    点击文件状态查看依据，抽样结果仅供参考。":
                r.deep?"按文件特征识别，可能包含现有文件。点击状态查看检测依据。":
                r.pendingChecks()?"点击「未检测」检查单个文件，点击其他状态查看依据。":
                "点击文件状态可查看检测依据。抽样结果仅供参考，请核对预览与恢复副本。";
            const auto color=error||hidden?amber:sub;
            icon(u,"summary.info","info",1,panelY-26,17,color);
            const float noteWidth=w-166-(hidden?126:0)-(error?118:0);
            label(u,"result.note",fit(info,noteWidth),26,panelY-31,noteWidth,26,14,color);
            if(hidden) button(u,"show.checked","selection","查看已选",w-(error?356:242),panelY-31,118,28,[]{
                auto& r=session.result;
                r.resetHealthFilter();
                r.category=ResultsModel::All;
                r.query.clear();
                r.onlySelected=true;
                r.filter();
            },Quiet);
            if(error) button(u,"problem","","查看详情",w-232,panelY-31,106,28,[]{alert(session.result.problem);},Quiet);
            button(u,"assessment.help","help","检测说明",w-114,panelY-31,114,28,assessmentHelp,Quiet);
        } else {
            button(u,"assessment.help","help","",tools-48,top,38,38,assessmentHelp,Quiet);
            hoverTip(u,"assessment.help","检测说明",tools-29,top+36,true);
        }
        panel(u,"result.panel",0,panelY,w,h-panelY-(compact?9:15));
        const float options=w-(narrow?571:634);
        searchInput(u,options-35,toolbar);
        switchField(u,"hide.zero","隐藏疑似清除",options,toolbar,narrow?140:155,r.hideZero,[]{
            auto& r=session.result;
            r.hideZero=!r.hideZero;
            if(r.hideZero && r.healthFilter==Health::Zero) r.healthFilter=Health::Count;
            r.filter();
        });
        switchField(u,"selected.only","只看已选",w-(narrow?425:474),toolbar,narrow?112:122,r.onlySelected,[]{
            auto& r=session.result;
            r.onlySelected=!r.onlySelected;
            r.filter();
        });
        auto toggleMatching=[all]{session.result.markMatching(!all);};
        button(u,"all",all?"close":"selection",all?"取消全选":r.filtered()?"全选匹配项":"全选文件",
               w-(narrow?305:336),toolbar,narrow?124:139,38,toggleMatching,Soft,!n);
        button(u,"clear.filter","filterOff","清除筛选",w-(narrow?171:187),toolbar,narrow?106:120,38,[]{session.result.clearFilter();},Plain,!r.filtered());
        button(u,"filter.fold",folded?"down":"collapse","",w-56,toolbar,38,38,[]{
            auto& r=session.result;
            r.filtersCollapsed=!r.filtersCollapsed;
        },folded?Soft:Plain);
        if(!scope.empty()) box(u,"filter.fold.active",w-29,toolbar+5,7,7,blue,3.5f);
        hoverTip(u,"filter.fold",folded?"展开筛选":"收起筛选",w-60,toolbar);
        if(!folded) {
            fileTypes(u,w,typesY);
            if(!compact) box(u,"summary.rule",20,statesY-4,w-40,1,"#EAF0F9");
            healthFilters(u,w,statesY);
        }
        box(u,"head",1,head,w-2,38,"#F4F8FD");
        hit(u,"head.mark",11,head+1,42,36,toggleMatching,clear,"#2461E80C",8,clear,0,!n);
        selector(u,"head.mark",22,head+9,all,true,r.selectedMatching && !all);
        sortable(u,"sort.name","文件名",61,head,96,ResultsModel::NameAsc,ResultsModel::NameDesc);
        sortable(u,"sort","大小",left,head,73,ResultsModel::Largest,ResultsModel::Smallest);
        sortable(u,"sort.health","可恢复性",statusX+7,head,105,ResultsModel::BestFirst,ResultsModel::RiskFirst);
        if(!narrow) label(u,"head.source","识别依据",originX,head,83,38,13,sub);
        sortable(u,"sort.offset",narrow?"偏移 (B)":"起始偏移 (B)",offsetX,head,narrow?96:117,ResultsModel::OffsetAsc,ResultsModel::OffsetDesc);
        label(u,"head.action","操作",w-104,head,82,38,13,sub,false,true);
        if(!n) {
            const float size=std::clamp(tableHeight-73.f,56.f,118.f);
            const float mid=tableY+tableHeight/2;
            u.svg("no.match.scene").source(illustration("nothing")).position((w-size)/2,mid-size/2-17).size(size,size).contain().build();
            label(u,"no.match",r.onlySelected&&!r.selected?"暂未勾选文件。关闭「只看已选」即可返回列表。":
                r.hasHealthFilter()?"当前条件下没有文件。切换检测状态或清除筛选即可查看其他结果。":
                r.hits[ResultsModel::All]?"此类型中没有匹配的文件，请切换文件类型。":
                "没有匹配的文件，请更换关键词或清除筛选。",0,mid+size/2-9,w,32,15,sub,false,true);
            return;
        }
        auto theme=components::theme::light();
        auto style=components::ScrollStyle(theme);
        style.track=eui::Color("#F0F4FA");
        style.thumb=eui::Color("#A0B7D8");
        style.thumbHover=eui::Color("#708EBB");
        components::virtualList(u,r.listId()).position(0,tableY).size(w-7,tableHeight)
          .itemCount(n).rowHeight(rowHeight).step(rowHeight*2).overscanViewports(listOverscan(rowHeight,tableHeight))
          .theme(theme).style(style).scrollbarWidth(8).scrollbarGap(3).offset(r.scrollY)
          .onChange([revision=r.revision](float offset){
              if(session.result.revision==revision) session.result.scrollY=offset;
          })
          .row([left,statusX,originX,offsetX,narrow,tableHeight](Ui& u,const string&,std::int64_t j,float width,float rh){
            const auto& r=session.result;
            const size_t index=r.visible[j];
            const auto& f=r.files[index];
            // Recycled slots must never transfer focus or a press to another file.
            const string id="file."+to_string(index);
            const bool checked=r.marks[index];
            if(checked) box(u,id+".chosen",2,0,width-2,rh-1,"#ECF4FF");
            hit(u,id,2,0,width-97,rh-1,[index,j]{
                auto& r=session.result;
                if(size_t(j)<r.visible.size() && r.visible[j]==index)
                    r.chooseRow(size_t(j),(GetKeyState(VK_SHIFT)&0x8000)!=0);
            },checked?"#ECF4FF":white,checked?"#E3EFFF":"#F4F8FF",0);
            rowKeyboard(u,id,size_t(j),index,tableHeight,rh);
            selector(u,id,22,(rh-20)/2,checked,true);
            fileIcon(u,id+".icon",r.types[index],59,(rh-22)/2,22);
            label(u,id+".title",fitFilename(utf8(f.name),left-103),88,0,left-103,rh);
            label(u,id+".size",bytes(f.size),left,0,statusX-left-2,rh,narrow?13:14,ink);
            healthCell(u,id+".health",index,statusX,rh);
            if(!narrow) label(u,id+".origin",f.origin==Origin::Signature?"文件特征":f.origin==Origin::Ntfs?"NTFS 记录":"目录记录",
                              originX,0,offsetX-originX-8,rh,13,sub);
            label(u,id+".offset",fit(to_string(f.extents.front().offset),width-offsetX-92,13),offsetX,0,width-offsetX-92,rh,13,sub);
            button(u,id+".eye","eye","预览",width-95,(rh-32)/2,82,32,[index]{session.inspect(index);},Quiet,
                session.busy() && session.job!=Job::Preview);
            box(u,id+".line",19,rh-1,width-27,1,"#EDF2F9");
        }).build();
    }).build();
}
}
