#pragma once
#include "controls.hpp"

namespace desktop {
namespace aboutPage {

// Show the Windows release rather than the compatibility version from GetVersionEx.
inline string systemLabel() {
    using ReadVersion=LONG (WINAPI*)(OSVERSIONINFOW*);
    auto module=GetModuleHandleW(L"ntdll.dll");
    auto read=module?reinterpret_cast<ReadVersion>(GetProcAddress(module,"RtlGetVersion")):nullptr;
    OSVERSIONINFOEXW os{};
    os.dwOSVersionInfoSize=sizeof(os);
    string name="Windows";
    if(read && read(reinterpret_cast<OSVERSIONINFOW*>(&os))==0) {
        if(os.wProductType!=VER_NT_WORKSTATION) name+=" Server";
        else if(os.dwMajorVersion==10) name+=os.dwBuildNumber>=22000?" 11":" 10";
    }
    SYSTEM_INFO info{};
    GetNativeSystemInfo(&info);
    return name+(info.wProcessorArchitecture==PROCESSOR_ARCHITECTURE_ARM64?" ARM64":" x64");
}

struct Environment {
    string os;
    UINT dpi;
    string scale() const {
        return to_string(MulDiv(int(dpi),100,96))+"%   ·   "+to_string(dpi)+" DPI";
    }
    string description() const {
        return "Kaelo " KAELO_VERSION " (Windows x64)\r\n"+os+"\r\nC++17 · EUI-NEO\r\n"
               "图形要求  OpenGL 3.3\r\n界面缩放  "+scale();
    }
};

inline Environment environment() {
    static const string os=systemLabel();
    // A window can be moved to another display without restarting the app.
    const UINT dpi=hwnd?GetDpiForWindow(hwnd):96;
    return {os,dpi?dpi:96};
}

inline void identity(Ui& u,float w,float top,float height,const Environment& env) {
    static const auto mark=resource(101);
    static bool copied=false;
    const bool compact=height<110;
    const float center=top+height/2, size=compact?54.f:72.f;
    const float inset=compact?18.f:24.f, left=inset+size+(compact?16:20);
    const float tags=compact?left+87:left, tagY=center+(compact?-29:21);
    panel(u,"about.app",0,top,w,height);
    u.svg("about.logo").source(mark).position(inset,center-size/2).size(size,size).contain().build();
    label(u,"about.brand","Kaelo",left,center-(compact?34:51),84,36,compact?23:25,ink,true);
    label(u,"about.summary","从本机分区或磁盘镜像中恢复丢失的文件。",left,center+(compact?3:-15),
          w-left-188,28,14,sub);
    badge(u,"about.version",KAELO_VERSION,tags,tagY,76);
    box(u,"about.target.bg",tags+84,tagY,112,26,"#F0F4F9",7);
    label(u,"about.target","Windows x64",tags+84,tagY,112,26,13,sub,false,true);
    button(u,"about.copy",copied?"check":"copy",copied?"已复制版本信息":"复制版本信息",
           w-inset-158,center-20,158,40,[env]{
        // The GLFW backend reports clipboard contention via its per-thread error.
        glfwGetError(nullptr);
        core::window::setClipboardText(env.description());
        copied=glfwGetError(nullptr)==GLFW_NO_ERROR;
        if(!copied) alert(L"无法复制版本信息，请稍后重试。");
    });
    if(copied) u.rect("about.copy.timer").size(1,1).color(clear)
        .onTimer(1.6f,[]{copied=false;}).build();
}

// Small two-tone symbols stay aligned at both row heights.
enum Symbol { Scan, Preview, Restore, Access, HistoryLog, License };
inline void spot(Ui& u,const string& id,Symbol symbol,float x,float mid,float size) {
    static const auto pictures=[]{
        const string start=R"svg(<svg xmlns="http://www.w3.org/2000/svg" width="32" height="32">
<defs>
  <linearGradient id="blue" x1="20%" y1="0%" x2="70%" y2="100%"><stop stop-color="#61B8FF"/><stop offset="1" stop-color="#2256ED"/></linearGradient>
  <linearGradient id="teal" x1="20%" y1="0%" x2="70%" y2="100%"><stop stop-color="#28D5C4"/><stop offset="1" stop-color="#00938D"/></linearGradient>
  <linearGradient id="violet" x1="20%" y1="0%" x2="70%" y2="100%"><stop stop-color="#A894FF"/><stop offset="1" stop-color="#5940E9"/></linearGradient>
</defs><g stroke-linejoin="round" stroke-linecap="round">)svg";
        const string end="</g></svg>";
        return std::array<string,6>{
            start+R"svg(<path fill="url(#blue)" d="M3 19L6 8Q7 5 10 5H22Q25 5 26 8L29 19V23H3Z"/>
<rect x="3" y="17" width="26" height="10" rx="3" fill="#2655D3"/>
<path d="M8 22h7" stroke="white" stroke-width="2.2"/><circle cx="24" cy="22" r="1.6" fill="#60FFDA"/>
<path d="M2 13H30" stroke="#56F4E0" stroke-width="2.6"/>)svg"+end,
            start+R"svg(<rect x="2" y="4" width="24" height="21" rx="4" fill="url(#teal)"/>
<circle cx="9" cy="10" r="2.3" fill="white"/><path d="M5 21l6-6 3 3 6-7 4 5v5Z" fill="#DBFFF9"/>
<path d="M25 24l4 5" stroke="#204BC5" stroke-width="3.6"/>
<circle cx="21" cy="20" r="6" fill="#EFF7FF" stroke="#326CF8" stroke-width="3"/>)svg"+end,
            start+R"svg(<path d="M2 10Q2 6 6 6H13L16 9H26Q30 9 30 13V21H2Z" fill="#6648D6"/>
<rect x="5" y="11" width="22" height="8" rx="2" fill="white"/>
<rect x="2" y="13" width="28" height="15" rx="3" fill="url(#violet)"/>
<path d="M21 23Q21 18 15 18H11M14 15l-3 3 3 3" fill="none" stroke="white" stroke-width="2.2"/>)svg"+end,
            start+R"svg(<path d="M16 2L28 7V14Q28 24 16 30Q4 24 4 14V7Z" fill="url(#blue)"/>
<path d="M16 2L28 7V14Q28 24 16 30Z" fill="#214BDD" opacity=".38"/>
<path d="M10 16l4 4 8-9" fill="none" stroke="white" stroke-width="2.8"/>)svg"+end,
            start+R"svg(<circle cx="17" cy="16" r="13" fill="url(#teal)"/>
<circle cx="17" cy="16" r="10" fill="#F5FFFD"/><path d="M17 10v6l5 3" fill="none" stroke="#009E98" stroke-width="2.5"/>
<path d="M2 5v9l8-2Z" fill="#078D8F"/>)svg"+end,
            start+R"svg(<path d="M5 6Q5 3 8 3H19L26 10V26Q26 29 23 29H8Q5 29 5 26Z" fill="url(#violet)"/>
<path d="M19 3V10H26" fill="#E8DEFF"/><path d="M10 12h5m-5 5h10m-10 5h5" stroke="white" stroke-width="2"/>
<circle cx="24" cy="24" r="6.5" fill="#06AD9D" stroke="white" stroke-width="1.5"/>
<path d="M21 24l2 2 4-4" fill="none" stroke="white" stroke-width="1.8"/>)svg"+end
        };
    }();
    const char* fills[] = {light,"#E2F8F4","#F0EDFF"};
    box(u,id+".tile",x,mid-size/2,size,size,fills[symbol%3],10);
    u.svg(id+".icon").source(pictures[symbol]).position(x+6,mid-size/2+6).size(size-12,size-12).contain().build();
}

inline void heading(Ui& u,const string& id,const string& name,float x,float center) {
    box(u,id+".accent",x,center-8,3,16,blue,1.5f);
    label(u,id+".title",name,x+12,center-16,156,32,16,ink,true);
}

inline void columns(Ui& u,float w,float y,float height,float gap) {
    const bool narrow=w<950, dense=height<240;
    const float cw=std::floor((w-gap)/2), right=w-cw;
    const float pad=narrow?14.f:20.f, size=dense?34.f:40.f;
    const float head=dense?34.f:50.f, rowH=(height-head-(dense?4:10))/3;
    const float actionW=narrow?94.f:108.f, actionX=w-pad-actionW;
    const float buttonH=dense?32.f:36.f;
    panel(u,"about.features",0,y,cw,height);
    panel(u,"about.info",right,y,cw,height);
    heading(u,"about.features","主要功能",pad,y+head/2+(dense?2:4));
    heading(u,"about.info","程序信息",right+pad,y+head/2+(dense?2:4));

    auto row=[&](Symbol symbol,const string& id,const string& name,const string& value) {
        const int index=symbol%3;
        const bool info=symbol>=Access;
        const float x=(info?right:0)+pad, top=y+head+index*rowH;
        const float mid=std::round(top+rowH/2), left=x+size+(narrow?10:14);
        const float available=(info?actionX-10:cw-pad)-left;
        if(index) box(u,id+".rule",x,std::round(top),cw-2*pad,1,"#E6EDF7");
        spot(u,id,symbol,x,mid,size);
        label(u,id+".label",name,left,mid-(dense?22:27),available,24,dense?14:15,ink,true);
        label(u,id+".value",value,left,mid+(dense?0:3),available,23,narrow||dense?13:14,sub);
        return mid;
    };
    row(Scan,"about.scan","只读扫描","快速查找误删文件，或按文件特征深度扫描。");
    row(Preview,"about.preview","文件预览","查看图片、文本或文件头，确认要恢复的内容。");
    row(Restore,"about.restore","保存副本","将文件另存到其他磁盘，同名文件自动编号。");

    auto rights=row(Access,"about.rights","当前权限",
        elevated?"可读取本机分区和磁盘镜像":narrow?"可读镜像，分区需管理员权限":"可读取磁盘镜像，扫描分区需管理员权限");
    badge(u,"about.privilege",elevated?"管理员权限":"普通权限",actionX,rights-13,actionW,elevated?green:blue);
    auto records=row(HistoryLog,"about.history","恢复记录",
        (narrow?"本次 ":"本次会话共 ")+to_string(session.history.size())+" 条，退出后清空");
    button(u,"about.records","list","查看记录",actionX,records-buttonH/2,actionW,buttonH,[]{session.go(History);});
    auto license=row(License,"about.legal","开源许可",narrow?"第三方组件的许可条款":"第三方组件的版权声明与许可条款");
    button(u,"licenses","file","查看许可",actionX,license-buttonH/2,actionW,buttonH,[]{
        static const auto notices=wide(resource(103));
        details(L"开源许可",notices);
    });
}

inline void runtime(Ui& u,float w,float y,float height,const Environment& env) {
    const bool compact=height<100;
    const float pad=w<950?14.f:20.f, gap=10;
    const float top=compact?y+8:y+std::round(height*.38f);
    const float h=y+height-top-(compact?8:std::round(height*.13f));
    const float step=(w-2*pad+gap)/4;
    panel(u,"about.runtime",0,y,w,height);
    if(!compact) heading(u,"about.runtime","运行环境",pad,(y+top)/2+1);
    auto field=[&](int i,const string& id,const string& name,const string& value) {
        const float x=std::round(pad+i*step), width=std::round(pad+(i+1)*step)-gap-x;
        if(compact) {
            if(i) box(u,id+".divider",x-gap/2,top+8,1,h-16,line);
        } else u.rect(id+".bg").position(x,top).size(width,h).color("#F5F8FD").border(1,"#E2EBF8").radius(8).build();
        const float mid=top+h/2;
        label(u,id+".label",name,x+13,mid-24,width-22,22,13,sub);
        label(u,id+".value",value,x+13,mid-1,width-22,25,14,ink);
    };
    field(0,"about.os","操作系统",env.os);
    field(1,"about.framework","语言与框架","C++17  ·  EUI-NEO");
    field(2,"about.graphics","图形要求","OpenGL 3.3");
    field(3,"about.scale","界面缩放",env.scale());
}
} // namespace aboutPage

inline void about(Ui& u,float width,float vh) {
    const float w=std::min(width,1128.f), height=std::clamp(vh,388.f,726.f);
    const float gap=std::clamp(std::round(height/40),10.f,18.f);
    const float hero=std::clamp(std::round(height*.205f),88.f,140.f);
    const float envHeight=std::round(height*.205f), middle=height-hero-envHeight-4*gap;
    const auto env=aboutPage::environment();
    // The scroll view lays out its direct children in a column. Use a stack
    // as the positioning area for the capped page on maximized windows.
    u.stack("about.viewport").size(width,std::max(vh,height)).content([&]{
        const float x=std::floor((width-w)/2), y=std::max(0.f,std::floor((vh-height)/2));
        u.stack("about").position(x,y).size(w,height).content([&]{
            aboutPage::identity(u,w,gap,hero,env);
            aboutPage::columns(u,w,hero+2*gap,middle,gap);
            aboutPage::runtime(u,w,height-gap-envHeight,envHeight,env);
        }).build();
    }).build();
}
} // namespace desktop
