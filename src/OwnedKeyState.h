#pragma once
// Tracks only a synthetic key owned by this mod. A failed key-up must not be
// mistaken for confirmed release when a reader takes input ownership.
namespace OwnedKeyState {
class Key {
    bool down_{};
public:
    bool down()const{return down_;}
    template<class Send> bool sync(bool want,Send&& send){
        if(want==down_)return true;
        if(!send(want))return false;
        down_=want;return true;
    }
};
}
