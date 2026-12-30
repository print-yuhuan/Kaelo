#pragma once
// Exercise the actual EUI font stack with one unusually long text line,
// surrogate pairs, blank lines and a final newline. No clipboard or disk I/O.
void checkWrap() {
    auto& text=session.contents.text;
    text=L"\n\n";
    for(int n=0;text.size()<previewTextLimit-60;++n)
        text+=L"文件_"+std::to_wstring(n)+L" \U0001F4C2 Kaelo, 演示数据 \t ";
    text+=L"\n\n小结\n";
    viewer::ReaderView view;
    auto reflow=[&](float width) {
        const auto start=Session::Clock::now();
        view.wrap(width);
        return std::chrono::duration<double,std::milli>(Session::Clock::now()-start).count();
    };
    auto check=[&] {
        size_t at=0, number=0;
        for(const auto& line:view.lines) {
            if(line.number) {
                require(line.number==++number,"source line number");
                if(number>1) require(at<text.size() && text[at++]==L'\n',"line break");
            }
            require(at==line.start && at+line.length<=text.size(),"contiguous line ranges");
            const auto part=std::wstring_view(text).substr(at,line.length);
            if(!part.empty()) {
                require(!IS_LOW_SURROGATE(part.front()) && !IS_HIGH_SURROGATE(part.back()),"split UTF-16 pair");
                require(measure(utf8(part),float(view.fontSize))<=view.width+1,"text extends past edge");
            }
            at+=line.length;
        }
        require(at==text.size() && number==6,"preserve blank lines and trailing newline");
    };
    std::array<double,5> first{},resize{};
    for(int i=0;i<5;++i) {
        view={};
        resetWidths();
        first[i]=reflow(608);
        resize[i]=reflow(331);
    }
    std::sort(first.begin(),first.end());
    std::sort(resize.begin(),resize.end());
    std::cout<<"text units "<<text.size()<<" first wrap median "<<first[2]<<" ms, resize median "
             <<resize[2]<<" ms\n";
    check();
    view.find("KAeLo");
    require(view.matches.size()>100,"find across soft wraps");
    view.current=view.matches.size()-1;
    view.fontSize=24;
    reflow(525);
    check();
    require(view.offset>2000,"retain active match after font change");
    view.fontSize=12;
    reflow(1180);
    check();
}
