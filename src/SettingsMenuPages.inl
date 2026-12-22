// Methods of SettingsMenuDraw. Controls and text stay solid even with a translucent shell.
void Paragraph(const wchar_t* text,int x,int y,int w,int h,COLORREF color=RGB(238,231,213)) {
    auto old=SelectObject(dc,helpFont);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,color);
    RECT r{x,y,x+w,y+h};if(text&&*text&&!DrawTextW(dc,text,-1,&r,DT_LEFT|DT_WORDBREAK|DT_NOPREFIX))drawError=true;SelectObject(dc,old);
}
void Fill(int x,int y,int w,int h,COLORREF color){RECT r{x,y,x+w,y+h};auto b=CreateSolidBrush(color);FillRect(dc,&r,b);DeleteObject(b);}
void Flat(SettingsMenu::Rect r,const wchar_t* value,bool focus,bool enabled=true){
    Fill(r.x,r.y,r.w,r.h,focus?RGB(74,65,36):RGB(30,34,26));
    if(focus)Fill(r.x,r.y,4,r.h,RGB(233,185,79));
    auto old=SelectObject(dc,font);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,enabled?RGB(238,231,213):RGB(140,138,121));
    RECT box{r.x+8,r.y,r.x+r.w-8,r.y+r.h};DrawTextW(dc,value,-1,&box,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS);SelectObject(dc,old);
}
// A value that cycles when selected: arrows at both edges (Claude, December 5; Mark: "Yes, do 2-4").
// Disabled values show no arrows. Drawn outside the label so long values keep their room.
void Choice(SettingsMenu::Rect r,const wchar_t* value,bool focus,bool enabled=true){
    Flat(r,value,focus,enabled);if(!enabled)return;
    auto old=SelectObject(dc,font);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(233,185,79));
    RECT left{r.x+16,r.y,r.x+48,r.y+r.h},right{r.x+r.w-48,r.y,r.x+r.w-16,r.y+r.h};
    if(!DrawTextW(dc,L"<",-1,&left,DT_LEFT|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX)||
       !DrawTextW(dc,L">",-1,&right,DT_RIGHT|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX))drawError=true;
    SelectObject(dc,old);
}
void Accent(SettingsMenu::Rect r,const wchar_t* label){
    Fill(r.x,r.y,r.w,r.h,RGB(233,185,79));auto old=SelectObject(dc,font);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(20,24,16));
    RECT box{r.x+8,r.y,r.x+r.w-8,r.y+r.h};DrawTextW(dc,label,-1,&box,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX|DT_END_ELLIPSIS);SelectObject(dc,old);
}
void Main(const SettingsMenu::State& s,const Transport::MenuState& game){
    using namespace SettingsMenu;
    auto hover=[&](Rect r){return s.pointer&&r.Has(s.x,s.y);};
    auto control=[&](Rect r,const wchar_t* value,bool enabled=true){Flat(r,value,!s.saving&&enabled&&hover(r),enabled&&!s.saving);};
    auto choice=[&](Rect r,const wchar_t* value,bool enabled=true){Choice(r,value,!s.saving&&enabled&&hover(r),enabled&&!s.saving);};
    const wchar_t* help=L"Select a setting to see what it changes.";
    std::wstring weaponHelp;
    const wchar_t* heading=L"SELECTED SETTING";const wchar_t* timing=L"APPLIES AFTER SAVE";
    Text(s.tab==TabWheel?L"CONTROLS / WEAPON WHEEL":s.tab==TabGestures?L"CONTROLS / AUG GESTURES":s.tab==TabReading?L"VIEW & HUD / READING":s.tab==TabRoom?L"MOVEMENT / ROOMSCALE":s.tab==TabPointers?L"VIEW & HUD / POINTERS & MENUS":s.tab==TabGrenades?L"CONTROLS / GRENADES":s.tab==TabCamera?L"VIEW & HUD / CAMERA & SCOPE":L"VR SETTINGS",240,60,760,55,true,true);
    if(s.tab<Tabs){
        auto capture=[&](Rect r,FrameCapture::Sequence mode,const wchar_t* label){
            if(!s.captureF8.Armed(mode))control(r,label);
            else if(s.saving)control(r,L"CANCEL F8");
            else Accent(r,L"CANCEL F8");
        };
        capture(CaptureSingle,FrameCapture::Sequence::Single,L"F8 SINGLE");
        capture(CaptureBurst,FrameCapture::Sequence::Burst,L"F8 BURST");
    }
    Flat(Recenter,L"RECENTER",hover(Recenter)&&!s.saving,!s.saving);
    if(game.devEnabled)Flat(DeveloperEntry,L"DEV >",hover(DeveloperEntry)&&!s.saving,!s.saving);
    const wchar_t* names[]={L"MOVEMENT",L"CONTROLS",L"COMBAT",L"VIEW & HUD",L"IMAGE"};
    int active=s.tab==TabRoom?TabMovement:(s.tab==TabCamera||s.tab==TabPointers||s.tab==TabReading)?TabView:(s.tab==TabGrenades||s.tab==TabGestures||s.tab==TabWheel)?TabControls:s.tab;
    for(int i=0;i<Tabs;++i){const auto r=Tab(i);Flat(r,names[i],active==i||(!s.saving&&hover(r)));if(active==i)Accent(r,names[i]);}
    const bool changedTabs[]={
        s.draftPages.on(PlayerPages::Independent)!=s.originalPages.on(PlayerPages::Independent)||s.RoomChanged()||s.draftSnap!=s.originalSnap||s.draft!=s.original||s.draftMovement!=s.originalMovement||s.draftSprint!=s.originalSprint||s.draftResponse!=s.originalResponse||s.draftScale!=s.originalScale||s.draftPages.eyeCm!=s.originalPages.eyeCm,
        s.WheelChanged()||s.GesturesChanged()||s.draftLeftHanded!=s.originalLeftHanded||s.draftSwapSticks!=s.originalSwapSticks||s.draftBindings!=s.originalBindings||s.draftHold!=s.originalHold||s.draftReset||s.draftInteraction!=s.originalInteraction||s.draftThrowAim!=s.originalThrowAim||s.draftThrowMarker!=s.originalThrowMarker,
        s.draftHandHit!=s.originalHandHit||s.draftWeaponHit!=s.originalWeaponHit||s.draftHitSpeed!=s.originalHitSpeed,
        s.draftPages.value(PlayerPages::Avatar)!=s.originalPages.value(PlayerPages::Avatar)||
        s.WristChanged()||s.ReadingChanged()||s.draftMenuPointer!=s.originalMenuPointer||s.draftMenuScroll!=s.originalMenuScroll||s.draftHandHud!=s.originalHandHud||s.draftHudSize!=s.originalHudSize||s.draftQuickBar!=s.originalQuickBar||s.draftCrosshair!=s.originalCrosshair||s.draftHandPointers!=s.originalHandPointers||s.draftScope!=s.originalScope||s.draftLens!=s.originalLens||s.draftSteady!=s.originalSteady||s.draftShadow!=s.originalShadow||s.draftZoom!=s.originalZoom||s.draftCoverFollow!=s.originalCoverFollow||s.draftDialogue!=s.originalDialogue,
        s.ImageChanged()||s.draftBrightness!=s.originalBrightness||s.draftContrast!=s.originalContrast
    };
    for(int i=0;i<Tabs;++i)if(changedTabs[i]){auto r=Tab(i);Fill(r.x+r.w-9,r.y+5,5,5,active==i?RGB(20,24,16):RGB(233,185,79));}
    auto row=[&](int i,const wchar_t* label,const wchar_t* detail,bool changed=false,const wchar_t* when=L"APPLIES AFTER SAVE"){
        const int yRow=(s.tab==TabView||s.tab==TabRoom)?ViewRowY(i):MainRowY(i);
        Fill(220,yRow,820,52,s.helpRow==i?RGB(45,45,30):RGB(24,28,22));
        Text(label,232,yRow,410,52,false,true);
        if(changed)Fill(221,yRow+19,4,14,RGB(233,185,79));
        if(s.helpRow==i){heading=label;help=detail;timing=when;}
    };
    auto number=[&](Rect minus,Rect plus,const wchar_t* value,bool enabled){control(minus,L"-",enabled);Text(value,minus.x+minus.w,minus.y,plus.x-minus.x-minus.w,52,true);control(plus,L"+",enabled);};
    wchar_t value[96]{};
    if(s.tab==TabMovement){
        row(0,L"Turn mode",L"Snap rotates the view in fixed steps.\nSmooth rotates continuously.",s.draftSnap!=s.originalSnap);choice(TurnMode,s.draftSnap?L"SNAP":L"SMOOTH");
        row(1,L"Snap angle",s.draftSnap?L"Degrees rotated by each snap turn.":L"Inactive while Turn mode is Smooth.",s.draft!=s.original);swprintf_s(value,L"%.6g\u00b0",double(s.draft));number(Minus,Plus,value,s.draftSnap);
        row(2,L"Movement direction",L"Choose which tracked direction steers walking.",s.draftMovement!=s.originalMovement);choice(Movement,s.draftMovement==1?L"HEAD":s.draftMovement==3?L"LEFT HAND":s.draftMovement==2?L"RIGHT HAND":L"FROM CONFIG");
        row(3,L"Sprint direction",L"Choose sprint steering independently, or follow the movement setting.",s.draftSprint!=s.originalSprint);choice(Sprint,s.originalSprint?DirectionConfig::SprintLabel(s.draftSprint):L"UNAVAILABLE",s.originalSprint!=0);
        row(4,L"Walking response",L"Gentle and Gentler reduce partial-stick movement. Full deflection still reaches full output.",s.draftResponse!=s.originalResponse);choice(Response,s.draftResponse==2?L"GENTLER":s.draftResponse==1?L"GENTLE":L"NORMAL");
        row(5,L"Scale & Height",L"Adjust world size and player height separately.",s.draftScale!=s.originalScale||s.draftPages.eyeCm!=s.originalPages.eyeCm,L"SAVE, THEN RESUME");control(WorldScale,L"ADJUST  >");
        row(6,L"Roomscale",L"Choose how Jensen follows physical steps, turns and ladder interactions.",s.RoomChanged());
        control(PageLink,L"CONFIGURE  >",s.draftPages.valid());
        const bool independent=s.draftPages.on(PlayerPages::Independent);
        row(7,L"Independent tracking",L"Experimental. Prepare the next view while the game draws. Turn off to restore normal timing.",
            independent!=s.originalPages.on(PlayerPages::Independent),L"SAVE, THEN RESUME");
        choice(MainRow(7),independent?L"ON":L"OFF",s.draftPages.valid());
    }else if(s.tab==TabControls){
        weaponHelp=L"Fire: "+Assigned(TriggerRT,s.draftBindings,game)+L"\nAim: "+Assigned(TriggerLT,s.draftBindings,game)+
            L"\n\nTrigger bindings follow your weapon hand. Custom bindings stay as set.";
        row(0,L"Weapon hand",weaponHelp.c_str(),s.draftLeftHanded!=s.originalLeftHanded);choice(LeftHandedRow,s.leftHandedAvailable?(s.draftLeftHanded?L"LEFT":L"RIGHT"):L"UNAVAILABLE",s.leftHandedAvailable);
        row(1,L"Swap move / turn sticks",L"Swaps the stick axes. Stick-click assignments stay unchanged.",s.draftSwapSticks!=s.originalSwapSticks);choice(SwapSticksRow,s.swapSticksAvailable?(s.draftSwapSticks?L"ON":L"OFF"):L"UNAVAILABLE",s.swapSticksAvailable);
        row(2,L"Button mapping",L"Assign gameplay actions to controller buttons, including tap and hold actions.",s.draftBindings!=s.originalBindings);control(Remap,L"CONFIGURE  >");
        row(3,L"Tap / hold delays",L"Choose how long a button must be held. Configure its tap action in Button mapping.",s.draftHold!=s.originalHold);control(HoldDelaysRow,L"ADJUST  >");
        row(4,L"Interaction method",L"Choose how to select objects. With Both Hands, either hand can select a target when Forgiving Aim is on. Button bindings stay the same.",s.draftInteraction!=s.originalInteraction);
        choice(Interaction,DirectionConfig::Interaction::Label(s.draftInteraction));
        row(5,L"Grenades",L"Choose throw direction and whether to show the landing ring.",s.draftThrowAim!=s.originalThrowAim||s.draftThrowMarker!=s.originalThrowMarker);control(Grenades,L"CONFIGURE  >");
        row(6,L"Aug gestures",L"Use the side grips near your temples or opposite shoulders. Choose each aug separately. Button shortcuts still work.",s.GesturesChanged());
        control(PageLink,L"CONFIGURE  >",s.draftPages.valid());
        const bool available=s.draftImage.wheel.available();
        row(7,L"Weapon wheel",available?L"Choose where the wheel opens and adjust its size. The stick works in both modes.":L"Requires WheelHands in the VR settings file.",s.WheelChanged());
        control(MainRow(7),available?L"CONFIGURE  >":L"UNAVAILABLE",available);
    }else if(s.tab==TabWheel){
        const auto wheel=s.draftImage.wheel;
        const bool on=wheel.mode==WheelSettings::Values::on;
        row(0,L"Hand-centered wheel",L"Open at your weapon hand. Move your hand or the stick to select. Turn off for the original wheel and stick controls.",
            wheel.mode!=s.originalImage.wheel.mode,L"NEXT WHEEL OPEN");
        choice(MainRow(0),on?L"ON":L"OFF");
        row(1,L"Wheel size",on?L"Changes the diameter of the ring and scales the prompts. Hand travel stays the same. Default is 18 inches.":L"Turn on Hand-centered wheel to adjust the size.",
            wheel.inches!=s.originalImage.wheel.inches,on?L"NEXT WHEEL OPEN":L"INACTIVE");
        swprintf_s(value,L"%u in",unsigned(wheel.inches));
        number(MainMinus(1),MainPlus(1),value,on);
    }else if(s.tab==TabGrenades){
        row(0,L"Grenade aim",L"Choose which direction steers grenade throws. Default uses the game's own aim.",s.draftThrowAim!=s.originalThrowAim);choice(ThrowAimRow,s.originalThrowAim?(s.draftThrowAim==2?L"HEAD":s.draftThrowAim==3?L"RIGHT HAND":s.draftThrowAim==4?L"LEFT HAND":L"DEFAULT"):L"UNAVAILABLE",s.originalThrowAim!=0);
        row(1,L"Grenade landing ring",s.draftThrowAim==1?L"Inactive with Default grenade aim. Select Head or a hand to use the landing ring.":L"Hold the throw button to preview the grenade's first landing point.",s.draftThrowMarker!=s.originalThrowMarker);choice(ThrowMarkerRow,s.throwMarkerAvailable?(s.draftThrowMarker?L"ON":L"OFF"):L"UNAVAILABLE",s.throwMarkerAvailable&&s.draftThrowAim!=1);
    }else if(s.tab==TabHands){
        row(0,L"Hand hits",L"Fast empty-hand swings can knock people out. The game's protected characters remain protected.",s.draftHandHit!=s.originalHandHit);choice(HandHitRow,s.originalHandHit?HitLabel(s.draftHandHit):L"UNAVAILABLE",s.originalHandHit!=0);
        row(1,L"Weapon hits",L"Choose Off, Knock out, or Kill enemies for swings with a held weapon.",s.draftWeaponHit!=s.originalWeaponHit);choice(WeaponHitRow,s.originalWeaponHit?HitLabel(s.draftWeaponHit):L"UNAVAILABLE",s.originalWeaponHit!=0);
        row(2,L"Swing speed needed",s.HitsOn()?L"Minimum swing speed for a hit. Lower values require less physical effort.":L"Inactive while both Hand hits and Weapon hits are Off.",s.draftHitSpeed!=s.originalHitSpeed);swprintf_s(value,L"%u.%u m/s",s.draftHitSpeed/10,s.draftHitSpeed%10);number(HitSpeedMinus,HitSpeedPlus,s.originalHitSpeed?value:L"UNAVAILABLE",s.originalHitSpeed&&s.HitsOn());
    }else if(s.tab==TabView){
        row(0,L"HUD placement",L"Place supported HUD pieces on the hands, or keep the game's default HUD.",s.draftHandHud!=s.originalHandHud);choice(HandHud,s.handHudAvailable?(s.draftHandHud?L"HANDS":L"DEFAULT"):L"UNAVAILABLE",s.handHudAvailable);
        row(1,L"HUD size",L"Size of the HUD in front of you. Wrist pieces, scope and in-game menus are unchanged.",s.draftHudSize!=s.originalHudSize);swprintf_s(value,L"%u%%",s.draftHudSize);number(HudSizeMinus,HudSizePlus,s.originalHudSize?value:L"UNAVAILABLE",s.originalHudSize!=0);
        row(2,L"Quickbar",L"Keep the game's quickbar visible or let it hide automatically.",s.draftQuickBar!=s.originalQuickBar);choice(QuickBarRow,s.originalQuickBar?(s.draftQuickBar==2?L"AUTO-HIDE":L"ALWAYS SHOWN"):L"UNAVAILABLE",s.originalQuickBar!=0);
        row(3,L"Crosshair",L"Choose when the cover / third-person aiming crosshair is shown.",s.draftCrosshair!=s.originalCrosshair);choice(CrosshairRow,s.originalCrosshair?CoverCrosshair::Label(s.draftCrosshair):L"UNAVAILABLE",s.originalCrosshair!=0);
        row(4,L"Pointers & menus",L"Hand interaction markers, menu pointing and right-stick scrolling.",s.draftHandPointers!=s.originalHandPointers||s.draftMenuPointer!=s.originalMenuPointer||s.draftMenuScroll!=s.originalMenuScroll);control(Pointers,L"CONFIGURE  >");
        row(5,L"Camera & scope",L"Scope style, zoom, steadying and shadow, cover camera and conversation camera.",s.draftScope!=s.originalScope||s.draftLens!=s.originalLens||s.draftSteady!=s.originalSteady||s.draftShadow!=s.originalShadow||s.draftZoom!=s.originalZoom||s.draftCoverFollow!=s.originalCoverFollow||s.draftDialogue!=s.originalDialogue);control(Camera,L"CONFIGURE  >");
        row(6,L"Reading",L"Choose how you hold and read books, newspapers and pocket secretaries.",s.ReadingChanged());
        control(ViewRow(6),L"CONFIGURE  >",s.draftPages.valid());
        constexpr const wchar_t* views[]={L"HANDS ONLY",L"+ ARMS",L"+ BODY"};
        const unsigned body=s.draftPages.value(PlayerPages::Avatar);
        row(7,L"First-person body",L"Experimental. Adds arms or a full body to tracked hands. Save and resume to switch.",body!=s.originalPages.value(PlayerPages::Avatar));
        choice(ViewRow(7),s.draftPages.valid()?views[body]:L"UNAVAILABLE",s.draftPages.valid());
        const auto layout=s.draftImage.wrist;
        const bool available=WristSettings::Available(layout);
        constexpr const wchar_t* labels[]={L"UNAVAILABLE",L"AUTO",L"STACKED",L"SIDE BY SIDE",L"WRIST ENDS"};
        const wchar_t* detail=!available?L"Wrist layout unavailable.":!s.draftHandHud?L"Set HUD placement to Hands to choose a wrist layout.":
            layout==WristSettings::Auto?L"Hands only uses the wrist ends. Arms and Body use Stacked.":
            layout==WristSettings::Stacked?L"Place the minimap above Mark & Track on the palm side. Applies to all body modes.":
            layout==WristSettings::SideBySide?L"Place a larger minimap beside Mark & Track around the wrist. Applies to all body modes.":
            L"Original wrist ends override from the INI. Choose Auto to use the default for each body mode.";
        row(8,L"Wrist layout",detail,s.WristChanged());
        choice(WristRow,labels[available?layout:0],available&&s.draftHandHud);
    }else if(s.tab==TabRoom||s.tab==TabReading||s.tab==TabGestures){
        using namespace PlayerPages;
        struct Field{const wchar_t* label;const wchar_t* detail;};
        constexpr Field fields[]={
            {L"In-hand reading",L"Hold books and newspapers in your hand. Off puts them in front of you and keeps pocket secretaries in the Media Log."},
            {L"Pocket secretaries",L"Open a message when you collect it. The Media Log keeps a copy either way."},
            {L"From loot",L"Open a looted pocket secretary after you close the loot screen."},
            {L"Gold styling",L"Use gold and ivory for pocket secretaries. Off uses the normal e-book colors."},
            {L"Hide weapon",L"Hide your weapon while you hold a page in that hand."},
            {L"Hide crosshair",L"Hide the crosshair while reading with your weapon hidden."},
            {L"Physical walking",L"Jensen follows physical steps with the stick at rest. Leave room to lean. Watch for ledges."},
            {L"Physical rotation",L"Turn your body to turn Jensen during normal gameplay."},
            {L"Head-centered turns",L"Stick turns pivot around your current head position after you step away from center."},
            {L"Snap realignment",L"Align Jensen with the direction you face when you snap turn."},
            {L"Third-person alignment",L"Center the view when entering a ladder climb or third-person takedown."},
            {L"Left grip on ladders",L"Use left grip to climb when offered. Requires Forgiving Aim and both hands. Use Sprint or an unassigned grip."},
            {L"Right temple",L"Bring your right hand beside your right temple. Leave space between the controller and headset."},
            {L"Left temple",L"Bring your left hand beside your left temple. Leave space between the controller and headset."},
            {L"Left hand to right shoulder",L"Reach across your chest with your left hand and use the left grip."},
            {L"Right hand to left shoulder",L"Reach across your chest with your right hand and use the right grip."},
            {L"Gesture vibration",L"Feel a short buzz when a gesture sends an aug command. The game still checks energy and availability."},
            {L"Device width",L"Set the width of e-books and pocket secretaries in centimeters."},
            {L"Newspaper width",L"Set the width of newspapers in centimeters."},
            {}, // Body view has its own row under View.
            {L"Physical crouching",L"Recenter upright. Lower your head 35 cm to crouch. Rise before using Sprint or button crouch."},
            {L"Follow walking path",L"Match sustained physical steps and follow bends. Keep room to lean when standing."},
            {}, // Independent tracking has its own row under Movement.
            {L"Stabilize walking",L"Reduce world sliding when the game continues a physical step. Keeps normal stick movement."},
        };
        static_assert(sizeof(fields)/sizeof(*fields)==PlayerPages::EyeHeight); // Eye height shares the scale panel.
        for(int i=0;i<s.HelpRows();++i){
            const unsigned k=s.PageOption(i);
            const bool enabled=s.draftPages.enabled(k);
            const bool restart=(game.pageCold&bit(k))&&s.draftPages.on(k);
            const auto detail=enabled?fields[k].detail:(k==PathFollow||k==Stabilize)?L"Turn on Physical walking first.":!s.draftPages.on(InHand)?L"Turn on In-hand reading first.":
                k==HideCrosshair?L"Turn on Hide weapon first.":L"Turn on Pocket secretaries first.";
            row(i,fields[k].label,detail,s.draftPages.value(k)!=s.originalPages.value(k),
                !enabled?L"INACTIVE":restart?L"RESTART GAME":s.tab==TabReading?L"NEXT READING":L"SAVE, THEN RESUME");
            if(PlayerPages::location(k)){
                constexpr const wchar_t* actions[]={L"OFF",L"SMART VISION",L"CLOAK",L"MOVE SILENTLY",L"TYPHOON"};
                choice(MainRow(i),actions[unsigned(assigned(s.draftPages.flags,k))],enabled);
            }else if(k<Device||k==Crouch||k==PathFollow||k==Stabilize)choice(s.tab==TabRoom?ViewRow(i):MainRow(i),s.draftPages.on(k)?L"ON":L"OFF",enabled);
            else{
                swprintf_s(value,L"%u cm",s.draftPages.value(k));
                number(MainMinus(i),MainPlus(i),value,enabled);
            }
        }
        if(s.tab==TabGestures){
            Paragraph(L"Select a row to cycle through augs or Off. Move into place, then squeeze the side grip. Hold for 0.4 seconds for Typhoon.",232,606,810,69);
        }
    }else if(s.tab==TabPointers){
        row(0,L"Hand pointers",L"Show where the selected hands' interaction lines land in the world.",s.draftHandPointers!=s.originalHandPointers);choice(HandPointerRow,s.originalHandPointers?HandPointer::Label(s.draftHandPointers):L"UNAVAILABLE",s.originalHandPointers!=0);
        row(1,L"Menu pointer",s.draftMenuPointer==3?L"The INI has different settings for menus and terminals. Choose On or Off to set both together.":L"Point and click in inventory, map, objectives, computers, keypads and hacking. Off keeps pointing in VR Settings, title, pause and game-over menus.",s.draftMenuPointer!=s.originalMenuPointer);choice(MenuPointerRow,State::MenuOptionLabel(s.draftMenuPointer),s.originalMenuPointer!=0);
        row(2,L"Right stick scrolls",s.draftMenuScroll==3?L"The INI has different scrolling settings. Choose On or Off to set menus and terminals together.":L"Right stick up/down scrolls notes and computers, and zooms maps and hacking. On also stops right-stick view movement at terminals. Off restores normal stick behavior.",s.draftMenuScroll!=s.originalMenuScroll);choice(MenuScrollRow,State::MenuOptionLabel(s.draftMenuScroll),s.originalMenuScroll!=0);
    }else if(s.tab==TabCamera){
        row(0,L"Scope",L"Raise the gun to your eye to scope. Lens: the magnified picture sits in the scope on the gun. Full view: the scope fills the headset. Off: no raise-to-eye scope.",s.draftScope!=s.originalScope||s.draftLens!=s.originalLens);choice(ScopeRow,s.scopeAvailable?(!s.draftScope?L"OFF":s.LensDrafted()?L"LENS":L"FULL VIEW"):L"UNAVAILABLE",s.scopeAvailable);
        row(1,L"Scope zoom",s.draftScope?L"Magnification of the scope. The menu minimum avoids exposed screen edges in full view.":L"Inactive while Scope is Off.",s.draftZoom!=s.originalZoom);swprintf_s(value,L"%.6gx",double(s.draftZoom));number(ZoomMinus,ZoomPlus,game.scopeZoom>=1?value:L"UNAVAILABLE",s.draftScope&&game.scopeZoom>=1);
        row(2,L"Lens steadying",s.LensDrafted()?L"Smooths hand shake in the lens picture; fast swings still follow. Higher is steadier with a little more delay. Shots follow the steadied crosshair.":L"Only with Scope set to Lens.",s.draftSteady!=s.originalSteady);
        if(s.draftSteady)swprintf_s(value,L"%u%%",s.draftSteady);else wcscpy_s(value,L"OFF");
        number(SteadyMinus,SteadyPlus,s.steadyAvailable?value:L"UNAVAILABLE",s.steadyAvailable&&s.LensDrafted());
        row(3,L"Lens shadow",s.LensDrafted()?L"0: the lens always shows the scope picture. 100: the scope's dark housing shows when your eye is off its line, as with a real scope.":L"Only with Scope set to Lens.",s.draftShadow!=s.originalShadow);
        swprintf_s(value,L"%u",s.draftShadow);number(ShadowMinus,ShadowPlus,s.shadowAvailable?value:L"UNAVAILABLE",s.shadowAvailable&&s.LensDrafted());
        row(4,L"Cover camera",L"Choose whether the cover view follows aim or stays still.",s.draftCoverFollow!=s.originalCoverFollow);choice(CoverFollowRow,s.coverFollowAvailable?(s.draftCoverFollow?L"FOLLOWS AIM":L"STILL"):L"UNAVAILABLE",s.coverFollowAvailable);
        row(5,L"Conversation camera",L"Stay in first person during conversations or use the game's camera cuts.",s.draftDialogue!=s.originalDialogue);choice(Dialogue,game.dialogueAvailable?(s.draftDialogue?L"FIRST PERSON":L"GAME CAMERA"):L"UNAVAILABLE",game.dialogueAvailable!=0);
    }else{
        row(0,L"Brightness",L"Adjust the headset image brightness.",s.draftBrightness!=s.originalBrightness);swprintf_s(value,L"%+d",s.draftBrightness);number(BrightnessMinus,BrightnessPlus,s.imageAvailable?value:L"UNAVAILABLE",s.imageAvailable);
        row(1,L"Contrast",L"Adjust the headset image contrast.",s.draftContrast!=s.originalContrast);swprintf_s(value,L"%+d",s.draftContrast);number(ContrastMinus,ContrastPlus,s.imageAvailable?value:L"UNAVAILABLE",s.imageAvailable);
        row(2,L"Original image",L"Reset only Brightness and Contrast to zero. Save to apply.");control(ImageReset,L"RESET TO 0",s.imageAvailable);
        if(s.originalImage.scale){
            const bool scale=s.originalImage.scale&&s.originalImage.scale!=ImagePresets::Custom;
            row(3,L"Render resolution",L"Experimental. 100% uses the headset recommendation. Higher values may cause stutter or crashes.",s.draftImage.scale!=s.originalImage.scale,L"RESTART GAME");
            swprintf_s(value,L"%u%%",unsigned(s.draftImage.scale));number(RenderMinus,RenderPlus,scale?value:L"INI ONLY",scale);
            const auto room=s.draftImage.apartment;
            if(s.originalImage.apartment.available()){
                row(4,L"Apartment resolution",L"Main menu and Game Over scenery. 100% uses the headset recommendation. Lower values reduce GPU work and keep TV text sharp.",
                    room.percent!=s.originalImage.apartment.percent);
                swprintf_s(value,L"%u%%",unsigned(room.percent));number(MainMinus(4),MainPlus(4),value,true);
                row(5,L"Apartment MSAA",L"Smooths edges in the apartment by day and night. Try 2x for a lighter GPU load or Off for maximum performance.",
                    room.samples!=s.originalImage.apartment.samples);
                choice(MainRow(5),room.samples==4?L"4x":room.samples==2?L"2x":L"OFF");
                if(s.originalImage.apartment.hasRaysControl()){
                    row(6,L"Apartment god rays",L"Sunbeams through the apartment windows. Turn off to reduce GPU work and keep the darker room.",
                        room.rays!=s.originalImage.apartment.rays);
                    choice(MainRow(6),room.rays==ApartmentSettings::raysOn?L"ON":L"OFF");
                }
            }
        }
    }
    Fill(1080,216,300,480,RGB(25,29,22));Paragraph(heading,1100,236,260,85,RGB(233,185,79));Paragraph(help,1100,330,260,275);Paragraph(timing,1100,625,260,65,RGB(233,185,79));

    const wchar_t* status=L"Select a value to change it.";
    if(s.saving)status=L"Saving...";
    else if(s.committed&&(s.ImageChanged()||s.WheelChanged()||s.draftPages!=s.originalPages)&&game.result==3)status=L"Save failed. Check settings and retry.";
    else if(s.committed)status=game.result==3?L"Applied; save failed. Retry Save, or Close to leave.":L"Change refused. Retry Save, or Close to leave.";
    else if(s.captureF8.Armed(FrameCapture::Sequence::Single))status=L"Single armed. Capture both eyes 3 seconds after you resume.";
    else if(s.captureF8.Armed(FrameCapture::Sequence::Burst)){
        if(s.captureF8.remaining==3)status=L"Burst armed. Capture both eyes at 3, 5 and 7 seconds after you resume.";
        else if(s.captureF8.remaining==2)status=L"Burst paused. Two captures left at 2 and 4 seconds after you resume.";
        else status=L"Burst paused. One capture left 2 seconds after you resume.";
    }
    else if(s.tab<Tabs&&hover(CaptureSingle))status=L"Save one capture of both eyes 3 seconds after you resume.";
    else if(s.tab<Tabs&&hover(CaptureBurst))status=L"Save three captures of both eyes at 3, 5 and 7 seconds after you resume.";
    else if(s.Dirty()){const int n=s.Changes();swprintf_s(value,L"%d unsaved change%s across all player tabs",n,n==1?L"":L"s");status=value;}
    else if(game.worldScale!=game.activeWorldScale)status=L"World scale saved. Resume to apply it.";
    else if(game.handHud&&game.activeHandHud&&game.handHud!=game.activeHandHud)status=L"HUD saved; not active. Restart the game to retry.";
    Text(status,240,StatusY,1120,40,false,true);
    const wchar_t* backLabel=s.tab==TabRoom?L"MOVEMENT":(s.tab==TabGrenades||s.tab==TabGestures||s.tab==TabWheel)?L"CONTROLS":(s.tab==TabCamera||s.tab==TabPointers||s.tab==TabReading)?L"VIEW & HUD":L"CLOSE";
    Flat(Back,backLabel,hover(Back)&&!s.saving,!s.saving);
    Flat(Discard,s.committed?L"CLOSE":L"DISCARD CHANGES",hover(Discard)&&s.Dirty()&&!s.saving,s.Dirty()&&!s.saving);
    Flat(SettingsMenu::Save,s.saving?L"SAVING...":L"SAVE & BACK",hover(SettingsMenu::Save)&&s.Dirty()&&!s.saving,s.Dirty()&&!s.saving);
    if(s.Dirty()&&!s.saving)Accent(SettingsMenu::Save,L"SAVE & BACK");
}
void Developer(const SettingsMenu::State& s,const Transport::MenuState& game){
    using namespace SettingsMenu;auto hover=[&](Rect r){return s.pointer&&r.Has(s.x,s.y)&&!s.devSaving;};
    Text(L"DEVELOPER TOOLS",240,60,900,55,true,true);
    Flat(DevTab(0),L"DIAGNOSTICS",s.devTab==0||hover(DevTab(0)),!s.devSaving);Flat(DevTab(1),L"SOUND TUNING",s.devTab==1||hover(DevTab(1)),!s.devSaving);
    Accent(DevTab(s.devTab),s.devTab==0?L"DIAGNOSTICS":L"SOUND TUNING");
    Fill(1080,216,300,490,RGB(25,29,22));wchar_t value[160];
    if(s.devTab==0){
        for(int row=0;row<DevRows;++row){unsigned i=DeveloperSettings::MenuIndex(s.devPage*DevRows+row);if(i>=DeveloperSettings::Count)break;
            Text(DeveloperSettings::Diagnostics[i].label,240,MainRowY(row),400,52,false,true);
            const auto bit=1u<<i;swprintf_s(value,L"%ls%ls",s.devDraft&bit?L"ON":L"OFF",(s.devDraft^s.devOriginal)&bit?L"  *":L"");Flat(MainRow(row),value,s.helpRow==row||hover(MainRow(row)),!s.devSaving);
        }
        unsigned selected=DeveloperSettings::MenuIndex(s.devPage*DevRows+s.helpRow);
        if(selected<DeveloperSettings::Count){const auto& entry=DeveloperSettings::Diagnostics[selected];uint32_t bit=1u<<selected;
            Paragraph(entry.key,240,625,800,42,RGB(170,166,145));
            Paragraph(entry.label,1100,236,260,85,RGB(233,185,79));
            swprintf_s(value,L"Now: %ls\nSaved: %ls\nDraft: %ls",DeveloperSettings::Status(game,bit),game.devConfigured&bit?L"ON":L"OFF",s.devDraft&bit?L"ON":L"OFF");
            Paragraph(value,1100,326,260,150);
            Paragraph(entry.help,1100,490,260,150);Paragraph(L"APPLIES ON SAVE",1100,652,260,48,RGB(233,185,79));
        }
        Flat(DevPrevious,L"< PREV",hover(DevPrevious)&&s.devPage>0,!s.devSaving&&s.devPage>0);Flat(DevNext,L"NEXT >",hover(DevNext)&&unsigned((s.devPage+1)*DevRows)<DeveloperSettings::Count,!s.devSaving&&unsigned((s.devPage+1)*DevRows)<DeveloperSettings::Count);
        swprintf_s(value,L"Page %d of %u",s.devPage+1,(DeveloperSettings::Count+DevRows-1)/DevRows);Text(value,240,680,380,45,false,true);
    }else{
        Text(L"Hit sound gain",240,MainRowY(0),400,52,false,true);Text(L"Object impact strength",240,MainRowY(1),400,52,false,true);
        auto sound=[&](uint32_t v,uint32_t available,Rect minus,Rect plus){if(!available)wcscpy_s(value,L"UNAVAILABLE");else if(v==1)wcscpy_s(value,L"OFF");else swprintf_s(value,L"%u%%",v*10);Text(value,720,minus.y,250,52,true);Flat(minus,L"-",hover(minus)&&available,available&&!s.devSaving);Flat(plus,L"+",hover(plus)&&available,available&&!s.devSaving);};
        sound(s.devHit,s.devHitOriginal,HitSoundMinus,HitSoundPlus);sound(s.devObject,s.devObjectOriginal,ObjectSoundMinus,ObjectSoundPlus);
        Paragraph(s.helpRow==1?L"OBJECT IMPACT STRENGTH":L"HIT SOUND GAIN",1100,236,260,85,RGB(233,185,79));
        Paragraph(s.helpRow==1?L"Scales impact strength supplied to the game's object sound system. Requires a supported pushed object.":L"Scales the impact sound gain. Sound plays only when an enabled hand or weapon hit lands.",1100,340,260,240);
        Paragraph(L"APPLIES AFTER SAVE",1100,652,260,48,RGB(233,185,79));
    }
    Text(s.devSaving?L"Saving developer settings...":game.devResult==3?L"Save failed; some values may be saved. Retry to complete.":game.devResult==2?L"Change refused. Reopen Developer Tools and retry.":s.DevDirty()?L"Developer changes only. Player edits stay separate.":L"Armed waits for data. Full means the session limit was reached.",240,StatusY,1120,40,false,true);
    Flat(Back,L"VR SETTINGS",hover(Back),!s.devSaving);Flat(Discard,L"DISCARD CHANGES",hover(Discard)&&s.DevDirty(),!s.devSaving&&s.DevDirty());Flat(SettingsMenu::Save,L"SAVE CHANGES",hover(SettingsMenu::Save)&&s.DevDirty(),!s.devSaving&&s.DevDirty());
    if(s.DevDirty()&&!s.devSaving)Accent(SettingsMenu::Save,L"SAVE CHANGES");
}
void ExitDialog(bool developer,bool saving){
    Fill(220,200,1160,650,RGB(19,23,17));Text(L"UNSAVED CHANGES",280,290,1040,65,true);
    Paragraph(developer?L"Save developer changes, discard them, or keep editing. Player edits will stay unchanged.":L"Save changes across all player tabs, discard them, or keep editing.",340,390,920,160);
    Flat(SettingsMenu::Back,L"KEEP EDITING",false,!saving);Flat(SettingsMenu::Discard,L"DISCARD & LEAVE",false,!saving);Flat(SettingsMenu::Save,L"SAVE CHANGES",false,!saving);
}
