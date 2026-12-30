#include "../src/ui.cpp"
#include "preview_samples.hpp"
#include "eui/detail/dsl_app_impl.h"
#include <glad/glad.h>
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "3rd/glfw/deps/stb_image_write.h"
#include <iostream>
#include <fstream>

namespace {
using namespace desktop;
void require(bool ok, string reason) { if(!ok) throw std::runtime_error(reason); }
void mockDrives() {
    constexpr u64 gb=1024ull*1024*1024;
    session.drives={
        {L"C:\\",L"Windows",L"NTFS",476*gb+gb/2,182*gb+gb/3,true,false},
        {L"D:\\",L"本地磁盘",L"NTFS",931*gb+gb/2,643*gb+gb/4,true,false},
        {L"E:\\",L"移动存储",L"exFAT",64*gb,25*gb+gb/5,true,true}};
    session.choose(session.drives.front());
}
void wait() {
    for(int i=0;i<3000 && session.busy();++i) {
        bool preview=session.job==Job::Preview;
        session.poll();
        if(preview && !session.busy()) updateImage();
        std::this_thread::sleep_for(std::chrono::milliseconds(3));
    }
    require(!session.busy() && session.notice.empty(),"worker completion");
}
#include "dialog_check.hpp"
auto buttonAction(Ui& ui,const string& id) {
    auto* node=ui.find(controlTarget(ui,id));
    require(node && !node->disabled && node->onClick,"missing or disabled button "+id);
    return node->onClick;
}
void verify() {
    mockDrives();
    Ui ui;
    float width=1180,height=788;
    auto paint=[&]{ui.begin(); draw(ui,{width,height}); ui.end();ui.layout(width,height);};
    auto click=[&](const string& name) {
        buttonAction(ui,name)(); wait(); waitListing(); paint();
    };
    session.drives.clear();session.chosen.reset();paint();
    require(ui.find("no.disks.art") && ui.find("start.bg")->disabled,"no drive state");
    mockDrives();
    for(float w : {820.f,970.f,1180.f,1520.f}) {
        width=w; paint();
        auto start=ui.find("start"), title=ui.find("drives.title");
        require(start && start->frame.x+start->frame.width<=width && title && title->frame.y>=70,"window bounds");
        click("volume.1"); require(session.chosen->path.root_name()==L"D:","select D");
        click("quick"); click("deep"); require(session.deep,"deep selection");
        click("nav.1");click("nav.2");click("nav.3");click("nav.4");click("nav.5");click("nav.0");
    }
    click("volume.0.indicator.hit");
    require(session.chosen->path.root_name()==L"C:" && ui.find("volume.0.capacity.fill"),"radio source and capacity control");
    click("deep.indicator.hit");require(session.deep,"radio scan choice");
    const string abbreviated=fitFilename("非常长的文件名-很长的图片说明-中文及标点-测试样本.png",116);
    require(abbreviated.size()>4 && abbreviated.substr(abbreviated.size()-4)==".png" &&
            measure(abbreviated,14)<=116,"truncated name preserves extension");
    struct Temporary {
        fs::path path=fs::temp_directory_path()/("kaelo-view-"+to_string(GetCurrentProcessId())+"-"+to_string(GetTickCount64()));
        Temporary(){require(fs::create_directory(path),"create test directory");}
        ~Temporary(){session.result={};std::error_code ec;fs::remove_all(path,ec);}
    } tmp;
    auto file=tmp.path/L"测试.img";
    click("nav.4");
    click("topic.0");require(ui.find("topic.0.answer") && !modalOpen(),"FAQ answer expands inline");
    click("topic.1");require(!ui.find("topic.0.answer") && ui.find("topic.1.answer"),"single expanded topic");
    click("topic.1");click("guide.keys");require(ui.find("guide.keys.top"),"shortcut sheet");
    click("guide.keys.top");require(ui.find("guide.keys"),"back to guide");click("nav.0");
    {
        std::ofstream out(file,std::ios::binary);
        for(int i=0;i<15;++i) {
            const Byte color[]={Byte(12+i),124,240,255};
            stbi_write_png_to_func([](void* ctx,void* src,int n){
                static_cast<std::ofstream*>(ctx)->write(static_cast<char*>(src),n);
            }, &out,1,1,4,color,4);
        }
        require(bool(out),"image write");
    }
    const auto output=tmp.path/L"恢复目录";
    require(fs::create_directory(output),"temporary export directory");
    std::ofstream(tmp.path/L"说明.txt")<<"readme";
    lastImageDir=tmp.path;
    static std::atomic<unsigned> wakeups{0};
    session.onComplete=[] { ++wakeups; };
    buttonAction(ui,"open")();
    for(int i=0;i<3000 && !wakeups;++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    require(wakeups==1 && picker.loading,"directory ready notification before any UI polling");
    paint();
    require(picker.active && picker.rows.size()==2 && picker.listing.entries.front().directory,"directory listing");
    click("picker.filter.hit.1");require(picker.rows.size()==3,"show all files");
    click("picker.filter.hit.0");
    click("item."+to_string(picker.revision)+".0"); require(picker.listing.dir==output,"navigate to folder");
    click("picker.back");require(picker.listing.dir==tmp.path,"back from folder");
    picker.address="X:bad path";click("picker.go");
    require(!picker.error.empty() && picker.listing.dir==tmp.path,"bad path feedback");
    click("picker.back");
    const auto emptyFile=tmp.path/L"空白.img";
    std::ofstream(emptyFile,std::ios::binary).close();
    picker.navigate(emptyFile);waitListing();paint();
    click("picker.ok");require(prompt && prompt->warning && picker.active,"empty image error stays in browser");
    click("dialog.ok");require(!prompt && picker.active,"return to picker after error");
    picker.navigate(tmp.path/L"missing");
    picker.navigate(L"\""+file.wstring()+L"\"");waitListing();paint();
    require(picker.target==file && picker.rows.size()==3,"full file address supersedes prior request");
    click("picker.ok");require(!modalOpen() && session.chosen->path==file,"choose image in EUI");
    auto scanAction=ui.find("start.bg")->onClick;
    scanAction();session.go(Help);wait();paint();
    require(session.unseenScan && ui.find("nav.pending"),"background completion indicated");
    click("scan.ready");require(!session.unseenScan && session.page==Results,"show background results");
    auto& r=session.result;
    require(r.files.size()==15 && r.problem.empty(),"scan via UI");
    require(!ui.find("next") && !ui.find("prev") && !ui.find("paging"),"pagination removed");
    const auto* list=ui.find(r.listId());
    require(list && list->scrollMaxOffset>0 && list->onScrollOffsetChanged,"scrolling viewport");
    auto move=list->onScrollOffsetChanged;
    const auto bottom=list->scrollMaxOffset;
    click("file.0.indicator.hit"); require(r.selected==1 && ui.find("head.mark.indicator.mixed"),"partial selection");
    move(bottom); paint(); click("file.14");
    require(r.selected==2 && r.marks[0] && r.marks[14],"selection while scrolling");
    click("file.14.eye");
    const auto fitted=ui.find("preview.image")->frame.width;
    click("preview.zoomIn");require(ui.find("preview.image")->frame.width>fitted,"zoom in");
    click("preview.fit");require(ui.find("preview.image")->frame.width==fitted,"fit to viewport");
    click("preview.prev");require(session.preview==13,"previous in preview");
    click("preview.next");require(session.preview==14,"next in preview");click("preview.return");
    click("release");require(prompt && r.files.size()==15,"release confirmation");
    click("dialog.cancel");
    require(r.scrollY==bottom && ui.find("file.14"),"return to scroll position");
    click("sort"); require(r.scrollY==0 && r.selected==2,"sort returns to top");
    click("sort.offset");click("sort.offset");
    require(r.visible.front()==14 && r.visible.back()==0,"offset descending");
    click("sort.offset");require(r.order==ResultsModel::ScanOrder,"return to scan order");
    click("sort.name");
    require(r.order==ResultsModel::NameAsc,"name heading");click("sort.name");click("sort.name");
    click("selected.only.hit");require(r.visible.size()==2,"show checked files only");
    click("file.14");require(r.visible.size()==1 && r.visible[0]==0,"hide unticked row");
    click("selected.only.hit");focusResult(14);paint();click("file.14");require(r.selected==2,"show all keeps selections");
    r.query=utf8(r.files[0].name);r.filter();paint();
    require(r.visible.size()==1 && r.selectedMatching==1,"selection in filter");
    click("head.mark");require(r.selected==1 && r.marks[14],"keep hidden selection");
    click("show.checked");require(r.onlySelected && r.visible.size()==1 && r.visible[0]==14,"review hidden selection");
    click("clear.filter");
    click("all");require(r.selected==15,"all matching rows");
    click("clear");click("file.0.eye");require(imageStream && session.preview==0,"image preview");
    click("preview.select");click("preview.return");require(r.selected==1,"preview selection");
    r.query="XYZ";r.filter();paint();require(ui.find("no.match")!=nullptr,"search no match");
    click("clear.filter");require(r.visible.size()==15,"clear search");
    click("nav.2");click("history.type.1");
    require(session.page==Results && r.category==ResultsModel::Photo && r.selected==1,"return from history by type");
    click("clear.filter");
    click("type.1");require(r.category==ResultsModel::Photo,"filter file type");click("clear.filter");
    r.query="none"; r.filter();paint();
    lastOutputDir=tmp.path;
    click("restore");
    require(picker.active && picker.folder && picker.rows.size()==1,"folders only");
    click("item."+to_string(picker.revision)+".0");
    click("picker.ok");
    require(ui.find("confirm.hidden") && ui.find("confirm.type.1") && prompt && prompt->destination==output,
            "hidden selection, selected type and destination");
    click("dialog.cancel");
    require(picker.active && picker.target==output && fs::is_empty(output),"no write on cancellation");
    click("picker.ok");click("dialog.ok");
    require(session.page==History && session.history.size()==2 && !session.history.front().warning,"recovery log");
    require(fs::file_size(output/r.files.front().name)==r.files.front().size,"exported byte count");
    click("event.2.info");require(prompt && !prompt->warning,"history details");click("dialog.ok");
    session.history.push_back(session.history[0]);
    session.history.push_back(session.history[1]);paint();
    click("history.tab.hit.3");require(ui.find("history.none"),"history warning filter");click("history.tab.hit.0");
    session.history.resize(2);
    click("nav.1");click("release");click("dialog.ok");
    require(!modalOpen() && r.files.empty() && session.page==Home,"release via modal");
    std::cout<<"UI actions OK\n";
}

#include "scroll_check.hpp"
#include "pages_check.hpp"

void checkAbout(float width,float height) {
    Ui ui;
    auto paint=[&]{ui.begin(); draw(ui,{width,height}); ui.end(); ui.layout(width,height);};
    auto action=[&](const string& id) {
        auto* node=ui.find(controlTarget(ui,id));
        require(node && !node->disabled && node->onClick,"missing or disabled button "+id);
        return node->onClick;
    };
    session.go(About); paint();
    for(const string id:{"about.brand","about.logo","about.version.label","about.privilege.label",
                         "about.copy","about.guide","about.records","licenses","about.runtime"}) {
        auto* node=ui.find(id);
        require(node && node->frame.width>0 && node->frame.height>0 && node->frame.x>=0 &&
                node->frame.x+node->frame.width<=width && node->frame.y>=0 &&
                node->frame.y+node->frame.height<=height,"about layout "+id);
    }
    const auto page=ui.find("about")->frame;
    require(std::abs(2*page.x+page.width-width)<=1 && page.y>=bar &&
            page.y+page.height<=height-foot,"about centered between navigation and footer");
    auto fits=[&](const string& id) {
        const auto* n=ui.find(id);
        require(n && !n->text.empty() && core::TextPrimitive::measureTextWidth(n->text,n->fontFamily,
                n->fontSize,n->fontWeight)<=n->frame.width,"about clipped text "+id);
    };
    for(const string key:{"scan","preview","restore","rights","history","legal","os","framework","graphics","scale"})
        fits("about."+key+".value");
    require(ui.find("about.privilege.label")->text=="普通权限","normal access");
    elevated=true;
    session.history.resize(123);
    paint();
    require(ui.find("about.privilege.label")->text=="管理员权限" &&
            ui.find("about.history.value")->text.find("123")!=string::npos,"live session info");
    fits("about.rights.value"); fits("about.history.value");
    session.history.clear();
    elevated=false;
    const auto info=aboutPage::Environment{"Windows 11 x64",144}.description();
    const auto version=ui.find("about.version.label")->text;
    require(version==KAELO_VERSION && version.front()=='v' &&
            info.rfind("Kaelo "+version+" (Windows x64)\r\n",0)==0 && info.find("150%")!=string::npos &&
            info.find("144 DPI")!=string::npos && info.find(":\\")==string::npos,"version information");
    action("about.copy"); // Check availability without touching the clipboard.
    action("about.guide")(); require(session.page==Help,"about opens help");
    session.go(About); paint();
    action("about.records")(); require(session.page==History,"about opens history");
    session.go(About); paint();
    action("licenses")(); paint();
    require(prompt && !prompt->warning && !prompt->body.empty() && ui.find("dialog.contents"),"license dialog");
    action("dialog.ok")(); require(!modalOpen() && session.page==About,"dismiss license dialog");
    paint(); action("return")(); require(session.page==Home,"about returns home");
}

#include "preview_ui_check.hpp"
#include "preview_wrap_check.hpp"
#include "assessment_ui_check.hpp"
#include "settings_ui_check.hpp"

void render(int width,int height,const fs::path& sample,const std::wstring& mode,int percent=100) {
    struct Apartment {
        HRESULT status=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
        ~Apartment() { if(SUCCEEDED(status)) CoUninitialize(); }
    } apartment;
    mockDrives();
    const float scale=percent/100.f;
    const int px=int(std::round(width*scale)),py=int(std::round(height*scale));
    core::render::initializeRenderBackendLoader();
    require(glfwInit()!=0,"GLFW");
    core::window::WindowCreateRequest req;
    req.visible=false; req.decorated=false;req.resizable=false;
    req.width=px;req.height=py;
    req.renderApi=core::render::windowRenderApi();req.title="Kaelo UI QA";
    auto* win=static_cast<GLFWwindow*>(core::window::createWindow(req));
    require(win!=nullptr,"hidden context");
    auto backend=core::render::createRenderBackend(win,nullptr,false);
    require(backend&&backend->initialize(),"OpenGL");
    backend->makeCurrent();
    std::exception_ptr previewError;
    {
        core::render::ScopedRenderBackend scope(*backend);
        core::dsl::Runtime runtime;
        require(runtime.initialize(win),"runtime initialization");
        Ui* tree=nullptr;
        auto frame=[&]{
            runtime.compose("screen",px/scale,py/scale,[&](Ui& ui,const eui::Screen& screen){
                tree=&ui; draw(ui,screen);
            });
            runtime.update(win,.2f,1,scale,mode==L"--preview" || mode==L"--scale");
        };
        auto click=[&](const string& id){buttonAction(*tree,id)(); frame();};
        auto capture=[&](Page page,const string& file,float position=0.f) {
            session.go(page);
            session.scroll=position;
            for(int k=0;k<5;++k) {
                frame();
                backend->beginFrame({win,core::window::nativeWindowInfo(win),px,py,scale});
                runtime.requestFullPaint();
                runtime.render(px,py,scale,eui::Color(pale));
            }
            glFinish();
            glBindFramebuffer(GL_FRAMEBUFFER,0);
            glReadBuffer(GL_BACK);
            std::vector<Byte> pixels(size_t(px)*py*4);
            glReadPixels(0,0,px,py,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
            require(glGetError()==GL_NO_ERROR,"frame read");
            auto name=file+"-"+to_string(width)+(percent==100?"":"-dpi"+to_string(percent))+".png";
            auto* first=pixels.data()+size_t(py-1)*px*4;
            require(stbi_write_png(name.c_str(),px,py,4,first,-4*px)!=0,name);
            if(file=="home" && width==1180 && percent==100)
                require(stbi_write_png("window-top.png",px,int(bar),4,first,-4*px)!=0,"white title strip");
        };
        if(mode==L"--scale") {
            auto point=[&](const string& id) {
                const auto* node=tree->find(controlTarget(*tree,id));
                require(node!=nullptr,"scaled control "+id);
                const auto b=node->frame;
                const double x=std::round((b.x+b.width*.5f)*scale), y=std::round((b.y+b.height*.5f)*scale);
                require(x>=0 && x<px && y>=0 && y<py,"scaled bounds "+id);
                for(auto a:{core::PointerAction::Press,core::PointerAction::Release}) {
                    core::queuePointerButton(win,x,y,core::PointerButton::Left,a,{});
                    frame();
                }
                frame();
            };
            capture(Home,"home");
            point("volume.1");
            require(session.chosen && session.chosen->path==session.drives[1].path,"scaled partition hit");
            auto& r=session.result;
            r.source=*session.chosen;
            auto input=std::make_unique<PreviewSource>();
            input->append(L"湖畔步道 · 踏查简报.pdf",preview_samples::pdf());
            for(int i=0;i<16;++i) input->append(L"行程记录_"+std::to_wstring(i)+L".txt",{'o','k'});
            r.input=std::move(input);
            r.prepare(false);
            capture(Results,"results");
            point("file.0");
            require(r.selected==1 && r.marks[0],"scaled row hit");
            point("file.0.eye");
            wait();
            require(session.preview==0 && session.contents.kind==PreviewKind::Pdf,"scaled preview action");
            capture(Results,"pdf");
            point("preview.return");
            require(!session.preview && r.marks[0],"scaled preview return");
            std::cout<<"Scaled rendering and pointer input OK "<<percent<<"%\n";
        } else if(mode==L"--settings") {
            try { checkSettings(tree,frame,click,capture,width,height); }
            catch (...) { previewError=std::current_exception(); }
        } else if(mode==L"--assess") {
            try { checkAssessment(tree,frame,click,capture); }
            catch (...) { previewError=std::current_exception(); }
        } else if(mode==L"--preview") {
            try { checkPreview(runtime,win,width,height,tree,frame,click,capture,sample); }
            catch (...) { previewError=std::current_exception(); }
        } else if(mode==L"--pages") {
            auto wheel=[&](const string& name,float offset,double delta) {
                const auto* target=tree->find(name);
                require(target!=nullptr,"scroll target "+name);
                const auto frameBox=target->frame;
                core::queuePointerMotion(win,frameBox.x+100,frameBox.y+offset,{},{});
                core::queueScrollInput(win,0,delta);
                for(int i=0;i<20;++i) {
                    runtime.update(win,1.f/30,1,1,true);
                    if(core::platform::consumeUiUpdate() || runtime.composeRequested()) frame();
                }
                core::queuePointerMotion(win,2,2,{},{});
                runtime.update(win,1.f/30,1,1,true);
                frame();
            };
            checkPages(tree,capture,click,wheel);
        } else if(mode==L"--about") {
            checkAbout(float(width),float(height));
            capture(About,"about");
        } else if(mode==L"--scroll") {
            checkScroll(runtime,win,width,height);
            session.result.scrollY=session.result.listRowHeight*6;
            capture(Results,"scroll");
        } else {
            checkDialogs(runtime,win,width,height);
            capture(Home,"home");
            session.job=Job::Scan;
            session.started=Session::Clock::now()-std::chrono::seconds(37);
            session.total=100; session.done=65; session.count=26;
            capture(Results,"task");
            require(tree->find("task.pct")->text=="65%" && tree->find("task.eta")->text!="—","scan progress");
            click("pause");
            const double frozen=session.activeSeconds();
            capture(Results,"task-paused");
            require(session.pause && tree->find("task.eta")->text=="已暂停" && session.activeSeconds()==frozen,
                    "pause should suspend estimates");
            handleKey({eui::InputKey::F1});frame();
            require(session.page==Help && manual::current==manual::Tasks && tree->find("check.progress"),
                    "task help preserves progress");
            click("back.task");
            require(session.page==Results && session.pause,"return to paused task");
            click("pause");
            require(!session.pause && session.pausedTime>Session::Clock::duration::zero(),"resume timing");
            session.deep=true;
            session.total=4ull<<30; session.done=1ull<<30;
            capture(Results,"task-deep");
            require(tree->find("task.speed")->text.find("/s")!=string::npos,"deep scan speed");
            session.phase=ScanPhase::Index; frame();
            require(tree->find("pause.bg")->disabled && tree->find("stop.bg")->disabled,"indexing controls");
            session.deep=false;
            session.job=Job::None;
            capture(Results,"empty");
            capture(History,"log-empty");
            session.go(Home);
            mockPicker(false);
            capture(Home,"picker");dismiss();
            startScan();capture(Home,"permission");dismiss();
            session.drives.resize(2);
            capture(Home,"two");
            if(!sample.empty()) {
                session.choose(imageSource(fs::absolute(sample)));
                capture(Home,"image");
                core::platform::consumeUiUpdate();
                session.onComplete=core::platform::requestUiUpdate;
                session.start();
                for(int i=0;i<500 && session.busy();++i) {
                    if(core::platform::consumeUiUpdate()) session.poll();
                    else glfwWaitEventsTimeout(.01);
                }
                require(!session.busy(),"scan completed via EUI notification");
                require(session.result.files.size()==4,"sample size");
                session.result.mark(1,true);
                capture(Results,"results");
                session.result.query="unmatched";session.result.filter();capture(Results,"nomatch");
                session.result.clearFilter();
                mockPicker(true);
                capture(Results,"folder");
                session.result.mark(0,true);session.result.mark(3,true);
                picker.accept();
                capture(Results,"confirm");dismiss();dismiss();
                session.result.mark(0,false);session.result.mark(3,false);
                session.inspect(1);wait();
                checkPicture(runtime,win,width,height);
                capture(Results,"preview");
                session.inspect(0);wait();capture(Results,"text");
                session.inspect(3);wait();frame();
                if(session.contents.kind==PreviewKind::Archive) {
                    capture(Results,"archive");
                    click("preview.raw");
                }
                capture(Results,"hex");
                session.preview.reset();
                session.history.front().source="D:\\磁盘备份\\Kaelo-FAT16.img";
                session.history.front().time="14:36:08";
                capture(History,"history");
                session.history.insert(session.history.begin(),{"14:37:26",session.history.front().source,"文件恢复","",false,
                    L"E:\\恢复的文件",L"",1,0,false,4454});
                capture(History,"saved");
            }
            capture(Help,"help");
            click("guide.keys");capture(Help,"keys",session.scroll);click("guide.keys.top");
            capture(About,"about");
            details(L"开源许可",wide(resource(103)));capture(About,"licenses");dismiss();
        }
        runtime.shutdown();
    }
    backend.reset(); core::window::destroyWindow(win);glfwTerminate();
    if(previewError) std::rethrow_exception(previewError);
    if(mode==L"--preview") std::cout<<"Preview runtime shutdown OK\n"<<std::flush;
}
}
int wmain(int argc,wchar_t** argv) {
    try {
        auto font=(desktop::fonts()/L"msyh.ttc").u8string();
        core::TextPrimitive::setDefaultFontFiles(font,font);
        settings::trim.change=[](bool)->TrimResult { throw std::runtime_error("no system changes in tests"); };
        settings::persist=[](bool)->wstring { throw std::runtime_error("no shared writes in tests"); };
        const std::wstring mode=argc>1?argv[1]:L"";
        if(mode==L"--wrap") { checkWrap(); return 0; }
        if(mode==L"--scale") {
            require(argc==5,"usage: --scale logical_width logical_height percent");
            const int scale=std::stoi(argv[4]);
            require(scale>=100 && scale<=300,"DPI percentage");
            render(std::stoi(argv[2]),std::stoi(argv[3]),{},mode,scale);
            return 0;
        }
        if(mode==L"--about" || mode==L"--pages" || mode==L"--assess" || mode==L"--settings") {
            require(argc==2 || argc==4,"usage: --about, --pages, --settings or --assess [width height]");
            render(argc==4?std::stoi(argv[2]):1180,argc==4?std::stoi(argv[3]):788,{},mode);
        } else if(argc>=4 && (mode==L"--render" || mode==L"--scroll" || mode==L"--preview"))
            render(std::stoi(argv[2]),std::stoi(argv[3]),argc>4?argv[4]:fs::path{},mode);
        else verify();
        return 0;
    } catch (const std::exception& e) {std::cerr<<e.what()<<'\n';}
      catch (const kaelo::ScanError& e) {std::cerr<<kaelo::utf8(e.message)<<'\n';}
    return 1;
}
