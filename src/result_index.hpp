#pragma once

#include "scan.hpp"
#include <windows.h>
#include <algorithm>
#include <cwctype>
#include <numeric>
#include <string_view>

namespace kaelo {
// One index per immutable scan. It holds no references into the file array,
// so the worker can move the whole result to the UI after building it.
class ResultIndex {
    using Index = std::uint32_t; // A scan is capped at 250,000 files.
    struct Order {
        std::vector<Index> indices;
        bool descending = false;
        template<class Compare>
        void prepare(size_t count, bool reverse, Compare compare) {
            if (indices.empty()) {
                indices.resize(count);
                std::iota(indices.begin(),indices.end(),0u);
                std::stable_sort(indices.begin(),indices.end(),
                    [&](Index a,Index b){ return reverse ? compare(a,b)>0 : compare(a,b)<0; });
            } else if (reverse != descending) {
                // Reverse key groups, retaining scan order within every tie.
                std::reverse(indices.begin(),indices.end());
                for (auto i=indices.begin(); i!=indices.end();) {
                    auto j=i+1;
                    while(j!=indices.end() && !compare(*i,*j)) ++j;
                    std::reverse(i,j);
                    i=j;
                }
            }
            descending=reverse;
        }
    };
    Order names, sizes, offsets;
    std::wstring folded, previous;
    std::vector<Index> starts;
    std::vector<Byte> hits;

    static wchar_t fold(wchar_t c) {
        if (c<128) return c>=L'A' && c<=L'Z' ? wchar_t(c+32) : c;
        return wchar_t(std::towlower(c));
    }
    static int compareNumber(u64 a,u64 b) { return (a>b)-(a<b); }
public:
    void build(const std::vector<File>& files) {
        *this={};
        // One contiguous buffer instead of one allocation per file. Very
        // long names beyond the budget are folded into reusable scratch.
        constexpr size_t limit=16*1024*1024/sizeof(wchar_t);
        size_t chars=0;
        for (const auto& f:files) {
            if (f.name.size()>limit-chars) break;
            chars+=f.name.size();
        }
        folded.reserve(chars);
        starts.reserve(files.size()+1);
        starts.push_back(0);
        for (const auto& f:files) {
            if (f.name.size()>chars-folded.size()) break;
            folded.append(f.name);
            starts.push_back(Index(folded.size()));
        }
        std::transform(folded.begin(),folded.end(),folded.begin(),fold);
    }
    // Independent of category, status and selection. Extending a search
    // never makes a previously excluded name match.
    const std::vector<Byte>& search(const std::vector<File>& files,std::wstring term) {
        std::transform(term.begin(),term.end(),term.begin(),fold);
        if (term==previous) return hits;
        if (term.empty()) {
            hits.clear();
        } else {
            const bool refine=!previous.empty() && term.find(previous)!=std::wstring::npos;
            hits.resize(files.size());
            std::wstring scratch;
            for (size_t i=0;i<files.size();++i) {
                if (refine && !hits[i]) continue;
                std::wstring_view name;
                if (i+1<starts.size()) {
                    name={folded.data()+starts[i],starts[i+1]-starts[i]};
                } else {
                    scratch=files[i].name;
                    std::transform(scratch.begin(),scratch.end(),scratch.begin(),fold);
                    name=scratch;
                }
                hits[i]=name.find(term)!=std::wstring_view::npos;
            }
        }
        previous=std::move(term);
        return hits;
    }
    const auto& byName(const std::vector<File>& files,bool descending) {
        names.prepare(files.size(),descending,[&](Index a,Index b){
            return CompareStringOrdinal(files[a].name.c_str(),-1,files[b].name.c_str(),-1,TRUE)-CSTR_EQUAL;
        });
        return names.indices;
    }
    const auto& bySize(const std::vector<File>& files,bool descending) {
        sizes.prepare(files.size(),descending,[&](Index a, Index b){
            return compareNumber(files[a].size,files[b].size);
        });
        return sizes.indices;
    }
    const auto& byOffset(const std::vector<File>& files,bool descending) {
        offsets.prepare(files.size(),descending,[&](Index a,Index b){
            return compareNumber(files[a].extents.front().offset,files[b].extents.front().offset);
        });
        return offsets.indices;
    }
};
}
