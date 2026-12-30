#pragma once
#include "dialogs.hpp"
#include "illustrations.hpp"

namespace desktop {
inline void pickerInput(Ui& u,const string& id,float x,float y,float width,
                        const string& value,const string& hint,
                        std::function<void(const string&)> edit, Action submit) {
    auto theme=components::theme::light();
    components::InputStyle style(theme);
    style.text=eui::Color(ink);
    style.placeholder=eui::Color(muted);
    style.border=eui::Color("#D4E0F1");
    style.focusBorder=eui::Color(blue);
    style.radius=8;
    style.shadow={};
    components::input(u,id).position(x,y).size(width,36).value(value).placeholder(hint).inset(id=="picker.search"?34:11)
        .fontSize(17).theme(theme).style(style).onChange(std::move(edit))
        .onEnter([submit]{invokeAction(submit);}).build();
    auto* field=u.find(id+".hit");
    // EUI normally treats Escape in a single-line editor as a submission.
    // The browser must dismiss instead, even for a single search result.
    field->onKeyEvent=[editor=field->onKeyEvent](const eui::KeyEvent& k) {
        if(k.key==eui::InputKey::Escape || k.modifiers.alt) return false;
        return editor(k);
    };
    if(nextFocus==id+".hit") {
        auto& state=u.state<components::input_detail::InputModel::InputState>(id);
        state.selectionStart=0;
        state.cursor=state.selectionEnd=int(state.text.size());
        state.followCaret=true;
    }
}
inline void pickerPlaces(Ui& u,float x,float y,float width,float h) {
    auto& b=picker;
    box(u,"places.bg",x,y,width,h,"#F4F8FE",10);
    components::scrollView(u,"places").position(x+7,y+6).size(width-11,h-12)
        .theme(components::theme::light()).scrollbarWidth(4).scrollbarGap(2).reserveScrollbar()
        .offset(b.sideScroll).onChange([](float pos){picker.sideScroll=pos;})
        .content([&](Ui& ui,float w,float){
            const float height=float(b.places.size())*41+78;
            ui.stack("places.col").size(w,height).content([&]{
                label(ui,"places.title","常用位置",11,1,w-14,30,13,sub,true);
                float pos=33;
                bool first=true;
                for(size_t i=0;i<b.places.size();++i) {
                    const auto& place=b.places[i];
                    const bool disk=place.icon=="drive";
                    if(disk && first) {
                        first=false;
                        box(ui,"places.line",9,pos+5,w-18,1,line);
                        label(ui,"places.disks","磁盘分区",11,pos+11,w-14,28,13,sub,true);
                        pos+=42;
                    }
                    const auto key="place."+to_string(i);
                    const bool current=place.path==b.listing.dir;
                    const bool excluded=disk && b.sourceDrive(place.path);
                    hit(ui,key,0,pos,w,37,[path=place.path]{picker.navigate(path);},
                        current?"#DFEBFF":clear,"#E5EFFF");
                    icon(ui,key+".icon",place.icon,10,pos+9,19,current?blue:sub);
                    label(ui,key+".name",fit(place.name,w-42),38,pos,w-41,37,14,current?blue:ink,current);
                    if(excluded) label(ui,key+".src","源盘",w-41,pos,39,37,12,amber);
                    pos+=41;
                }
            }).build();
        }).build();
}
inline void pickerRows(Ui& u,float x,float top,float w,float bottom) {
    auto& b=picker;
    const auto n=b.rows.size();
    const float h=bottom-top, rowHeight=42;
    const bool output=b.folder;
    const size_t rev=b.revision;
    box(u,"items.head",x,top,w,32,pale,6);
    label(u,"items.name","名称",x+14,top,w-216,32,13,sub);
    if(!output) label(u,"items.type","类型",x+w-218,top,92,32,13,sub);
    label(u,"items.size",output?"操作":"大小",x+w-112,top,90,32,13,sub);
    if(b.loading || !b.error.empty() || !n) {
        const bool failed=!b.loading && !b.error.empty();
        const auto title=b.loading?"正在读取目录…":failed?b.error:!b.search.empty()?"找不到匹配项":
            output?"没有子文件夹，可选择当前目录":b.all?"文件夹为空":"此处没有镜像文件";
        const auto center=top+(h+32)/2;
        if(b.loading) icon(u,"items.empty.icon","refresh",x+w/2-15,center-49,30);
        else {
            const float side=std::clamp(h-140,54.f,94.f);
            u.svg("items.empty.icon").source(illustration(failed?"error":"nothing"))
                .position(x+(w-side)/2,center-14-side).size(side,side).contain().build();
        }
        label(u,"items.empty.title",fit(title,w-12),x+6,center-11,w-12,26,14,failed?amber:sub,false,true);
        if(failed && !b.address.empty())
            button(u,"picker.retry","refresh","重新读取",x+w/2-59,center+22,118,32,[]{picker.submit();},Soft);
        else if(!b.loading && !failed && !b.search.empty())
            button(u,"picker.clear.no","","清空搜索",x+w/2-59,center+22,118,32,[]{picker.search.clear();picker.filter();},Soft);
        else if(!b.loading && !output && !b.all)
            button(u,"picker.show.all","","查看所有文件",x+w/2-65,center+22,130,32,[]{picker.all=true;picker.filter();},Soft);
        return;
    }
    if(b.reveal && b.cursor) {
        const float y=*b.cursor*rowHeight;
        b.scroll=std::clamp(b.scroll,std::min(y,y+rowHeight-(h-33)),y);
        b.reveal=false;
    }
    b.scroll=std::clamp(b.scroll,0.f,std::max(0.f,n*rowHeight-(h-33)));
    auto theme=components::theme::light();
    components::ScrollStyle style(theme);
    style.track=eui::Color("#F0F4FA");
    style.thumb=eui::Color("#A0B7D8");
    style.thumbHover=eui::Color("#708EBB");
    components::virtualList(u,"items."+to_string(layerId)+"."+to_string(rev))
        .position(x,top+33).size(w,h-33).itemCount(n).rowHeight(rowHeight).step(84)
        .theme(theme).style(style).overscanViewports(listOverscan(rowHeight,h-33)).scrollbarWidth(7).scrollbarGap(2)
        .offset(b.scroll).onChange([rev](float pos){if(picker.revision==rev) picker.scroll=pos;})
        .row([output,rev](Ui& ui,const string&,std::int64_t j,float width,float rh){
            const auto i=picker.rows.at(j);
            const auto& entry=picker.listing.entries[i];
            const auto key=picker.itemId(i);
            const bool selected=entry.path==picker.target;
            const float avail=width-(output?168.f:271.f);
            hit(ui,key,0,0,width,rh-1,[i,j,rev]{
                auto& p=picker;
                if(!p.active || p.loading || rev!=p.revision) return;
                const auto& entry=p.listing.entries.at(i);
                if(entry.directory) p.navigate(entry.path);
                else {
                    p.cursor=size_t(j);
                    p.address=p.listing.dir.u8string();
                    if(p.target==entry.path) p.accept();
                    else p.target=entry.path;
                }
            },selected?light:white,"#F3F8FF",6);
            if(entry.directory) {
                static const string folder=R"svg(<svg xmlns='http://www.w3.org/2000/svg' width='32' height='32'>
                    <path fill='#E28A18' d='M2 8Q2 5 5 5H12L15 8H27Q30 8 30 11V24H2Z'/>
                    <rect x='5' y='10' width='22' height='12' rx='1' fill='#FFFAEB'/>
                    <rect x='2' y='12' width='28' height='15' rx='3' fill='#FFBF49'/>
                    <path d='M4 13H28' fill='none' stroke='#FFD985' stroke-width='2'/>
                    </svg>)svg";
                ui.svg(key+".icon").source(folder).position(10,8).size(26,26).contain().build();
            } else if(entry.image) ui.svg(key+".icon").source(illustration("image")).position(8,6).size(30,30).contain().build();
            else fileIcon(ui,key+".icon",ResultsModel::classify(entry.path.filename().wstring()),11,9,24);
            label(ui,key+".name",fitFilename(entry.path.filename().u8string(),avail),44,0,avail,rh,14,selected?blue:ink);
            if(!output) label(ui,key+".type",entry.directory?"文件夹":entry.image?"磁盘镜像":"文件",
                              width-209,0,90,rh,13,sub);
            if(entry.directory) {
                if(output) label(ui,key+".open","进入",width-103,0,68,rh,13,blue);
                icon(ui,key+".right","chevron",width-28,13,16,sub);
            } else {
                label(ui,key+".size",bytes(entry.size),width-103,0,88,rh,13,sub);
                if(selected) icon(ui,key+".check","check",width-22,12,18);
            }
            box(ui,key+".line",9,rh-1,width-14,1,"#EEF3F9");
        }).build();
}
inline void pickerDialog(Ui& u,float sw,float sh) {
    auto& b=picker;
    const bool output=b.folder;
    const float w=std::min(sw-48,884.f),h=std::min(sh-80,608.f),side=w>800?169.f:145.f;
    const float x=side+39,width=w-x-22;
    popupFrame(u,sw,sh,w,h,output?"save":"folder",output?"选择恢复目录":"打开磁盘镜像",false,[&]{
        label(u,"picker.subtitle",output?"请进入用于保存文件的文件夹":"支持 IMG、IMA、RAW、DD、BIN、001",218,13,w-297,45,13,sub);
        pickerPlaces(u,20,70,side,h-158);
        const auto dir=b.listing.dir;
        const bool pending=b.dirty() || !b.error.empty();
        button(u,"picker.back","back","",x,70,34,36,[]{picker.previous();},Plain,!pending && !b.loading && b.trail.empty());
        button(u,"picker.up","up","",x+40,70,34,36,[]{picker.up();},Plain,!b.canGoUp());
        pickerInput(u,"picker.address",x+81,70,width-124,b.address,output?"输入文件夹完整路径":"输入文件夹或镜像完整路径",
            [](const string& value){picker.address=value;},[]{picker.submit();});
        button(u,"picker.go",pending?"enter":"refresh","",x+width-36,70,36,36,[]{picker.submit();},Soft,b.address.empty());
        const float searchW=width-(output?132:202);
        pickerInput(u,"picker.search",x,116,searchW,b.search,output?"搜索子文件夹":"搜索当前目录",
            [](const string& value){picker.search=value;picker.filter();},[]{
                if(!picker.loading && picker.error.empty() && picker.rows.size()==1) {
                    const auto& match=picker.listing.entries[picker.rows[0]];
                    if(match.directory) picker.navigate(match.path);
                    else {picker.target=match.path; picker.accept();}
                }
            });
        icon(u,"picker.search.mark","search",x+10,125,18,muted);
        if(!b.search.empty()) button(u,"picker.clear","close","",x+searchW-33,119,30,30,[]{picker.search.clear();picker.filter();},Quiet);
        if(!output) segments(u,"picker.filter",x+width-191,116,191,36,{"镜像文件","所有文件"},b.all?1:0,[](int i){
            if(picker.all!=bool(i)) {picker.all=bool(i);picker.filter();}
        });
        else label(u,"folder.count",b.loading||!b.error.empty()?"":to_string(b.rows.size())+" 个子文件夹",
                     x+width-128,116,128,36,13,sub,false,true);
        pickerRows(u,x,163,width,h-87);
        hoverTip(u,"picker.back","后退  Alt + ←",x+17,70);
        hoverTip(u,"picker.up","上一级  Alt + ↑",x+57,70);
        hoverTip(u,"picker.go",pending?"前往  Enter":"刷新  F5",x+width-47,70);
        box(u,"picker.rule",21,h-73,w-42,1,line);
        const bool blocked=b.sourceDrive(dir);
        const string summary=pending?"输入完整路径，按 Enter 前往":blocked?"源分区不可作为恢复目录，请选择另一块磁盘":
            output?dir.u8string():b.target.empty()?"选择镜像文件，或将它拖入此窗口":b.target.filename().u8string();
        icon(u,"picker.info",blocked?"warning":output?"folder":b.target.empty()?"info":"drive",24,h-46,20,blocked?amber:blue);
        label(u,"picker.selected",fitFilename(b.loading?"正在读取目录…":summary,w-344),54,h-55,w-344,38,14,blocked?amber:ink);
        button(u,"picker.cancel","","取消",w-274,h-57,92,40,dismiss);
        button(u,"picker.ok",pending?"enter":"check",pending?"前往路径":output?"选择当前目录":"打开镜像",
            w-170,h-57,148,40,[]{picker.accept();},Primary,
            b.loading || (pending?b.address.empty():blocked||b.target.empty()));
    });
}
}
