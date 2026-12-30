#pragma once
#include "page_layout.hpp"
#include "home.hpp"
#include "trim.hpp"
#include <future>

namespace desktop::settings {
// Keep the system policy out of config.ini. The switch always reflects a
// completed OS query, including after elevation was declined.
struct TrimControl {
    std::optional<bool> enabled;
    bool applying=false;
    std::wstring message;
    std::future<TrimResult> worker;
    std::function<TrimResult()> query=queryTrim;
    std::function<TrimResult(bool)> change=changeTrim;

    bool busy() const { return worker.valid(); }
    void begin(std::optional<bool> desired={}) {
        if(busy()) return;
        message.clear();
        worker=std::async(std::launch::async,[desired,read=query,write=change]{
            return desired ? write(*desired) : read();
        });
        applying=desired.has_value();
    }
    void poll() {
        if(!busy() || worker.wait_for(std::chrono::seconds(0))!=std::future_status::ready) return;
        TrimResult result;
        try { result=worker.get(); }
        catch(...) { result.error=L"无法完成系统操作，请刷新状态后重试。"; }
        enabled=result.enabled;
        message=result.cancelled?L"已取消授权，未更改 TRIM 设置。":result.error;
        const bool failed=applying && !result.cancelled && !message.empty();
        applying=false;
        if(failed && !modalOpen()) alert(message);
    }
};
inline TrimControl trim;
inline bool active=false, saved=false;
inline std::function<std::wstring(bool)> persist=[](bool admin){return savePreferences(admin);};

inline void refresh() {
    if(!modalOpen() && !trim.busy()) trim.begin();
}
inline void update() {
    trim.poll();
    if(session.page!=Settings) { active=false; saved=false; return; }
    if(!active) { active=true; refresh(); }
}

inline void toggle() {
    if(session.busy() || modalOpen() || !trim.enabled || trim.busy()) return;
    const bool target=!*trim.enabled;
    const wstring scope=L"更改将应用于本机所有 NTFS 分区，包括系统盘。\n\n";
    const auto risk=target ?
        L"系统可通知固态硬盘回收已释放的空间，原数据可能无法恢复。如有误删文件，请先完成恢复，再开启 TRIM。":
        L"关闭后，固态硬盘的长期写入性能可能下降。已执行的 TRIM 无法撤销，后续写入仍可能覆盖已删除的文件。";
    confirm(target?L"开启 NTFS TRIM？":L"关闭 NTFS TRIM？",
        scope+risk+(elevated?L"":L"\n\nWindows 将请求管理员授权。"),
        target?"确认开启":"确认关闭",[target]{
            if(!session.busy() && !trim.busy()) trim.begin(target);
        });
}
inline void selectStartup(bool admin) {
    if(modalOpen() || trim.applying) return;
    auto& prefs=launch.preferences;
    if(prefs.startElevated==admin && prefs.error.empty()) return;
    auto save=[admin]{
        auto& pref=launch.preferences;
        const auto error=persist(admin);
        saved=error.empty();
        if(saved) pref={admin,{}};
        else { pref.error=error; alert(error); }
    };
    if(!prefs.error.empty())
        confirm(L"重新保存启动方式？",prefs.error+L"\n\n继续将用所选启动方式重建配置文件。","重新保存",save);
    else save();
}

// Original two-tone symbols for the two launch policies.
inline const string& identity(bool admin) {
    static const string user=R"svg(<svg xmlns='http://www.w3.org/2000/svg' width='64' height='64' viewBox='0 0 64 64'>
        <defs><linearGradient id='u' x1='0' y1='0' x2='.65' y2='1'><stop stop-color='#76C9FF'/><stop offset='1' stop-color='#2457EB'/></linearGradient></defs>
        <circle cx='32' cy='32' r='31' fill='#E1EDFF'/>
        <circle cx='32' cy='23' r='12' fill='url(#u)'/>
        <path d='M11 49C13 40 22 36 32 36S51 40 53 49Q54 54 48 54H16Q10 54 11 49Z' fill='url(#u)'/>
        <path d='M25 20Q27 15 32 15M17 46Q19 42 26 41' stroke='#C3EEFF' stroke-width='2.5' stroke-linecap='round' fill='none'/>
        </svg>)svg";
    static const string shield=R"svg(<svg xmlns='http://www.w3.org/2000/svg' width='64' height='64' viewBox='0 0 64 64'>
        <defs><linearGradient id='s' x1='0' y1='0' x2='.6' y2='1'><stop stop-color='#62E7D9'/><stop offset='1' stop-color='#009E8D'/></linearGradient></defs>
        <circle cx='32' cy='32' r='31' fill='#DCF8F3'/>
        <path d='M32 7L53 15V30Q53 47 32 57Q11 47 11 30V15Z' fill='url(#s)'/>
        <path d='M32 7L53 15V30Q53 47 32 57Z' fill='#077C9D' opacity='.22'/>
        <path d='M22 31L29 38L42 24' stroke='white' stroke-width='5' fill='none' stroke-linecap='round' stroke-linejoin='round'/>
        </svg>)svg";
    return admin?shield:user;
}

inline void startupOptions(Ui& u,float w,float y,float h,float pad) {
    const bool compact=h<174, narrow=w<940;
    const float head=std::clamp(std::round(h*.32f),44.f,65.f);
    panel(u,"settings.start",0,y,w,h);
    const float top=y+head/2;
    sectionHeading(u,"settings.launch","默认启动方式",pad+2,top);
    label(u,"settings.next","下次启动生效",pad+127,top-13,150,26,13,sub);
    const float badgeW=elevated?112.f:96.f;
    label(u,"settings.current","当前权限",w-pad-badgeW-68,top-13,62,26,13,sub);
    badge(u,"settings.token",elevated?"管理员权限":"普通权限",w-pad-badgeW,top-13,badgeW,elevated?green:blue);

    const float gap=compact?12.f:16.f, width=(w-2*pad-gap)/2;
    const float row=h-head-pad, mid=y+head+row/2;
    for(bool admin:{false,true}) {
        const bool on=launch.preferences.startElevated==admin;
        const string id=admin?"settings.admin":"settings.standard";
        const float x=pad+(admin?width+gap:0), inset=compact||narrow?14.f:22.f;
        const float size=compact||narrow?44.f:60.f, left=x+inset+size+(narrow?12.f:18.f);
        hit(u,id,x,y+head,width,row,[admin]{selectStartup(admin);},
            on?"#F3F7FF":white,"#EBF3FF",11,on?"#6092F8":line,on?1.6f:1.f);
        auto activate=u.find(id)->onKeyEvent;
        u.find(id)->onKeyEvent=[activate](const eui::KeyEvent& event){
            using K=eui::InputKey;
            if(event.action!=core::KeyAction::Press || event.modifiers.alt ||
               (event.key!=K::Left && event.key!=K::Right)) return activate(event);
            if(modalOpen() || trim.applying) return false;
            const bool right=event.key==K::Right;
            selectStartup(right);
            if(!modalOpen()) nextFocus=right?"settings.admin":"settings.standard";
            return true;
        };
        selector(u,id,x+width-inset-20,mid-10,on);
        u.svg(id+".art").position(x+inset,mid-size/2).size(size,size).source(identity(admin)).contain().build();
        const float room=x+width-left-inset-28;
        label(u,id+".name",admin?"管理员权限":"普通权限",left,mid-(compact?25:30),room,28,compact?16:17,ink,true);
        const float font=compact||narrow?13.f:14.f;
        const string text=admin?"启动时申请管理员权限，可直接扫描本机分区。":"可直接打开磁盘镜像，扫描本机分区时再申请权限。";
        const string brief=admin?"启动时请求授权，可扫描本机分区":"直接打开镜像，扫描分区时再授权";
        label(u,id+".hint",measure(text,font)<room?text:brief,left,mid+(compact?1:5),room,25,font,sub);
    }
}

inline void trimPanel(Ui& u,float w,float y,float h,float pad) {
    const bool compact=h<200, slim=w<930;
    const float head=std::clamp(std::round(h*.25f),43.f,62.f);
    const float bh=compact?32.f:36.f, barH=compact?38.f:50.f;
    const float top=y+head/2, barY=y+h-pad-barH;
    const float mid=std::round((y+head+barY)/2);
    const bool busy=trim.busy(), known=trim.enabled.has_value(), on=trim.enabled.value_or(false);
    const bool blocked=session.busy() || busy || !known;
    panel(u,"settings.trim",0,y,w,h);
    sectionHeading(u,"settings.trim","磁盘 TRIM",pad+2,top);
    button(u,"settings.refresh","refresh","刷新状态",w-pad-110,top-bh/2,110,bh,refresh,Quiet,busy);
    box(u,"settings.trim.rule",pad,y+head,w-2*pad,1,line);
    const float size=compact?42.f:60.f, x=pad+size+(compact?12.f:20.f);
    u.svg("settings.drive").source(driveArt(false)).position(pad,mid-size/2).size(size,size).contain().build();
    label(u,"settings.policy","NTFS 删除通知",x,mid-(compact?25:30),w-x-235,27,compact?15:17,ink,true);
    label(u,"settings.scope","影响本机所有 NTFS 分区，不影响 ReFS。",x,mid+(compact?1:4),w-x-215,24,compact?13:14,sub);
    const auto state=trim.applying?"正在更改":busy?"检测中":!known?"状态未知":on?"已开启":"已关闭";
    const auto color=busy?sub:!known?amber:on?green:sub;
    if(known) {
        const float sx=w-pad-57;
        label(u,"settings.trim.state",state,sx-85,mid-16,86,32,15,color,true,true);
        auto theme=components::theme::light();
        auto style=components::SwitchStyle(theme);
        style.on=eui::Color(blocked?"#9DCBC8":green);
        style.off=eui::Color("#A4B5CC"); style.knob=eui::Color(white);
        u.stack("settings.switch.slot").position(sx,mid-19).size(61,38).content([&]{
            components::toggleSwitch(u,"settings.switch").size(61,38).trackSize(46,25).checked(on)
                .theme(theme).style(style).onChange([action=guarded(toggle,blocked)](bool){action();}).build();
            focusKey(u,"settings.switch.hit",blocked);
            if(keyboardFocus && u.isFocused("settings.switch.hit"))
                u.rect("settings.switch.ring").size(61,38).color(clear).radius(8).border(2,blue).build();
        }).build();
    } else badge(u,"settings.trim.state",state,w-pad-99,mid-13,99,busy?blue:amber);
    const bool problem=!trim.message.empty();
    const string info=problem?utf8(trim.message):trim.applying?"正在等待系统确认并重新检测，请稍候。":
        session.busy()?"任务进行中，完成后可以更改 TRIM 设置。":
        busy?"正在查询 Windows 的 NTFS 删除通知设置。":
        !known?"未能确认系统状态，请刷新后重试。":
        on?"删除后原数据可能无法恢复。关闭 TRIM 无法找回已释放的数据。":
           "长期关闭可能降低写入性能，仍无法防止新数据覆盖已删除文件。";
    box(u,"settings.note.bg",pad,barY,w-2*pad,barH,problem?"#FFF5E7":"#F4F8FE",9);
    icon(u,"settings.note.icon",problem?"warning":"info",pad+13,barY+barH/2-9,18,problem?amber:blue);
    const float room=w-2*pad-168;
    label(u,"settings.note",fit(info,room,slim?13:14),pad+40,barY,room,barH,slim?13:14,problem?amber:sub);
    button(u,"settings.learn","help","了解 TRIM",w-pad-122,barY+barH/2-16,116,32,[]{manual::show(manual::Trim);},Quiet);
}

inline void page(Ui& u,float width,float vh) {
    const float w=std::min(width,1128.f), height=std::clamp(vh,388.f,684.f);
    const float gap=std::clamp(std::round(height*.025f),10.f,17.f);
    const float pad=height<500 || w<920?13.f:20.f;
    const float file=std::clamp(std::round(height*.16f),64.f,106.f);
    const float first=std::round((height-4*gap-file)*.47f), second=height-4*gap-file-first;
    u.stack("settings.viewport").size(width,std::max(height,vh)).content([&]{
        u.stack("settings").position(std::floor((width-w)/2),std::max(0.f,std::floor((vh-height)/2))).size(w,height).content([&]{
            startupOptions(u,w,gap,first,pad);
            trimPanel(u,w,first+2*gap,second,pad);
            const float y=height-gap-file, mid=y+file/2;
            panel(u,"settings.config",0,y,w,file);
            box(u,"settings.folder.bg",pad,mid-20,40,40,light,10);
            icon(u,"settings.folder","folder",pad+9,mid-11,22);
            const float x=pad+55;
            label(u,"settings.file.title","共享配置文件",x,mid-25,220,26,15,ink,true);
            static const auto path=preferencesPath();
            static bool copied=false;
            label(u,"settings.path",fit(path.u8string(),w-x-pad-270),x,mid+1,w-x-pad-270,24,14,sub);
            button(u,"settings.copy",copied?"check":"copy",copied?"已复制":"复制路径",w-pad-250,mid-18,114,36,
                   []{
                       glfwGetError(nullptr);
                       core::window::setClipboardText(path.u8string());
                       copied=glfwGetError(nullptr)==GLFW_NO_ERROR;
                       if(!copied) alert(L"无法复制配置路径，请稍后重试。");
                   },Soft);
            if(copied) u.rect("settings.copy.timer").size(1,1).color(clear)
                .onTimer(1.6f,[]{copied=false;}).build();
            button(u,"settings.open","external","打开目录",w-pad-124,mid-18,124,36,
                   []{showFolder(path.parent_path());});
        }).build();
    }).build();
}
} // namespace desktop::settings
