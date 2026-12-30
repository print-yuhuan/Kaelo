#pragma once

#include "recovery.hpp"
#include "preview.hpp"
#include "assessment.hpp"
#include "result_index.hpp"
#include <windows.h>
#include <objbase.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cwctype>
#include <mutex>
#include <optional>
#include <thread>

namespace kaelo {
using std::wstring;
using std::string;
using std::to_string;

inline string utf8(std::wstring_view s) {
    int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0, nullptr, nullptr);
    string result(size_t(n), 0);
    if (n) WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), result.data(), n, nullptr, nullptr);
    return result;
}
inline wstring wide(const string& s) {
    int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
    wstring result(size_t(n), 0);
    if (n) MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), result.data(), n);
    return result;
}
inline string display(const Source& source) {
    return utf8(source.label) + (source.volume ? " (" + source.path.root_name().u8string() + ")" : "");
}
inline string bytes(u64 n) {
    const char* units[] = {"B","KB","MB","GB","TB","PB","EB"};
    double v = double(n);
    int i = 0;
    while (v >= 1024 && i < 6) { v /= 1024; ++i; }
    char buf[64]{};
    sprintf_s(buf, i == 0 ? "%.0f %s" : "%.2f %s", v, units[i]);
    return buf;
}
inline wstring lower(wstring s) {
    for (auto& c : s) c = wchar_t(std::towlower(c));
    return s;
}

enum Page { Home, Results, History, Settings, Help, About };
enum class Job { None, Drives, Scan, Preview, Assess, Export };
enum class ScanPhase { Search, Sample, Index };
inline bool atRisk(Health h) {
    return h==Health::Zero || h==Health::Suspect || h==Health::ReadError;
}
struct Event {
    string time, source, action, summary;
    bool warning;
    fs::path folder;
    wstring detail;
    size_t written = 0, failed = 0;
    bool cancelled = false;
    u64 restoredBytes = 0;
    size_t found = 0;
    double seconds = 0;
};

struct ResultsModel {
    enum Type : Byte { All, Photo, Document, Media, Archive, Other, TypeCount };
    static Type classify(const wstring& name) {
        const auto dot = name.rfind(L'.');
        if (dot == wstring::npos || name.size() - dot > 6) return Other;
        const auto ext = lower(name.substr(dot+1));
        if (ext==L"jpg" || ext==L"jpeg" || ext==L"png" || ext==L"gif" || ext==L"webp" ||
            ext==L"bmp" || ext==L"tif" || ext==L"tiff" || ext==L"heic" || ext==L"avif" ||
            ext==L"ico" || ext==L"heif" || ext==L"jfif" || ext==L"jpe") return Photo;
        if (ext==L"txt" || ext==L"md" || ext==L"pdf" || ext==L"doc" || ext==L"docx" ||
            ext==L"xls" || ext==L"xlsx" || ext==L"csv" || ext==L"ppt" || ext==L"pptx" ||
            ext==L"rtf" || ext==L"odt" || ext==L"ods" || ext==L"odp" || ext==L"epub" ||
            ext==L"docm" || ext==L"xlsm" || ext==L"pptm") return Document;
        if (ext==L"wav" || ext==L"mp3" || ext==L"flac" || ext==L"m4a" || ext==L"ogg" ||
            ext==L"mp4" || ext==L"mov" || ext==L"avi" || ext==L"mkv" || ext==L"webm" ||
            ext==L"wave" || ext==L"m4v") return Media;
        if (ext==L"zip" || ext==L"rar" || ext==L"7z" || ext==L"gz" || ext==L"tar" ||
            ext==L"bz2" || ext==L"xz") return Archive;
        return Other;
    }
    std::unique_ptr<Reader> input;
    Source source;
    bool deep = false, cancelled = false;
    wstring problem;
    std::vector<File> files;
    std::vector<bool> marks;
    std::vector<Assessment> assessments;
    size_t selected = 0, selectedRisk = 0, selectedUnchecked = 0, assessed = 0;
    // Status counts reflect the keyword, "selected only" and file type filters,
    // independent of the active status. The list stays stable during a batch.
    std::array<size_t,size_t(Health::Count)> byHealth{};
    std::vector<Byte> inScope;
    Health healthFilter = Health::Count;
    bool hideZero = false;
    Health health(size_t i) const {
        return i<assessments.size() ? assessments[i].health : Health::Unchecked;
    }
    bool hasHealthFilter() const { return hideZero || healthFilter!=Health::Count; }
    void resetHealthFilter() { hideZero=false; healthFilter=Health::Count; }
    size_t pendingChecks() const {
        if (healthFilter!=Health::Count && healthFilter!=Health::Unchecked) return 0;
        return byHealth[size_t(Health::Unchecked)];
    }
    void record(size_t i,const Assessment& value) {
        const auto old=health(i), next=value.health;
        assessments.at(i)=value;
        if (old==next) return;
        if (old==Health::Unchecked) ++assessed;
        if (next==Health::Unchecked) --assessed;
        if (inScope[i]) {
            --byHealth[size_t(old)];
            ++byHealth[size_t(next)];
        }
        if (marks[i]) {
            if (atRisk(old)) --selectedRisk;
            if (atRisk(next)) ++selectedRisk;
            if (old==Health::Unchecked) --selectedUnchecked;
            if (next==Health::Unchecked) ++selectedUnchecked;
        }
        if (hasHealthFilter() || order==BestFirst || order==RiskFirst) selectionDirty=true;
    }
    u64 checkedBytes = 0;
    std::vector<size_t> visible;
    // Keep the table position separate from the preview and page scroll views.
    float scrollY = 0, listRowHeight = 0;
    size_t revision = 0, selectedMatching = 0;
    std::vector<Byte> matches;
    ResultIndex index;
    Type category = All;
    std::vector<Type> types;
    std::array<size_t,TypeCount> totals{}, hits{};
    std::optional<size_t> revealRow, anchor;
    bool filtersCollapsed=false;
    enum Order { ScanOrder, Largest, Smallest, NameAsc, NameDesc, OffsetAsc, OffsetDesc, BestFirst, RiskFirst };
    Order order = ScanOrder;
    bool onlySelected = false, selectionDirty = false;
    string query;
    string listId() const { return "files." + to_string(revision); }
    bool filtered() const { return onlySelected || category != All || !query.empty() || hasHealthFilter(); }
    void clearFilter() { resetHealthFilter(); onlySelected=false; category = All; query.clear(); filter(); }
    void sortBy(Order first, Order second) {
        order=order==first?second:order==second?ScanOrder:first;
        filter();
    }
    size_t position(size_t i) const {
        return size_t(std::find(visible.begin(), visible.end(), i) - visible.begin());
    }
    void mark(size_t i, bool on) {
        if (marks[i] == on) return;
        marks[i] = on;
        if (atRisk(health(i))) { if(on) ++selectedRisk; else --selectedRisk; }
        if (health(i)==Health::Unchecked) { if(on) ++selectedUnchecked; else --selectedUnchecked; }
        if(onlySelected) selectionDirty=true;
        if (matches[i]) {
            if (on) ++selectedMatching;
            else --selectedMatching;
        }
        if (on) { ++selected; checkedBytes += files[i].size; }
        else { --selected; checkedBytes -= files[i].size; }
    }
    void markMatching(bool on) {
        anchor.reset();
        for (auto i : visible) mark(i, on);
    }
    // Ranges are in the displayed order, never raw scan indices. Hidden
    // marks belong to other views and must survive every range operation.
    void chooseRow(size_t row,bool extend) {
        if (row>=visible.size()) return;
        if (extend && anchor && *anchor<visible.size()) {
            const auto first=std::min(row,*anchor), last=std::max(row,*anchor);
            for(size_t j=first;j<=last;++j) mark(visible[j],true);
        } else {
            anchor=row;
            mark(visible[row],!marks[visible[row]]);
        }
    }
    void clearMarks() {
        anchor.reset();
        if (!selected) return;
        std::fill(marks.begin(),marks.end(),false);
        selected=selectedRisk=selectedUnchecked=selectedMatching=checkedBytes=0;
        if (onlySelected) selectionDirty=true;
    }
    void prepare(bool warmOrder) {
        marks.resize(files.size());
        filter();
        // String comparisons are expensive on a large result. Prime the
        // immutable orders here, before handing the model to the UI thread.
        if (warmOrder && files.size()>=32768) {
            index.byName(files,false);
            index.bySize(files,true);
            index.byOffset(files,false);
        }
    }
    void orderVisible() {
        if (order==ScanOrder || visible.size()<2) return;
        if (order==BestFirst || order==RiskFirst) {
            // There are only seven ranks. A stable counting pass keeps
            // unchecked files last in either direction, even after rechecks.
            std::array<size_t,size_t(Health::Count)> next{};
            auto rank=[&](size_t i) {
                const size_t h=size_t(health(i)),last=next.size()-1;
                return !h ? last : order==BestFirst ? h-1 : last-h;
            };
            for (auto i:visible) ++next[rank(i)];
            size_t start=0;
            for (auto& n:next) {const auto count=n; n=start; start+=count;}
            std::vector<size_t> sorted(visible.size());
            for (auto i:visible) sorted[next[rank(i)]++]=i;
            visible.swap(sorted);
            return;
        }
        const auto& ordered=order==NameAsc || order==NameDesc ? index.byName(files,order==NameDesc) :
            order==Largest || order==Smallest ? index.bySize(files,order==Largest) :
                                               index.byOffset(files,order==OffsetDesc);
        size_t out=0;
        for(auto i:ordered) if(matches[i]) visible[out++]=i;
    }
    void filter() {
        selectionDirty=false;
        // Scan output is immutable. Classify once, then only count the search hits
        // by type so the tabs reflect the query independently of the active tab.
        if (types.size() != files.size()) {
            index.build(files);
            visible.reserve(files.size());
            totals.fill(0);
            totals[All] = files.size();
            types.resize(files.size());
            for (size_t i = 0; i < files.size(); ++i) {
                types[i] = classify(files[i].name);
                ++totals[types[i]];
            }
        }
        assessments.resize(files.size());
        byHealth.fill(0);
        inScope.assign(files.size(),false);
        assessed=selectedRisk=selectedUnchecked=0;
        hits.fill(0);
        visible.clear();
        matches.assign(files.size(), false);
        selectedMatching = 0;
        const auto& keywords=index.search(files,wide(query));
        for (size_t i = 0; i < files.size(); ++i) {
            const auto state=health(i);
            assessed+=state!=Health::Unchecked;
            if (marks[i]) {
                selectedRisk+=atRisk(state);
                selectedUnchecked+=state==Health::Unchecked;
            }
            if (onlySelected && !marks[i]) continue;
            if (!keywords.empty() && !keywords[i]) continue;
            if (category==All || types[i]==category) {
                inScope[i]=true;
                ++byHealth[size_t(state)];
            }
            if (hideZero && state==Health::Zero) continue;
            if (healthFilter!=Health::Count && state!=healthFilter) continue;
            ++hits[All];
            ++hits[types[i]];
            if (category != All && types[i] != category) continue;
            matches[i] = true;
            if (marks[i]) ++selectedMatching;
            visible.push_back(i);
        }
        orderVisible();
        // Discard the old virtual list's in-flight wheel inertia as well.
        scrollY = 0;
        revealRow.reset();
        anchor.reset();
        ++revision;
    }
    string status() const {
        return !problem.empty() ? "扫描异常" : cancelled ? "扫描已停止" : "扫描完成";
    }
};

// At most one worker owns the source cursor. Results built on the worker are
// published on the UI thread after join. Progress and cancellation are atomic.
class Session {
    std::thread thread;
    std::atomic<bool> finished{false};
    std::vector<Source> incoming;
    fs::path requestedDrive;
    ResultsModel pending;
    Report saved;
    Preview decoded;
    Assessment decodedReport;
    std::atomic<bool> superseded{false};
    unsigned requestedPage=0;
    // Immutable job snapshot. The worker publishes the initialized prefix
    // through done. Only the UI thread writes result.assessments.
    std::vector<size_t> checkIndices;
    std::vector<Assessment> reports;
    size_t applied=0;
    void publishChecks() {
        const auto ready=done.load(std::memory_order_acquire);
        while(applied<ready) {
            const size_t index=checkIndices[applied];
            const auto& previous=result.assessments[index];
            const auto& current=reports[applied++];
            // A repeat sample cannot disprove a previous decoder finding or
            // bytes seen outside the sample. Invalidate it if the sample changed.
            const bool unchanged=current.sampled && previous.sampled==current.sampled &&
                previous.parts==current.parts && previous.sampleCrc==current.sampleCrc;
            if(unchanged && ((current.health==Health::Matched || current.health==Health::Data) &&
                    (previous.health==Health::Previewable || previous.issue==Issue::Decode) ||
                    (current.health==Health::Zero && previous.issue==Issue::OutsideSample))) continue;
            result.record(index,current);
        }
    }
    fs::path output;
    wstring error;
    std::mutex pauseMutex;
    std::condition_variable resumed;
    bool halted() {
        if (pause && !stop) {
            std::unique_lock<std::mutex> lock(pauseMutex);
            resumed.wait(lock,[this]{return !pause || stop;});
        }
        return stop;
    }
    template<class F>
    void run(Job next, F task) {
        if (busy()) return;
        stop = pause = finished = false;
        count = done = total = 0;
        error.clear();
        notice.clear();
        started = Clock::now();
        pausedAt = {};
        pausedTime = {};
        phase = ScanPhase::Search;
        thread = std::thread([this, next, wake=onComplete, task=std::move(task)] {
            HRESULT com = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
            try { task(); }
            catch (const ScanError& e) { error = e.message; }
            catch (const std::exception& e) { error = L"任务中断。 " + wide(e.what()); }
            catch (...) { error = L"任务中断，请检查数据源后重试。"; }
            if (next==Job::Scan) {
                // Include partial results after cancellation and I/O errors.
                phase=ScanPhase::Index;
                try { pending.prepare(!stop && error.empty()); }
                catch (const std::exception&) {
                    pending={};
                    pending.source=*chosen;
                    error=L"扫描结果占用的内存过多，无法建立索引。请关闭其他程序后再试。";
                }
            }
            if (SUCCEEDED(com)) CoUninitialize();
            finished = true;
            if (wake) wake();
        });
        job = next;
    }
    void log(string action, string summary, bool warning, const fs::path& path, const wstring& details) {
        SYSTEMTIME t{};
        GetLocalTime(&t);
        char time[24]{};
        sprintf_s(time, "%02u:%02u:%02u", unsigned(t.wHour), unsigned(t.wMinute), unsigned(t.wSecond));
        const auto name = result.source.volume ? display(result.source) : result.source.path.u8string();
        history.insert(history.begin(), {time, name, action, summary, warning, path, details});
        history.front().seconds=activeSeconds();
    }
public:
    using Clock = std::chrono::steady_clock;
    Clock::time_point started{}, pausedAt{};
    Clock::duration pausedTime{};
    std::atomic<ScanPhase> phase{ScanPhase::Search};
    void (*onComplete)() = nullptr;
    void requestStop() {
        {
            std::lock_guard<std::mutex> lock(pauseMutex);
            stop=true;
        }
        resumed.notify_one();
    }
    void togglePause() {
        if ((job!=Job::Scan && job!=Job::Assess && job!=Job::Export) || stop ||
            (job==Job::Scan && phase==ScanPhase::Index)) return;
        std::lock_guard<std::mutex> lock(pauseMutex);
        if (pause) {
            if (pausedAt!=Clock::time_point{}) pausedTime+=Clock::now()-pausedAt;
            pausedAt={};
            pause=false;
            resumed.notify_one();
        } else {
            pausedAt=Clock::now();
            pause=true;
        }
    }
    double activeSeconds() const {
        auto end=pausedAt==Clock::time_point{}?Clock::now():pausedAt;
        return std::max(0.,std::chrono::duration<double>(end-started-pausedTime).count());
    }
    Job job = Job::None;
    Page page = Home, helpReturn = Home;
    std::atomic<bool> stop{false}, pause{false};
    std::atomic<u64> done{0}, total{0}, count{0};
    std::vector<Source> drives;
    std::optional<Source> chosen;
    bool deep = false, unseenScan = false;
    ResultsModel result;
    std::vector<Event> history;
    std::optional<size_t> preview;
    Preview contents;
    size_t previewRevision = 0;
    wstring notice;
    string checkSummary;
    float scroll = 0;
    bool busy() const { return job != Job::None; }
    void go(Page next) {
        if (next==Help && page!=Help) helpReturn=page;
        page = next;
        if(next==Results) unseenScan=false;
        scroll = 0;
    }
    ~Session() { shutdown(); }
    void shutdown() {
        requestStop();
        if (thread.joinable()) thread.join();
        job = Job::None;
    }
    void refresh(fs::path preferred = {}) {
        if (busy()) return;
        incoming.clear();
        requestedDrive=std::move(preferred);
        run(Job::Drives, [this]{ incoming = volumes(); });
    }
    void choose(Source source) {
        if (busy()) return;
        chosen = std::move(source);
        go(Home);
    }
    void start() {
        if (!chosen || busy()) return;
        pending = {};
        checkSummary.clear();
        pending.source = *chosen;
        pending.deep = deep;
        preview.reset();
        contents = {};
        result = {};
        go(Results);
        run(Job::Scan, [this] {
            pending.input = openSource(pending.source);
            size_t segments = 0;
            scan(*pending.input, pending.deep, {
                [this]{ return halted(); },
                [this](u64 n, u64 max){ total = max; done = n; },
                [this,&segments](File f) {
                    segments += f.extents.size();
                    if (pending.files.size() >= 250000 || segments > 2000000)
                        throw ScanError{L"达到单次扫描的结果上限，已保留找到的文件。"};
                    pending.files.push_back(std::move(f));
                    count = pending.files.size();
                }});
            // Bound automatic I/O even on a large live volume. An explicit
            // batch can continue with the remaining files at any time.
            phase=ScanPhase::Sample;
            pending.assessments.resize(pending.files.size());
            unsigned failures=0;
            for(size_t i=0;i<std::min<size_t>(24,pending.files.size()) && !halted();++i) {
                auto& a=pending.assessments[i];
                a=assessFile(*pending.input,pending.files[i],[this]{return halted();});
                failures=a.health==Health::ReadError?failures+1:0;
                if(failures>=3) {
                    checkSummary="连续 3 个文件读取失败，已停止自动检测。请先检查设备连接。";
                    break;
                }
            }
            pending.cancelled = stop;
        });
    }
    void check(bool selectedOnly, bool onlyUnchecked, std::optional<size_t> single={}) {
        if (busy() || preview || !result.input) return;
        checkIndices.clear();
        auto add=[&](size_t i) {
            if (!onlyUnchecked || result.health(i)==Health::Unchecked) checkIndices.push_back(i);
        };
        if (single) {
            if (*single<result.files.size()) add(*single);
        } else if (selectedOnly) {
            for (size_t i=0;i<result.marks.size();++i) if (result.marks[i]) add(i);
        } else for (auto i:result.visible) add(i);
        if (checkIndices.empty()) return;
        checkSummary.clear();
        reports.resize(checkIndices.size());
        applied=0;
        go(Results);
        run(Job::Assess,[this] {
            total=checkIndices.size();
            unsigned failures=0;
            for (size_t n=0;n<checkIndices.size() && !halted();++n) {
                auto& item=reports[n];
                item=assessFile(*result.input,result.files[checkIndices[n]],[this]{return halted();});
                if (item.health==Health::Unchecked && stop) break;
                done.store(n+1,std::memory_order_release);
                failures=item.health==Health::ReadError?failures+1:0;
                if (failures>=3)
                    throw ScanError{L"连续 3 个文件读取失败，已停止检测。请检查设备连接和介质状态。"};
            }
        });
    }
    void checkSelection() { check(true,true); }
private:
    void decode(size_t index,unsigned page,std::shared_ptr<const std::vector<Byte>> document) {
        superseded=false;
        decodedReport=document?result.assessments.at(index):Assessment{};
        decoded = {};
        run(Job::Preview, [this,index,page,document]{
            const auto& file = result.files[index];
            if (document) {
                decoded = decodePreview(file, *document, page);
                decoded.document = document;
                return;
            }
            decoded = readPreview(*result.input,file,page,&decodedReport,[this]{return superseded || stop;});
        });
    }
public:
    void inspect(size_t index,unsigned page=0) {
        if ((busy() && job!=Job::Preview) || !result.input || index>=result.files.size()) return;
        auto document=preview==index ? contents.document : nullptr;
        preview=index;
        ++previewRevision;
        contents={};
        go(Results);
        // Rapid navigation replaces the pending request, not the active
        // reader. The next decode starts only after the old worker joins.
        if (job==Job::Preview) {
            requestedPage=page;
            superseded=true;
        } else decode(index,page,std::move(document));
    }
    void leavePreview() {
        if (job==Job::Preview) superseded=true;
        preview.reset();
        contents={};
    }
    void save(const fs::path& target,bool skipRisk=false) {
        if (!result.selected || busy() || (skipRisk && result.selected==result.selectedRisk)) return;
        output = target;
        saved = {};
        go(Results);
        run(Job::Export, [this,skipRisk] {
            std::vector<size_t> indices;
            for (size_t i = 0; i < result.marks.size(); ++i)
                if (result.marks[i] && (!skipRisk || !atRisk(result.health(i)))) indices.push_back(i);
            count=indices.size();
            saved = recover(*result.input, result.files, indices, output, [this]{return halted();},
                [this](u64 n, u64 max){total = max; done = n;});
        });
    }
    void poll() {
        if (job==Job::Assess) publishChecks();
        if (!busy() || !finished) return;
        thread.join();
        const auto last = job;
        job = Job::None;
        if (last == Job::Drives) {
            drives = std::move(incoming);
            if (chosen && chosen->volume) {
                auto it = std::find_if(drives.begin(), drives.end(), [&](const auto& drive){
                    return drive.path == chosen->path && drive.serial == chosen->serial;
                });
                if (it != drives.end()) chosen = *it;
                else chosen.reset();
            }
            notice = error;
            if (!requestedDrive.empty()) {
                auto it=std::find_if(drives.begin(),drives.end(),[&](const Source& drive){
                    return drive.path.root_name()==requestedDrive;
                });
                if (it!=drives.end()) chosen=*it;
                else if (notice.empty()) notice=L"启动时指定的分区不可用，请刷新并重新选择。";
                requestedDrive.clear();
            } else if (!chosen && !drives.empty()) chosen = drives.front();
        } else if (last == Job::Scan) {
            unseenScan = page!=Results;
            result = std::move(pending);
            if (result.files.empty()) result.input.reset();
            result.problem = error;
            log(result.deep ? "深度扫描" : "快速扫描", result.status() + " · " +
                to_string(result.files.size()) + " 个文件", result.cancelled || !error.empty(), {}, error);
            history.front().found = result.files.size();
            history.front().cancelled = result.cancelled;
        } else if (last == Job::Assess) {
            publishChecks();
            checkSummary=string(!error.empty() || stop ? "检测已停止" : "检测完成")+"  "+
                to_string(applied)+" / "+to_string(checkIndices.size())+" 项";
            notice=error;
            checkIndices.clear();
            reports.clear();
        } else if (last == Job::Preview) {
            if (superseded) {
                decoded={};
                if (preview) decode(*preview,requestedPage,nullptr);
                return;
            }
            if (!error.empty()) {
                contents.kind = PreviewKind::Error;
                contents.message = error;
                decoded = {};
                decodedReport={Health::ReadError};
            } else {
                contents = std::move(decoded);
                if (contents.malformed) noteDamage(decodedReport);
                else if (contents.kind!=PreviewKind::Binary && contents.kind!=PreviewKind::Empty &&
                         contents.kind!=PreviewKind::Error && !atRisk(decodedReport.health))
                    decodedReport.health=Health::Previewable;
            }
            if (preview) result.record(*preview,decodedReport);
        } else if (last == Job::Export) {
            preview.reset();
            contents = {};
            const bool warn = !error.empty() || saved.failed || saved.cancelled;
            string summary = !error.empty() ? "未能恢复" : saved.cancelled ? "已停止" : "已恢复";
            if (error.empty()) summary += " · " + to_string(saved.written) + " 个文件，" + bytes(saved.bytes);
            if (saved.failed) summary += " · 失败 " + to_string(saved.failed) + " 个";
            log("文件恢复", summary, warn, output, error.empty() ? saved.details : error);
            auto& event = history.front();
            event.written = saved.written;
            event.failed = saved.failed;
            event.cancelled = saved.cancelled;
            event.restoredBytes = saved.bytes;
            go(History);
        }
    }
};
}
