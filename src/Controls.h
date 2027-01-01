#pragma once
#include "Menu.h"
#include <array>

namespace nativefocus {
// Shared by the ViceHook plugin and the optional native VISE companion.
struct Control {
    Menu::Row row;
    Menu::Value Menu::*field;
    const wchar_t* key;
    int low=0,high=1,factory=1;
};
inline constexpr Control controls[]={
    {Menu::Enable,&Menu::enabled,L"Enabled"},
    {Menu::Strength,&Menu::strength,L"NativeStrength",0,100,50},
    {Menu::Markers,&Menu::assist,L"HudMarkers"},
    {Menu::Radius,&Menu::radius,L"RadiusMeters",5,maxRadiusMeters,60},
    {Menu::Shape,&Menu::diamond,L"HudDiamond",0,1,0},
    {Menu::Distance,&Menu::distance,L"HudDistance",0,1,0},
    {Menu::Opacity,&Menu::opacity,L"HudOpacity",10,100,90},
    {Menu::Limit,&Menu::limit,L"HudLimit",1,int(maxDrawn),12},
    {Menu::Cash,&Menu::cash,L"Cash"},
    {Menu::Drugs,&Menu::drugs,L"Drugs"},
    {Menu::Safes,&Menu::safes,L"Safes"},
    {Menu::Important,&Menu::important,L"Important"}
};
using Values=std::array<int32_t,std::size(controls)>;
// 0 = unavailable, 1 = complete, negative = negated mask of failed INI writes.
using Sync=int (*)(int32_t*,uint32_t,bool*,uint32_t);
} // namespace nativefocus
