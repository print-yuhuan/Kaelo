#pragma once

// Exercise only the three pages. All paths below are display data.
template<class Capture,class Click,class Wheel>
void checkPages(Ui*& tree,const Capture& capture,const Click& click,const Wheel& wheel) {
    auto& s=session;
    constexpr u64 gb=1024ull*1024*1024;
    auto press=[&](const string& id,eui::InputKey key) {
        const auto* node=tree->find(id);
        require(node && node->onKeyEvent && node->onKeyEvent({key}),"keyboard action "+id);
    };
    capture(Home,"home");
    buttonAction(*tree,"open"); // Do not open the system's folders.
    click("volume.1"); require(s.chosen && s.chosen->path==s.drives[1].path,"select partition");
    click("volume.0.indicator.hit"); require(s.chosen && s.chosen->path==s.drives[0].path,"select first radio");
    click("deep"); require(s.deep,"choose deep scan");
    click("quick"); require(!s.deep,"choose quick scan");
    click("volume.0");
    s.drives.resize(2);
    capture(Home,"home-two");
    s.drives.resize(1);
    capture(Home,"home-one");
    mockDrives();
    s.drives[1].label=L"摄影素材与项目文档长期归档备份分区";
    s.drives[1].available=128*1024*1024;
    for(wchar_t letter=L'F';letter<=L'Z';++letter)
        s.drives.push_back({wstring(1,letter)+L":\\",L"资料卷 "+std::to_wstring(s.drives.size()+1),
                            L"NTFS",512*gb,(letter-L'E')*20*gb,true});
    s.choose(s.drives[1]);
    nextFocus="volume.1";
    capture(Home,"home-many");
    require(tree->find("selected")->text.find("(D:)")!=string::npos,"long drive label keeps letter");
    require(tree->find("volume.1.space")->text.find(">99%")!=string::npos,"nonempty free space");
    const float modeY=tree->find("quick")->frame.y;
    wheel("partitions",30,-5);
    require(tree->find("partitions")->scrollOffset>0 && !s.scroll &&
            tree->find("quick")->frame.y==modeY,"scroll only partitions");
    wheel("partitions",30,25);
    require(tree->find("partitions")->scrollOffset<1,"return to the first partition");
    press("volume.1",eui::InputKey::End);
    require(s.chosen->path==s.drives.back().path && homePage::diskScroll>0,"end selects the final partition");
    press("volume.23",eui::InputKey::Home);
    require(s.chosen->path==s.drives.front().path && homePage::diskScroll==0,"home selects first partition");
    nextFocus.clear();
    s.drives.clear(); s.chosen.reset();
    capture(Home,"home-none");
    auto* start=tree->find("start.bg");
    require(start && start->disabled,"no source disables start");
    mockDrives();
    const Source image{L"D:\\磁盘备份\\相机存储卡.img",L"相机存储卡.img",L"镜像",32*gb};
    s.choose(image);
    nextFocus="open";
    capture(Home,"image");
    click("image.clear"); require(s.chosen && s.chosen->volume,"remove image");
    click("compare"); require(s.page==Help,"compare scan modes");

    capture(Help,"help-modes");
    click("guide.quick.scope"); require(prompt.has_value(),"quick scan scope"); click("dialog.ok");
    click("guide.deep.choose"); require(s.page==Home && s.deep,"select scan mode from help");
    click("quick"); click("compare");
    click("guide.start");
    capture(Help,"help");
    click("step.0"); require(tree->find("topic.0.answer") && !modalOpen(),"guide opens source topic");
    capture(Help,"faq",s.scroll);
    press("topic.0",eui::InputKey::Down);
    capture(Help,"help-preview");
    require(!tree->find("topic.0.answer") && tree->find("topic.1.answer"),"switch topic by keyboard");
    for(int i=2;i<5;++i) {
        const auto id="topic."+to_string(i);
        click(id); require(tree->find(id+".answer"),"read help "+id);
    }
    click("guide.keys");
    capture(Help,"keys",s.scroll);
    click("keys.group.hit.1");
    require(tree->find("keys.0.4.action")->text=="连续勾选","switch result shortcuts");
    capture(Help,"keys-results");
    click("keys.group.hit.0");
    click("guide.keys.top"); require(tree->find("guide.keys"),"return from shortcuts");

    capture(History,"log-empty");
    click("empty.history.help"); require(tree->find("step.0") && s.page==Help,"empty history opens guide");
    click("return");require(s.page==History,"guide returns to caller");
    auto& r=s.result;
    r.source=image;
    for(auto name:{L"海岸.jpg",L"日落.jpg",L"山谷.jpg",L"地图.png",L"行程.pdf",
                   L"笔记.txt",L"录音.wav",L"素材.zip",L"索引.dat"}) {
        const u64 length=(r.files.size()+1)*65536;
        r.files.push_back({name,length,Origin::Fat,{{(r.files.size()+1)*1048576,length}}});
    }
    r.marks.resize(r.files.size());
    r.filter(); r.mark(0,true);
    const auto source=image.path.u8string();
    s.history.push_back({"14:36:08",source,"快速扫描","扫描完成 · "+to_string(r.files.size())+" 个文件",false,{},{}});
    s.history.front().found=r.files.size();
    capture(History,"history");
    r.onlySelected=true; r.query="jpg"; r.filter();
    click("history.type.1");
    require(s.page==Results && r.category==ResultsModel::Photo && r.visible.size()==4 &&
            !r.onlySelected && r.query.empty() && r.selected==1 && r.marks[0],"open unfiltered photo category");
    r.clearFilter();

    const fs::path folder=L"E:\\恢复的文件";
    auto add=[&](const string& time,size_t written,bool failed) {
        u64 total=0;
        for(size_t i=0;i<written;++i) total+=r.files[i].size;
        const string summary="已恢复 · "+to_string(written)+" 个文件，"+bytes(total)+(failed?" · 失败 1 个":"");
        const wstring detail=failed?L"日落.jpg：目标磁盘空间不足。":L"";
        s.history.insert(s.history.begin(),{time,source,"文件恢复",summary,failed,folder,detail,written,
                                            failed?1u:0u,false,total});
    };
    add("14:37:26",1,false);
    capture(History,"saved");
    click("event.2.info"); require(prompt && !prompt->warning,"successful recovery details"); click("dialog.ok");
    click("event.1.row"); require(tree->find("history.type.1"),"revisit current scan from history");
    add("14:38:02",4,false); add("14:39:15",2,false);
    capture(History,"history-many");
    click("history.find");
    require(tree->find("history.search.hit"),"toggle history search");
    historyView::selection.search("14:38");
    capture(History,"history-search");
    require(tree->find("event.3.row") && !tree->find("event.2.row") &&
        tree->find("event.3.info") && historyView::selection.saved==7,"time filter keeps totals");
    press("history.search.hit",eui::InputKey::Enter);
    require(nextFocus=="event.3.row","enter focuses first matching event");
    capture(History,"history-search-focused");
    require(tree->isFocused("event.3.row"),"focus history event after search");
    historyView::selection.search("恢复的文件");
    click("history.tab.hit.2");
    require(historyView::selection.shown.size()==3,"destination filter");
    click("history.resetSearch");click("history.find");
    require(!tree->find("history.search.hit"),"close history search");
    click("history.tab.hit.0");
    click("history.tab.hit.3"); require(tree->find("history.none"),"no unfinished tasks");
    click("history.tab.hit.0");
    add("14:40:19",1,true); add("14:41:07",0,true);
    capture(History,"history-failed");
    click("event.6.info"); require(prompt && prompt->warning && prompt->body.find("日落.jpg")!=string::npos,
                                  "recovery failure details");
    click("dialog.ok"); click("history.tab.hit.3");
    require(tree->find("event.5.row") && !tree->find("event.2.row"),"filter unfinished recoveries");
    click("event.5.row");
    require(tree->find("event.5.info"),"inspect partial recovery");
    click("history.tab.hit.0");
    for(int i=0;i<23;++i) add("14:42:00",1,false);
    capture(History,"history-long");
    // Several wheel turns respect the runtime's cap on scroll velocity.
    for(int i=0;i<6;++i) wheel("history.records",145,-6);
    require(!s.scroll && tree->find("event.1.row") && !tree->find("event.29.row"),"scroll to oldest record");
    click("event.1.row"); require(tree->find("history.type.1"),"select record after scrolling");
    press("event.1.row",eui::InputKey::Up);
    capture(History,"history-previous");
    require(tree->find("event.2.info"),"navigate between records with arrow keys");
}
