#pragma once
#include "controls.hpp"

namespace desktop {
// Keep the panels aligned between pages and center them on tall monitors.
template<class Draw>
inline void pageBody(Ui& u,const string& id,float w,float viewport,Draw draw) {
    const float h=std::clamp(viewport,388.f,804.f);
    const float y=std::max(0.f,std::floor((viewport-h)/2));
    u.stack(id+".viewport").size(w,std::max(viewport,h)).content([&]{
        u.stack(id).position(0,y).size(w,h).content([&]{draw(h);}).build();
    }).build();
}

inline void sectionHeading(Ui& u,const string& id,const string& text,float x,float mid) {
    box(u,id+".accent",x,mid-8,3,16,blue,1.5f);
    label(u,id+".title",text,x+12,mid-16,std::ceil(measure(text,16,true))+4,32,16,ink,true);
}

namespace manual {
enum Page { Start, Modes, Keys, Trim, Source, Preview, Save, Tasks, Missing };
inline Page current=Start;
inline void show(Page page) {
    current=page;
    session.go(Help);
}
}
}
