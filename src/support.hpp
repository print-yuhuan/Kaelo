#pragma once
#include "page_layout.hpp"
#include "scan_art.hpp"
#include "illustrations.hpp"

namespace desktop::manual {
struct Entry {
    const char *id,*icon,*name;
};
constexpr Entry contents[]={
    {"guide.start","help","恢复指南"},{"guide.modes","mode","扫描方式"},{"guide.keys","keyboard","键盘快捷键"},
    {"guide.trim","shield","TRIM 与恢复"},
    {"topic.0","drive","分区与镜像"},{"topic.1","eye","筛选与预览"},{"topic.2","save","保存文件"},
    {"topic.3","pause","暂停与停止"},{"topic.4","search","找不到文件"}
};

inline void navigation(Ui& u,float w,float h) {
    const bool compact=h<460;
    const float gap=compact?2.f:6.f, head=compact?37.f:58.f;
    const float step=std::floor((h-2*head-(compact?4:14))/float(std::size(contents)));
    const float pad=compact?10.f:15.f;
    panel(u,"guide.menu",0,0,w,h);
    sectionHeading(u,"guide.heading","使用帮助",pad+6,head/2+2);
    for(int i=0;i<int(std::size(contents));++i) {
        const string id=contents[i].id;
        const float y=head+i*step+(i>=Source?head:0);
        const float mid=y+step/2;
        const bool on=i==current;
        if(i==Source) {
            box(u,"guide.rule",pad+5,y-head+gap,w-2*pad-10,1,line);
            label(u,"guide.faq","常见问题",pad+6,y-head/2-11,w-38,26,13,sub,true);
        }
        hit(u,id,pad,y+gap/2,w-2*pad,step-gap,[i]{show(Page(i));},
            on?light:clear,"#F1F6FE",9);
        auto* item=u.find(id);
        item->onKeyEvent=[i,activate=item->onKeyEvent](const eui::KeyEvent& k){
            using K=eui::InputKey;
            if(k.action!=core::KeyAction::Press || (k.key!=K::Up && k.key!=K::Down)) return activate(k);
            const auto to=std::clamp(i+(k.key==K::Up?-1:1),0,int(std::size(contents))-1);
            show(Page(to));
            nextFocus=contents[to].id;
            return true;
        };
        icon(u,id+".icon",contents[i].icon,pad+12,mid-10,20,on?blue:sub);
        label(u,id+".name",contents[i].name,pad+43,mid-14,w-2*pad-58,28,compact?14:15,on?blue:ink,on);
    }
}

inline void introduction(Ui& u,float w,float h) {
    const bool compact=h<465 || w<665;
    const float pad=compact?18.f:28.f;
    const float head=std::round(h*.265f), note=compact?47.f:64.f;
    const float size=std::min(head*2.f,w*.40f);
    static const auto scene=resource(102);
    u.stack("guide.art").position(w-size-pad/2,1).size(size,head-1).clip().content([&]{
        u.svg("guide.scene").source(scene).position(0,(head-size)/2).size(size,size).contain().build();
    }).build();
    label(u,"guide.title","恢复文件的步骤",pad,head/2-37,w-size-pad,38,compact?20:23,ink,true);
    label(u,"guide.intro",compact?"从选择数据源到保存恢复副本。":"先确认文件丢失的位置，再扫描、预览并保存副本。",
          pad,head/2+5,w-size-pad,26,14,sub);
    const float row=(h-head-note-pad)/3;
    const char* names[]={"选择数据源","选择扫描方式","预览并保存"};
    const char* detail[]={"选择文件原来所在的分区，或打开已有的磁盘镜像。",
        "误删文件先试快速扫描。分区已格式化时，使用深度扫描。",
        "核对文件内容，勾选需要的文件并恢复到另一块磁盘。"};
    const char* compactDetail[]={"选中原分区，或打开已有的磁盘镜像。","误删先试快速扫描，格式化后用深度扫描。","预览并勾选文件，恢复到另一块磁盘。"};
    constexpr Page target[]={Source,Modes,Preview};
    const char* mark[]={"drive","scan","save"};
    const char* fg[]={blue,green,"#7251DB"};
    const char* bg[]={light,"#DFF7F1","#F1EDFF"};
    for(int i=0;i<3;++i) {
        const float y=std::round(head+row*i), mid=y+row/2;
        const float side=compact?36.f:46.f;
        const string id="step."+to_string(i);
        const float left=pad+side+(compact?14:20);
        box(u,id+".rule",pad,y,w-2*pad,1,"#E3ECF7");
        hit(u,id,pad-9,y+4,w-2*pad+18,row-8,[page=target[i]]{
            show(page);
            nextFocus=contents[page].id;
        },clear,"#F6F9FE");
        box(u,id+".tile",pad,mid-side/2,side,side,bg[i],11);
        icon(u,id+".icon",mark[i],pad+side*.225f,mid-side*.275f,side*.55f,fg[i]);
        label(u,id+".title",to_string(i+1)+".  "+names[i],left,mid-(compact?24:29),w-left-52,26,compact?15:16,ink,true);
        label(u,id+".text",compact?compactDetail[i]:detail[i],left,mid+(compact?0:4),w-left-pad-28,24,compact?13:14,sub);
        icon(u,id+".link","chevron",w-pad-20,mid-10,20,sub);
    }
    box(u,"guide.safe",pad,h-note-pad,w-2*pad,note,"#EAF8F5",10);
    icon(u,"guide.shield","shield",pad+14,h-note/2-pad-10,20,green);
    label(u,"guide.warning",compact?"从另一块磁盘运行 Kaelo，避免向源盘写入数据。":
          "请从另一块磁盘运行 Kaelo。扫描只读，但系统和其他程序仍可能向源盘写入数据。",
          pad+45,h-note-pad,w-2*pad-56,note,compact?13:14,"#12776A");
}

inline void modes(Ui& u,float w,float h) {
    const bool compact=h<480 || w<700;
    const float pad=compact?16.f:26.f, head=compact?51.f:79.f;
    label(u,"guide.title","如何选择扫描方式？",pad,0,w-2*pad,head,compact?19:21,ink,true);
    const float row=(h-head-8)/2;
    for(int i=0;i<2;++i) {
        const bool deep=i!=0;
        const float y=head+i*row, mid=y+row/2;
        const string id=deep?"guide.deep":"guide.quick";
        const float size=compact?50.f:72.f, x=pad+size+(compact?14:24);
        box(u,id+".rule",pad,y,w-2*pad,1,line);
        const float lineTop=mid-(compact?68:86);
        u.svg(id+".icon").source(scanArt(deep)).position(pad,lineTop+4).size(size,size).contain().build();
        label(u,id+".title",deep?"深度扫描":"快速扫描",x,lineTop,w-x-pad,28,18,ink,true);
        badge(u,id+".tag",deep?"格式化后":"误删文件",x+92,lineTop+1,82,deep?green:blue);
        const string text=deep?"按文件特征查找，适合格式化或目录损坏的情况。\n耗时较长，通常无法保留原文件名。":
            "从删除记录查找文件，尽量保留原文件名。\n支持 NTFS、FAT16、FAT32 和 exFAT。";
        para(u,id+".intro",text,x,lineTop+(compact?34:44),w-x-pad,52,14);
        const float actionY=lineTop+(compact?94:125);
        button(u,id+".choose","",deep?"选择深度扫描":"选择快速扫描",x,actionY,130,38,[deep]{
            if(!session.busy()) { session.deep=deep; session.go(Home); }
        },Soft,session.busy());
        button(u,id+".scope","info","查看范围",x+143,actionY,114,38,[deep]{
            if(deep) details(L"深度扫描的识别范围",
                L"图片和音频\nJPEG、PNG、GIF、WebP 和 WAV。\n\n文档和压缩包\nPDF、ZIP，以及常见的 DOCX、XLSX、PPTX。\n\n"
                L"按连续的文件结构识别，结果可能包含仍在使用的文件或内嵌图片。不支持碎片文件和 ZIP64，无法还原原文件名及目录。");
            else details(L"快速扫描的识别范围",
                L"NTFS\n检查主文件表中的删除记录和数据簇分配情况。部分压缩文件、加密文件和稀疏文件会跳过。\n\n"
                L"FAT16、FAT32 和 exFAT\n检查删除的目录项。FAT 短文件名的首字符可能用下划线代替。按连续布局推测的内容可能不完整。");
        },Quiet);
    }
}

inline float keyCap(Ui& u, const string& id, const string& text, float right, float center) {
    const float width=std::max(29.f,std::ceil(measure(text,13,true))+18);
    box(u,id+".base",right-width,center-12,width,27,"#CDDAEA",6);
    u.rect(id).position(right-width,center-13).size(width,26).radius(6).border(1,"#D3DFEF")
        .gradient(white,"#F3F7FC",core::GradientDirection::Vertical).build();
    label(u,id+".text",text,right-width,center-13,width,26,13,ink,true,true);
    return right-width;
}


inline void shortcuts(Ui& u,float w,float h) {
    struct Shortcut { const char* action; const char* first; const char* second=""; bool either=false; };
    static const Shortcut keys[][6]={
        {{"打开使用帮助","F1"},{"打开磁盘镜像","Ctrl","O"},{"搜索文件或目录","Ctrl","F"},
         {"刷新磁盘或目录","F5"},{"切换预览文件","←","→",true},{"返回或关闭弹窗","Esc"}},
        {{"定位到地址栏","Ctrl","L"},{"进入上一级目录","Alt","↑"},{"返回上一位置","Alt","←"},
         {"移动选择","↑","↓",true},{"打开或前往路径","Enter"},{"翻阅弹窗内容","PgUp","PgDn",true}},
        {{"移动焦点","↑","↓",true},{"首行或末行","Home","End",true},{"滚动一屏","PgUp","PgDn",true},
         {"勾选或取消","Space"},{"连续勾选","Shift","Space"},{"全选匹配项","Ctrl","A"}},
        {{"打开文件预览","Enter"},{"切换文件","←","→",true},{"放大图片","Ctrl","+"},
         {"缩小图片","Ctrl","−"},{"适应窗口","Ctrl","0"},{"翻阅 PDF","PgUp","PgDn",true}}
    };
    static int group=0;
    const bool compact=h<465 || w<680;
    const float pad=compact?16.f:26.f, head=compact?56.f:76.f;
    label(u,"guide.title","键盘快捷键",pad,0,140,head,compact?19:21,ink,true);
    const float selectWidth=std::min(278.f,w-2*pad-254);
    segments(u,"keys.group",(w-selectWidth)/2,head/2-17,selectWidth,34,
             {"通用操作","结果与预览"},group,[](int i){group=i;});
    button(u,"guide.keys.top","back","返回指南",w-pad-110,head/2-17,110,34,[]{
        show(Start);
        nextFocus="guide.start";
    },Quiet);
    const float width=(w-3*pad)/2;
    const float row=(h-head-pad)/7;
    for(int col=0;col<2;++col) {
        const float x=pad+col*(width+pad);
        const string prefix="keys."+to_string(col);
        box(u,prefix+".band",x,head,width,row-2,"#F3F7FD",8);
        const string heading=group?(col?"图片与文档预览":"扫描结果 · 选中文件行时"):(col?"文件选择与弹窗":"常用操作与预览");
        label(u,prefix+".name",heading,x+12,head,width-24,row-2,14,ink,true);
        for(int j=0;j<6;++j) {
            const auto& key=keys[group*2+col][j];
            const auto id=prefix+"."+to_string(j);
            const float start=head+(j+1)*row, mid=start+row/2;
            if(j) box(u,id+".rule",x,start,width,1,"#E7EEF8");
            float right=x+width-5;
            if(*key.second) {
                right=keyCap(u,id+".second",key.second,right,mid);
                label(u,id+".join",key.either?"/":"+",right-19,mid-14,19,28,14,sub,false,true);
                right-=19;
            }
            right=keyCap(u,id+".first",key.first,right,mid);
            label(u,id+".action",key.action,x+6,start,right-x-11,row,compact?13:14,sub);
        }
    }
}

inline void trimGuide(Ui& u,float w,float h) {
    const bool compact=h<490 || w<730;
    const float pad=compact?18.f:28.f, width=w-2*pad;
    const float head=std::clamp(std::round(h*.21f),78.f,126.f);
    const float scope=std::clamp(std::round(h*.16f),60.f,92.f);
    const float note=std::clamp(std::round(h*.15f),58.f,84.f);
    const float textSize=compact?13.f:15.f;
    const float titleY=head*.37f;
    label(u,"guide.trim.title","TRIM 与文件恢复",pad,titleY-19,width-154,38,compact?19:22,ink,true);
    button(u,"guide.trim.settings","mode","前往程序配置",w-pad-146,titleY-17,146,34,
           []{session.go(kaelo::Settings);},Soft);
    label(u,"guide.trim.intro","删除文件后，系统可通过 TRIM 告诉固态硬盘哪些空间不再使用。",
          pad,head*.76f-13,width,26,textSize,sub);

    box(u,"guide.trim.scope.bg",pad,head,width,scope,light,10);
    icon(u,"guide.trim.scope.icon","drive",pad+15,head+scope/2-12,24,blue);
    const float x=pad+53, mid=head+scope/2, dy=compact?12.f:15.f;
    label(u,"guide.trim.scope","此系统设置作用于本机所有 NTFS 卷，不影响 ReFS。",
          x,mid-dy-12,width-65,24,compact?14:16,ink,true);
    label(u,"guide.trim.device","开关状态无法说明某块磁盘是否实际执行了 TRIM。",
          x,mid+dy-12,width-65,24,textSize,sub);

    // These rows explain the two policies. They never read or change a setting.
    const float bottom=h-pad-note, row=(bottom-head-scope)/2;
    auto policy=[&](bool enabled,const char* effect,const char* risk) {
        const string id=enabled?"guide.trim.on":"guide.trim.off";
        const float y=head+scope+(enabled?0:row), center=y+row/2;
        const float side=compact?34.f:44.f, left=pad+(compact?106.f:144.f);
        if(!enabled) box(u,id+".line",pad,y,width,1,line);
        box(u,id+".tile",pad,center-side/2,side,side,enabled?"#E2F8F2":"#F1EDFF",10);
        icon(u,id+".icon",enabled?"play":"pause",pad+side/4,center-side/4,side/2,enabled?green:"#7251DB");
        label(u,id+".title",enabled?"开启":"关闭",pad+side+12,center-15,60,30,compact?16:18,ink,true);
        const float gap=compact?13.f:18.f;
        label(u,id+".effect",effect,left,center-gap-13,w-left-pad,26,textSize,ink,true);
        label(u,id+".risk",risk,left,center+gap-13,w-left-pad,26,textSize,sub);
    };
    policy(true,"允许 NTFS 发送删除通知，有助于维持写入性能。",
           "原数据可能无法恢复，已执行的 TRIM 无法撤销。");
    policy(false,"停止发送后续通知，长期关闭可能降低写入性能。",
           "新写入的数据仍可能覆盖原内容，关闭也不能保证恢复。");

    box(u,"guide.trim.safety",pad,bottom,width,note,"#FFF7E9",10);
    icon(u,"guide.trim.alert","warning",pad+16,bottom+note/2-11,22,amber);
    label(u,"guide.trim.backup","更改设置前，请先将重要文件备份到另一块磁盘。",
          x,bottom+note/2-dy-12,width-65,24,compact?14:15,amber,true);
    label(u,"guide.trim.loss","如果已经误删文件，请停止向源盘写入，优先检查已有备份。",
          x,bottom+note/2+dy-12,width-65,24,textSize,sub);
}

struct Article {
    const char* title;
    struct Part { const char *heading,*text; } parts[3];
};
constexpr Article topics[]={
    {"如何选择分区或打开镜像？",{
        {"本机分区","在「数据恢复」选择文件丢失前所在的分区。读取分区需要管理员权限，按提示重新打开后，请再次核对盘符。"},
        {"磁盘镜像","用普通权限即可打开或拖入一个原始磁盘镜像。暂不支持 VHD、VHDX 或压缩镜像。"},
        {"选择扫描方式","快速扫描需要镜像从分区引导扇区开始。对于包含多个分区的整盘镜像，请选择深度扫描。"}}},
    {"如何检测、预览和勾选文件？",{
        {"检测可恢复性","按类型、关键词或状态筛选，点击「检测当前结果」检查未检测项。点击文件状态查看依据。全零样本无法证明整个文件已清除。"},
        {"核对文件内容","支持图片、PDF、Office 文字、纯文本、ZIP 目录和 WAV 试听。用 Ctrl + F 查找文字，按 Page Up 或 Page Down 翻阅 PDF。"},
        {"批量选择","单击文件行，再按住 Shift 单击另一行即可连续勾选。表头方框控制所有匹配项。被筛选隐藏的勾选项仍会参与恢复。"}}},
    {"恢复的文件应该保存到哪里？",{
        {"使用另一块磁盘","从分区恢复时，请选择另一块物理磁盘上的目录。Kaelo 会拒绝同盘的其他分区和无法核实底层存储位置的虚拟磁盘。"},
        {"确认目标目录","点击「恢复所选文件」，核对路径、剩余空间与文件数。所有副本集中保存到所选目录，遇到同名文件会自动编号。"},
        {"检查恢复结果","在「恢复记录」查看保存情况，打开目录核对文件内容。写入成功不代表文件完整，请谨慎打开来源不明的文件。"}}},
    {"暂停、停止和关闭结果有什么区别？",{
        {"暂停","暂时中断扫描、检测或恢复。准备好后点击「继续」，可以接着处理当前任务。"},
        {"停止","保留已找到的文件、已完成的检测和已保存的副本。可以继续检查未检测项。重新扫描会从头开始。"},
        {"关闭结果","释放当前数据源，清空列表和勾选。开始新扫描也会清空旧结果。操作记录只在本次会话保留，无法用来重新打开旧列表。"}}},
    {"为什么找不到文件，或文件内容不完整？",{
        {"核对扫描来源","确认所选分区或镜像包含丢失的文件。快速扫描没有找到时，可试用深度扫描，再按文件类型筛选。"},
        {"检查预览和副本","原文件分散存放、数据已被覆盖或被 SSD 的 TRIM 清除，都可能造成内容不完整。请核对预览与恢复副本。"},
        {"留意设备状态","如果设备有异响、反复断开或出现大量读取错误，请停止扫描，避免反复读取。"}}}
};

inline void article(Ui& u,float w,float h) {
    const auto& entry=contents[current];
    const auto& topic=topics[current-Source];
    const bool compact=h<490 || w<680;
    const float pad=compact?18.f:28.f, head=compact?56.f:84.f;
    const float row=(h-head-(compact?6:16))/3;
    const string id=entry.id;
    label(u,id+".answer",topic.title,pad,0,w-2*pad,head,compact?18:21,ink,true);
    for(int i=0;i<3;++i) {
        const auto key=id+".part."+to_string(i);
        const float y=head+i*row, top=y+(compact?9:20), x=pad+42;
        box(u,key+".line",pad,y,w-pad*2,1,line);
        badge(u,key+".index",to_string(i+1),pad,top,28);
        label(u,key+".name",topic.parts[i].heading,x,top,w-x-pad,26,compact?15:16,ink,true);
        para(u,key+".text",topic.parts[i].text,x,top+(compact?29:36),w-x-pad,row-(top-y)-(compact?29:36),compact?13:15);
    }
}
} // namespace desktop::manual

namespace desktop {
inline void guide(Ui& u,float w,float vh) {
    pageBody(u,"guide",w,vh,[&](float height){
        const float gap=height<500?10.f:16.f, h=height-2*gap;
        const float nav=std::clamp(std::round(w*.225f),188.f,266.f), body=w-nav-gap;
        u.stack("guide.sidebar").position(0,gap).size(nav,h).content([&]{manual::navigation(u,nav,h);}).build();
        u.stack("guide.reader").position(nav+gap,gap).size(body,h).content([&]{
            panel(u,"guide.paper",0,0,body,h);
            switch(manual::current) {
                case manual::Start: manual::introduction(u,body,h); break;
                case manual::Modes: manual::modes(u,body,h); break;
                case manual::Keys: manual::shortcuts(u,body,h); break;
                case manual::Trim: manual::trimGuide(u,body,h); break;
                default: manual::article(u,body,h); break;
            }
        }).build();
    });
}
}
