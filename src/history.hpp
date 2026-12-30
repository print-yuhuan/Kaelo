#pragma once
#include "results.hpp"
#include "illustrations.hpp"
#include "page_layout.hpp"

namespace desktop {
inline string eventTitle(const Event& e) {
    if (e.folder.empty())
        return e.action + (e.cancelled ? "已停止" : e.warning ? "未完成" : "完成");
    if (e.cancelled) return "恢复已停止";
    if (e.warning) return e.written ? "部分恢复成功" : "恢复失败";
    return "恢复完成";
}

inline string eventSummary(const Event& e) {
    if (e.folder.empty()) return "找到 " + to_string(e.found) + " 个文件";
    if (!e.written && !e.failed) return "未保存文件";
    string summary = "已保存 " + to_string(e.written) + " 个文件";
    if (e.written) summary += "   ·   " + bytes(e.restoredBytes);
    if (e.failed) summary += "   ·   失败 " + to_string(e.failed) + " 个";
    return summary;
}

inline string eventHint(const Event& e) {
    if (e.folder.empty()) {
        if (e.found) return "先预览文件内容，再勾选需要恢复的文件。";
        if (e.cancelled) return "再次开始扫描时，将从头检查数据源。";
        return "请核对数据源和扫描方式。已被覆盖或清除的内容可能无法找回。";
    }
    if (e.cancelled && !e.written) return "停止恢复后，已勾选的文件仍保留在当前扫描结果中。";
    if (e.warning && e.written) return "已保存的文件会保留。再次恢复前请先核对目标目录，避免产生重复副本。";
    if (e.warning) return "请检查失败原因，核对目标目录和剩余空间后再试。";
    return "同名文件会自动编号。请打开副本，核对内容是否完整。";
}

inline void eventDetails(const Event& e) {
    wstring body = wide(eventSummary(e)) + L"\n\n结束时间    " + wide(e.time) +
                   L"\n数据源        " + wide(e.source);
    if(e.seconds>0) body+=L"\n任务用时    "+wide(e.seconds<1?"不到 1 秒":durationText(e.seconds));
    if (!e.folder.empty()) body += L"\n目标目录    " + e.folder.wstring();
    if (!e.detail.empty()) {
        body += e.failed > 10 ? L"\n\n失败详情（前 10 项）\n" : L"\n\n详细信息\n";
        body += e.detail;
    }
    body += L"\n\n" + wide(eventHint(e));
    details(wide(eventTitle(e)), body, e.warning);
}

inline string locationLabel(const string& value, float width, float size=14) {
    const auto last=value.find_last_of("/\\");
    if (last!=string::npos && last>3 && measure(value,size)>width-1) {
        const auto root=value[1]==':'?value.substr(0,3):string{};
        return fit(root+"…"+value.substr(last),width,size);
    }
    return fit(value,width,size);
}

inline string historyShare(size_t count, size_t total) {
    if (!count) return "0%";
    if (count==total) return "100%";
    const size_t tenths=(1000*count+total/2)/total;
    if (!tenths) return "<0.1%";
    if (tenths==1000) return ">99.9%";
    return to_string(tenths/10)+(tenths%10?"."+to_string(tenths%10):"")+"%";
}

namespace historyView {
struct Selection {
    int tab=0;
    size_t count=0, selected=0, revision=0;
    size_t scans=0, found=0, saved=0;
    u64 volume=0;
    bool searching=false, dirty=true;
    string query;
    std::vector<size_t> shown;
    float offset=0;
    void change(int next) {
        tab=next;
        selected=0;
        offset=0;
        dirty=true;
        ++revision;
    }
    void search(string term) {
        query=std::move(term);
        change(tab);
    }
    void refresh(const std::vector<Event>& records) {
        // Session history is append-only. Scrolling or selecting a row does
        // not change the filter or the session totals.
        if(count!=records.size()) {
            count=records.size();
            searching=false;
            query.clear();
            change(0);
        }
        if(!dirty) return;
        const auto term=lower(wide(query));
        scans=found=saved=volume=0;
        shown.clear();
        for(size_t i=0;i<records.size();++i) {
            const auto& e=records[i];
            const bool scan=e.folder.empty();
            scans+=scan;
            found+=e.found;
            saved+=e.written;
            volume+=e.restoredBytes;
            if((tab==1 && !scan) || (tab==2 && scan) || (tab==3 && !e.warning && !e.cancelled)) continue;
            if(!term.empty() && lower(wide(e.time+" "+eventTitle(e)+" "+e.source)+L" "+e.folder.wstring()).find(term)==wstring::npos)
                continue;
            shown.push_back(records.size()-i);
        }
        if(!shown.empty()) selected=shown.front();
        dirty=false;
    }
};
inline Selection selection;
inline void findHistory() {
    if(session.history.empty()) return;
    selection.searching=true;
    nextFocus="history.search.hit";
}
inline void closeSearch() {
    selection.searching=false;
    selection.search({});
    nextFocus="history.find";
}

// Serials count from the oldest entry. A job can finish between drawing and clicking.
inline size_t currentScan() {
    if(session.busy() || session.result.files.empty()) return 0;
    size_t serial=session.history.size();
    for(const auto& e:session.history) {
        if(e.folder.empty()) return e.found==session.result.files.size()?serial:0;
        --serial;
    }
    return 0;
}

inline void blank(Ui& u,float w,float y,float h) {
    const bool running=session.job==Job::Scan;
    const float size=std::clamp(h*.39f,102.f,195.f), bottom=y+(h+size-124)/2;
    panel(u,"empty.history",0,y,w,h);
    u.svg("empty.history.scene").source(illustration("history"))
        .position((w-size)/2,bottom-size).size(size,size).contain().build();
    label(u,"empty.history.title",running?"正在扫描":"暂无操作记录",0,bottom,w,34,21,ink,true,true);
    label(u,"empty.history.text",running?"扫描结束后，可在这里按类型查看找到的文件。":
          "扫描和恢复完成后，可在这里查看操作详情、返回扫描结果或打开保存目录。",
          0,bottom+39,w,26,14,sub,false,true);
    if(running) button(u,"empty.history.start","scan","查看扫描进度",w/2-75,bottom+84,150,40,
                       []{session.go(Results);},Primary);
    else button(u,"empty.history.help","help","查看恢复指南",w/2-75,bottom+84,150,40,
                []{manual::show(manual::Start);},Soft);
}

inline void metric(Ui& u,int i,float width,float mid,float side,const string& mark,
                   const char* tint,const char* color,const string& title,const string& value) {
    const auto id="history.metric."+to_string(i);
    const float x=i*width, inset=width<230?16.f:24.f;
    const float text=x+inset+side+13, available=x+width-text-12;
    if(i) box(u,id+".rule",x,mid-side/2,1,side,line);
    box(u,id+".spot",x+inset,mid-side/2,side,side,tint,11);
    icon(u,id+".icon",mark,x+inset+side*.23f,mid-side*.27f,side*.54f,color);
    label(u,id+".title",title,text,mid-25,available,22,13,sub);
    const float size=measure(value,20,true)+2<available?20.f:16.f;
    label(u,id+".value",fit(value,available,size,true),text,mid-4,available,28,size,ink,true);
}

inline void recordRow(Ui& u,Selection& state,const std::vector<size_t>& shown,size_t index,
                      float w,float h,float viewport) {
    const auto serial=shown[index];
    const auto& e=session.history[session.history.size()-serial];
    const bool current=serial==state.selected, scan=e.folder.empty(), warn=e.warning || e.cancelled;
    const auto id="event."+to_string(serial);
    hit(u,id+".row",1,2,w-2,h-4,[&state,serial]{state.selected=serial;},
        current?light:clear,current?"#E6F0FF":"#F5F9FE",9,current?"#CCE0FF":clear,current?1.f:0.f);
    // Only the adjacent serials survive this compose pass, never a reference
    // to the temporary vector of filtered entries.
    auto* node=u.find(id+".row");
    const auto prev=index?shown[index-1]:0, next=index+1<shown.size()?shown[index+1]:0;
    node->onKeyEvent=[&state,prev,next,index,h,viewport,activate=node->onKeyEvent](const eui::KeyEvent& k){
        using K=eui::InputKey;
        if(k.action!=core::KeyAction::Press || (k.key!=K::Up && k.key!=K::Down)) return activate(k);
        const auto dest=k.key==K::Up?prev:next;
        if(dest) {
            state.selected=dest;
            const float top=(k.key==K::Up?index-1:index+1)*h;
            state.offset=std::clamp(state.offset,std::max(0.f,top+h-viewport),top);
            nextFocus="event."+to_string(dest)+".row";
        }
        return true;
    };
    box(u,id+".spot",13,h/2-17,34,34,warn?"#FFF1DC":current?white:scan?light:"#DFF7F1",10);
    icon(u,id+".symbol",warn?"warning":scan?"scan":"save",21,h/2-9,18,warn?amber:scan?blue:green);
    label(u,id+".title",fit(eventTitle(e),w-144,15,true),58,h/2-24,w-144,24,15,
          warn?amber:current?blue:ink,true);
    label(u,id+".time",e.time,w-76,h/2-23,70,22,13,sub);
    // Keep failure counts visible even when the full summary is too wide.
    const auto summary=e.failed?"已保存 "+to_string(e.written)+" 个   ·   失败 "+to_string(e.failed)+" 个":eventSummary(e);
    label(u,id+".summary",fit(summary,w-70,13),58,h/2+2,w-70,22,13,sub);
}

inline void types(Ui& u,size_t serial,float x,float y,float w,float h) {
    const auto& r=session.result;
    const bool reset=!r.query.empty() || r.onlySelected || r.hasHealthFilter();
    const float header=h<235?32.f:48.f;
    label(u,"history.types.heading","文件类型",x,y,100,header,15,ink,true);
    const string tip=reset?"选择类型会清除其他筛选，保留勾选":"选择类型查看对应的文件";
    const float tipW=std::ceil(measure(tip,13))+3;
    label(u,"history.types.note",tip,x+w-tipW,y,tipW,header,13,sub);
    const float row=std::min(64.f,(h-header)/(ResultsModel::TypeCount-1));
    const float side=row<38?20.f:25.f;
    for(int k=1;k<ResultsModel::TypeCount;++k) {
        const auto type=ResultsModel::Type(k);
        const auto count=r.totals[type];
        const auto id="history.type."+to_string(k);
        const float mid=y+header+row*(k-.5f);
        const bool on=!reset && r.category==type && count;
        hit(u,id,x-7,mid-row/2+1,w+14,row-2,[serial,type]{
            if(serial!=currentScan()) return;
            closePreview();
            auto& result=session.result;
            result.category=type;
            result.query.clear();
            result.onlySelected=false;
            result.resetHealthFilter();
            result.filtersCollapsed=false;
            result.filter();
            nextFocus="type."+to_string(type);
        },on?light:clear,"#F1F6FF",7,clear,0,!count);
        fileIcon(u,id+".icon",type,x,mid-side/2,side);
        label(u,id+".label",typeName(type),x+side+8,mid-13,62,26,14,count?ink:sub);
        meter(u,id+".bar",x+94,mid-3,w-250,6,float(count)/r.files.size(),typeColor(type));
        label(u,id+".count",to_string(count),x+w-150,mid-13,70,26,14,count?ink:muted,true,true);
        label(u,id+".percent",historyShare(count,r.files.size()),x+w-80,mid-13,57,26,13,count?sub:muted,false,true);
        if(count) icon(u,id+".link",on?"check":"chevron",x+w-16,mid-8,16,on?blue:sub);
    }
}

inline void inspect(Ui& u,size_t serial,bool active,float x,float y,float w,float h) {
    const auto& e=session.history[session.history.size()-serial];
    const string id="event."+to_string(serial);
    const bool scan=e.folder.empty(), open=!scan && e.written, compact=h<395;
    const bool failed=e.warning && !e.cancelled && !e.written && !e.found;
    const float top=y+(compact?24:33), bh=compact?32.f:36.f;
    sectionHeading(u,id+".action",e.action,x,top);
    const auto status=e.cancelled?"已停止":failed?"失败":e.warning?"未完成":"已完成";
    const auto tint=failed?"#B8424E":e.warning?amber:green;
    box(u,id+".badge",x+90,top-12,64,24,failed?"#FDECEE":e.warning?"#FFF2DF":"#E3F7F2",7);
    label(u,id+".status",status,x+90,top-12,64,24,13,tint,true,true);
    button(u,id+".info","info",e.detail.empty()?"详情":"原因",x+w-(open?206:82),top-bh/2,82,bh,[serial]{
        const auto& records=session.history;
        if(serial && serial<=records.size()) eventDetails(records[records.size()-serial]);
    },open?Plain:Soft);
    if(open) button(u,id+".open","external","打开目录",x+w-116,top-bh/2,116,bh,
                    [path=e.folder]{showFolder(path);},Primary);
    auto field=[&](const string& key,const string& mark,const string& title,const string& value,float mid){
        icon(u,id+key+".icon",mark,x,mid-9,18,sub);
        label(u,id+key+".name",title,x+26,mid-13,68,26,14,sub);
        label(u,id+key,locationLabel(value,w-104),x+104,mid-13,w-104,26);
    };
    if(active) {
        const float dy=compact?28.f:38.f;
        field(".ended","clock","结束时间",e.time+"    ·    "+eventSummary(e),top+dy);
        field(".source","drive","数据源",e.source,top+2*dy);
        const float rule=top+2.7f*dy;
        box(u,id+".rule",x,rule,w,1,line);
        types(u,serial,x,rule+3,w,y+h-rule-(compact?12:21));
        return;
    }

    const float side=std::clamp(h*.28f,76.f,146.f);
    const float mid=top+bh/2+side/2+(compact?1:11);
    u.svg(id+".scene").source(illustration(failed?"error":e.warning || scan?"history":"success"))
        .position(x,mid-side/2).size(side,side).contain().build();
    const float tx=x+side+14, tw=w-side-14;
    const auto headline=scan?eventSummary(e):"已保存 "+to_string(e.written)+" 个文件";
    const bool waiting=scan && e.found && session.busy() && session.job!=Job::Scan;
    const auto detail=scan?(waiting?"任务进行中":e.found?"扫描结果已关闭":e.warning?"扫描未完成":"未找到可恢复的文件"):
        "写入 "+bytes(e.restoredBytes)+(e.failed?"   ·   失败 "+to_string(e.failed)+" 个":"");
    const float font=compact?18.f:21.f;
    label(u,id+".total",fit(headline,tw,font,true),tx,mid-31,tw,34,font,ink,true);
    label(u,id+".volume",fit(detail,tw),tx,mid+5,tw,26,14,e.warning?amber:sub);
    const float rule=mid+side/2+(compact?2:12);
    box(u,id+".rule",x,rule,w,1,line);
    const float dy=std::min(50.f,(y+h-rule-54)/3.5f);
    field(".ended","clock","结束时间",e.time,rule+dy);
    field(".source","drive","数据源",e.source,rule+dy*2);
    if(!scan) field(".folder","folder","目标目录",e.folder.u8string(),rule+dy*3);
    string note=waiting?"请等待当前任务结束后再查看扫描结果。":
                scan && e.found?"重新扫描该数据源可查看文件列表。":eventHint(e);
    if(!e.detail.empty()) note=utf8(e.detail.substr(0,e.detail.find_first_of(L"\r\n")));
    const float textY=rule+dy*(scan?2.7f:3.7f);
    icon(u,id+".note.icon",e.warning?"warning":"info",x,textY+3,17,e.warning?amber:sub);
    if(!e.detail.empty() && measure(note,13)>(w-26)*1.8f)
        note=fit(note,w-26,13)+"\n点击「原因」查看完整信息。";
    para(u,id+".note",note,x+26,textY,w-26,46,13,e.warning?amber:sub);
}
} // namespace historyView

inline void historyPage(Ui& u,float w,float vh) {
    using namespace historyView;
    auto& state=selection;
    const auto& records=session.history;
    state.refresh(records);
    pageBody(u,"history",w,vh,[&](float h){
        const bool compact=h<500;
        const float gap=compact?10.f:16.f, summary=compact?66.f:90.f;
        const float mid=gap+summary/2, side=compact?36.f:44.f, cell=w/4;
        const auto& shown=state.shown;
        panel(u,"history.metrics",0,gap,w,summary);
        metric(u,0,cell,mid,side,"scan",light,blue,"扫描次数",to_string(state.scans));
        metric(u,1,cell,mid,side,"file","#F1EDFF","#7954CF","累计找到文件",to_string(state.found));
        metric(u,2,cell,mid,side,"save","#DFF8F3",green,"累计保存文件",to_string(state.saved));
        metric(u,3,cell,mid,side,"drive","#E7F5FF","#1579BE","累计写入",bytes(state.volume));

        const float y=gap*2+summary, height=h-y-gap, inset=w<900?16.f:22.f;
        if(records.empty()) return blank(u,w,y,height);
        const float left=std::clamp(std::round((w-gap)*.36f),316.f,444.f), x=left+gap;
        const float head=y+(compact?24:33), tabY=y+(compact?46:62), tabH=compact?34.f:38.f;
        const float rowY=tabY+tabH+10+(state.searching?44:0), listH=y+height-rowY-10;
        panel(u,"history.records",0,y,left,height);
        panel(u,"history.details",x,y,w-x,height);
        sectionHeading(u,"history","操作记录",inset,head);
        badge(u,"history.count",to_string(shown.size()),inset+87,head-13,42);
        const size_t active=currentScan();
        const float findX=left-inset-(active?140:32);
        button(u,"history.find","search","",findX,head-16,34,32,[]{
            if(selection.searching) closeSearch(); else findHistory();
        },state.searching?Soft:Quiet);
        hoverTip(u,"history.find",state.searching?"关闭搜索  Esc":"搜索记录  Ctrl + F",findX+17,head+16,true);
        if(active) button(u,"history.list","list","扫描结果",left-inset-100,head-16,104,32,
                          [active]{if(active==currentScan()) closePreview();},Quiet);
        segments(u,"history.tab",inset,tabY,left-2*inset,tabH,{"全部","扫描","恢复","未完成"},
                 state.tab,[&state](int i){state.change(i);});
        if(state.searching) {
            const float start=tabY+tabH+9;
            auto style=components::InputStyle(components::theme::light());
            style.text=eui::Color(ink);style.placeholder=eui::Color(muted);
            style.border=eui::Color(line);style.focusBorder=eui::Color(blue);style.shadow={};
            components::input(u,"history.search").position(inset,start).size(left-2*inset,36)
                .value(state.query).placeholder("搜索时间、操作或路径").fontSize(16).style(style).inset(33)
                .onChange([](const string& text){selection.search(text);}).build();
            auto* field=u.find("history.search.hit");
            field->onKeyEvent=[edit=field->onKeyEvent](const eui::KeyEvent& k){
                using K=eui::InputKey;
                if(k.action==core::KeyAction::Press && !k.modifiers.alt) {
                    if(k.key==K::Escape) {closeSearch();return true;}
                    if(k.key==K::Down || k.key==K::Enter || k.key==K::NumpadEnter) {
                        if(!selection.shown.empty()) {
                            selection.offset=0;
                            selection.selected=selection.shown.front();
                            nextFocus="event."+to_string(selection.selected)+".row";
                        }
                        return true;
                    }
                }
                return edit(k);
            };
            icon(u,"history.glass","search",inset+9,start+9,17,muted);
            button(u,"history.resetSearch","close","",left-inset-33,start+3,30,30,[]{
                if(selection.query.empty()) closeSearch();
                else {selection.search({}); findHistory();}
            },Quiet);
        }
        if(shown.empty()) {
            label(u,"history.none","没有符合筛选条件的记录",0,rowY,left,listH,14,sub,false,true);
            const float cx=(w+x)/2, cy=y+height/2, size=std::min(164.f,height*.43f);
            u.svg("history.none.scene").source(illustration("nothing")).position(cx-size/2,cy-size/2-40)
                .size(size,size).contain().build();
            label(u,"history.none.hint","切换筛选条件，查看其他操作",x,cy+size/2-40,w-x,32,15,sub,false,true);
            button(u,"history.reset","filterOff","显示全部",cx-62,cy+size/2+7,124,37,[&state]{
                state.query.clear();
                state.change(0);
            },Soft);
            return;
        }
        const float rowHeight=compact?66.f:76.f;
        state.offset=std::clamp(state.offset,0.f,std::max(0.f,rowHeight*shown.size()-listH));
        components::virtualList(u,"history.rows."+to_string(state.revision))
            .position(10,rowY).size(left-16,listH).itemCount(shown.size()).rowHeight(rowHeight)
            .overscanViewports(listOverscan(rowHeight,listH))
            .step(rowHeight).theme(components::theme::light()).scrollbarWidth(6).scrollbarGap(4)
            .offset(state.offset).onChange([&state](float value){state.offset=value;})
            .row([&](Ui& row,const string&,std::int64_t j,float width,float rh){
                recordRow(row,state,shown,size_t(j),width,rh,listH);
            }).build();
        inspect(u,state.selected,state.selected==active,x+inset,y,w-x-inset*2,height);
    });
}
} // namespace desktop
