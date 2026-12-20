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
inline uint32_t route(uint32_t flags){return flags&(Mask|Surface);}
inline bool contact(uint32_t flags){return (flags&(Surface|Hit))==(Surface|Hit);}
inline uint32_t tag(uint32_t flags){return flags&Mask;}
inline bool matches(uint32_t menu,uint32_t picture){
    return tag(menu)!=0 && tag(menu)==tag(picture);
}
inline bool enter(bool firstPerson,bool player,bool dialogue,unsigned reasons,int mode){
    return firstPerson && player && !dialogue && reasons==1u && mode==5;
}

struct Session {
    std::atomic<void*> owners[unsigned(Page::Count)]{};
    std::atomic<uint32_t> serial{};
    std::atomic<bool> live{};
    bool blocked()const{
        return owners[unsigned(Page::Shop)].load() || owners[unsigned(Page::Alarm)].load();
    }
    void advance(){
        if(!tag(serial.fetch_add(256u)+256u))serial.fetch_add(256u);
    }
    void movie(Page page,bool opening,void* self){
        if(!self)return;
        auto& owner=owners[unsigned(page)];
        if(opening){
            if(owner.exchange(self)==self)return;
        }
        else if(!owner.compare_exchange_strong(self,nullptr))return;
        advance();
    }
    uint32_t pointer()const{return live&&!blocked()?tag(serial.load()):0u;}
    void begin(){advance();live=true;}
    void reset(){
        live=false;
        for(auto& owner:owners)owner=nullptr;
    }
};
inline Session session;
}
