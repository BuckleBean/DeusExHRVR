#pragma once
// Serialized raw-input release gates. No hooks or game calls.
#include <cstdint>
#include <limits>

namespace SecretaryExperiment {
struct PhysicalPad {
    std::uint16_t buttons{};
    std::uint8_t leftTrigger{},rightTrigger{};
    std::int16_t lx{},ly{},rx{},ry{};
};
struct InputThresholds {
    std::uint8_t trigger;
    std::uint16_t stickRadius; // Supplied policy, not a claimed engine threshold.
};
class PageInputOwner {
    struct Gate {
        std::uint16_t buttons{};
        bool left{},right{},leftStick{},rightStick{};
        static bool moved(std::int16_t x,std::int16_t y,InputThresholds t) {
            const std::int64_t a=x,b=y,r=t.stickRadius;
            return a*a+b*b>r*r;
        }
        void add(const PhysicalPad& p,InputThresholds t) {
            buttons|=p.buttons;
            left|=p.leftTrigger>t.trigger;right|=p.rightTrigger>t.trigger;
            leftStick|=moved(p.lx,p.ly,t);rightStick|=moved(p.rx,p.ry,t);
        }
        PhysicalPad filter(PhysicalPad p,InputThresholds t) {
            buttons&=p.buttons;
            left=left && p.leftTrigger>t.trigger;
            right=right && p.rightTrigger>t.trigger;
            leftStick=leftStick && moved(p.lx,p.ly,t);
            rightStick=rightStick && moved(p.rx,p.ry,t);
            p.buttons=static_cast<std::uint16_t>(p.buttons & ~buttons);
            if(left)p.leftTrigger=0;if(right)p.rightTrigger=0;
            if(leftStick)p.lx=p.ly=0;if(rightStick)p.rx=p.ry=0;
            return p;
        }
    };
    InputThresholds thresholds_;
    Gate opening_{},exit_{};
    std::uint64_t serial_{},owner_{};
    bool unavailable_{};
public:
    struct Routed {PhysicalPad gameplay{},page{};};
    explicit PageInputOwner(InputThresholds thresholds):thresholds_(thresholds){}
    PageInputOwner(const PageInputOwner&)=delete;
    PageInputOwner& operator=(const PageInputOwner&)=delete;
    // Caller must clear pending tap/hold/synthetic actions before setting this
    // precondition. This boolean is not proof that a game adapter did so.
    std::uint64_t begin(PhysicalPad raw,bool enabled,bool pendingActionsCleared) {
        if(!enabled || !pendingActionsCleared || owner_ ||
           serial_==std::numeric_limits<std::uint64_t>::max())return 0;
        owner_=++serial_;opening_={};opening_.add(raw,thresholds_);
        exit_.add(raw,thresholds_);return owner_;
    }
    Routed sample(PhysicalPad raw,std::uint16_t pageButtons,bool pageTriggers=false) {
        if(unavailable_){
            // A returning source must release whatever it now holds, including
            // controls first pressed during the gap. A gap is not a release.
            exit_.add(raw,thresholds_);
            if(owner_)opening_.add(raw,thresholds_);
            unavailable_=false;
        }
        auto game=exit_.filter(raw,thresholds_);
        if(!owner_)return {game,{}};
        exit_.add(raw,thresholds_);
        auto page=opening_.filter(raw,thresholds_);
        page.buttons&=pageButtons;
        if(!pageTriggers)page.leftTrigger=page.rightTrigger=0;
        // Page sticks are deliberately not routed until native mapping is known.
        page.lx=page.ly=page.rx=page.ry=0;
        return {{},page};
    }
    bool end(std::uint64_t token,PhysicalPad current) {
        if(!token || token!=owner_)return false;
        exit_.add(current,thresholds_);owner_=0;return true;
    }
    std::uint64_t owner() const {return owner_;}
    void holdUntilReleased(PhysicalPad raw){exit_.add(raw,thresholds_);}
    // Use instead of sample({}) for stale/disconnected input. No gate advances.
    Routed unavailable(){unavailable_=true;return {};}
};
}
