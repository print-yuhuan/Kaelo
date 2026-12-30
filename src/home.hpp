#pragma once
#include "controls.hpp"
#include "illustrations.hpp"
#include "page_layout.hpp"
#include "scan_art.hpp"

namespace desktop {
inline string art(const string& content) {
    return "<svg xmlns='http://www.w3.org/2000/svg' width='64' height='64'>"+content+"</svg>";
}
inline string driveArt(bool removable) {
    if(removable) return art(
        "<defs><linearGradient id='case' x1='0' y1='0' x2='.7' y2='1'><stop stop-color='#79E8DA'/>"
        "<stop offset='1' stop-color='#059F95'/></linearGradient></defs>"
        "<ellipse cx='31' cy='57' rx='24' ry='4' fill='#CBE2F5'/>"
        "<g transform='rotate(24 32 32)'><rect x='20' y='2' width='24' height='23' rx='3' fill='#80ACD4'/>"
        "<path d='M21 3H42V21H21Z' fill='#D1E7FF'/><path d='M25 8H29V13H25ZM34 8H38V13H34Z' fill='#557DAF'/>"
        "<rect x='13' y='17' width='39' height='41' rx='9' fill='#067F85'/>"
        "<rect x='12' y='17' width='36' height='40' rx='8' fill='url(#case)'/>"
        "<path d='M17 25Q17 21 21 21H40' fill='none' stroke='#A9FFF0' stroke-width='2.2' stroke-linecap='round'/>"
        "<rect x='22' y='45' width='17' height='5' rx='2.5' fill='#067980'/>"
        "<circle cx='31' cy='31' r='3' fill='white'/></g>");
    const string top="#9fd6ff",front="#2866e7";
    return art("<defs><linearGradient id='a' x1='0' y1='0' x2='.2' y2='1'><stop stop-color='"+top+
        "'/><stop offset='1' stop-color='"+front+"'/></linearGradient></defs>"
        "<rect x='5' y='45' width='54' height='10' rx='5' fill='#c9dcf9'/>"
        "<path d='M3 36L10 15Q11 11 16 11H48Q53 11 54 15L61 36V46Q61 52 55 52H9Q3 52 3 46Z' fill='url(#a)'/>"
        "<rect x='3' y='32' width='58' height='20' rx='6' fill='"+front+"'/>"
        "<rect x='6' y='35' width='52' height='14' rx='4' fill='#102e85' opacity='.43'/>"
        "<path d='M16 18H33M14 23H26M14 42H32' fill='none' stroke='#ecf8ff' stroke-width='3' stroke-linecap='round'/>"
        "<circle cx='49' cy='42' r='3' fill='#5ffde2'/>");
}
inline string modeArt(bool deep) {
    if (!deep)
        return art("<defs><linearGradient id='b' x1='0' y1='0' x2='.4' y2='1'><stop stop-color='#80c8ff'/><stop offset='1' stop-color='#2357ee'/></linearGradient></defs>"
            "<circle cx='32' cy='32' r='31' fill='#e2eeff'/><circle cx='32' cy='32' r='25' fill='url(#b)'/>"
            "<path d='M37 11L16 35H29L26 53L49 26H35Z' stroke='white' stroke-width='2' stroke-linejoin='round' fill='white'/>");
    return art("<defs><linearGradient id='g' x1='0' y1='0' x2='.6' y2='1'><stop stop-color='#79ede0'/><stop offset='1' stop-color='#00a69c'/></linearGradient></defs>"
        "<circle cx='32' cy='32' r='31' fill='#dbf8f4'/><circle cx='32' cy='32' r='25' fill='url(#g)'/>"
        "<circle cx='32' cy='32' r='17' fill='none' stroke='white' stroke-width='1.5' opacity='.65'/>"
        "<circle cx='32' cy='32' r='9' fill='none' stroke='white' stroke-width='1.5' opacity='.65'/>"
        "<path d='M32 32V7A25 25 0 0 1 51 16Z' fill='#fff' opacity='.55'/>"
        "<path d='M32 32L51 16' stroke='white' stroke-width='3' stroke-linecap='round'/>"
        "<circle cx='32' cy='32' r='3.5' fill='white'/><circle cx='21' cy='39' r='3' fill='#fff'/>");
}
namespace homePage {
inline float diskScroll=0;

inline void stepHeading(Ui& u,const string& id,int step,const string& text,float mid,bool compact) {
    const float side=compact?23.f:26.f;
    box(u,id+".step",1,mid-side/2,side,side,blue,8);
    label(u,id+".step.number",to_string(step),1,mid-side/2,side,side,compact?14:15,white,true,true);
    label(u,id+".heading",text,side+12,mid-18,230,36,compact?17:19,ink,true);
}

inline string sourceLabel(const Source& source,float width,float font=14,bool bold=false) {
    if(!source.volume) return fitFilename(display(source),width,font,bold);
    const string suffix=" ("+source.path.root_name().u8string()+")";
    return fit(utf8(source.label),width-measure(suffix,font,bold),font,bold)+suffix;
}

inline void diskRow(Ui& u,int index,float width,float row,float viewport) {
    const auto& drive=session.drives[index];
    const bool selected=session.chosen && session.chosen->volume && session.chosen->path==drive.path;
    const string id="volume."+to_string(index);
    const float y=index*row, mid=std::round(y+row/2);
    const bool dense=row<78 || width<540, tall=row>=136;
    const float inset=dense?12.f:20.f, side=dense?36.f:row>190?72.f:52.f;
    const float x=inset+side+(dense?10:16);
    const float end=width-inset, button=end-20;
    hit(u,id,1,y+3,width-2,row-6,[index]{
        if(!session.busy() && size_t(index)<session.drives.size()) session.chosen=session.drives[index];
    },selected?"#F0F6FF":white,"#ECF4FF",10,selected?"#739FFF":row>82?"#E3EBF6":clear,
      selected?1.5f:row>82?1.f:0.f,session.busy());
    const auto activate=u.find(id)->onKeyEvent;
    u.find(id)->onKeyEvent=[index,row,viewport,activate](const eui::KeyEvent& k) {
        using K=eui::InputKey;
        if(k.action!=core::KeyAction::Press || session.busy()) return false;
        const int n=int(session.drives.size());
        int to=index;
        if(k.key==K::Down || k.key==K::Right) ++to;
        else if(k.key==K::Up || k.key==K::Left) --to;
        else if(k.key==K::Home) to=0;
        else if(k.key==K::End) to=n-1;
        else return activate(k);
        if(to>=0 && to<n) {
            session.chosen=session.drives[to];
            diskScroll=std::clamp(diskScroll,std::max(0.f,(to+1)*row-viewport),to*row);
            nextFocus="volume."+to_string(to);
        }
        return true;
    };
    const float center=tall?mid-std::min(38.f,row*.18f):mid;
    static const auto fixed=driveArt(false),usb=driveArt(true);
    u.svg(id+".art").source(drive.removable?usb:fixed).position(inset,center-side/2).size(side,side).contain().build();
    const float barX=tall?inset:std::round(width*.475f);
    const float barEnd=tall?end:button-(dense?14:24);
    const float nameW=(tall?button:barX)-x-10;
    const float font=dense?14.f:row>190?19.f:16.f;
    label(u,id+".name",sourceLabel(drive,nameW,font,true),x,center-(dense?22:27),nameW,26,font,ink,true);
    const string kind=drive.removable?"可移动磁盘":"本地磁盘";
    const auto form=utf8(drive.format);
    const auto type=form.empty()?kind:form+"  ·  "+kind;
    const string total="共 "+bytes(drive.capacity);
    const auto subtitle=drive.capacity && !tall?(form.empty()?total:form+"  ·  "+total):type;
    label(u,id+".fs",fit(subtitle,nameW,13),x,center+(dense?0:3),nameW,23,13,sub);
    selector(u,id,button,center-10,selected);

    const float used=drive.capacity?float(std::clamp(1.-drive.available/double(drive.capacity),0.,1.)):0;
    const auto occupied=bytes(drive.capacity-std::min(drive.capacity,drive.available));
    const string ratio=used>=.995f && drive.available?">99%":to_string(int(std::round(used*100)))+"%";
    const float track=barEnd-barX, barY=tall?mid+std::min(52.f,row*.23f):mid+9;
    const string available=bytes(drive.available)+" 可用";
    if(!drive.capacity) {
        label(u,id+".unknown","容量未知",barX,barY-26,track,20,13,sub);
    } else {
        const auto right=tall?total:available;
        const float tw=std::ceil(measure(right,13))+2;
        label(u,id+".space",tall?available+"    ·    已用 "+ratio:"已用 "+ratio,barX,barY-30,track-tw-4,24,13,used>=.9f?amber:sub);
        label(u,id+".total",right,barEnd-tw,barY-30,tw,24,13,sub);
        meter(u,id+".capacity",barX,barY,track,tall?8.f:6.f,used,used>=.9f?"#E48A22":"#4485FC");
        if(row>190) label(u,id+".usage","已使用 "+occupied,barX,barY+12,track,24,13,sub);
    }
}

inline void disks(Ui& u,float width,float y,float h) {
    auto& s=session;
    const int count=int(s.drives.size());
    const bool compact=h<300;
    const float pad=compact?11.f:16.f, head=compact?42.f:54.f;
    panel(u,"drives",0,y,width,h);
    icon(u,"drives.icon","drive",pad+3,y+head/2-10,21);
    label(u,"drives.title","本机分区",pad+32,y+head/2-16,76,32,16,ink,true);
    badge(u,"number",to_string(count),pad+108,y+head/2-13,32);
    button(u,"refresh","refresh",s.job==Job::Drives?"刷新中":"刷新磁盘",width-pad-108,y+head/2-17,108,34,
           []{ session.refresh(); },Quiet,s.busy());
    if(!s.busy()) hoverTip(u,"refresh","刷新磁盘  F5",width-pad-56,y+head/2+16,true);
    const float top=y+head, listH=h-head-pad+3;
    if(!count) {
        const bool loading=s.job==Job::Drives;
        const float size=std::clamp(listH-80,66.f,126.f);
        const float cy=top+(listH-size-60)/2;
        u.svg("no.disks.art").source(illustration(loading?"empty":"nothing"))
            .position((width-size)/2,cy).size(size,size).contain().build();
        label(u,"no.disks.title",loading?"正在读取磁盘列表…":"未找到可用分区",0,cy+size,width,30,16,ink,true,true);
        label(u,"no.disks.hint",loading?"请保持设备连接。":"连接设备后按 F5 刷新，或打开磁盘镜像。",0,cy+size+32,width,24,14,sub,false,true);
        return;
    }
    const int visible=std::min(count,std::max(3,int(listH/86)));
    const float row=std::floor(listH/visible);
    const float offset=std::min(diskScroll,std::max(0.f,count*row-listH));
    components::scrollView(u,"partitions").position(pad,top).size(width-2*pad,listH)
        .theme(components::theme::light()).scrollbarWidth(5).scrollbarGap(6).step(row)
        .offset(offset).onChange([](float pos){diskScroll=pos;})
        .content([=](Ui& ui,float w,float vh){
            ui.stack("partitions.rows").size(w,row*count).content([&]{
                for(int i=0;i<count;++i) diskRow(ui,i,w,row,vh);
            }).build();
        }).build();
    // Tooltips are siblings of the scroll viewport, so the top and bottom rows
    // can show their full labels without being cut off by the list clip.
    for(int i=0;i<count;++i) {
        const float mid=top+row*(i+.5f)-offset;
        if(mid<top-row/2 || mid>top+listH+row/2) continue;
        const auto& d=s.drives[i];
        const string stats=d.capacity?"共 "+bytes(d.capacity)+"   ·   已用 "+
            bytes(d.capacity-std::min(d.capacity,d.available))+"   ·   可用 "+bytes(d.available):"容量未知";
        const string tip=sourceLabel(d,width-measure(stats,13)-70,13)+"     "+stats;
        hoverTip(u,"volume."+to_string(i),tip,width/2,mid>top+64?mid-row/2:mid+row/2,mid<=top+64);
    }
}

inline void diskImage(Ui& u,float x,float y,float w,float h) {
    auto& s=session;
    const bool chosen=s.chosen && !s.chosen->volume, compact=h<300;
    const float pad=compact?12.f:17.f, head=compact?42.f:54.f;
    panel(u,"image",x,y,w,h);
    icon(u,"image.icon","diskImage",x+pad+2,y+head/2-10,21);
    label(u,"image.title","磁盘镜像",x+pad+31,y+head/2-16,112,32,16,ink,true);
    if(chosen) badge(u,"image.selected","已选择",x+w-pad-74,y+head/2-13,74,green);
    else {
        box(u,"image.key",x+w-pad-65,y+head/2-12,64,24,"#F1F5FB",6);
        label(u,"image.key.text","Ctrl + O",x+w-pad-65,y+head/2-12,64,24,12,sub,false,true);
    }
    const float top=y+head+2, bottom=y+h-pad;
    const float center=x+w/2, cy=(top+bottom)/2;
    const float buttonH=compact?34.f:40.f;
    if(chosen) {
        u.rect("image.active").position(x+pad,top).size(w-2*pad,bottom-top).radius(11)
            .color("#F0F6FF").border(1.5f,"#739FFF").build();
        const float side=std::clamp(bottom-top-116,48.f,152.f);
        const float artY=cy-(side+94)/2;
        u.svg("image.art").source(illustration("image")).position(center-side/2,artY).size(side,side).contain().build();
        const float labelY=artY+side;
        label(u,"image.name",fitFilename(display(*s.chosen),w-2*pad,16,true),x+pad,labelY,w-2*pad,26,16,ink,true,true);
        const string dir=s.chosen->path.parent_path().u8string();
        const string capacity=bytes(s.chosen->capacity)+"   ·   ";
        label(u,"image.path",capacity+fit(dir,w-2*pad-measure(capacity,13),13),x+pad,labelY+26,w-2*pad,22,13,sub,false,true);
        const float actions=labelY+(compact?54:62);
        button(u,"open","diskImage","更换镜像",center-116,actions,116,buttonH,openImage,Soft,s.busy());
        button(u,"image.clear","close","移除镜像",center+4,actions,112,buttonH,[]{
            session.chosen.reset();
            diskScroll=0;
            if(!session.drives.empty()) session.chosen=session.drives.front();
        },Quiet,s.busy());
    } else {
        const float area=bottom-top;
        const float side=std::min({area-82,w-50,164.f});
        const float artY=cy-(side+75)/2;
        hit(u,"image.drop",x+pad,top,w-2*pad,area,openImage,"#F5F9FF","#EAF3FF",11,"#DFECFF",1,s.busy());
        u.find("image.drop")->focusable=false; // The Open button has the same action.
        u.svg("image.art").source(illustration("image")).position(center-side/2,artY).size(side,side).contain().build();
        const float action=artY+side+(compact?0:6);
        button(u,"open","folder","打开磁盘镜像",center-76,action,152,buttonH,openImage,Plain,s.busy());
        label(u,"image.hint","或拖入 IMG、RAW、DD 文件",x+6,action+buttonH+4,w-12,24,13,sub,false,true);
    }
}

inline void scanOptions(Ui& u,float w,float y,float h) {
    const bool compact=h<158;
    const float gap=compact?10.f:16.f, head=compact?44.f:58.f;
    stepHeading(u,"modes",2,"选择扫描方式",y+head/2,compact);
    button(u,"compare","help","如何选择",w-108,y+head/2-17,108,34,[]{manual::show(manual::Modes);},Quiet);
    const float cw=(w-gap)/2, bh=h-head, mid=y+head+bh/2;
    for(int i=0;i<2;++i) {
        const bool deep=i!=0, active=session.deep==deep, slim=cw<464 || compact;
        const string id=deep?"deep":"quick";
        const float x=i*(cw+gap), side=slim?46.f:62.f, inset=slim?14.f:22.f, left=x+side+inset+(slim?12:19);
        hit(u,id,x,y+head,cw,bh,[deep]{session.deep=deep;},active?"#F8FBFF":white,"#EBF3FF",
            12,active?"#5287FF":line,active?1.8f:1.f,session.busy());
        const auto activate=u.find(id)->onKeyEvent;
        u.find(id)->onKeyEvent=[activate](const eui::KeyEvent& k){
            using K=eui::InputKey;
            if(k.action!=core::KeyAction::Press || session.busy()) return false;
            if(k.key!=K::Left && k.key!=K::Right && k.key!=K::Up && k.key!=K::Down) return activate(k);
            session.deep=k.key==K::Right || k.key==K::Down;
            nextFocus=session.deep?"deep":"quick";
            return true;
        };
        selector(u,id,x+cw-inset-20,mid-10,active);
        u.svg(id+".art").position(x+inset,mid-side/2).size(side,side).source(scanArt(deep)).contain().build();
        const float room=x+cw-left-inset-32;
        const float titleY=mid-(compact?25:30);
        label(u,id+".title",deep?"深度扫描":"快速扫描",left,titleY,82,28,slim?16:17,ink,true);
        badge(u,id+".badge",deep?"格式化后":"误删优先",left+82,titleY+1,74,deep?green:blue);
        const float font=slim?13.f:14.f;
        const string hint=deep?"按文件特征查找，结果以起始偏移命名。":"读取文件系统中的删除记录，尽量保留原文件名。";
        const string brief=deep?"按文件特征查找，不保留原文件名":"查找删除记录，尽量保留文件名";
        label(u,id+".details",measure(hint,font)<room?hint:brief,left,mid+(compact?1:4),room,24,font,sub);
    }
}
} // namespace homePage

inline void home(Ui& u,float w,float vh) {
    pageBody(u,"home",w,vh,[&](float height){
        const bool compact=height<500;
        const float gap=compact?10.f:16.f, top=compact?45.f:61.f;
        const float lower=std::round(height*.29f), upper=height-lower-top-gap;
        const float left=std::round((w-gap)*.628f);
        homePage::stepHeading(u,"source",1,"选择数据源",top/2,compact);
        const bool volume=!session.chosen || session.chosen->volume;
        const string hint=elevated?"已获得分区读取权限":volume?"扫描本机分区时需授权":"普通权限即可读取镜像";
        const float tx=w-128-std::ceil(measure(hint,13));
        label(u,"source.hint",hint,tx,top/2-16,w-120-tx,32,13,sub);
        button(u,"source.permission",elevated?"shield":"mode",elevated?"管理员权限":"普通权限",
               w-118,top/2-16,118,32,[]{session.go(Settings);},Quiet);
        hoverTip(u,"source.permission","设置默认启动方式",w-76,top/2+16,true);
        homePage::disks(u,left,top,upper);
        homePage::diskImage(u,left+gap,top,w-left-gap,upper);
        homePage::scanOptions(u,w,upper+top,lower);
    });
}
}
