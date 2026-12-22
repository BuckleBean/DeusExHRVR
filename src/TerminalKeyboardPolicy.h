#pragma once
#include <cstdint>
#include <cmath>

namespace TerminalKeyboard {
// One native movie input pass: Move, button edges, then Advance. Never keep a
// movie alive or dereference a cached movie. A new Move invalidates old work.
struct ClickQueue {
    uintptr_t movie{};uint64_t tick{};
    void move(){movie=0;}
    void press(uintptr_t m,uint64_t now){movie=m;tick=now;}
    bool take(uintptr_t m,uint64_t now){
        if(movie!=m)return false;
        movie=0;return now>=tick&&now-tick<=250;
    }
};
inline bool Preserve(bool identified,bool validState,double state){
    // LOGIN=0 is set before the opening tween. The visible flag is set only
    // when that tween completes, too late to protect opening from a mode swap.
    return identified&&validState&&state==0;
}
// Both 9580 movies use the same passwordBox_mc artwork. The backing strip
// extends under enter_btn. The text bounds also overlap it by 0.55 units.
// Stop at the preceding whole unit to absorb rounding at x=94.65.
inline bool LoginFieldFace(double x,double y){
    return x>=-181.15&&x<94&&y>=8.5&&y<65.6;
}
// Movie 9580 KeyValidate bitmap: texture origin (-32.2,-0.7), face
// x=36..220/y=70..125 plus x=165..220/y=4..125. Insets exclude
// transparent margin and rounded corners; local mouse coordinates follow tween/scale.
inline bool EnterFace(double x,double y){
    return std::isfinite(x)&&std::isfinite(y)&&
        ((x>=4&&x<187&&y>=70&&y<123)||(x>=134&&x<187&&y>=5&&y<123));
}
// Adapter supplies movie-local hit tests and native actions. No password access,
// screen-resolution assumptions or synthetic keyboard events. Enter uses its
// verified L-shaped face, not the transparent area of its bitmap rectangle.
template<class Api> bool Click(Api& api){
    double x{},y{};
    if(!api.ready()||!api.mouse(x,y)||!std::isfinite(x)||!std::isfinite(y))return false;
    // Verified buildKeyboard layout: rows 0..3, at most ten columns.
    for(unsigned row=0;row<4;++row)for(unsigned col=0;col<10;++col)
        if(api.keyHit(row,col,x,y))return api.keyCharacter(row,col);
    if(api.enterHit())return api.character("\n");
    if(api.hit("buttonLT",x,y))return api.character("\b");
    if(api.hit("buttonB",x,y))return api.button(66);
    if(api.hit("buttonA",x,y))return api.button(65);
    return false; // Background and password field clicks cannot dismiss/focus it.
}
}
