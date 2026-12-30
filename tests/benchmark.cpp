#include "session.hpp"
#include <cstring>
#include <iostream>
#include <iomanip>
#include <random>

// Deterministic workloads. No device handles, temporary files, or user data.
namespace {
using namespace kaelo;
using Clock = std::chrono::steady_clock;
constexpr size_t rows = 250000, MiB = 1024 * 1024;

template<class F> double elapsed(F fn) {
    auto t = Clock::now();
    fn();
    return std::chrono::duration<double,std::milli>(Clock::now()-t).count();
}
template<class F> void median(const char* name, F fn) {
    std::array<double,5> samples{};
    for(auto& sample:samples) sample=fn();
    std::sort(samples.begin(),samples.end());
    std::cout << std::setw(24) << std::left << name << std::fixed << std::setprecision(2)
              << std::right << std::setw(9) << samples[2] << " ms\n";
}

struct Memory : Reader {
    std::vector<Byte> block = std::vector<Byte>(8*MiB);
    u64 size() const override { return 128*MiB; }
    bool read(u64 at,void* dest,size_t n) override {
        const auto pos=at%block.size();
        if(at>size() || n>size()-at || n>block.size()-pos) return false;
        std::memcpy(dest,block.data()+pos,n);
        return true;
    }
};
void scanBench() {
    Memory mem;
    size_t count=0;
    Hooks hooks{[]{return false;},[](u64,u64){},[&](File){++count;}};
    auto run=[&]{return elapsed([&]{carve(mem,hooks);});};
    median("carve 128 MiB zeros",run);
    std::mt19937 rng(1024);
    for(auto& b:mem.block) b=Byte(rng());
    median("carve 128 MiB mixed",run);
    std::cout << "signature hits " << count << '\n';
}
void modelBench() {
    using R=ResultsModel;
    R r;
    std::mt19937 rng(2026);
    r.files.reserve(rows);
    for(size_t i=0;i<rows;++i) {
        const auto size=1024+rng()%40000;
        wstring name=(i%3 ? L"IMG_" : L"资料_") + std::to_wstring(rng()) +
                     (i%5 ? L"_Camera.JPG" : L"_文档.pdf");
        r.files.push_back({std::move(name),size,Origin::Ntfs,{{rng(),size}},{}});
    }
    r.marks.resize(rows);
    r.assessments.resize(rows);
    for(auto& a:r.assessments) a.health=Health(rng()%size_t(Health::Count));
    std::cout << "250000 files, prepare once " << elapsed([&]{r.prepare(true);}) << " ms\n";
    size_t hits=0;
    auto reset=[&]{r.order=R::ScanOrder; r.clearFilter();};
    auto measureSort=[&](const char* label,R::Order order){
        median(label,[&]{
            reset();
            r.order=order;
            auto t=elapsed([&]{r.filter();});
            hits+=r.visible.front();
            return t;
        });
    };
    median("keyword (one edit)",[&]{
        reset();
        r.query="camera.j";
        auto t=elapsed([&]{r.filter();});
        hits+=r.visible.size();
        return t;
    });
    measureSort("sort health",R::BestFirst);
    measureSort("sort size",R::Largest);
    measureSort("sort name",R::NameAsc);
    median("edit after name sort",[&]{
        r.query.clear();
        r.filter();
        r.query="cam";
        auto t=elapsed([&]{r.filter();});
        hits+=r.visible.size();
        return t;
    });
    median("type after name sort",[&]{
        r.category=R::All;
        r.filter();
        r.category=R::Photo;
        auto t=elapsed([&]{r.filter();});
        hits+=r.visible.size();
        return t;
    });
    std::cout << "model checksum " << hits << '\n';
}
}
int main() {
    modelBench();
    scanBench();
}
