#pragma once
template<class Frame,class Click,class Capture>
void checkAssessment(Ui*& tree,Frame frame,Click click,Capture capture) {
    using Bytes=std::vector<Byte>;
    auto& r=session.result;
    session.go(Results);
    r={};
    r.source={L"D:\\",L"新加卷",L"NTFS",1ull<<40,0,true};
    r.input=std::make_unique<PreviewSource>();
    auto& reader=static_cast<PreviewSource&>(*r.input);
    reader.append(L"湖畔步道 · 踏查简报.pdf",preview_samples::pdf());
    reader.append(L"照片_20241201.png",Bytes(256040,0));
    reader.append(L"木栈道环境音.wav",preview_samples::wave());
    reader.append(L"步道示意图.png",{137,80,78,71,13,10,26,10});
    reader.append(L"路线记录.txt",Bytes(13502,'x'));
    reader.append(L"旧版备份.zip",Bytes(6246,0));
    reader.append(L"湖畔步道踏查手记.docx",preview_samples::docx());
    reader.append(L"相册索引.dat",Bytes(18350,0xfe));
    reader.append(L"调查表.xlsx",Bytes(51671,0));
    reader.append(L"设备说明.docx",preview_samples::docx());
    reader.append(L"现场记录.mp4",Bytes(81930,0));
    reader.append(L"错名文件.jpg",{'H','e','l','l','o'});
    for(int j=0;j<19;++j) reader.append(L"图片_"+std::to_wstring(2000+j)+L".png",Bytes(100,0));
    r.marks.resize(r.files.size());r.filter();
    for(size_t i=1;i<6;++i) r.record(i,assessFile(reader,r.files[i]));
    reader.fail=true;
    r.record(7,assessFile(reader,r.files[7]));
    reader.fail=false;
    session.inspect(0);wait();closePreview();
    r.mark(0,true);r.mark(2,true);
    capture(Results,"assessment");
    require(tree->find("file.0.health") && tree->find("sort.health") && tree->find("state.5"),"health column");
    const auto expanded=tree->find(r.listId())->frame.height;
    click("filter.fold");
    require(tree->find(r.listId())->frame.height>expanded+60 && !tree->find("state.5") &&
            r.selected==2 && r.visible.size()==31,"folding frees space and preserves results");
    capture(Results,"assessment-folded");
    click("filter.fold");
    click("file.1.health");
    require(prompt && prompt->body.find("中段")!=string::npos && !r.marks[1],"status details without selection");
    click("dialog.ok");
    const auto counts=r.byHealth;
    r.byHealth.fill(35714);frame();
    const auto& last=tree->find("state.0")->frame;
    const auto& panel=tree->find("results")->frame;
    require(last.x+last.width<=panel.x+panel.width-8,"large status counts should fit");
    r.byHealth=counts;frame();
    click("sort.health");
    require(r.visible[0]==0,"sort by evidence");
    click("sort.health");click("sort.health");
    click("state.5");
    require(r.visible==std::vector<size_t>{1,5},"zero only");
    click("filter.fold");
    require(tree->find("summary.source")->text.find("疑似清除")!=string::npos &&
            tree->find("filter.fold.active"),"active filter visible when collapsed");
    click("filter.fold");
    click("file.1.eye");wait();capture(Results,"zero");
    require(tree->find("preview.status") && tree->find("preview.health") &&
            tree->find("preview.sample.2") && !tree->find("preview.hexList"),"zero explanation");
    click("preview.raw");require(tree->find("preview.hexList"),"optional hex");
    click("preview.content");click("preview.detail");
    require(prompt && prompt->body.find("抽样")!=string::npos,"report details");
    click("dialog.ok");click("preview.next");wait();capture(Results,"zero-small");
    require(r.assessments[5].complete && !tree->find("preview.sample.1"),"entire short file");
    click("preview.return");
    click("hide.zero.hit");require(r.visible.size()==r.files.size()-2,"hide zero");
    click("clear.filter");
    click("state.5");click("file.1.eye");wait();frame();
    click("preview.hideZero");
    require(!session.preview && r.hideZero && !r.matches[1] && r.selected==2 &&
            r.visible.size()==r.files.size()-2,"hide cleared from viewer, preserve other marks");
    click("clear.filter");
    session.inspect(11);wait();frame();
    require(tree->find("preview.status") && r.health(11)==Health::Suspect,"extension mismatch warning");
    click("preview.partial");require(tree->find("preview.lines"),"readable fragment");
    click("preview.raw");click("preview.content");
    require(tree->find("preview.status") && !tree->find("preview.lines"),"return to warning from bytes");
    click("preview.return");
    require(tree->find("file.11"),"return to last previewed row");
    focusResult(1);frame();click("file.1");
    r.mark(3,true);r.mark(7,true);r.mark(6,true);
    click("type.1");
    require(r.selected==6 && r.selectedRisk==3 && r.selectedMatching==2,"hidden selection counts");
    mockPicker(true);picker.accept();
    capture(Results,"assessment-confirm");
    require(prompt && prompt->plan.risks()==3 && prompt->plan.unchecked==1 &&
            tree->find("confirm.hidden") && tree->find("confirm.exclude"),"confirmation summary");
    click("confirm.exclude");
    require(prompt->plan.planned().count==3 && r.selected==6,"skip without changing marks");
    capture(Results,"assessment-skip");
    click("confirm.assess");wait();frame();
    require(!modalOpen() && !r.selectedUnchecked && r.health(6)==Health::Matched &&
            session.page==Results,"check hidden items");
    click("show.checked");
    require(r.onlySelected && r.visible.size()==6,"show all marked");
    click("clear.filter");
    click("assess");wait();frame();
    require(r.assessed==r.files.size() && r.health(7)==Health::ReadError,"check remaining");
    click("state.6");click("assess");wait();frame();
    require(r.health(7)==Health::Data && r.visible.empty(),"retry failed check");
    click("clear.filter");
    click("clear");click("file.1");mockPicker(true);picker.accept();frame();
    click("confirm.exclude");require(tree->find("dialog.ok.bg")->disabled,"zero planned output");
    click("dialog.cancel");dismiss();frame();
    click("file.0");
    // No real partition. Check the risk exclusion on synthetic bytes only.
    const auto temp=fs::temp_directory_path()/("kaelo-checked-"+to_string(GetCurrentProcessId())+"-"+to_string(GetTickCount64()));
    require(fs::create_directory(temp),"create test folder");
    mockPicker(true);picker.target=temp;confirmRestore(temp);frame();
    click("confirm.exclude");click("dialog.ok");wait();frame();
    require(session.page==History && session.history.front().written==1 && r.selected==2 &&
            fs::file_size(temp/r.files[0].name)==r.files[0].size &&
            !fs::exists(temp/r.files[1].name),"only the requested subset is written");
    fs::remove(temp/r.files[0].name);
    fs::remove(temp);
    std::cout<<"Assessment UI and selective recovery OK\n";
}
