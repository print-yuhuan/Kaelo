#include "eui_neo.h"
#include "core/render/image_stream.h"
#include "home.hpp"
#include "results.hpp"
#include "history.hpp"
#include "support.hpp"
#include "settings.hpp"
#include "about.hpp"
#include "file_picker.hpp"

namespace desktop {
void captionButtons(Ui& u,float w) {
    if(!customFrame) return;
    const float x=w-captionInset-captionWidth*3;
    const char* names[]={"minimize",hwnd && IsZoomed(hwnd)?"unmaximize":"maximize","close"};
    box(u,"caption.line",x-9,23,1,24,line);
    for(int i=0;i<3;++i) {
        const float start=x+i*captionWidth;
        const string id="caption."+to_string(i);
        hit(u,id,start,16,captionWidth,38,[i]{
            if(i==2) PostMessageW(hwnd,WM_CLOSE,0,0);
            else if(i==1) maximizeWindow();
            else PostMessageW(hwnd,WM_SYSCOMMAND,SC_MINIMIZE,0);
        },i==1&&maxHover?"#E4EDFC":clear,i==2?"#FFDEDE":"#E4EDFC",8);
        icon(u,id+".icon",names[i],start+12,26,18,ink);
    }
}
void navigation(Ui& u,float w,float pad) {
    auto& s=session;
    // Place the antialiased rectangle edges outside the client area so the
    // first visible row is solid white against the native caption.
    box(u,"nav.bg",-2,-2,w+4,bar+2,white);
    box(u,"nav.line",0,bar-1,w,1,line);
    static const auto mark=resource(101);
    u.svg("logo").source(mark).position(pad,15).size(40,40).contain().build();
    label(u,"brand","Kaelo",pad+49,0,100,bar,22,ink,true);
    const char* labels[]={"数据恢复","扫描结果","恢复记录","程序配置","使用帮助","关于程序"};
    const char* marks[]={"home","list","history","mode","help","info"};
    constexpr int pages=int(std::size(labels));
    static_assert(pages==About+1 && pages==std::size(marks));
    const float end=customFrame?w-158:w-pad;
    const bool showStatus=end-pad>=880;
    const float right=end-110;
    const float bound=showStatus?right-10:end;
    const float space=bound-pad;
    const float inset=std::clamp(space-pages*112.f,126.f,std::clamp(w*.151f+8,126.f,202.f));
    float x=pad+inset;
    const float stride=std::min((bound-x)/pages,135.f);
    const bool compact=stride<108;
    const bool icons=stride>=94;
    dragEnd=x;
    dragBegin=x+pages*stride;
    statusX=showStatus?right:0;
    if(inset>151) box(u,"nav.divider",pad+126,23,1,24,line);
    for(int i=0;i<pages;++i) {
        const auto key="nav."+to_string(i);
        const float width=stride-(compact?3:10);
        const bool on=s.page==i;
        const string name=labels[i];
        const auto color=on?blue:sub;
        const float font=compact?14.f:15.f;
        const float offset=icons?(compact?24.f:27.f):0;
        const float start=x+std::round((width-measure(name,font,on)-offset)*.5f);
        hit(u,key,x,14,width,42,[i]{session.go(Page(i));},on?light:clear,"#F2F6FD",9);
        auto* tab=u.find(key);
        tab->onKeyEvent=[i,pages,activate=tab->onKeyEvent](const eui::KeyEvent& k){
            using K=eui::InputKey;
            if(!modalOpen() && k.action==core::KeyAction::Press && !k.modifiers.alt && (k.key==K::Left || k.key==K::Right)) {
                const int target=(i+(k.key==K::Left?pages-1:1))%pages;
                session.go(Page(target));
                nextFocus="nav."+to_string(target);
                return true;
            }
            return activate(k);
        };
        if(icons) icon(u,key+".icon",marks[i],start,compact?26:25,compact?18:20,color);
        label(u,key+".name",name,start+offset,14,width-offset,42,font,color,on);
        if(i==Results && s.unseenScan)
            box(u,"nav.pending",x+width-10,14,8,8,s.result.problem.empty()?green:amber,4);
        if(on) box(u,"nav.underline",std::round(x+(width-28)/2),bar-3,28,3,blue,2);
        x+=stride;
    }
    const bool working=s.busy()&&s.job!=Job::Drives;
    captionButtons(u,w);
    if(!showStatus) return;
    if(working) {
        const auto text=s.stop?"停止中":s.pause?"已暂停":s.job==Job::Export?"恢复中":
            s.job==Job::Scan?"扫描中":s.job==Job::Assess?"检测中":"预览中";
        button(u,"running",s.pause?"pause":s.job==Job::Export?"save":s.job==Job::Preview?"eye":"scan",text,
               right,17,110,36,[]{session.go(Results);},Soft);
    } else if(s.unseenScan) {
        button(u,"scan.ready","list","查看结果",right,17,110,36,[]{session.go(Results);},Soft);
    } else {
        box(u,"state.bg",right,19,110,32,"#E0F7F1",16);
        icon(u,"state.icon","shield",right+13,26,18,green);
        label(u,"state.title","只读扫描",right+38,19,70,32,13,green);
    }
}

void footer(Ui& u,float w,float h,float pad) {
    auto& s=session;
    const float y=h-foot, end=w-pad;
    const float actions=y+(foot-42)/2;
    box(u,"footer",0,y,w,foot,white);
    box(u,"footer.line",0,y,w,1,line);
    auto tip=[&](const string& msg,float right,const char* color=sub) {
        const bool selecting=s.page==Results&&!s.busy()&&!s.result.files.empty();
        const bool keys=!s.busy() && s.page==Help;
        icon(u,"tip.icon",selecting?"selection":keys?"keyboard":color==amber?"info":"shield",
             pad,y+(foot-20)/2,20,color==amber?amber:(selecting||keys)?blue:color==sub?green:color);
        auto width=right-pad-40;
        label(u,"tip.text",fit(msg,width),pad+29,y,width,foot,14,color);
    };
    if(s.busy() && s.job!=Job::Drives) {
        const bool background=s.page!=Results;
        if(s.job==Job::Preview) {
            if(background && s.preview) {
                tip("正在读取预览内容。",end-160);
                button(u,"back.task","eye","返回预览",end-140,actions,140,42,[]{session.go(Results);},Plain);
            } else tip(s.preview?"正在读取预览内容，可切换文件或按 Esc 返回。":"正在结束预览读取…",end);
            return;
        }
        const bool indexing=s.job==Job::Scan && s.phase==ScanPhase::Index;
        if(s.job==Job::Assess || background) {
            const auto total=s.total.load(),count=s.done.load();
            const auto action=s.stop?"正在停止":indexing?"正在整理结果":s.pause?"已暂停":
                s.job==Job::Assess?"可恢复性检测":s.job==Job::Export?"文件恢复":s.deep?"深度扫描":"快速扫描";
            const auto status=s.job==Job::Assess?to_string(count)+" / "+to_string(total)+" 项":
                total?to_string(int(100.*count/total))+"%":"准备中";
            const float room=end-pad-282-(background?144.f:0.f);
            icon(u,"check.progress.icon","scan",pad,y+22,20,blue);
            label(u,"check.progress",action+string("    ")+status,pad+28,y+6,room,29,14,ink,true);
            meter(u,"check.meter",pad+28,y+42,room,6,total?float(count)/total:0.f,s.pause?amber:blue);
            if(background) button(u,"back.task","back","返回任务",end-364,actions,132,42,[]{session.go(Results);},Soft);
        } else tip(s.stop?"正在安全停止…":s.job==Job::Scan?"停止后可以查看已找到的文件。":"停止后会保留已写完的文件。",end-242);
        button(u,"pause",s.pause?"play":"pause",s.pause?"继续":"暂停",end-220,actions,100,42,[]{session.togglePause();},Plain,s.stop||indexing);
        button(u,"stop","stop","停止",end-108,actions,108,42,[]{session.requestStop();},StopTone,s.stop||indexing);
    } else if(s.page==Home) {
        const bool live=s.chosen && s.chosen->volume;
        const bool enabled=bool(s.chosen)&&!s.busy();
        const auto selected=s.chosen?"已选   "+homePage::sourceLabel(*s.chosen,242-measure("已选   ",14)):"请选择数据源";
        const float tw=std::min(242.f,std::ceil(measure(selected,14))+5);
        const float x=end-180-tw;
        tip(!s.chosen?"请连接设备或打开磁盘镜像。":live?"为避免覆盖原数据，请将文件恢复到另一块磁盘。":"仅读取镜像，恢复时自动保留同名文件。",x);
        label(u,"selected",selected,x,y,tw,foot,14,ink);
        button(u,"start","scan","开始扫描",end-156,actions-1,156,44,startScan,Primary,!enabled);
    } else if(s.page==Results && !s.result.files.empty()) {
        auto& r=s.result;
        const bool check=r.selected && !s.busy();
        const auto risk=r.selectedRisk?"    ·    "+to_string(r.selectedRisk)+" 项有风险":"";
        tip(r.selected?"已选 "+to_string(r.selected)+" 项    ·    "+bytes(r.checkedBytes)+risk:
            "已检测 "+to_string(r.assessed)+" / "+to_string(r.files.size())+" 项    ·    暂未勾选文件",
            end-(check?440:310),r.selectedRisk?amber:r.selected?ink:sub);
        if(check) button(u,"assess.selected","scan",r.selectedUnchecked?"检测已选":"复检已选",end-426,actions,118,42,[]{
            if(session.preview) closePreview();
            session.check(true,session.result.selectedUnchecked!=0);
        },Soft);
        button(u,"clear","close","清空选择",end-296,actions,120,42,[]{
            session.result.clearMarks();
        },Plain,!r.selected);
        button(u,"restore","save","恢复所选文件",end-162,actions,162,42,restore,Primary,!r.selected);
    } else if(s.page==Settings) {
        const auto& pref=launch.preferences;
        const auto msg=!pref.error.empty()?"启动配置未保存，请检查共享目录的访问权限。":
            settings::saved?"已保存启动方式，下次启动时生效。":"启动方式自动保存，系统 TRIM 需确认后更改。";
        tip(msg,end-180,!pref.error.empty()?amber:settings::saved?green:sub);
        button(u,"return","back","返回数据恢复",end-158,actions,158,42,[]{session.go(Home);},Plain);
    } else {
        const bool onAbout=s.page==About;
        const auto target=s.page==Help?s.helpReturn:Home;
        const char* back=target==Results?"返回扫描结果":target==History?"返回恢复记录":
            target==Settings?"返回程序配置":target==About?"返回关于程序":"返回数据恢复";
        tip(s.page==History?"仅显示本次会话的操作，关闭后清空记录。":
            s.page==Help?"按 Tab 移动焦点，按 Enter 激活控件。":
            onAbout?"请将文件恢复到另一块磁盘，避免覆盖原始数据。":
            "扫描期间请尽量停止向源盘写入数据。",end-(onAbout?302:176));
        if(onAbout) button(u,"about.guide","help","使用帮助",end-294,actions,124,42,[]{session.go(Help);},Plain);
        button(u,"return","back",back,end-158,actions,158,42,[target]{session.go(target);},Plain);
    }
}

void draw(Ui& u,const eui::Screen& screen) {
    bindClose();
    auto& s=session;
    const bool previewReady=s.job==Job::Preview;
    s.poll();
    // Never keep measured filenames or snippets across views or sources.
    static Page lastPage=Home;
    static size_t lastPreview=0,lastLayer=0,lastFiles=0;
    const auto revision=s.preview?s.previewRevision:0;
    if(fontMetricsChanged) viewer::view.reader.advances.clear();
    if(fontMetricsChanged || lastPage!=s.page || lastPreview!=revision ||
       lastLayer!=layerId || lastFiles!=s.result.files.size()) {
        resetWidths();
        lastPage=s.page;
        lastPreview=revision;
        lastFiles=s.result.files.size();
        lastLayer=layerId;
        fontMetricsChanged=false;
    }
    settings::update();
    if(previewReady && !s.busy()) updateImage();
    if(!s.preview || s.job==Job::Preview) imageStream.reset();
    if(previewReady || !s.preview || s.page!=Results || s.busy() || s.contents.kind!=PreviewKind::Audio)
        viewer::player.stop();
    if(!s.preview && viewer::view.revision) viewer::view={};
    // Keep the current preview's neighbours stable while its check mark
    // changes. Reconcile the selected-only view once back in the table.
    auto& r=s.result;
    if(!s.preview && !s.busy() && r.selectionDirty) {
        const auto pos=r.scrollY;
        const auto focus=r.revealRow;
        r.filter();
        r.scrollY=pos;
        if(focus && s.page==Results && !r.visible.empty()) focusResult(std::min(*focus,r.visible.size()-1));
    }
    if(picker.loading) picker.poll();
    if(!s.notice.empty() && !modalOpen()) {
        auto msg=std::move(s.notice);
        s.notice.clear();
        alert(msg);
    }
    const float w=screen.width,h=screen.height;
    const float pad=std::max(w<980?18.f:26.f,(w-1320)/2);
    auto bg=u.rect("background").size(w,h).color(pale);
    // Session completion wakes EUI directly. Only refresh live progress,
    // never spin the whole layout waiting for a paused job or file preview.
    if(settings::trim.busy() || ((s.busy() || picker.loading) && !s.onComplete)) bg.onTimer(.05f,[]{});
    // Directory completion also posts an event. Keep a slower cancellation
    // check for a superseded synchronous read blocked by a network redirector.
    else if(picker.loading) bg.onTimer(.2f,[]{});
    else if((s.job==Job::Scan || s.job==Job::Export || s.job==Job::Assess) && !s.pause && !s.stop)
        bg.onTimer(s.total?.12f:.06f,[]{});
    bg.build();
    u.stack("workspace").size(w,h).content([&]{
        navigation(u,w,pad);
        const float height=std::max(250.f,h-bar-foot);
        const auto id="body."+to_string(s.page);
        components::scrollView(u,id).size(w-2*pad+14,height).position(pad,bar).theme(components::theme::light())
            .offset(s.scroll).scrollbarWidth(6).scrollbarGap(8).reserveScrollbar().step(56)
            .onChange([](float pos){session.scroll=pos;})
            .content([](Ui& ui,float width,float vh){
                switch(session.page) {
                    case Home: home(ui,width,vh); break;
                    case Results: results(ui,width,vh); break;
                    case History: historyPage(ui,width,vh); break;
                    case Settings: settings::page(ui,width,vh); break;
                    case Help: guide(ui,width,vh); break;
                    case About: about(ui,width,vh); break;
                }
            }).build();
        footer(u,w,h,pad);
    }).build();
    if(modalOpen() || settings::trim.applying) u.find("workspace")->disabled=true;
    if(modalOpen()) {
        if(prompt) messageDialog(u,w,h);
        else pickerDialog(u,w,h);
    }
    if(!nextFocus.empty()) {
        u.requestFocus(controlTarget(u,nextFocus));
        nextFocus.clear();
    }
}
void handleKey(const eui::KeyEvent& key) {
    using K=eui::InputKey;
    if(key.action!=core::KeyAction::Press || settings::trim.applying) return;
    const auto k=key.key;
    const bool ctrl=key.modifiers.control;
    invokeAction([&]{
        if(modalOpen()) {
            if(k==K::Escape) {dismiss();return;}
            if(prompt) {
                auto& d=*prompt;
                const float step=std::max(d.viewport-25,25.f);
                if(k==K::PageDown) d.offset+=step;
                if(k==K::PageUp) d.offset-=step;
                if(k==K::Home) d.offset=0;
                if(k==K::End) d.offset=d.contentHeight;
                return;
            }
            if(k==K::F5) picker.submit();
            if(key.modifiers.alt && k==K::Up) picker.up();
            if(key.modifiers.alt && k==K::Left) picker.previous();
            if(!key.modifiers.alt && (k==K::Up || k==K::Down)) picker.move(k==K::Up?-1:1);
            if(ctrl && k==K::L) nextFocus="picker.address.hit";
            if(ctrl && k==K::F) nextFocus="picker.search.hit";
            return;
        }
        auto& s=session;
        if(k==K::F1) {
            if(s.page==Settings) manual::show(manual::Trim);
            else if(s.page==Results) manual::show(s.busy() && s.job!=Job::Preview?manual::Tasks:manual::Preview);
            else if(s.page==History) manual::show(manual::Save);
            else manual::show(manual::Start);
            return;
        }
        if(s.page==History) {
            if(ctrl && k==K::F) {historyView::findHistory();return;}
            if(k==K::Escape && historyView::selection.searching) {historyView::closeSearch();return;}
        }
        if(s.busy() && s.job!=Job::Preview) return;
        if(s.page==Results && s.preview) {
            if(k==K::Escape) {closePreview();return;}
            if(k==K::Left) {stepPreview(-1);return;}
            if(k==K::Right) {stepPreview(1);return;}
            if(s.busy()) return;
            if(k==K::PageUp) viewer::turnPage(-1);
            if(k==K::PageDown) viewer::turnPage(1);
            if(ctrl && k==K::F && !s.contents.text.empty() && !viewer::view.raw)
                nextFocus="preview.search.hit";
            if(ctrl && !viewer::view.raw && imageStream) {
                if(k==K::Digit0 || k==K::Numpad0) viewer::view.reset();
                if(k==K::Equal || k==K::NumpadAdd) viewer::view.scale(1.25f);
                if(k==K::Minus || k==K::NumpadSubtract) viewer::view.scale(.8f);
            }
        } else if(ctrl && k==K::F && s.page==Results && !s.result.files.empty())
            nextFocus="search.hit";
        if(k==K::F5 && s.page==Home) s.refresh();
        if(k==K::F5 && s.page==Settings) settings::refresh();
        if(ctrl && k==K::O) openImage();
    });
}
} // namespace desktop

namespace app {
const DslAppConfig& dslAppConfig() {
    static const auto config=[]{
        const float scale=GetDpiForSystem()/96.f;
        RECT area{};
        SystemParametersInfoW(SPI_GETWORKAREA,0,&area,0);
        int w=std::clamp(int(area.right-area.left)-40,int(820*scale),int(1180*scale));
        int h=std::clamp(int(area.bottom-area.top)-62,int(530*scale),int(788*scale));
        auto font=desktop::fonts()/L"msyh.ttc";
        if(!std::filesystem::exists(font)) font=desktop::fonts()/L"simhei.ttf";
        return DslAppConfig{}.title("Kaelo  ·  数据恢复").iconPath("").windowSize(w,h).centerWindow()
            .minWindowSize(int(820*scale),int(530*scale)).highDpi().fonts(font.u8string(),font.u8string())
            .clearColor(eui::Color(desktop::pale)).showDebugOverlay(false).showDebugStatsInTitle(false)
            .onStart(desktop::startup).onShutdown([]{
                desktop::viewer::player.stop();
                desktop::browser.shutdown();
                desktop::session.shutdown();
                if(desktop::comReady) CoUninitialize();
            }).onKeyEvent(desktop::handleKey);
    }();
    return config;
}
void compose(eui::Ui& u,const eui::Screen& screen) {
    desktop::draw(u,screen);
}
}
