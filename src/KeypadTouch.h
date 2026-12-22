#pragma once
#include "DeviceSurface.h"
#include "InteractionCurl.h"
#include <algorithm>

// One foreground cursor for the controller ray and both fingertips.
// The game owns hit testing, rollover and click handling on every surface.
namespace KeypadTouch {
using DeviceSurface::Contact;
using DeviceSurface::Source;
using DeviceSurface::Sample;
using CameraMath::Matrix;
inline std::atomic<bool> enabled{},haptics{},hackEnabled{};
inline std::atomic<bool> boardEnabled{},panelEnabled{},deviceHaptics{};
inline std::atomic<bool> mailScroll{},shopScroll{},shopCategories{},boardDrag{},computerStop{};
inline std::atomic<bool> shortLift{true};
inline std::atomic<bool> earlyPoint{true};
inline constexpr float inch=.0254f;
struct Reach {
    float start,extended,hide,release;
    float amount(float depth)const{
        return std::clamp((start-depth)/(start-extended),0.f,1.f);
    }
};
inline constexpr Reach reach(bool early){
    return early?Reach{7*inch,5*inch,7*inch,8*inch}:Reach{.12f,.08f,.070f,.105f};
}
inline std::atomic<unsigned> pulses{};
inline bool anyEnabled(){return enabled||boardEnabled||panelEnabled||DeviceSurface::computerTouch||DeviceSurface::shopTouch;}
inline bool keypad(const Source& s){
    return s.tag&&s.wrapper&&s.resource==9622&&s.kind==DeviceSurface::Kind::Monitor&&
        s.meshPose&&!s.displayOnly;
}
inline bool accepts(const Source& s){
    if(!DeviceSurface::touchSurface(s))return false;
    if(s.resource==ShopPanel::movie)return DeviceSurface::shopTouch;
    if(s.resource==9622)return enabled;
    if(s.kind==DeviceSurface::Kind::Board)return boardEnabled;
    if(DeviceSurface::computer(s.resource))return DeviceSurface::computerTouch;
    return panelEnabled; // 9621 laser terminal and 25226 alarm panel
}
inline bool cardEnabled(const Source& s){
    return s.resource==9622?hackEnabled.load():s.resource==9621&&panelEnabled;
}
// The wall movie gets the exact fingertip through DeviceSurface. The separate
// code card (87483) also reads the hidden window cursor, putting Hack over 9.
// Keep that cursor moving above the card for the whole tap, including hover.
inline float cursorY(const Sample& sample){
    const auto& hit=sample.hit;
    if(!sample.finger||sample.hack||!hit.valid())return hit.y;
    if(keypad(sample.source))return .25f+.25f*hit.y;
    // The dedicated terminal's card occupies the top of the HUD.
    if(sample.source.resource==9621&&panelEnabled)return .5f+.25f*hit.y;
    return hit.y;
}
// The code card is coplanar with the keypad, beyond its right edge.
// Convert the visible button rectangle using the same transform as drawing.
struct HackButton {
    float x{},y{},halfX{},halfY{},cursorX{},cursorY{};
    bool contains(const Contact& p,float margin=0)const{
        return halfX>0&&std::abs(p.x-x)<=halfX+margin&&std::abs(p.y-y)<=halfY+margin;
    }
};
inline HackButton button(float left,float top,float width,float height,bool isKeypad=true){
    const float x=isKeypad?767.f:-18.f,y=isKeypad?437.f:97.f;
    if(!(left>=x&&left+width<=x+403&&top>=y&&top+height<=y+153&&width>0&&height>0))return {};
    const auto transform=DeviceSurface::codePlacement(isKeypad);
    const float u=(left+width*.5f)/1280.f,v=(top+height*.5f)/720.f;
    return {.5f+.5f*((2*u-1)*transform.m[0]+transform.m[12]),
            .5f-.5f*((1-2*v)*transform.m[5]+transform.m[13]),
            width/1024.f,height/1024.f,u,v};
}
struct Card {
    unsigned tag{},wrapper{};
    uint64_t tick{};
    HackButton target{};
    bool live(const Source& s,uint64_t now)const{
        return cardEnabled(s)&&s.tag==tag&&s.wrapper==wrapper&&target.halfX>0&&DeviceSurface::recent(tick,now);
    }
};
inline Card card; // guarded with DeviceSurface::guard, no retained movie pointer
inline void observeCard(const Source& s,HackButton target){
    std::lock_guard lock(DeviceSurface::guard);
    if(DeviceSurface::same(s,DeviceSurface::page))card={s.tag,s.wrapper,GetTickCount64(),target};
}
struct Tip {
    Contact hit{};
    float depth{}; // metres in front of the glass
    bool hack{};
    bool keys(bool full=false)const{
        return hit.valid()&&(full||hack||(hit.x>=.16f&&hit.x<=.84f&&hit.y>=.33f&&hit.y<=.975f));
    }
    // Reserve the whole keypad while crossing the gaps between buttons.
    bool overDevice(bool full)const{
        return hit.valid()&&(full||(hit.x>=.06f&&hit.x<=.94f&&hit.y>=.20f));
    }
};
struct Frame {Source source{};uint64_t tick{};Tip tips[2]{};float scale{316.f};};
inline Frame latest; // guarded with DeviceSurface::guard

// Work in world coordinates after the handedness mirror, like the skin.
inline Tip project(const Source& s,const Matrix& skin,const ModelHandAlignment::V& bind,float scale){
    using DeviceSurface::dot;
    const auto a=s.axes,u=a+4,v=a+8,m=skin.m;
    const float n[]={u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]};
    const float uu=dot(u,u),vv=dot(v,v),len=std::sqrt(dot(n,n));
    if(!(scale>0&&std::isfinite(scale)&&len>0))return {};
    float delta[3];
    for(int j=0;j<3;++j)delta[j]=(m[12+j]-a[j])+float(bind[0]*m[j]+bind[1]*m[4+j]+bind[2]*m[8+j]);
    return {{.5f+.5f*dot(delta,u)/uu,.5f-.5f*dot(delta,v)/vv,0},dot(delta,n)/(len*scale)};
}
inline Tip point(const Source& s,Matrix* palette,unsigned count,const InteractionCurl::Definition& grip,
                 bool left,float scale,HackButton target={}){
    if(!palette||!grip.valid||grip.palm!=(left?101u:130u)||(count!=162&&count!=223))return {};
    const auto& palm=palette[grip.palm];
    // Distal index vertex, shared by the 162 and 223 bone meshes.
    const ModelHandAlignment::V vertex{left?251.29735:-251.29735,-41.08890,370.69217};
    auto rest=project(s,palm,vertex,scale);
    const bool early=earlyPoint;
    const auto range=reach(early);
    const bool wall=rest.hit.x>-.15f&&rest.hit.x<1.15f&&rest.hit.y>(keypad(s)?.1f:-.15f)&&rest.hit.y<1.15f;
    if(!(rest.depth>-.065f&&(wall||target.contains(rest.hit,.1f))))return {};
    if(!early&&rest.depth>=range.start)return {};
    // A tracked withdrawal can release the ray immediately, even when
    // the next pose skips over the entire return band.
    if(early&&rest.depth>range.release)return {{},rest.depth};
    // Reject a hand approaching backwards or edge-on. Use the knuckle's
    // actual distance from the glass for the native contact query.
    const float distance=project(s,palm,grip.pivots[10],scale).depth*scale;
    if(!(distance-rest.depth*scale>5.f))return {};
    rest.hit.distance=distance;
    // Only start the earlier pose where the cursor can actually yield.
    if(early&&!rest.overDevice(!keypad(s))&&!target.contains(rest.hit))return {};
    auto pointing=grip;
    for(int i=9;i<=11;i++)pointing.target[i]={0,0,0,1};
    const float amount=range.amount(rest.depth);
    if(!InteractionCurl::Apply(palette,count,pointing,amount))return {};
    // During the blend the extended tip is only a proximity
    // estimate. Never use a partially extended finger to issue a click.
    auto tip=amount<1.f?rest:project(s,palette[grip.palm+12],vertex,scale);
    tip.hit.distance=distance;
    if(target.contains(tip.hit)){
        tip.hack=true;
        tip.hit={target.cursorX,target.cursorY,distance};
    }
    return tip;
}
// Take up shallow overshoot as a rigid motion, never a stretched finger.
// Keep raw tracking for taps, drag and lift. Fade out on deep pass-through.
inline void stopAtGlass(const Source& s,const Tip& tip,Matrix* palette,unsigned palm,float scale){
    if(!computerStop||(!DeviceSurface::computer(s.resource)&&s.resource!=ShopPanel::movie)||!tip.hit.valid()||
       !(tip.depth<0&&tip.depth>-.065f&&scale>0&&std::isfinite(scale)))return;
    const auto u=s.axes+4,v=s.axes+8;
    const float normal[]={u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0]};
    const auto length=std::sqrt(DeviceSurface::dot(normal,normal));
    if(!(length>0&&std::isfinite(length)))return;
    const float edge=std::min({tip.hit.x,1-tip.hit.x,tip.hit.y,1-tip.hit.y});
    const float lift=std::min({-tip.depth,.018f,.065f+tip.depth,.45f*edge})*scale/length;
    for(unsigned bone=palm-1;bone<=palm+15;++bone)
        for(int j=0;j<3;++j)palette[bone].m[12+j]+=lift*normal[j];
}
inline void pose(unsigned tag,uint64_t tick,unsigned tracked,float scale,Matrix* palette,unsigned count,
                 const InteractionCurl::Definition& right,const InteractionCurl::Definition& left){
    const auto now=GetTickCount64();
    const auto s=DeviceSurface::current(tag,now);
    if(!accepts(s)||!DeviceSurface::recent(tick,now))return;
    HackButton target{};
    if(cardEnabled(s)){
        std::lock_guard lock(DeviceSurface::guard);
        if(card.live(s,now))target=card.target;
    }
    Frame frame{s,tick};frame.scale=scale;
    if(tracked&Transport::HeadTracked){
        if(tracked&Transport::RightTracked)frame.tips[0]=point(s,palette,count,right,false,scale,target);
        if(tracked&Transport::LeftTracked)frame.tips[1]=point(s,palette,count,left,true,scale,target);
        stopAtGlass(s,frame.tips[0],palette,right.palm,scale);
        stopAtGlass(s,frame.tips[1],palette,left.palm,scale);
    }
    std::lock_guard lock(DeviceSurface::guard);
    if(DeviceSurface::same(s,DeviceSurface::page))latest=frame;
}

inline bool canSlide(const Source& s){
    return (s.resource==9582&&mailScroll)||(s.resource==ShopPanel::movie&&shopScroll);
}
// A wheel step can change the selected row. Start measuring only
// after the normal press, and require several samples of deliberate motion.
struct Slide {
    Tip mark{};
    uint64_t tick{},lastMove{};
    float travel{},across{};
    bool scrolling{},changedCategory{};
    int step(const Tip& tip,const Frame& f,int& category){
        if(changedCategory)return 0; // one category per contact, even on reversal
        if(f.tick<=tick)return 0; // multiple menu updates can share one pose
        tick=f.tick;
        const float height=2*f.source.axes[11]/f.scale;
        const float dy=(tip.hit.y-mark.hit.y)*height;
        if(!scrolling){
            // Accumulate small movements from the last meaningful position.
            // Measure both axes in inches on the physical panel.
            const float dx=(tip.hit.x-mark.hit.x)*2*f.source.axes[7]/f.scale;
            const float dz=tip.depth-mark.depth;
            const float other=std::max(std::abs(dx),std::abs(dz));
            if(std::max(std::abs(dy),other)<inch/16)return 0;
            mark=tip;
            if(std::abs(dy)<=other){
                travel=0;
                // The shop alone has a horizontal action. Require an inch of
                // clearly sideways travel. Depth, diagonals and drift cancel it.
                if(f.source.resource!=ShopPanel::movie||!shopCategories||
                   std::abs(dx)<=1.5f*std::max(std::abs(dy),std::abs(dz))){
                    across=0;return 0;
                }
                if(!DeviceSurface::recent(lastMove,tick)||dx*across<0)across=0;
                lastMove=tick;
                across+=std::clamp(dx,-inch/4,inch/4);
                if(std::abs(across)>=inch){
                    changedCategory=true;
                    category=across<0?1:-1; // drag the next category in from the right
                }
                return 0;
            }
            across=0;
            if(!DeviceSurface::recent(lastMove,tick)||dy*travel<0)travel=0;
            lastMove=tick;
            // Even a large jump counts for at most a quarter inch. A single
            // pose, a pause or a rebound cannot turn a tap into a scroll.
            travel+=std::clamp(dy,-inch/4,inch/4);
            if(!(std::abs(travel)>=.75f*inch))return 0;
            scrolling=true;
        }else{
            constexpr float stride=.5f*inch;
            if(!(std::abs(dy)>=stride))return 0;
            mark.hit.y+=std::copysign(stride,dy)/height;
        }
        return dy>0?1:-1;
    }
};
struct Action {Sample sample{};int hand{-1};bool down{},clearHack{};int wheel{},category{};};
struct State {
    Source source{};
    Tip last[2]{};
    bool armed[2]{},yielded[2]{},tapped[2]{};
    int owner{-1};
    enum Phase {Hover,Waiting,Release,SlideNext,SlideRelease,Scrolling,BoardHold} phase{};
    Slide slide{};
    bool moved{};
    bool holding()const{return phase==BoardHold||phase==Release||phase==SlideRelease;}
    Sample pinned{};
    uint64_t tick{},nearTick{};
    bool reserved()const{return nearTick!=0;}
    Action step(const Frame& f,uint64_t now,bool delivered,bool allow=true){
        if(!DeviceSurface::touchSurface(f.source)||!DeviceSurface::recent(f.tick,now)){*this={};return {};}
        if(!DeviceSurface::same(source,f.source)||!DeviceSurface::recent(tick,now)){
            *this={};source=f.source;
        }
        tick=f.tick;
        int first=-1,nearest=-1;
        constexpr float press=.002f,approach=.016f,hover=.055f;
        const float repeat=shortLift?.008f:approach;
        // Separate pointer ownership from contact. Keep the ray out through
        // a lift, edge crossing or brief loss, without inventing a fingertip.
        const bool full=!keypad(source);
        const auto range=reach(earlyPoint);
        const auto close=[&](const Tip& t){
            return t.overDevice(full)&&t.depth<=(reserved()?range.release:range.hide);
        };
        if(close(f.tips[0])||close(f.tips[1])){
            if(allow||reserved())nearTick=tick;
        }else if(tick-nearTick>=90||f.tips[0].depth>range.release||f.tips[1].depth>range.release)nearTick=0;
        for(int i=0;i<2;i++){
            const auto& t=f.tips[i];
            if(!t.keys(full)||t.depth>hover)yielded[i]=false;
            else if(!allow)yielded[i]=true;
            if(!allow||!reserved()||!t.keys(full)||t.depth>.08f||yielded[i]){
                armed[i]=tapped[i]=false;last[i]={};continue;
            }
            // A 9 and a Hack sample can have almost identical cursor
            // coordinates. Never carry an approach across the two surfaces.
            if(t.hack!=last[i].hack)armed[i]=false;
            // After a confirmed tap the same finger can lift and press
            // again without leaving the key. Never repeat while held.
            if(t.depth>=(tapped[i]?repeat:approach))armed[i]=true;
            if(t.depth<=press){
                // Keep the same lateral tolerance in world units on a
                // wide board as on the small keypad. Reject tracking jumps.
                const float dx=(t.hit.x-last[i].hit.x)*source.axes[7];
                const float dy=(t.hit.y-last[i].hit.y)*source.axes[11];
                if(armed[i]&&last[i].depth>press&&last[i].depth-t.depth<.065f&&
                   (full?std::hypot(dx,dy)<7.2f:std::hypot(t.hit.x-last[i].hit.x,t.hit.y-last[i].hit.y)<.18f)&&
                   (first<0||i==owner))first=i;
                armed[i]=false; // consume both crossings, never queue the second
            }
            last[i]=t;
            if(t.depth<=hover&&(armed[i]||i==owner)&&
               (nearest<0||t.depth-(i==owner?.006f:0.f)<f.tips[nearest].depth-(nearest==owner?.006f:0.f)))nearest=i;
        }
        if(!allow||!reserved()){phase=Hover;owner=-1;return {};}
        if(phase!=Hover){
            // Retain the start point until the game has sampled it. Only the
            // board's native held-drag handler follows subsequent positions.
            if(!DeviceSurface::recent(pinned.tick,now)||!f.tips[owner].hit.valid()||
               pinned.hack!=f.tips[owner].hack){
                phase=Hover;owner=-1;return {};
            }
            const auto& tip=f.tips[owner];
            const auto& hit=tip.hit;
            const bool lifted=tip.depth>=std::min(.005f,repeat);
            if(phase==Release){
                const Action up{pinned,owner,false};
                phase=Hover;
                // A quick repeat can cross the glass while the last tap is
                // still owed button-up. Finish that release at its own point.
                if(canSlide(source)&&first==owner){
                    pinned={source,hit,tick,true};
                    phase=SlideNext;
                }
                return up;
            }
            if(phase==BoardHold){
                // The game's 1580 x 870 canvas interprets a release within
                // ten pixels of the press as Select. Filter tremor before pan.
                const float dx=(hit.x-pinned.hit.x)*1580,dy=(hit.y-pinned.hit.y)*870;
                if(lifted||!boardDrag||std::abs(dx)>240||std::abs(dy)>240){
                    phase=Hover;return {pinned,owner,false};
                }
                if(std::max(std::abs(dx),std::abs(dy))>13)moved=true;
                if(moved)pinned.hit=hit;
                pinned.tick=tick;
                return {pinned,owner,true};
            }
            if(phase==SlideNext){
                // The last native query belonged to the previous release,
                // even if both taps shared a clock tick and coordinates.
                delivered=false;
                phase=Waiting;
            }
            if(phase==SlideRelease||phase==Scrolling){
                // Keep the cursor at the original point of contact. Never
                // turn the motion of a withdrawing finger into a wheel step.
                if(!(tip.depth<=press)||!canSlide(source)||!(f.scale>0&&std::isfinite(f.scale))){
                    phase=Hover;return {pinned,owner,false};
                }
                phase=Scrolling;
                if(!delivered)return {pinned,owner,false};
                pinned.tick=tick;
                Action action{pinned,owner};
                action.wheel=slide.step(tip,f,action.category);
                return action;
            }
            if(delivered){
                phase=source.kind==DeviceSurface::Kind::Board&&boardDrag&&!lifted?BoardHold:Release;
                // A swipe always starts with the normal confirmed tap and haptic.
                // Only measure movement after that click.
                if(canSlide(source)&&tip.depth<=press){
                    phase=SlideRelease;pinned.tick=tick;
                    slide={tip,tick};
                }
                moved=false;
                // The hand can already be lifting when the query arrives.
                if(f.tips[owner].keys(full)&&f.tips[owner].depth<=.08f){
                    tapped[owner]=true;
                    if(f.tips[owner].depth>=repeat)armed[owner]=true;
                }
            }
            return {pinned,owner,delivered};
        }
        owner=first>=0?first:nearest;
        if(owner<0)return {};
        Sample sample{source,f.tips[owner].hit,f.tick,true};
        sample.hack=f.tips[owner].hack;
        if(first>=0){pinned=sample;phase=Waiting;}
        return {sample,owner,false};
    }
};
inline State gesture; // only under GamepadBridge's menu lock
inline Action read(unsigned tag,uint64_t now,bool allow){
    if(!tag||!anyEnabled()){gesture={};return {};}
    std::lock_guard lock(DeviceSurface::guard);
    const auto& page=DeviceSurface::page;
    const auto& driven=DeviceSurface::driven;
    if(tag!=page.tag||tag!=DeviceScreen::session.pointer()||!accepts(page)||!DeviceSurface::recent(page.tick,now)||
       !DeviceSurface::same(page,latest.source)){gesture={};return {};}
    auto frame=latest;
    if(page.resource==ShopPanel::movie){
        if(!DeviceSurface::shopReady||!DeviceSurface::recent(DeviceSurface::shopShown,now)){
            gesture={};return {};
        }
        if(!(DeviceSurface::shopHands&Transport::RightTracked))frame.tips[0]={};
        if(!(DeviceSurface::shopHands&Transport::LeftTracked))frame.tips[1]={};
    }
    if(!card.live(page,now)){
        for(auto& tip:frame.tips)if(tip.hack)tip={};
    }
    auto action=gesture.step(frame,now,driven.finger&&driven.delivered&&driven.tick==gesture.pinned.tick&&
        driven.hack==gesture.pinned.hack&&driven.hit.x==gesture.pinned.hit.x&&driven.hit.y==gesture.pinned.hit.y,allow);
    action.clearHack=allow&&driven.hack&&action.hand<0&&gesture.reserved();
    return action;
}
}
