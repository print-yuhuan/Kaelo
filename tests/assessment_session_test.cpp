#include "session.hpp"
#include "preview_samples.hpp"
#include <cstring>
#include <iostream>

namespace {
using namespace kaelo;
void require(bool ok,const char* msg) {
    if (!ok) throw std::runtime_error(msg);
}
struct SourceStub : Reader {
    std::vector<Byte> data;
    std::atomic<unsigned> reads{0};
    bool fail=false, slow=false;
    u64 size() const override { return data.size(); }
    bool read(u64 pos,void* out,size_t n) override {
        ++reads;
        if(slow) std::this_thread::sleep_for(std::chrono::milliseconds(3));
        if(fail || pos>size() || n>size()-pos) return false;
        std::memcpy(out,data.data()+pos,n);
        return true;
    }
    void add(ResultsModel& r,wstring name,const std::vector<Byte>& bytes) {
        r.files.push_back({name,bytes.size(),Origin::Ntfs,{{data.size(),bytes.size()}},L""});
        data.insert(data.end(),bytes.begin(),bytes.end());
    }
};
void wait(Session& s) {
    for(int i=0;i<3000 && s.busy();++i) {
        s.poll();
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    require(!s.busy(),"job timed out");
}
void navigation() {
    Session s;
    static std::atomic<unsigned> wakes{0};
    s.onComplete=[] { ++wakes; };
    auto& r=s.result;
    r.input=std::make_unique<SourceStub>();
    auto& mem=static_cast<SourceStub&>(*r.input);
    mem.add(r,L"slow.png",std::vector<Byte>(500000,0));
    mem.add(r,L"next.docx",preview_samples::docx());
    mem.add(r,L"final.txt",{'f','i','n','a','l'});
    r.prepare(false);
    mem.slow=true;
    s.inspect(0);
    for(int i=0;i<1000 && !mem.reads;++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    require(mem.reads>0,"preview worker started");
    s.inspect(1);
    s.inspect(2);
    s.go(Help);
    wait(s);
    require(s.page==Help && s.preview==2 && s.contents.text==L"final","latest request only, no forced navigation");
    require(wakes==2,"worker completion wakes the UI once per decode");
    require(r.health(0)==Health::Unchecked && r.health(1)==Health::Unchecked &&
            r.health(2)==Health::Previewable,"stale report must not be applied");
    s.inspect(0);
    s.leavePreview();
    wait(s);
    require(!s.preview && s.contents.header.empty() && r.health(0)==Health::Unchecked,
            "cancel during read cannot reopen preview");
    require(wakes==3,"cancelled work must wake the UI");
    s.inspect(1);
    s.leavePreview();
    s.inspect(0);
    wait(s);
    require(s.preview==0 && r.health(0)==Health::Zero && r.health(1)==Health::Unchecked,
            "request after cancel");
}
void test() {
    Session s;
    auto& r=s.result;
    r.input=std::make_unique<SourceStub>();
    auto& mem=static_cast<SourceStub&>(*r.input);
    mem.add(r,L"test.png",std::vector<Byte>(300000,0));
    mem.add(r,L"test.txt",{'a','b','c'});
    mem.add(r,L"test.docx",preview_samples::docx());
    mem.add(r,L"short.png",{137,80,78,71,13,10,26,10});
    for(int i=0;i<32;++i) mem.add(r,L"other.bin",std::vector<Byte>(17000,1));
    r.marks.resize(r.files.size());
    r.filter();
    r.mark(0,true);r.mark(1,true);
    require(r.selectedUnchecked==2 && r.pendingChecks()==36,"uncached counts");
    r.category=ResultsModel::Photo;
    r.filter();
    s.check(false,true);
    wait(s);
    require(r.health(0)==Health::Zero && r.health(3)==Health::Suspect &&
            r.health(1)==Health::Unchecked && r.selectedRisk==1 && r.selectedUnchecked==1,"visible scope");
    r.hideZero=true; r.filter();
    require(r.visible==std::vector<size_t>({3}) && !r.selectedMatching && r.selected==2,"hidden checks");
    s.checkSelection();wait(s);
    require(r.health(1)==Health::Data && !r.selectedUnchecked && r.selectedRisk==1,"selection includes hidden");
    r.clearFilter();
    r.healthFilter=Health::Zero;r.filter();
    require(r.visible==std::vector<size_t>({0}) && r.hits[ResultsModel::Photo]==1,"zero status facet");
    r.clearFilter();
    const auto readCount=mem.reads.load();
    s.inspect(2);wait(s);
    require(r.health(2)==Health::Previewable && mem.reads==readCount+1,"inspection reuses input");
    s.inspect(0);wait(s);
    require(r.health(0)==Health::Zero && !r.assessments[0].complete &&
            r.assessments[0].sampled==12288 && s.contents.header.size()==4096,"zero preview");
    s.inspect(3);wait(s);
    require(r.health(3)==Health::Suspect,"structural damage");
    s.preview.reset();
    r.sortBy(ResultsModel::BestFirst,ResultsModel::RiskFirst);
    require(r.visible.front()==2,"health sort");
    r.sortBy(ResultsModel::BestFirst,ResultsModel::RiskFirst);
    require(r.visible.front()==0 && r.health(r.visible.back())==Health::Unchecked,"risk first, unchecked last");
    s.check(false,false,2);wait(s);
    require(r.health(2)==Health::Previewable,"recheck keeps previous preview evidence");
    auto report=r.assessments[1];
    noteDamage(report);r.record(1,report);
    s.check(false,false,1);wait(s);
    require(r.health(1)==Health::Suspect && r.selectedRisk==2,"recheck keeps decoder errors");
    mem.data[r.files[1].extents.front().offset]='z';
    s.check(false,false,1);wait(s);
    require(r.health(1)==Health::Data && r.selectedRisk==1,"changed sample invalidates cached evidence");
    r.order=ResultsModel::ScanOrder;
    r.clearFilter();
    mem.slow=true;
    s.check(false,true);
    while(s.done==0 && s.busy()) {
        s.poll(); std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    s.togglePause();
    const auto paused=s.activeSeconds();
    r.query="other";r.filter();
    s.poll();
    require(r.pendingChecks()<32 && r.pendingChecks()>0,"partial results");
    require(s.pause && s.activeSeconds()==paused,"paused time is frozen");
    // Let the active source read finish before checking the pause gate.
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    const auto held=mem.reads.load();
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
    require(mem.reads==held,"no more source reads while paused");
    s.togglePause();
    for(int i=0;i<1000 && mem.reads==held;++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
    require(mem.reads>held && !s.pause,"resume wakes worker");
    s.togglePause();
    s.requestStop();wait(s);
    const auto pending=r.pendingChecks();
    require(pending && pending<32 && s.notice.empty(),"cancel while paused");
    mem.slow=false;
    mem.fail=true;
    s.check(false,true);wait(s);
    require(!s.notice.empty() && r.pendingChecks()==pending-3 &&
            r.byHealth[size_t(Health::ReadError)]==3,"stop on repeated I/O failures");
    mem.fail=false;
    s.check(false,true);wait(s);
    require(!r.pendingChecks() && r.byHealth[size_t(Health::ReadError)]==3,"resume unchecked");
    r.healthFilter=Health::ReadError;r.filter();
    s.check(false,false);wait(s);r.filter();
    require(r.visible.empty(),"retry failed reads");
    r.clearFilter();
    require(!r.pendingChecks() && r.selected==2 && r.selectedRisk==1,"stable counts");
}
}
int main() {
    try {test(); navigation();} catch(const std::exception& ex) {std::cerr<<ex.what()<<'\n';return 1;}
    return 0;
}
