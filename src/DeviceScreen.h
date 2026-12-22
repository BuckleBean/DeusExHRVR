#pragma once
#include <atomic>
#include <cstdint>

// The camera owns the view. Device movies can open late and overlap the
// return to play. Only their input changes when switching pages.
namespace DeviceScreen {
enum class Page : unsigned { Keypad, Login, Terminal, Emails, Hacking, Security, Shop, Alarm, Count };

// Use the high 24 bits of RenderInfo::coverState and MenuState::pointerEligible.
// Preserve all existing flags and the shared pair layout. A queued picture
// cannot arm a click for a different page, even at the same screen position.
inline constexpr uint32_t Mask=0xffffff00u;
// Only the game knows the native hit coordinates. The companion gates the
// trigger against a current hit and a matching stereo picture.
// A tracked miss is distinct from a missing/stale sample. Only the former
// can start a controller trigger press. These bits never change page identity.
inline constexpr uint32_t Surface=4,Hit=8,Miss=16,Board=32,Pad=64;
// Companion acknowledgement on the same route, independent of right ray hit.
inline constexpr uint32_t TouchReady=128;
inline uint32_t route(uint32_t flags){return flags&(Mask|Surface);}
// Pad with a board hit gives RT to zoom. Pad without either ray result
// reserves input for a close fingertip, including on a hacking board.
inline uint32_t reserveTouch(uint32_t flags){return (flags&~(Hit|Miss))|Pad;}
inline bool touching(uint32_t flags){return (flags&(Surface|Pad|Hit|Miss))==(Surface|Pad);}
inline uint32_t touchPermission(uint32_t flags,uint32_t pictureRoute,bool focused,float trigger){
    return focused&&(flags&Surface)&&(flags&Mask)&&
        route(flags)==pictureRoute&&(touching(flags)||trigger<.05f)?TouchReady:0;
}
inline bool contact(uint32_t flags){return (flags&(Surface|Hit))==(Surface|Hit);}
inline uint32_t tag(uint32_t flags){return flags&Mask;}
inline bool matches(uint32_t menu,uint32_t picture){
    return tag(menu)!=0 && tag(menu)==tag(picture);
}
inline bool enter(bool firstPerson,bool player,bool dialogue,unsigned reasons,int mode){
    return firstPerson && player && !dialogue && reasons==1u && mode==5;
}

inline constexpr unsigned shopMask=1u<<unsigned(Page::Shop);
inline constexpr unsigned alarmMask=1u<<unsigned(Page::Alarm),hackMask=1u<<unsigned(Page::Hacking);
struct Session {
    std::atomic<void*> owners[unsigned(Page::Count)]{};
    std::atomic<uint32_t> serial{};
    std::atomic<bool> live{},alarmEnabled{},alarmVisit{};
    // Lock the live trading view to one owner generation. A replacement,
    // closing page or overlapping device immediately loses input.
    std::atomic<unsigned> shopVisit{};
    bool shopOnly()const{
        if(!owners[unsigned(Page::Shop)].load())return false;
        for(unsigned i=0;i<unsigned(Page::Count);++i)
            if(i!=unsigned(Page::Shop)&&owners[i].load())return false;
        return true;
    }
    bool blocked(bool allowAlarm)const{
        return owners[unsigned(Page::Shop)].load() || (!allowAlarm&&owners[unsigned(Page::Alarm)].load());
    }
    bool blocked()const{
        const auto visit=shopVisit.load();
        return visit?(visit!=tag(serial.load())||!shopOnly()):blocked(alarmEnabled.load());
    }
    // A panel may still be present behind its board. Only this specific
    // combination admits a second owner. Never include a shop or other UI.
    bool boardPages(unsigned pages)const{
        return pages==hackMask||(pages==(hackMask|alarmMask)&&alarmEnabled.load());
    }
    void advance(){
        if(!tag(serial.fetch_add(256u)+256u))serial.fetch_add(256u);
    }
    void movie(Page page,bool opening,void* self){
        if(!self)return;
        auto& owner=owners[unsigned(page)];
        if(opening){
            if(owner.exchange(self)==self)return;
            if(page==Page::Alarm)alarmVisit=true;
        }
        else if(!owner.compare_exchange_strong(self,nullptr))return;
        advance();
    }
    uint32_t pointer()const{return live&&!blocked()?tag(serial.load()):0u;}
    void begin(bool allowAlarm=false,bool shop=false){
        alarmEnabled=allowAlarm;
        alarmVisit=owners[unsigned(Page::Alarm)].load()!=nullptr;
        advance();shopVisit=shop?tag(serial.load()):0u;live=true;
    }
    void reset(){
        live=false;alarmEnabled=false;alarmVisit=false;shopVisit=0;
        for(auto& owner:owners)owner=nullptr;
    }
};
inline Session session;
}
