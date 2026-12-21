#pragma once
#include <atomic>
#include <cstdint>

// Search is a HUD overlay. Only the loot callbacks inspect native memory.
// Controller polling needs just the presence of a local, live menu.
namespace SearchMenu {
class Session {
    std::atomic<uint32_t> owner{};
    template<class Reader>
    static bool live(const Reader& r,uint32_t id,uint32_t expected){
        uint32_t wrapper{},context{},actor{},table{},player{},local{};
        return id&&r.field(id,8,4,wrapper)&&wrapper&&r.field(id,0x10,4,context)&&context&&
            (!expected||context==expected)&&r.field(context,4,4,actor)&&actor&&
            r.global(0x1a07b1c,table)&&r.field(table,0,4,player)&&r.field(player,4,4,local)&&local==actor;
    }
public:
    bool active()const{return owner.load()!=0;}
    void clear(uint32_t id){owner.compare_exchange_strong(id,0);}
    template<class Reader>
    void opened(const Reader& r,uint32_t id,uint32_t context){
        if(context&&live(r,id,context))owner.store(id);
        else clear(id);
    }
    template<class Reader>
    void updated(const Reader& r,uint32_t id){
        // A close request may precede the update which actually removes the menu.
        if(id&&owner.load()==id&&!live(r,id,0))clear(id);
    }
};
inline Session session;
}
