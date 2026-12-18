#pragma once
#include "HandWheel.h"

// Game-thread only. All paths below are relative to QuickInventory's own
// movie, never a HUD slot. Access through the already checked GFx wrapper.
namespace HandWheel {
struct Movie {
    using Read=bool(*)(void*,const char*,double&);
    using Write=bool(*)(void*,const char*,double);
    struct Property {
        const char* path;
        bool changed{};
        double original{},written{};
        bool Owns(double x)const{return changed&&std::abs(x-written)<.15;}
        bool Set(void* movie,Read read,Write write,double current,double want){
            if(Owns(current)&&std::abs(current-want)<.15)return true;
            if(!Owns(current))original=current;
            if(!write(movie,path,want))return false;
            changed=true;written=want;
            double actual{};
            return read(movie,path,actual)&&Owns(actual);
        }
        void Restore(void* movie,Read read,Write write){
            double current{};
            if(changed&&read(movie,path,current)&&Owns(current))write(movie,path,original);
            changed=false;
        }
    };
    void* owner{};
    void* wrapper{};
    const char* mode="stock";
    bool left{};
    Property parentY{"_root.mainQuickInventory_mc._y"};
    Property legendY{"_root.mainQuickInventory_mc.legend_mc._y"};
    Property y{"_root.mainQuickInventory_mc.wheel_mc._y"};
    Property border{"_root.mainQuickInventory_mc.wheel_mc.wheelBorder_mc._alpha"};
    Property center{"_root.mainQuickInventory_mc.wheel_mc.wheelCenter_mc._alpha"};
    Property image{"_root.mainQuickInventory_mc.wheel_mc.mainImageLoader_mc._x"};
    Property info{"_root.mainQuickInventory_mc.wheel_mc.infoBox_mc._x"};
    int selected=-2;
    double axisX{},axisY{};
    unsigned updates{};
    bool pathSeen{};
    bool clearBackground{};
    unsigned blurSkipped{};
    Session stats{};

    // QuickSelector requests its blur before the movie update. An opening
    // grip is enough on frame one. A pending grip or failed mapping is not.
    bool SkipBlur(void* self,bool eligible)const{
        if(!clearBackground||!eligible||!self||self!=owner)return false;
        std::lock_guard lock(guard);
        return session.running&&session.draw.anchor.diameter>0&&!session.failed;
    }

    void Finish(void* live,Read read,Write write,uint64_t now,const char* fallback=nullptr){
        if(!owner)return;
        stats=Close(now);
        if(fallback)mode=fallback;
        else if(!updates)mode="no-update";
        else if(!stats.draw.anchor.diameter)mode="no-anchor";
        else if(!stats.parked)mode="not-ready";
        if(wrapper&&wrapper==live){
            for(auto p:{&info,&image,&center,&border,&y,&legendY,&parentY})p->Restore(live,read,write);
        }
        owner=wrapper=nullptr;
    }
    static Layout Inventory(void* movie,Read read){
        double n{},w{},end{};
        if(!read(movie,"_root.mainQuickInventory_mc.m_totalItemsCount_num",n)||n<1)
            if(!read(movie,"_root.mainQuickInventory_mc.wheel_mc.selectionWheel_mc.m_amountOfItems_num",n))return {};
        if(!read(movie,"_root.mainQuickInventory_mc.m_weaponItemsData_array.length",w)){
            // Zero can mean either an empty section or one item.
            if(!read(movie,"_root.mainQuickInventory_mc.m_weaponSectionEndIndex_num",end)||end<1)return {};
            w=end+1;
        }
        if(!(w>=0&&w<=n&&n<=64&&int(w)==w&&int(n)==n))return {};
        return {int(w),int(n)};
    }
    void Details(Read read,Write write){
        // Scaleform is a near overlay. Let fingers show through the opaque
        // backing and put the picture and text to the inside of the hand.
        for(auto p:{&border,&center}){
            double a{};
            if(read(wrapper,p->path,a)&&!p->Owns(a)&&a>20)p->Set(wrapper,read,write,a,20);
        }
        for(auto p:{&image,&info}){
            double x{};
            if(read(wrapper,p->path,x)&&!p->Owns(x)&&std::abs(x)<250)
                p->Set(wrapper,read,write,x,x+(left?355:-355));
        }
    }
    void Update(void* live,Read read,Write write,uint64_t now,bool eligible,bool diagnostic){
        ++updates;
        Session state;
        {std::lock_guard lock(guard);state=session;}
        auto stop=[&](const char* why){Finish(live,read,write,now,why);};
        if(!eligible||!state.running)return stop("interrupted");
        if(!state.draw.anchor.diameter){
            if(now>=state.opened&&now-state.opened>250)stop("no-anchor");
            return;
        }
        mode="anchored";
        if(wrapper&&wrapper!=live)return stop("wrapper");
        if(state.failed)return stop("mapping");
        if(state.parked&&now-state.parked>400&&(!state.placed[0]||!state.placed[1]))return stop("no-stereo");
        double x{},home{},px{},py{},sx{},sy{},lx{},ly{};
        if(!live||!read(live,y.path,home)||!read(live,"_root.mainQuickInventory_mc.wheel_mc._x",x)||
           !read(live,"_root.mainQuickInventory_mc.legend_mc._x",lx)||!read(live,legendY.path,ly)||
           !read(live,"_root.mainQuickInventory_mc._x",px)||!read(live,parentY.path,py)||
           !read(live,"_root.mainQuickInventory_mc._xscale",sx)||!read(live,"_root.mainQuickInventory_mc._yscale",sy)){
            if(wrapper||now-state.started>500)stop(live?"paths":"movie");
            return;
        }
        double rootX{},rootY{},rootSX=100,rootSY=100;
        read(live,"_root._x",rootX);read(live,"_root._y",rootY);
        read(live,"_root._xscale",rootSX);read(live,"_root._yscale",rootSY);
        rootSX/=100;rootSY/=100;sx*=rootSX/100;sy*=rootSY/100;
        const double atY=y.Owns(home)?y.original:home;
        const double parentHome=parentY.Owns(py)?parentY.original:py;
        const double legendHome=legendY.Owns(ly)?legendY.original:ly;
        if(!(sx>.15&&sx<5&&sy>.15&&sy<5&&std::abs(x-635.4)<160&&std::abs(atY-335.25)<160))
            return stop("geometry");
        const double top=rootY+parentHome*rootSY;
        const double leftEdge=rootX+px*rootSX;
        Stage stage{float(leftEdge+x*sx),float(top+atY*sy),float(509*sx),float(509*sy)};
        // The authored legend includes the selection and cancel prompts.
        // Center their combined bounds beneath the rim. Keep the clip's
        // animation, localized text and the game's own button icons.
        double inset=151.65,width=1087.7,height=81.8,scale=100;
        read(live,"_root.mainQuickInventory_mc.legend_mc.selection360_mc._x",inset);
        read(live,"_root.mainQuickInventory_mc.legend_mc._xscale",scale);
        read(live,"_root.mainQuickInventory_mc.legend_mc._width",width);
        read(live,"_root.mainQuickInventory_mc.legend_mc._height",height);
        if(!(width>50&&width<2400))width=1087.7;
        if(!(height>5&&height<300))height=81.8;
        Stage legend{float(leftEdge+(lx+inset*scale/100+width*.5)*sx),
            float(top+(legendHome-11.15+height*.5)*sy),float(width*sx),float(width*sy)};
        auto layout=diagnostic?Inventory(live,read):Layout{};
        pathSeen=true;
        wrapper=live;
        {
            std::lock_guard lock(guard);
            if(!session.running)return;
            if(!session.parked)session.parked=now;
            session.draw.stage=stage;session.draw.legend=legend;session.layout=layout;
            tagged=true;
        }
        // Negative screen Y in three separate ranges. The unnamed dark
        // backdrop inherits the parent shift. Only the ring and legend
        // are translated back and projected, each on the same fixed plane.
        if(!parentY.Set(live,read,write,py,parentHome-2*parkPixels/rootSY)||
           !y.Set(live,read,write,home,atY+parkPixels/sy)||
           !legendY.Set(live,read,write,ly,legendHome-parkPixels/sy))return stop("write");
        Details(read,write);
        if(diagnostic){
            double index{};
            if(read(live,"_root.mainQuickInventory_mc.wheel_mc.selectionWheel_mc.m_currentSelection_num",index))
                selected=int(index);
            double ax{},ay{};
            if(read(live,"_root.mainQuickInventory_mc.m_xAxis_num",ax)&&
               read(live,"_root.mainQuickInventory_mc.m_yAxis_num",ay)&&std::abs(ax)+std::abs(ay)>.1){
                axisX=ax;axisY=ay;
            }
        }
    }
};
}
