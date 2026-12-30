#pragma once
#include "controls.hpp"

namespace desktop {
template<class F>
void popupFrame(Ui& u,float sw,float sh,float w,float h,const string& mark,const string& heading,
                bool caution,F content) {
    const float x=std::round((sw-w)/2);
    const float y=std::round(std::max(customFrame?61.f:16.f,(sh-h)/2));
    u.rect("dim").size(sw,sh).zIndex(2000).color("#0E274F58")
        .onScroll([](const core::ScrollEvent&){}).blockPointer().preserveFocusOnPress().build();
    u.stack("dialog").position(x,y).size(w,h).zIndex(2001).content([&]{
        u.rect("dialog.panel").size(w,h).radius(16).color(white).border(1,line)
            .shadow({true,{0,10},34,0,eui::Color("#0F2F5B45")}).blockPointer().preserveFocusOnPress().build();
        box(u,"dialog.tile",22,16,38,38,caution?"#FFF1DC":light,11);
        icon(u,"dialog.mark",mark,30,24,22,caution?amber:blue);
        label(u,"dialog.heading",fit(heading,w-136,19,true),72,12,w-136,46,19,ink,true);
        button(u,"dialog.close","close","",w-55,17,36,36,dismiss,Quiet);
        content();
    }).build();
}
// Keep totals and risk decisions above the scrollable path and notes. Even
// a very long destination must not push the controls under the footer.
inline void restoreOverview(Ui& u,const RestorePlan& plan,float width) {
    const auto& files=plan.planned();
    u.stack("confirm.summary").position(24,68).size(width,68).content([&]{
        box(u,"confirm.band",0,0,width,68,pale,10);
        auto stat=[&](int i,float x,float w,const string& name,const string& value) {
            const string key="stat."+to_string(i);
            if(i) box(u,key+".line",x-15,15,1,38,line);
            label(u,key+".title",name,x,7,w,22,13,sub);
            label(u,i==3?"confirm.hidden":key+".value",fit(value,w,16,true),x,28,w,32,16,
                  i==3?amber:i?blue:ink,true);
        };
        const float edge=width-(files.hidden?130.f:0.f);
        stat(0,16,edge-302,"数据源",display(session.result.source));
        stat(1,edge-256,100,"本次恢复",to_string(files.count)+" 个");
        stat(2,edge-126,116,"总大小",bytes(files.size));
        if(files.hidden) stat(3,width-112,104,"含筛选外文件",to_string(files.hidden)+" 个");
    }).build();

    const auto risk=plan.risks();
    u.stack("confirm.health").position(24,146).size(width,risk?86.f:50.f).content([&]{
        if(!risk) {
            const bool pending=plan.unchecked!=0;
            box(u,"confirm.health.bg",0,0,width,50,pending?light:"#E9F8F5",9);
            icon(u,"confirm.health.icon",pending?"info":"shield",14,15,20,pending?blue:green);
            const auto caption=pending?"未检测 "+to_string(plan.unchecked)+" 个":"已检测所选文件";
            label(u,"confirm.unchecked",caption,43,0,158,50,14,pending?blue:green,true);
            label(u,"confirm.effect",pending?"可先检测文件，也可以直接尝试恢复。":
                  "未发现明显异常，恢复后仍需核对文件内容。",205,0,width-216,50,14,sub);
            return;
        }

        box(u,"confirm.health.bg",0,0,width,86,"#FFF7EB",10);
        icon(u,"confirm.health.icon","warning",14,12,19,amber);
        label(u,"confirm.health.title","检测情况",40,3,60,36,14,ink,true);
        const float cell=(width-108)/4;
        auto metric=[&](int i,const string& id,const string& title,size_t n,const char* color) {
            const auto text=title+" "+to_string(n);
            label(u,id,text,100+i*cell,3,cell,36,13,n?color:sub,n!=0,true);
        };
        metric(0,"confirm.zero","疑似清除",plan.zero,amber);
        metric(1,"confirm.suspect","疑似损坏",plan.suspect,amber);
        metric(2,"confirm.readError","读取失败",plan.errors,"#B8424E");
        metric(3,"confirm.unchecked","未检测",plan.unchecked,blue);
        box(u,"confirm.health.rule",15,41,width-30,1,"#F2E0C8");
        hit(u,"confirm.exclude",7,45,244,37,[]{
            if(prompt) setRestoreScope(!prompt->plan.skipRisk);
        },clear,"#F9EBD7");
        selector(u,"confirm.exclude",15,53,plan.skipRisk,true);
        label(u,"confirm.exclude.label","本次跳过 "+to_string(risk)+" 个风险文件",44,45,202,37,14,ink,true);
        const string effect=!files.count?"已跳过全部文件，请取消跳过或调整勾选。":
            plan.skipRisk?"列表勾选保持不变，下次恢复可重新选择。":
            plan.errors?"将重试读取，仍可能无法保存或打开文件。":"恢复后的文件可能为空或无法正常打开。";
        label(u,"confirm.effect",effect,257,45,width-269,37,13,files.count?sub:amber);
    }).build();
}

inline void promptBody(Ui& u,const Prompt& p,float width) {
    const bool save=!p.destination.empty();
    auto text=[&](const string& id,const string& value,const char* color){
        u.text(id).width(width).text(value).fontSize(save?16.5f:18.f).lineHeight(save?22.f:25.f)
            .wrap().maxWidth(width).color(color).build();
    };
    u.column("dialog.contents").width(width).gap(save?8.f:12.f).content([&]{
        if(save) {
            const auto& files=p.plan.planned();
            u.row("confirm.path.title").width(width).gap(8).content([&]{
                u.stack("confirm.path.icon").size(88,24).content([&]{
                    icon(u,"confirm.folder","folder",0,2,20);
                    label(u,"confirm.caption","保存位置",27,0,61,24,14,ink,true);
                }).build();
                u.text("confirm.path").width(width-96).text(p.destination.u8string()).fontSize(17.5f)
                    .lineHeight(24).wrap().maxWidth(width-96).color(ink).build();
            }).build();
            if(files.count) u.flow("confirm.types").width(width).gap(7).content([&]{
                for(int i=1;i<ResultsModel::TypeCount;++i) {
                    if(!files.types[i]) continue;
                    const auto type=ResultsModel::Type(i);
                    const auto id="confirm.type."+to_string(i);
                    const auto caption=string(typeName(type))+"  "+to_string(files.types[i]);
                    const float itemW=std::ceil(measure(caption,13))+40;
                    u.stack(id).size(itemW,28).content([&]{
                        box(u,id+".bg",0,0,itemW,28,"#F4F7FC",7);
                        fileIcon(u,id+".art",type,6,4,20);
                        label(u,id+".name",caption,31,0,itemW-31,28,13,ink);
                    }).build();
                }
            }).build();
            else label(u,"confirm.none","本次没有要恢复的文件",0,0,width,28,14,sub);
            if(session.result.source.volume)
                text("confirm.safety","开始写入前会核对物理磁盘，禁止恢复到源盘。",amber);
        }
        text("dialog.message",p.body,!save?ink:p.plan.repeated?amber:sub);
    }).build();
}

inline void messageDialog(Ui& u,float sw,float sh) {
    auto& p=*prompt;
    const bool save=!p.destination.empty();
    const float w=std::min(sw-64,save?704.f:p.body.size()>900?744.f:508.f), width=w-48;
    const float top=save?(p.plan.risks()?244.f:208.f):73.f;
    const float extra=top+(save?86.f:95.f);
    const float maxContent=sh-74-extra;
    // Scope changes invalidate this cache. Ordinary wheel events need not
    // measure the whole message, including potentially long license text.
    if(p.measuredWidth!=width) {
        Ui measureUi;
        measureUi.begin();
        promptBody(measureUi,p,width-14);
        measureUi.end();
        p.contentHeight=std::ceil(Ui::measureElementHeight(*measureUi.find("dialog.contents"),width-14));
        p.measuredWidth=width;
    }
    const float vh=std::clamp(p.contentHeight+4,54.f,std::max(54.f,maxContent));
    p.viewport=vh;
    p.offset=std::clamp(p.offset,0.f,std::max(0.f,p.contentHeight-vh));
    const float h=vh+extra;
    popupFrame(u,sw,sh,w,h,p.warning?"warning":save?"save":"info",p.heading,p.warning,[&]{
        if(save) restoreOverview(u,p.plan,width);
        components::scrollView(u,"dialog.text."+to_string(layerId)).size(width,vh).position(24,top)
            .scrollbarWidth(6).scrollbarGap(8).reserveScrollbar().step(58).theme(components::theme::light())
            .offset(p.offset).onChange([](float y){if(prompt) prompt->offset=y;})
            .content([&](Ui& b,float inner,float){promptBody(b,p,inner);}).build();
        box(u,"dialog.rule",24,h-76,width,1,line);
        if(save && p.plan.unchecked) {
            button(u,"confirm.assess","scan","先检测 "+to_string(p.plan.unchecked)+" 项",
                   24,h-58,164,40,[]{reviewBeforeRestore(true);},Soft);
            label(u,"confirm.assess.hint","检测后回到列表，需再次确认恢复。",200,h-58,w-480,40,13,sub);
        } else if(save && p.plan.risks()) {
            button(u,"confirm.review","list","查看已选",24,h-58,120,40,[]{reviewBeforeRestore(false);},Soft);
        }
        if(p.accept) button(u,"dialog.cancel",save?"back":"",save?"重选目录":"取消",
                            w-270,h-58,110,40,dismiss,Plain);
        button(u,"dialog.ok",save?"save":"",p.affirmative,w-148,h-58,124,40,acceptPrompt,Primary,
               save && !p.plan.planned().count);
    });
}
}
