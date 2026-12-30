#pragma once
void waitListing() {
    for(int i=0;i<2000 && picker.loading;++i) {
        picker.poll();
        if(picker.loading) std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    require(!picker.loading,"directory read timed out");
}

void mockPicker(bool folder) {
    picker={};
    picker.active=true;
    picker.folder=folder;
    changeLayer({});
    picker.places={
        {L"C:\\Users\\Demo\\Desktop","桌面","desktop"},{L"C:\\Users\\Demo\\Downloads","下载","save"},
        {L"C:\\Users\\Demo\\Documents","文档","file"},{L"C:\\","C 盘","drive"},
        {L"D:\\","D 盘","drive"},{L"E:\\","E 盘","drive"}};
    auto& content=picker.listing;
    content.dir=folder?L"E:\\恢复的文件":L"D:\\磁盘备份";
    picker.address=content.dir.u8string();
    if(folder) {
        for(auto name:{L"工作资料",L"文档",L"照片",L"项目归档"})
            content.entries.push_back({content.dir/name,true});
        picker.target=content.dir;
    } else {
        for(auto name:{L"历史归档",L"存储卡",L"移动硬盘"})
            content.entries.push_back({content.dir/name,true});
        for(auto name:{L"Kaelo-FAT16.img",L"相机存储卡.raw",L"工作文档备份.dd"})
            content.entries.push_back({content.dir/name,false,content.entries.size()==3?4194304ull:
                content.entries.size()==4?16001269760ull:8444248064ull,true});
        picker.target=content.entries[3].path;
    }
    picker.filter();
}

void checkDialogs(core::dsl::Runtime& runtime, GLFWwindow* win,int w,int h) {
    session.go(Home);
    runtime.setKeyEventHandler(handleKey);
    Ui* tree=nullptr;
    auto frame=[&]{
        runtime.compose("screen",float(w),float(h),[&](Ui& ui,const eui::Screen& screen){
            tree=&ui;
            draw(ui,screen);
        });
        runtime.update(win,1.f/30,1,1,true);
    };
    auto mouse=[&](const string& id){
        auto* node=tree->find(id);
        require(node!=nullptr,"pointer target "+id);
        const auto f=node->frame;
        for(auto action:{core::PointerAction::Press,core::PointerAction::Release}) {
            core::queuePointerButton(win,f.x+f.width/2,f.y+f.height/2,core::PointerButton::Left,action,{});
            frame();
        }
        frame();
    };
    auto press=[&](eui::InputKey key,bool control=false){
        core::KeyEvent e{key}; e.modifiers.control=control;
        core::queueKeyInput(win,e);
        frame();frame();
    };
    frame();
    mouse("volume.1.indicator.hit");
    require(session.chosen->path==session.drives[1].path,"radio selects the second drive");
    press(eui::InputKey::Left);
    require(session.chosen->path==session.drives[0].path,"radio keyboard movement");
    mouse("deep.indicator.hit");
    require(session.deep,"deep radio via pointer");
    press(eui::InputKey::Left);
    require(!session.deep,"quick radio via keyboard");
    mockPicker(false);
    frame();frame();
    mouse("nav.2");
    require(session.page==Home && picker.active,"modal blocks page navigation");
    mouse("picker.filter.hit.1");
    require(picker.all,"all files segment");
    press(eui::InputKey::Left);
    require(!picker.all,"image segment by keyboard");
    press(eui::InputKey::Down);
    require(picker.target==picker.listing.entries[4].path && tree->isFocused(picker.itemId(4)),"keyboard move to image");
    press(eui::InputKey::Up);
    require(picker.target==picker.listing.entries[3].path,"keyboard move back");
    press(eui::InputKey::F,true);
    core::queueTextInput(win,"FAT16"); frame();frame();
    require(picker.search=="FAT16" && picker.rows.size()==1,"search by keyboard inside the modal");
    const auto before=session.chosen->path;
    press(eui::InputKey::Escape);
    require(!modalOpen() && session.chosen->path==before,"escape in editor must not open file");
    mockPicker(false);frame();
    press(eui::InputKey::L,true);
    core::queueTextInput(win,"D:\\图片");
    frame();frame();
    require(picker.address=="D:\\图片","address shortcut replaces path");
    press(eui::InputKey::F,true);
    core::queueTextInput(win,"FAT16");frame();frame();
    mouse("picker.clear");
    require(picker.rows.size()==6,"search clear via pointer");
    press(eui::InputKey::Escape);
    require(!modalOpen(),"escape browser");
    mouse("start");
    require(prompt && prompt->accept && session.chosen->volume,"permission prompt");
    press(eui::InputKey::Enter);
    require(!modalOpen() && !session.busy(),"Enter defaults to cancellation");
    mouse("start");mouse("dialog.close");
    require(!modalOpen(),"mouse dismisses dialog");
    session.result.source=*session.chosen;
    mockPicker(true);
    picker.listing.dir=picker.target=session.result.source.path;
    picker.address=picker.listing.dir.u8string();
    frame();
    require(tree->find("picker.ok.bg")->disabled,"source partition disabled");
    dismiss();session.result={};
    frame();
    std::cout<<"Modal input OK\n";
}

void checkPicture(core::dsl::Runtime& runtime,GLFWwindow* win,int w,int h) {
    Ui* tree=nullptr;
    auto frame=[&]{
        runtime.compose("screen",float(w),float(h),[&](Ui& u,const eui::Screen& screen){tree=&u;draw(u,screen);});
        runtime.update(win,1.f/30,1,1,true);
    };
    frame();
    const auto target=tree->find("preview.pan")->frame;
    const auto fit=tree->find("preview.image")->frame;
    const double x=target.x+target.width/2, y=target.y+target.height/2;
    core::queuePointerMotion(win,x,y,{},{});
    frame();
    core::queueScrollInput(win,0,3);
    frame();frame();
    const auto zoomed=tree->find("preview.image")->frame;
    require(zoomed.width>fit.width*1.2f && session.scroll==0,"wheel zooms preview only");
    core::queuePointerButton(win,x,y,core::PointerButton::Left,core::PointerAction::Press,{});
    frame();
    core::queuePointerMotion(win,x+25,y+19,core::PointerButton::Left,{});
    frame();frame();
    core::queuePointerButton(win,x+25,y+19,core::PointerButton::Left,core::PointerAction::Release,{});
    frame();
    const auto moved=tree->find("preview.image")->frame;
    require(moved.x>zoomed.x+10 && moved.y>zoomed.y+10,"pan zoomed preview");
    auto reset=tree->find("preview.fit.bg")->onClick;
    reset();frame();
    require(tree->find("preview.image")->frame.width==fit.width,"return to fit");
    std::cout<<"Image zoom and pan OK\n";
}
