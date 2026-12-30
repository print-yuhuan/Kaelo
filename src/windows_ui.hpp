#pragma once
#include "actions.hpp"
#include "launch.hpp"
#include "core/platform/platform.h"
#include <commctrl.h>
#include <dwmapi.h>
#include <windowsx.h>

namespace desktop {
inline GLFWwindowclosefun frameworkClose = nullptr;
inline string resource(int id) {
    auto res = FindResourceW(nullptr, MAKEINTRESOURCEW(id), RT_RCDATA);
    if (!res) return {};
    auto data = static_cast<const char*>(LockResource(LoadResource(nullptr, res)));
    return data ? string(data, SizeofResource(nullptr, res)) : string{};
}
inline fs::path fonts() {
    wchar_t dir[MAX_PATH+1]{};
    GetWindowsDirectoryW(dir, MAX_PATH);
    return fs::path(dir) / L"Fonts";
}
inline void applyCaptionColors(HWND window) {
    HIGHCONTRASTW contrast{sizeof(HIGHCONTRASTW), 0, nullptr};
    const bool custom = SystemParametersInfoW(SPI_GETHIGHCONTRAST, contrast.cbSize, &contrast, 0)
                        && !(contrast.dwFlags & HCF_HIGHCONTRASTON);
    if (custom) {
        constexpr BOOL dark = FALSE;
        DwmSetWindowAttribute(window, DWMWA_USE_IMMERSIVE_DARK_MODE, &dark, sizeof dark);
    }
    // Windows 10 may keep the system accent. Only request dark text on a white caption.
    const COLORREF background = custom ? RGB(255, 255, 255) : DWMWA_COLOR_DEFAULT;
    const HRESULT hr = DwmSetWindowAttribute(window, DWMWA_CAPTION_COLOR, &background, sizeof background);
    const COLORREF text = custom && SUCCEEDED(hr) ? RGB(22, 45, 80) : DWMWA_COLOR_DEFAULT;
    DwmSetWindowAttribute(window, DWMWA_TEXT_COLOR, &text, sizeof text);
}
// GLFW registers a class icon at the system's default large size. Select the
// original small and large ICO frames for the current monitor instead.
struct WindowIcons {
    HICON caption = nullptr, taskbar = nullptr;
    void update(HWND window, UINT dpi) {
        auto load = [&](HICON& owned, int kind, int metric) {
            const int side = GetSystemMetricsForDpi(metric, dpi);
            auto icon = static_cast<HICON>(LoadImageW(GetModuleHandleW(nullptr),
                MAKEINTRESOURCEW(1), IMAGE_ICON, side, side, 0));
            if (!icon) return;
            SendMessageW(window, WM_SETICON, kind, reinterpret_cast<LPARAM>(icon));
            if (owned) DestroyIcon(owned);
            owned = icon;
        };
        load(caption, ICON_SMALL, SM_CXSMICON);
        load(taskbar, ICON_BIG, SM_CXICON);
    }
    ~WindowIcons() {
        if (caption) DestroyIcon(caption);
        if (taskbar) DestroyIcon(taskbar);
    }
};
inline WindowIcons windowIcons;
// EUI draws the entire title strip. Keep WS_CAPTION and WS_THICKFRAME so
// Windows still handles dragging, the system menu, snapping and resizing.
inline bool customFrame=true, maxHover=false, maxPressed=false;
inline bool keyboardFocus=false;
inline bool fontMetricsChanged=false;
inline float dragEnd=146, dragBegin=0, statusX=0;
inline constexpr float captionWidth=42, captionInset=10;
inline LRESULT frameHit(HWND window, LPARAM lp) {
    RECT rc{};
    GetClientRect(window,&rc);
    POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
    ScreenToClient(window,&p);
    const float scale=GetDpiForWindow(window)/96.f;
    if(!IsZoomed(window)) {
        const int edge=int(6*scale+.5f);
        const bool left=p.x<edge, right=p.x>=rc.right-edge;
        if(p.y<edge) return left?HTTOPLEFT:right?HTTOPRIGHT:HTTOP;
        if(p.y>=rc.bottom-edge) return left?HTBOTTOMLEFT:right?HTBOTTOMRIGHT:HTBOTTOM;
        if(left || right) return left?HTLEFT:HTRIGHT;
    }
    const float x=p.x/scale, y=p.y/scale, end=rc.right/scale-captionInset;
    if(y>=70 || (modalOpen() && y>=60)) return HTCLIENT;
    if(x>=end-captionWidth*3 && y>=16 && y<54) {
        if(x>=end-captionWidth*2 && x<end-captionWidth) return HTMAXBUTTON;
        return HTCLIENT;
    }
    if(statusX && x>=statusX && x<statusX+110 && y>=16 && y<54) return HTCLIENT;
    if(x<dragEnd || x>=dragBegin || y<12 || y>=58) return HTCAPTION;
    return HTCLIENT;
}
inline void maximizeWindow() {
    PostMessageW(hwnd,WM_SYSCOMMAND,IsZoomed(hwnd)?SC_RESTORE:SC_MAXIMIZE,0);
}
inline LRESULT CALLBACK captionSettings(HWND window, UINT message, WPARAM wp, LPARAM lp,
                                        UINT_PTR id, DWORD_PTR) {
    if(message==WM_LBUTTONDOWN || message==WM_RBUTTONDOWN) keyboardFocus=false;
    if(message==WM_KEYDOWN || message==WM_SYSKEYDOWN) keyboardFocus=true;
    if(message==WM_FONTCHANGE || message==WM_DPICHANGED) fontMetricsChanged=true;
    if(customFrame) {
        switch(message) {
        case WM_NCCALCSIZE: {
            auto& rc=*reinterpret_cast<RECT*>(lp);
            if(IsZoomed(window)) {
                MONITORINFO mi{sizeof mi};
                if(GetMonitorInfoW(MonitorFromWindow(window,MONITOR_DEFAULTTONEAREST),&mi))
                    IntersectRect(&rc,&rc,&mi.rcWork);
            }
            return 0;
        }
        case WM_GETMINMAXINFO: {
            const auto result=DefSubclassProc(window,message,wp,lp);
            const UINT dpi=GetDpiForWindow(window);
            reinterpret_cast<MINMAXINFO*>(lp)->ptMinTrackSize={MulDiv(820,dpi,96),MulDiv(530,dpi,96)};
            return result;
        }
        case WM_NCHITTEST: return frameHit(window,lp);
        case WM_NCLBUTTONDOWN:
            if(wp==HTMAXBUTTON) {
                maxPressed=true;
                SetCapture(window);
                return 0;
            }
            break;
        case WM_CAPTURECHANGED: maxPressed=false; break;
        case WM_LBUTTONUP:
            if(maxPressed) {
                POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
                ClientToScreen(window,&p);
                ReleaseCapture();
                maxPressed=false;
                if(frameHit(window,MAKELPARAM(p.x,p.y))==HTMAXBUTTON) maximizeWindow();
                return 0;
            }
            break;
        case WM_NCMOUSEMOVE:
            if((wp==HTMAXBUTTON)!=maxHover) {
                maxHover=wp==HTMAXBUTTON;
                TRACKMOUSEEVENT track{sizeof track,TME_LEAVE|TME_NONCLIENT,window,0};
                if(maxHover) TrackMouseEvent(&track);
                app::requestUpdate();
            }
            break;
        case WM_NCMOUSELEAVE:
            if(maxHover) { maxHover=false; app::requestUpdate(); }
            break;
        }
    }
    if (message == WM_NCDESTROY) RemoveWindowSubclass(window, captionSettings, id);
    const auto result = DefSubclassProc(window, message, wp, lp);
    if (message == WM_DPICHANGED) windowIcons.update(window, LOWORD(wp));
    if (message == WM_SETTINGCHANGE || message == WM_THEMECHANGED ||
        message == WM_DWMCOLORIZATIONCOLORCHANGED || message == WM_DWMCOMPOSITIONCHANGED)
        applyCaptionColors(window);
    return result;
}
inline void startup() {
    auto* window = glfwGetCurrentContext();
    mainWindow = window;
    hwnd = glfwGetWin32Window(window);
    applyCaptionColors(hwnd);
    windowIcons.update(hwnd, GetDpiForWindow(hwnd));
    HIGHCONTRASTW hc{sizeof hc};
    customFrame=SystemParametersInfoW(SPI_GETHIGHCONTRAST,sizeof hc,&hc,0) && !(hc.dwFlags&HCF_HIGHCONTRASTON);
    if(!SetWindowSubclass(hwnd,captionSettings,1,0)) customFrame=false;
    if(customFrame) {
        RECT client{};
        GetClientRect(hwnd,&client);
        MARGINS margins{0,0,1,0};
        DwmExtendFrameIntoClientArea(hwnd,&margins);
        SetWindowPos(hwnd,nullptr,0,0,client.right,client.bottom,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED);
    }
    comReady = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
    elevated = administrator();
    session.onComplete=core::platform::requestUiUpdate;
    const auto& args=launch.arguments;
    fs::path preferred;
    if (args.size()==2 && (args[0]==L"--deep" || args[0]==L"--quick")) {
        session.deep = args[0]==L"--deep";
        preferred=args[1];
    } else if (args.size()==1) {
        invokeAction([&]{ session.choose(imageSource(fs::absolute(args[0]))); });
    }
    if(!prompt && !launch.notice.empty()) details(L"启动权限",launch.notice,true);
    else if(!prompt && !launch.preferences.error.empty())
        details(L"无法加载程序配置",launch.preferences.error+L"\n\n本次已使用默认设置。",true);
    glfwSetDropCallback(window, [](GLFWwindow*, int count, const char** paths){
        if (session.busy() || prompt) return;
        invokeAction([&]{
            if (picker.active) {
                if (count==1) picker.navigate(fs::u8path(paths[0]));
                else alert(L"请一次拖入一个文件或文件夹。");
                return;
            }
            if (count != 1) throw ScanError{L"请一次拖入一个镜像文件。"};
            session.choose(imageSource(fs::u8path(paths[0])));
        });
        app::requestUpdate();
    });
    session.refresh(std::move(preferred));
}
inline void bindClose() {
    // GLFW's main loop installs the framework callback after onStart.
    static bool bound=false;
    if (!mainWindow || bound) return;
    bound=true;
    frameworkClose=glfwSetWindowCloseCallback(mainWindow, [](GLFWwindow* win){
        if (frameworkClose) frameworkClose(win);
        if (!glfwWindowShouldClose(win)) return;
        if (!modalOpen() && (!session.busy() || session.job==Job::Drives)) return;
        glfwSetWindowShouldClose(win,GLFW_FALSE);
        if (modalOpen()) dismiss();
        else confirm(L"停止任务并退出？",L"正在进行的任务将停止，扫描结果和记录将清空。已完整写入的文件会保留。","停止并退出",[win]{
            session.requestStop();
            glfwSetWindowShouldClose(win,GLFW_TRUE);
        });
        app::requestUpdate();
    });
}
}
