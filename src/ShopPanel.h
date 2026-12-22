#pragma once
#include "CameraMath.h"
#include "ShopSettings.h"

// One world-space plane for both eyes, the controller and both model hands.
// Open level with the player's heading. Leave the merchant's face above the
// top edge. The slight tilt brings the bottom row closer to the player.
namespace ShopPanel {
constexpr unsigned movie=41780;
constexpr float inch=.0254f;
inline bool place(const CameraMath::Matrix& head,float scale,float* axes,unsigned inches=ShopSettings::defaultInches){
    if(!ShopSettings::validDistance(inches))return false;
    if(!(scale>0&&std::isfinite(scale)))return false;
    for(float f:head.m)if(!std::isfinite(f))return false;
    const auto level=CameraMath::HorizontalDirection(head,head);
    const float unit=scale*inch;
    constexpr float tilt=18.f*.01745329252f;
    for(unsigned j=0;j<3;++j){
        const float forward=level.m[8+j],down=level.m[4+j];
        axes[j]=head.m[12+j]+unit*(float(inches)*forward+10*down);
        axes[4+j]=16*unit*level.m[j];
        axes[8+j]=9*unit*(std::sin(tilt)*forward-std::cos(tilt)*down);
    }
    axes[3]=1;axes[7]=16*unit;axes[11]=9*unit;
    return true;
}
}
