struct PreviewSource : Reader {
    std::vector<Byte> data;
    bool fail=false;
    unsigned reads=0;
    u64 size() const override { return data.size(); }
    bool read(u64 start,void* target,size_t length) override {
        ++reads;
        if(fail || start>data.size() || length>data.size()-start) return false;
        std::memcpy(target,data.data()+start,length);
        return true;
    }
    void append(const wstring& name,const std::vector<Byte>& bytes) {
        session.result.files.push_back({name,bytes.size(),Origin::Ntfs,{{data.size(),bytes.size()}},
            L"根据已删除的文件记录定位数据段。文件内容可能已被覆盖，请核对预览。"});
        data.insert(data.end(),bytes.begin(),bytes.end());
    }
};

template<class Frame,class Click,class Capture>
void checkPreview(core::dsl::Runtime& runtime,GLFWwindow* win,int width,int height,
                  Ui*& tree,Frame frame,Click click,Capture capture,const fs::path& sample) {
    using K=eui::InputKey;
    runtime.setKeyEventHandler(handleKey);
    auto press=[&](K key,bool ctrl=false) {
        core::KeyEvent event{key};
        event.modifiers.control=ctrl;
        core::queueKeyInput(win,event);
        frame(); frame();
    };
    auto finish=[&]{wait();frame();};
    auto& r=session.result;
    session.choose(imageSource(fs::absolute(sample)));
    session.start(); wait();
    require(r.files.size()==4 && r.assessed==4,"auto-check FAT16 sample");
    capture(Results,"results");
    session.inspect(1); finish();
    require(tree->find("preview.image"),"sample preview loaded");
    press(K::Equal,true);
    require(viewer::view.zoom>1,"keyboard image zoom");
    press(K::Digit0,true);
    require(viewer::view.zoom==1,"keyboard image fit");
    if(width>=980) checkPicture(runtime,win,width,height);
    capture(Results,"preview");
    click("preview.actual");
    require(std::abs(tree->find("preview.image")->frame.width-session.contents.width)<1.1f,"actual pixels");
    click("preview.rotate");
    require(viewer::view.rotation==1,"quarter turn");
    capture(Results,"rotated");
    click("preview.raw");
    require(tree->find("preview.hexList") && !tree->find("preview.image"),"image raw view");
    click("preview.content");
    require(viewer::view.rotation==1,"retain rotation");
    click("preview.select");
    click("preview.prev"); finish();
    require(session.preview==0 && r.selected==1 && session.contents.kind==PreviewKind::Text,"previous text");
    capture(Results,"text");
    click("preview.larger");
    require(viewer::view.reader.fontSize==16,"font size");
    click("preview.smaller");
    buttonAction(*tree,"preview.copy"); // Never write test data to the clipboard.
    session.inspect(3);finish();
    require(session.contents.kind==PreviewKind::Archive && session.contents.format==L"ZIP" &&
            session.contents.text.find(L"readme.txt")!=wstring::npos,"ZIP directory");
    capture(Results,"archive");
    click("preview.return");
    require(!session.preview && !imageStream && session.contents.header.empty(),"release data");

    r={};
    r.input=std::make_unique<PreviewSource>();
    auto* source=static_cast<PreviewSource*>(r.input.get());
    source->append(L"湖畔步道 · 踏查简报.pdf",preview_samples::pdf());
    source->append(L"湖畔步道踏查手记.docx",preview_samples::docx());
    source->append(L"木栈道环境音.wav",preview_samples::wave());
    string text;
    for(int i=0;i<700;++i) text+="Entry "+to_string(i)+"  —  湖畔步道\n";
    source->append(L"行程日志.txt",{text.begin(),text.end()});
    source->append(L"受损图片.png",{137,80,78,71,13,10,26,10});
    r.marks.resize(r.files.size()); r.filter();
    session.inspect(0); finish();
    require(session.contents.kind==PreviewKind::Pdf && session.contents.pageCount==2,"PDF opens");
    const auto reads=source->reads;
    capture(Results,"pdf");
    click("preview.pageNext");finish();
    require(session.contents.page==1 && source->reads==reads,"page flip without new disk reads");
    press(K::PageUp); finish();
    require(session.contents.page==0,"page up");
    press(K::PageDown);finish();
    require(session.contents.page==1 && source->reads==reads,"page down");
    click("preview.sidebar");capture(Results,"wide");
    require(!tree->find("preview.side"),"hide sidebar");
    click("preview.sidebar");
    click("preview.next");finish();
    require(session.contents.format==L"DOCX" && !session.contents.document,"text preview releases PDF");
    press(K::F,true);
    require(tree->isFocused("preview.search.hit"),"find shortcut");
    auto& reader=viewer::view.reader;
    reader.find("观景台");
    capture(Results,"docx");
    require(reader.matches.size()==2,"Chinese text search");
    click("preview.matchNext");
    require(reader.current==1,"next match");
    click("preview.searchClear");
    click("preview.raw");capture(Results,"hex");
    require(tree->find("preview.hexList")->scrollMaxOffset>0,"hex scrollable");
    click("preview.next");finish();
    require(!viewer::player.active() && tree->find("preview.wave") && !tree->find("preview.hexList"),"no autoplay");
    buttonAction(*tree,"preview.play");
    capture(Results,"wav");
    press(K::Right);finish();
    require(session.preview==3 && reader.query.empty() && tree->find("preview.lines")->scrollMaxOffset>0,"long text");
    reader.find("entry 698");frame();
    require(reader.matches.size()==1 && reader.offset>1000,"find in long text");
    click("preview.raw");frame();
    require(session.contents.header.size()==4096 && tree->find("preview.hexList")->scrollMaxOffset>0,"raw bound");
    click("preview.next");finish();
    require(session.contents.kind==PreviewKind::Binary && !tree->find("preview.hexList") &&
            tree->find("preview.status") && r.health(4)==Health::Suspect,"damaged image");
    click("preview.raw");
    require(tree->find("preview.hexList"),"raw bytes of damaged image");
    click("preview.content");
    capture(Results,"damaged");
    click("preview.sidebar");
    require(tree->find("preview.tip") && !tree->find("preview.side"),"compact fallback");
    click("preview.sidebar");
    source->fail=true;
    click("preview.prev");finish();
    require(session.contents.kind==PreviewKind::Error && tree->find("preview.retry.bg"),"failed read");
    source->fail=false;
    click("preview.retry");finish();
    require(session.contents.kind==PreviewKind::Text && session.preview==3,"read retry");
    press(K::Escape);
    require(!session.preview && !session.busy() && !imageStream,"escape");
    std::cout<<"Preview interaction OK "<<width<<" x "<<height<<"\n";
}
