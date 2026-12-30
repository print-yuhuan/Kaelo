#pragma once
#include "session.hpp"
#include "browser_model.hpp"
#include <shellapi.h>
#define GLFW_INCLUDE_NONE
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

namespace desktop {
using namespace kaelo;
using Action = std::function<void()>;
inline Session session;
inline bool elevated = false, comReady = false;
inline HWND hwnd = nullptr;
inline GLFWwindow* mainWindow = nullptr;

struct RestoreSummary {
    size_t count=0, hidden=0;
    u64 size=0;
    std::array<size_t,ResultsModel::TypeCount> types{};

    void add(const ResultsModel& r,size_t i) {
        ++count;
        size+=r.files[i].size;
        if(i<r.matches.size() && !r.matches[i]) ++hidden;
        ++types[i<r.types.size()?r.types[i]:ResultsModel::classify(r.files[i].name)];
    }
};

// Include filtered-out selections. Changing scope only changes the current
// export, never the marks or the result list behind the two modal layers.
struct RestorePlan {
    RestoreSummary all, withoutRisk;
    size_t unchecked=0, suspect=0, zero=0, errors=0;
    bool skipRisk=false, repeated=false;
    size_t risks() const { return all.count-withoutRisk.count; }
    const RestoreSummary& planned() const { return skipRisk?withoutRisk:all; }
};

struct Prompt {
    string heading, body, affirmative;
    Action accept;
    bool warning = false;
    fs::path destination;
    float offset = 0, measuredWidth = 0, contentHeight = 0, viewport = 0;
    RestorePlan plan;
};
inline std::optional<Prompt> prompt;
inline string nextFocus;
inline size_t layerId = 0;
inline void changeLayer(string focus) {
    ++layerId;
    nextFocus = std::move(focus);
}
inline void details(const wstring& title, const wstring& body, bool warning=false) {
    prompt = Prompt{utf8(title), utf8(body), "知道了", {}, warning};
    changeLayer("dialog.ok");
}
inline void alert(const wstring& msg) { details(L"操作未完成", msg, true); }
inline void confirm(const wstring& title, const wstring& msg, const string& label, Action accept) {
    prompt = Prompt{utf8(title), utf8(msg), label, std::move(accept), true};
    changeLayer("dialog.cancel");
}
inline void invokeAction(const Action& fn) {
    try { fn(); }
    catch (const ScanError& e) { alert(e.message); }
    catch (const std::exception& e) { alert(wide(e.what())); }
}

inline BrowserModel browser;
inline fs::path lastImageDir, lastOutputDir;
struct Picker {
    bool active=false, folder=false, loading=false, all=false;
    BrowseListing listing;
    std::vector<BrowsePlace> places;
    std::vector<fs::path> trail;
    std::vector<size_t> rows;
    fs::path target, pending;
    string address, search, error;
    float scroll=0, sideScroll=0;
    size_t revision=0;
    std::optional<size_t> cursor;
    bool backtracking=false, reveal=false;
    string itemId(size_t i) const { return "item."+to_string(revision)+"."+to_string(i); }
    bool dirty() const { return address != listing.dir.u8string(); }
    bool sourceDrive(const fs::path& path) const {
        const auto& src=session.result.source;
        return folder && src.volume && lower(src.path.root_name().wstring())==lower(path.root_name().wstring());
    }
    void filter() {
        rows.clear();
        cursor.reset();
        const auto term=lower(wide(search));
        wstring leaf;
        bool found=false;
        for(size_t i=0;i<listing.entries.size();++i) {
            const auto& item=listing.entries[i];
            if(!all && !item.directory && !item.image) continue;
            if(!term.empty()) {
                const auto& path=item.path.native();
                leaf.assign(path,path.find_last_of(L"/\\")+1);
                for(auto& ch:leaf) ch=wchar_t(std::towlower(ch));
                if(leaf.find(term)==wstring::npos) continue;
            }
            if(item.path==target) { found=true; cursor=rows.size(); }
            rows.push_back(i);
        }
        if(!folder && !found) target.clear();
        scroll=0;
        reveal=found;
        ++revision;
    }
    void move(int direction) {
        if(loading || dirty() || !error.empty() || rows.empty()) return;
        if(!cursor) cursor=0;
        else if(direction<0 && *cursor) --*cursor;
        else if(direction>0 && *cursor+1<rows.size()) ++*cursor;
        const size_t i=rows[*cursor];
        const auto& entry=listing.entries[i];
        if(!folder) target=entry.directory?fs::path{}:entry.path;
        reveal=true;
        nextFocus=itemId(i);
    }
    void navigate(const fs::path& path, bool back=false) {
        pending=path;
        cursor.reset();
        backtracking=back;
        browser.request(pending,folder,session.onComplete);
        loading=true;
        error.clear();
        address=pending.u8string();
    }
    void poll() {
        BrowseListing incoming;
        if(!loading || !browser.poll(incoming)) return;
        loading=false;
        if(!incoming.error.empty()) {
            error=utf8(incoming.error);
            return;
        }
        if(backtracking && !trail.empty()) trail.pop_back();
        else if(!listing.dir.empty() && listing.dir!=incoming.dir) trail.push_back(listing.dir);
        if(listing.dir!=incoming.dir) search.clear();
        if(address==pending.u8string()) address=incoming.dir.u8string();
        listing=std::move(incoming);
        target=folder?listing.dir:listing.selected;
        if(!listing.selected.empty()) {
            search.clear();
            for(const auto& entry:listing.entries)
                if(entry.path==listing.selected && !entry.image) { all=true; break; }
        }
        filter();
    }
    void submit() {
        if(active && !address.empty()) navigate(fs::path(wide(address)));
    }
    void previous() {
        if(loading || !error.empty() || dirty()) {
            browser.cancel();
            loading=false;
            error.clear();
            address=listing.dir.u8string();
            if(listing.dir.empty()) error="请从左侧选择一个位置，或输入完整路径。";
        } else if(!trail.empty()) navigate(trail.back(),true);
    }
    bool canGoUp() const {
        const auto& dir=listing.dir;
        const auto parent=dir.parent_path();
        return !parent.empty() && parent!=dir && parent!=dir.root_name() &&
               !(dir.root_name().wstring().size()>2 && parent==dir.root_path());
    }
    void up() {
        if(canGoUp()) navigate(listing.dir.parent_path());
    }
    void close() {
        browser.cancel();
        const bool output=folder;
        *this={};
        changeLayer(output?"restore":"open");
    }
    void open(bool output) {
        *this={};
        folder=output;
        places=browsePlaces();
        active=true;
        changeLayer("picker.address.hit");
        auto start=folder?lastOutputDir:lastImageDir;
        if(!folder && session.chosen && !session.chosen->volume) start=session.chosen->path;
        if(!start.empty() && !sourceDrive(start)) { navigate(start); return; }
        // Never silently default to the partition being recovered.
        for(auto& place:places) {
            if(sourceDrive(place.path)) continue;
            if(place.icon==(folder?(session.result.source.volume?"drive":"file"):"save")) {
                navigate(place.path);
                return;
            }
        }
        for(auto& place:places)
            if(!sourceDrive(place.path)) { navigate(place.path); return; }
        error=folder?"请连接另一块磁盘，或输入目标文件夹的完整路径。":"请输入要打开的文件夹或镜像路径。";
    }
    void accept();
};
inline Picker picker;
inline bool modalOpen() { return prompt || picker.active; }
inline void dismiss() {
    if(prompt) {
        prompt.reset();
        changeLayer(picker.active?"picker.ok":"");
    } else if(picker.active) picker.close();
}
inline void acceptPrompt() {
    if(!prompt || (!prompt->destination.empty() && !prompt->plan.planned().count)) return;
    auto action=std::move(prompt->accept);
    dismiss();
    if(action) action();
}
inline void setRestoreScope(bool skip) {
    auto& p=*prompt;
    p.plan.skipRisk=skip;
    p.measuredWidth=p.offset=0;
    p.affirmative=skip?"恢复其余":p.plan.risks()?"仍要恢复":"开始恢复";
    p.accept=[dest=p.destination,skip]{
        if(!picker.active || !picker.folder || picker.target!=dest || session.busy()) return;
        lastOutputDir=dest;
        picker.close();
        session.save(dest,skip);
    };
}
inline void closePreview();
inline void reviewBeforeRestore(bool assess) {
    if(!prompt || prompt->destination.empty() || !picker.active || session.busy()) return;
    if(assess && !prompt->plan.unchecked) return;
    lastOutputDir=prompt->destination;
    dismiss();
    picker.close();
    // Restore is also available from the viewer. Assessment needs the source
    // cursor back and the viewer must release any active media first.
    if(session.preview) closePreview();
    if(assess) {
        nextFocus.clear();
        session.checkSelection();
    } else {
        auto& r=session.result;
        r.resetHealthFilter();
        r.category=ResultsModel::All;
        r.query.clear();
        r.onlySelected=true;
        r.filter();
        session.go(Results);
    }
}
inline void confirmRestore(const fs::path& target) {
    const auto& r=session.result;
    if(!r.selected) return;
    RestorePlan plan;
    for(size_t i=0;i<r.marks.size();++i) {
        if(!r.marks[i]) continue;
        plan.all.add(r,i);
        const auto h=r.health(i);
        if(!atRisk(h)) plan.withoutRisk.add(r,i);
        if(h==Health::Unchecked) ++plan.unchecked;
        else if(h==Health::Zero) ++plan.zero;
        else if(h==Health::Suspect) ++plan.suspect;
        else if(h==Health::ReadError) ++plan.errors;
    }
    // Look only at successful writes from this scan. No filesystem access.
    const auto path=lower(target.lexically_normal().wstring());
    for(const auto& e:session.history) {
        if(e.folder.empty()) break;
        if(e.written && lower(e.folder.lexically_normal().wstring())==path) {
            plan.repeated=true;
            break;
        }
    }
    const auto message=plan.repeated?L"此前已向此目录恢复过文件。重试会为同名文件另存编号副本。":
                                     L"同名文件会自动编号，已存在的文件将保留。";
    confirm(L"确认恢复文件",message,"开始恢复",{});
    prompt->destination=target;
    prompt->warning=plan.risks()!=0 || plan.repeated;
    prompt->plan=plan;
    setRestoreScope(false);
}
inline void Picker::accept() {
    if(!active || loading || prompt) return;
    if(dirty() || !error.empty()) { submit(); return; }
    if(target.empty() || sourceDrive(target) || session.busy()) return;
    if(folder) {
        confirmRestore(target);
    } else {
        // Consume metadata already read by the directory worker. The scanner
        // reopens the file and verifies both type and size on its own thread.
        const auto item=std::find_if(listing.entries.begin(),listing.entries.end(),
            [&](const auto& entry){return !entry.directory && entry.path==target;});
        if(item==listing.entries.end() || !item->size)
            throw ScanError{L"请选择可读取的非空磁盘镜像。"};
        session.choose({target,target.filename().wstring(),L"镜像",item->size});
        lastImageDir=listing.dir;
        close();
    }
}
inline void openImage() {
    if(!session.busy() && !modalOpen()) picker.open(false);
}
inline void restore() {
    if(!session.busy() && !modalOpen() && session.result.selected) picker.open(true);
}
inline bool launchShell(const wchar_t* verb,const wchar_t* file,const wchar_t* arguments=nullptr) {
    SHELLEXECUTEINFOW info{sizeof info};
    info.fMask=SEE_MASK_FLAG_NO_UI;
    info.hwnd=hwnd;
    info.lpVerb=verb;
    info.lpFile=file;
    info.lpParameters=arguments;
    info.nShow=SW_NORMAL;
    return ShellExecuteExW(&info)!=FALSE;
}
inline void startScan() {
    auto& s=session;
    if(!s.chosen || s.busy() || modalOpen()) return;
    if(s.chosen->volume && !elevated) {
        confirm(L"需要管理员权限",L"读取分区需要以管理员身份重新打开 Kaelo。当前扫描结果和会话记录将清空，已恢复的文件会保留。\n\n重新打开后，请核对分区并再次点击「开始扫描」。","重新打开",[]{
            wchar_t exe[32768]{};
            if (!GetModuleFileNameW(nullptr, exe, 32768)) throw ScanError{L"无法定位程序。"};
            auto params = wstring(session.deep ? L"--deep " : L"--quick ") + session.chosen->path.root_name().wstring();
            if (launchShell(L"runas",exe,params.c_str())) glfwSetWindowShouldClose(mainWindow, GLFW_TRUE);
            else if (GetLastError() != ERROR_CANCELLED) alert(L"无法以管理员身份启动，请右键 Kaelo.exe 选择「以管理员身份运行」。");
        });
    } else if(!s.result.files.empty()) {
        confirm(L"开始新的扫描？",L"将清空上次扫描的 "+std::to_wstring(s.result.files.size())+
            L" 条结果和所有勾选。已恢复的文件会保留。","开始扫描",[]{session.start();});
    } else s.start();
}
inline void showFolder(const fs::path& path) {
    std::error_code ec;
    if (!fs::is_directory(path, ec) || !launchShell(L"open",path.c_str()))
        throw ScanError{L"无法打开目标目录，请检查磁盘是否已连接。"};
}
}
