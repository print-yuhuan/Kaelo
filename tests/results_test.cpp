#include "session.hpp"

#include <algorithm>
#include <iostream>
#include <random>

namespace {
using namespace kaelo;
using R=ResultsModel;
void checkResult(bool ok,int line) {
    if (!ok) throw std::runtime_error("inconsistent results model at line "+std::to_string(line));
}
#define check(expr) checkResult((expr),__LINE__)

// Plain, deliberately uncached reference. Include ties, mixed-case names,
// changing assessment ranks and hidden marks in both sort directions.
void verify(R& r) {
    std::vector<size_t> expected;
    const auto term=lower(wide(r.query));
    size_t selected=0, matching=0, risk=0, checked=0, pending=0;
    u64 size=0;
    decltype(r.hits) hits{};
    decltype(r.byHealth) counts{};
    for(size_t i=0;i<r.files.size();++i) {
        const auto h=r.health(i);
        checked+=h!=Health::Unchecked;
        if(r.marks[i]) {
            ++selected;
            size+=r.files[i].size;
            risk+=atRisk(h);
            pending+=h==Health::Unchecked;
        }
        const bool keyword=lower(r.files[i].name).find(term)!=wstring::npos;
        const bool type=r.category==R::All || r.types[i]==r.category;
        const bool state=(!r.hideZero || h!=Health::Zero) &&
                         (r.healthFilter==Health::Count || r.healthFilter==h);
        const bool include=keyword && (!r.onlySelected || r.marks[i]);
        if(include && type) ++counts[size_t(h)];
        if(include && state) {++hits[R::All];++hits[r.types[i]];}
        check(r.inScope[i]==(include && type));
        check(r.matches[i]==(include && state && type));
        if(r.matches[i]) {expected.push_back(i); matching+=r.marks[i];}
    }
    std::stable_sort(expected.begin(),expected.end(),[&](size_t i,size_t j){
        const auto& a=r.files[i];
        const auto& b=r.files[j];
        switch(r.order) {
            case R::Largest: return a.size>b.size;
            case R::Smallest: return a.size<b.size;
            case R::OffsetAsc: return a.extents[0].offset<b.extents[0].offset;
            case R::OffsetDesc: return a.extents[0].offset>b.extents[0].offset;
            case R::NameAsc: case R::NameDesc:
                return CompareStringOrdinal(a.name.c_str(),-1,b.name.c_str(),-1,TRUE)==
                    (r.order==R::NameAsc?CSTR_LESS_THAN:CSTR_GREATER_THAN);
            case R::BestFirst: case R::RiskFirst:
                if(r.health(i)==Health::Unchecked || r.health(j)==Health::Unchecked)
                    return r.health(i)!=Health::Unchecked;
                return r.order==R::BestFirst?r.health(i)<r.health(j):r.health(i)>r.health(j);
            default: return false;
        }
    });
    check(r.visible==expected && r.byHealth==counts && r.hits==hits);
    check(r.selectedMatching==matching && r.checkedBytes==size && r.selected==selected &&
          r.selectedRisk==risk && r.assessed==checked && r.selectedUnchecked==pending);
}

void scenario() {
    R r;
    std::mt19937 gen(33);
    for(size_t i=0;i<6000;++i) {
        auto name=L"图片_"+std::to_wstring(gen()%100)+(i%3==0 ? L".tXT" : i%2 ? L".JPG" : L".jpg");
        r.files.push_back({name,gen()%10+1,Origin::Ntfs,{{gen()%30,15}},{}});
    }
    r.prepare(true);
    for(size_t i=0;i<r.files.size();++i) {
        r.mark(i,i%4==0);
        r.record(i,{Health(gen()%size_t(Health::Count))});
    }
    for(auto order:{R::NameAsc,R::NameDesc,R::OffsetDesc,R::OffsetAsc,R::Largest,
                    R::Smallest,R::BestFirst,R::RiskFirst,R::NameAsc,R::Largest,R::ScanOrder}) {
        r.order=order;
        r.clearFilter();
        verify(r);
        for (auto term:{"图","图片_","图片_1","图片_11.JPG","g","jpg","tXt","不存在",""}) {
            r.query=term;
            r.filter();
            verify(r);
        }
        r.onlySelected=true;
        r.category=R::Photo;
        r.hideZero=true;
        r.filter();
        verify(r);
        r.healthFilter=Health::Data;
        r.filter();
        verify(r);
        r.record(4,{Health::Data});
        r.filter();
        verify(r);
    }
    r.clearMarks();
    r.clearFilter();
    r.mark(0,true);
    r.order=R::NameDesc;
    r.category=R::Photo;
    r.filter();
    r.chooseRow(30,false);
    r.chooseRow(10,true);
    check(r.selected==22 && r.selectedMatching==21 && r.marks[0]);
    for (size_t i=10;i<=30;++i) check(r.marks[r.visible[i]]);
    r.sortBy(R::Largest,R::Smallest);
    check(!r.anchor);
    r.markMatching(false);
    check(r.selected==1 && r.marks[0]);
    r.clearMarks();
    verify(r);
    // Exceed the folded-name budget. Hits on both sides of its boundary
    // must be found, even after moving a completed scan onto the UI thread.
    R large;
    wstring stem(250,L'A');
    for(unsigned i=0;i<33700;++i)
        large.files.push_back({stem+std::to_wstring(i),10,Origin::Fat,{{i*10ull,10}},{}});
    large.prepare(true);
    r=std::move(large);
    r.query="a33699";
    r.filter();
    check(r.visible==std::vector<size_t>{33699});
    r.query="A0";
    r.filter();
    check(r.visible==std::vector<size_t>{0});
}
}
int main() {
    try {scenario();}
    catch(const std::exception& e) {std::cerr<<e.what()<<'\n'; return 1;}
}
