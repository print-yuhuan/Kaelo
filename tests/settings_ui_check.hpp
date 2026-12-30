#pragma once

template<class Frame,class Click,class Capture>
void checkSettings(Ui*& tree,Frame frame,Click click,Capture capture,int width,int height) {
    using K=eui::InputKey;
    auto& tr=settings::trim;
    unsigned changes=0, queries=0, saves=0;
    bool system=true, cancel=false, unavailable=false, disk=false, failSave=false;
    // Never allow settings UI tests to change the OS or the shared file.
    tr.query=[&]() -> TrimResult {
        ++queries;
        if(unavailable) return {std::nullopt,L"未能查询系统状态，请稍后重试。"};
        return {system,{}};
    };
    tr.change=[&](bool on) -> TrimResult {
        ++changes;
        if(cancel) return {system,{},true};
        system=on;
        return {system,{}};
    };
    settings::persist=[&](bool on) -> wstring {
        ++saves;
        if(failSave) return L"无法写入配置文件。";
        disk=on;
        return {};
    };
    auto finish=[&] {
        for(int i=0;i<200 && tr.busy();++i) {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            frame();
        }
        require(!tr.busy(),"settings worker");
        frame();
    };
    auto key=[&](const string& id,K k) {
        const auto* n=tree->find(id);
        require(n && n->onKeyEvent && n->onKeyEvent({k}),"key "+id);
        frame();
    };
    auto inside=[&](const string& id) {
        const auto* n=tree->find(id);
        require(n && n->frame.x>=0 && n->frame.y>=0 && n->frame.x+n->frame.width<=width+1 &&
                n->frame.y+n->frame.height<=height+1,"visible control "+id);
    };
    frame();
    click("nav.3");finish();
    require(session.page==Settings && tr.enabled==true && queries==1 && !changes,"query on entry");
    capture(Settings,"settings");
    for(const auto& id:{"settings.admin","settings.standard","settings.switch.hit","settings.refresh.bg",
                       "settings.open.bg","settings.path","settings.learn.bg","nav.5","return.bg"}) inside(id);
    auto fits=[&](const string& id){
        const auto* n=tree->find(id);
        require(n && !n->text.empty() && core::TextPrimitive::measureTextWidth(
            n->text,n->fontFamily,n->fontSize,n->fontWeight)<=n->frame.width,"clipped text "+id);
    };
    for(const auto& id:{"settings.admin.hint","settings.standard.hint","settings.path","settings.scope",
                         "settings.trim.state","settings.current","settings.next"}) fits(id);
    for(int i=0;i<6;++i) fits("nav."+to_string(i)+".name");
    click("settings.admin.indicator.hit");
    require(disk && !elevated && launch.preferences.startElevated && saves==1 && !changes,"next launch only");
    key("settings.admin",K::Left);
    require(!disk && saves==2 && !launch.preferences.startElevated,"return to standard");
    click("settings.standard");require(saves==2,"skip unchanged preferences");
    key("settings.switch.hit",K::Space);
    require(prompt && prompt->body.find("所有 NTFS")!=string::npos && changes==0 && system,"confirm before write");
    capture(Settings,"settings-confirm");
    click("dialog.cancel");require(!prompt && changes==0 && system,"cancel confirmation");
    click("settings.switch.hit");cancel=true;click("dialog.ok");finish();
    require(changes==1 && tr.enabled==true && !tr.message.empty(),"UAC cancellation");
    cancel=false;click("settings.switch.hit");click("dialog.ok");finish();
    require(changes==2 && tr.enabled==false && !system && saves==2,"readback disabled");
    capture(Settings,"settings-off");
    click("settings.switch.hit");require(prompt && !system,"enable also prompts");
    click("dialog.ok");finish();
    require(system && changes==3 && tr.enabled==true,"readback enabled");
    session.job=Job::Scan;frame();
    require(tree->find("settings.switch.hit")->disabled,"no changes during recovery jobs");
    session.job=Job::None;frame();
    unavailable=true;click("settings.refresh");finish();
    require(!tr.enabled && !tree->find("settings.switch.hit") && !tr.message.empty(),"unknown not shown as off");
    capture(Settings,"settings-unknown");
    unavailable=false;handleKey({K::F5});finish();
    require(tr.enabled && queries==3,"F5");
    click("settings.learn");
    require(session.page==Help && tree->find("guide.trim.title"),"open TRIM manual");
    capture(Help,"trim-help");
    for(const auto& id:{"guide.trim.settings.bg","guide.trim.on.risk","guide.trim.off.risk",
                       "guide.trim.loss","topic.4","guide.trim"}) inside(id);
    for(const auto& id:{"guide.trim.on.risk","guide.trim.off.risk","guide.trim.intro","guide.trim.device",
                         "guide.trim.loss","guide.trim.backup","guide.trim.scope"}) fits(id);
    click("guide.trim.settings");finish();
    require(session.page==Settings && queries==4,"return from help");
    failSave=true;click("settings.admin");
    require(prompt && !disk && !launch.preferences.startElevated && !launch.preferences.error.empty(),"save failure");
    click("dialog.ok");failSave=false;click("settings.admin");require(prompt.has_value(),"repair confirmation");
    click("dialog.ok");require(disk && launch.preferences.startElevated,"repair setting");
    click("return");
    require(session.page==Home && changes==3,"back to recovery");
    key("nav.0",K::Left); require(session.page==About,"wrap to about");
    key("nav.5",K::Right);require(session.page==Home,"wrap to home");
    std::cout<<"Settings and TRIM UI OK "<<width<<"x"<<height<<std::endl;
}
