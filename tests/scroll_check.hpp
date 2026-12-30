#pragma once

void checkScroll(core::dsl::Runtime& runtime, GLFWwindow* win, int width, int height) {
    constexpr size_t count = 250000;
    session.preview.reset();
    session.go(Results);
    auto& r = session.result;
    r = {};
    r.source.path = L"synthetic.img";
    r.source.label = L"synthetic.img";
    r.files.reserve(count);
    for (size_t i = 0; i < count; ++i)
        r.files.push_back({L"row_" + std::to_wstring(i) + L".png", 64 + i % 16,
                           Origin::Signature, {{128 * i, 64 + i % 16}}, {}});
    for(size_t i=19950;i<20150;++i)
        r.files[i].name=L"归档资料_"+std::to_wstring(i)+L"_相机照片_备份记录_"+
                        wstring(128,L'图')+L"_001.png";
    r.marks.assign(count, false);
    r.filter();

    Ui* tree = nullptr;
    auto compose = [&] {
        runtime.compose("screen", float(width), float(height), [&](Ui& ui, const eui::Screen& screen) {
            tree = &ui;
            draw(ui, screen);
        });
    };
    auto frame = [&] {
        runtime.update(win, 1.f / 30, 1, 1, true);
        if (core::platform::consumeUiUpdate() || runtime.composeRequested()) compose();
    };
    compose();
    frame();
    auto* list = tree->find(r.listId());
    require(list && tree->find("file.0") && !tree->find("file.249999"), "bounded virtual rows");
    const auto box = list->frame;
    const float rh = tree->find("file.0")->frame.height + 1;
    require(rh>=34 && std::fmod(box.height,rh)==0,"whole rows at the top of a result list");
    const float bottom = list->scrollMaxOffset;
    const double x = box.x + 105;
    auto wheel = [&](double delta) {
        core::queuePointerMotion(win, x, box.y + 23, {}, {});
        core::queueScrollInput(win, 0, delta);
        for (int i = 0; i < 25; ++i) frame();
    };
    auto button = [&](double px, double py, core::PointerAction action) {
        core::queuePointerButton(win, px, py, core::PointerButton::Left, action, {});
        frame();
    };
    wheel(-5);
    require(r.scrollY > 46 && session.scroll == 0, "wheel targets result list");
    const float saved = r.scrollY;
    compose();
    frame();
    require(std::abs(r.scrollY - saved) < 1, "wheel position survives layout");
    auto* thumb = tree->find(r.listId() + ".scroll.thumb");
    require(thumb && bottom > 0, "vertical scroll thumb");
    const double tx = thumb->frame.x + thumb->frame.width / 2;
    const double ty = thumb->frame.y + thumb->frame.height / 2 + thumb->scrollDragTravel * r.scrollY / bottom;
    button(tx, ty, core::PointerAction::Press);
    core::queuePointerMotion(win, tx, ty + box.height, core::PointerButton::Left, {});
    frame();
    button(tx, ty + box.height, core::PointerAction::Release);
    require(r.scrollY == bottom && tree->find("file.249999") && !tree->find("file.0"), "drag to end");

    // Aim at the first fully visible row, even in a short, clipped viewport.
    const auto row = size_t(std::ceil(double(r.scrollY) / rh));
    const double y = box.y + rh * row - r.scrollY + rh/2;
    button(x, y, core::PointerAction::Press);
    button(x, y, core::PointerAction::Release);
    require(row < count && r.selected == 1 && r.marks[row], "hit translated row");
    wheel(4);
    require(r.scrollY < bottom - 46 && r.marks[row], "wheel after releasing thumb");
    r.query = "row_0.png";
    r.filter();
    compose();
    frame();
    require(r.visible.size() == 1 && r.scrollY == 0 && tree->find("file.0") && r.marks[row], "filter reset");
    r.query.clear();
    r.filter();
    compose();
    frame();
    require(r.visible.size() == count && r.scrollY == 0 && tree->find("file.0"), "clear filter");
    // Focus can move farther than the mounted rows. Recompose before the
    // next event so the virtual view can mount and focus the destination.
    using K=eui::InputKey;
    auto key=[&](K code,bool control=false,bool shift=false) {
        core::KeyEvent event{code};
        event.modifiers.control=control;
        event.modifiers.shift=shift;
        core::queueKeyInput(win,event);
        frame();frame();
    };
    r.category=ResultsModel::Photo;
    r.query="row_0.png";r.filter();
    nextFocus="search.hit";compose();frame();
    key(K::Escape);
    require(r.query.empty() && r.category==ResultsModel::Photo && tree->isFocused("search.hit"),
            "Escape clears only the keyword");
    key(K::Enter);
    require(tree->isFocused("file.0"),"Enter in search focuses the first visible file");
    key(K::Space);
    require(r.marks[0],"keyboard selection");
    key(K::Down);
    key(K::Down);
    key(K::Space,false,true);
    require(r.marks[1] && r.marks[2] && !r.marks[3] && r.selected==4,"Shift range");
    key(K::End);
    require(r.scrollY==bottom && tree->find("file.249999"),"End mounts final row");
    key(K::Space);
    require(r.marks.back(),"selection at end");
    key(K::PageUp);
    require(r.scrollY<bottom,"keyboard scroll up");
    key(K::Home);
    require(r.scrollY==0 && tree->find("file.0"),"Home mounts first row");
    key(K::A,true);
    require(r.selected==count,"select filtered with keyboard");
    r.clearMarks();compose();frame();
    r.mark(4,true);r.mark(6,true);r.mark(8,true);
    r.onlySelected=true;r.filter();
    focusResult(1);compose();frame();
    key(K::Space);
    require(!r.marks[6] && tree->isFocused("file.8"),"keep focus when a selected-only row vanishes");
    key(K::Space);
    require(!r.marks[8] && tree->isFocused("file.4"),"focus preceding row when the last row vanishes");
    r.clearMarks();r.clearFilter();compose();frame();
    r.scrollY=100000*rh;
    r.filtersCollapsed=true;compose();frame();
    require(std::abs(r.scrollY-100000*r.listRowHeight)<1 && tree->find("file.100000") &&
            std::fmod(tree->find(r.listId())->frame.height,r.listRowHeight)==0,
            "fold preserves first visible file while row heights adapt");
    r.filtersCollapsed=false;r.scrollY=0;compose();frame();
    details(L"文件详情",L"检查弹窗下的列表");
    compose();
    wheel(-4);
    require(r.scrollY==0 && prompt,"modal prevents scroll through to results");
    dismiss();
    compose();
    frame();
    // Measure UI composition independently of VSync, GL upload and disk I/O.
    auto measureScroll=[&](size_t base,const char* label){
        std::array<double,61> times{};
        for(size_t k=0;k<times.size();++k) {
            r.scrollY=(base+k)*rh;
            const auto begin=Session::Clock::now();
            compose();
            times[k]=std::chrono::duration<double,std::milli>(Session::Clock::now()-begin).count();
        }
        std::sort(times.begin(),times.end());
        std::cout<<label<<" compose ms median "<<times[30]<<" p95 "<<times[57]<<'\n';
    };
    measureScroll(10000,"short");
    measureScroll(20000,"long");
    const auto title=tree->find("file.20060.title");
    require(title && title->text.find("…")!=string::npos &&
            title->text.substr(title->text.size()-4)==".png" &&
            measure(title->text,14)<=title->frame.width,"clip long names, keep extension");
    std::cout << "250000-row scrolling OK\n";
}
