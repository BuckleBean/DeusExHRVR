#pragma once
// The game replaces its display (swap chain) when its full-screen window gets focus back
// (0x4A4B20: 0x54D440 releases it, 0x54D680 makes another). Pairs are only taken from one
// display, so the pairs have to move to the new one with the game.
namespace DisplayFollow {
// A display made for a window that already had a different one takes its place.
inline bool Replaces(const void* oldChain,const void* oldWindow,const void* newChain,const void* newWindow) {
    return oldChain!=newChain && newWindow && oldWindow==newWindow;
}
// The display pairs are taken from, once newChain has replaced oldChain.
template<class T> T* Owner(T* owner,T* oldChain,T* newChain) {return owner && owner==oldChain?newChain:owner;}
// [VR] DisplayFollow (1 unless turned off) and DisplayFollowLog (0 unless turned on). Read once.
bool Enabled();
bool Log();
}
