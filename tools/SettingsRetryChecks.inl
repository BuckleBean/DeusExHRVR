// Drive the real menu encoder, game consumer and asynchronous writer. Only the
// engine and the optional late profile-write failure are simulated.
static bool CheckSettingsRetry(const std::filesystem::path& dir){
    const auto path=std::filesystem::absolute(dir/L"retry-test.ini");
    {std::ofstream f(path);f<<"[VR]\nSnapTurn=1\nSnapTurnDegrees=30\nSnapTurnMouseCounts=300\nSwapSticks=0\n[Buttons]\n";}
    Transport::Header h{};
    GamepadBridge::SetChannel(&h);
    wcscpy_s(GamepadBridge::configPath,path.c_str());
    GamepadBridge::LoadSnap();
    GamepadBridge::playerPages=PlayerPages::Read(path.c_str());
    GamepadBridge::swapSticks=EngineCamera::leftHanded=false;
    EngineCamera::throwMarkerSetting=EngineCamera::coverFollowSetting=EngineCamera::scopeSetting=1;
    EngineCamera::lensAvailable=true;EngineCamera::styleSetting=1;
    EngineCamera::steadyPercent=100;EngineCamera::shadowPercent=0;EngineCamera::zoom=4;
    for(auto& hold:GamepadBridge::buttonHoldMs)hold=0;
    auto& m=h.menu;
    SettingsMenu::State ui{};
    unsigned id=16000;
    auto open=[&]{
        GamepadBridge::MenuTick(2);
        ui={};ui.LoadTabDrafts(m);ui.request=id;ui.draft=30;ui.draftScale=300;ui.draftSnap=true;
        ui.draftMovement=m.movement;ui.draftInteraction=m.interaction;
        ui.draftZoom=ui.originalZoom=m.scopeZoom;ui.draftBindings=ui.originalBindings=m.bindings;
    };
    auto save=[&]{
        ui.Submit();id=ui.request;
        m.hostTick=GetTickCount64();m.blocked=1;m.request=id;
        m.requestedDegrees=ui.requested;m.requestedSnap=ui.requestedSnap;m.requestedMovement=ui.requestedMovement;
        m.requestedWorldScale=ui.requestedScale;m.requestedInteraction=ui.requestedInteraction;
        m.requestedBindings=ui.requestedBindings;m.bindingMask=ui.requestedBindingMask;m.resetBindings=ui.requestedReset;
        m.requestedLeftHanded=ui.requestedLeftHanded;m.requestedSwapSticks=ui.requestedSwapSticks;
        m.requestedThrowMarker=ui.requestedThrowMarker;m.requestedCoverFollow=ui.requestedCoverFollow;
        m.requestedImmersiveScope=ui.requestedImmersiveScope;m.requestedScopeStyle=uint8_t(ui.requestedScopeStyle);
        m.requestedScopeSteady=uint8_t(ui.requestedSteady);m.requestedScopeShadow=uint8_t(ui.requestedShadow);
        m.requestedScopeZoom=ui.requestedZoom;m.requestedPages=ui.requestedPages;
        m.holdMask=ui.requestedHoldMask;
        for(unsigned i=0;i<8;++i)m.requestedHoldMs[i]=ui.requestedHold[i];
        GamepadBridge::MenuTick(2);
        for(int i=0;i<400&&m.result==1;++i){Sleep(10);GamepadBridge::MenuTick(2);}
        return m.acknowledged==id&&((m.saved==id)==(m.result==0))?int(m.result):-1;
    };
    auto value=[&](const wchar_t* key){return GetPrivateProfileIntW(L"VR",key,9999,path.c_str());};
    auto holds=[&](unsigned step){
        for(unsigned i=0;i<8;++i){
            wchar_t key[48]{};swprintf_s(key,L"%lsHoldMs",ButtonBindings::Keys[i]);
            if(GetPrivateProfileIntW(L"Buttons",key,9999,path.c_str())!=step*(i+1)||
               unsigned(GamepadBridge::buttonHoldMs[i])!=step*(i+1))return false;
        }
        return true;
    };
    open();ui.draftReset=true;ui.draftBindings=ButtonBindings::Defaults;
    ui.draftHold[0]=50;ui.draftSwapSticks=true;
    const int first=save();
    const bool applied=GamepadBridge::swapSticks&&value(L"SwapSticks")==1&&
        GamepadBridge::buttonHoldMs[0]==50&&GetPrivateProfileIntW(L"Buttons",L"RightAHoldMs",0,path.c_str())==50;
    if(first==0)open();
    ui.draftHold={};ui.draftSwapSticks=false;
    const int second=save();
    bool ok=first==0&&applied&&second==0&&!GamepadBridge::swapSticks&&!value(L"SwapSticks")&&holds(0);
    printf("%s SI-05/10 reset + 50ms + swap result=%d applied=%d; undo result=%d liveSwap=%d diskSwap=%u\n",
        ok?"PASS":"FAIL",first,applied,second,GamepadBridge::swapSticks.load(),value(L"SwapSticks"));
    GamepadBridge::swapSticks=false;
    open();
    const auto initialPages=ui.draftPages;
    auto choices=[&](bool on){
        ui.draftSwapSticks=ui.draftLeftHanded=ui.draftThrowMarker=ui.draftCoverFollow=on;
        ui.draftScope=ui.draftLens=on;ui.draftSteady=on?125:100;ui.draftShadow=on?15:0;ui.draftZoom=on?5.f:4.f;
        ui.draftPages=initialPages;if(on)ui.draftPages.flags^=PlayerPages::bit(PlayerPages::InHand);
        for(unsigned i=0;i<8;++i)ui.draftHold[i]=on?50*(i+1):0;
    };
    auto match=[&](unsigned on){
        wchar_t style[16]{};GetPrivateProfileStringW(L"VR",L"ScopeStyle",L"",style,16,path.c_str());
        return unsigned(GamepadBridge::swapSticks.load())==on&&unsigned(EngineCamera::leftHanded)==on&&
            EngineCamera::throwMarkerSetting==on+1&&EngineCamera::coverFollowSetting==on+1&&
            EngineCamera::scopeSetting==on+1&&EngineCamera::styleSetting==on+1&&
            EngineCamera::steadyPercent==100+25*on&&EngineCamera::shadowPercent==15*on&&EngineCamera::zoom==4.f+on&&
            value(L"SwapSticks")==on&&value(L"LeftHanded")==on&&value(L"ThrowMarker")==on&&
            value(L"CoverCameraFollow")==on&&value(L"ImmersiveScope")==on&&!wcscmp(style,on?L"Lens":L"FullView")&&
            value(L"ScopeLensSteadyStrength")==100+25*on&&value(L"ScopeLensShadow")==15*on&&
            value(L"ScopeMagnification")==4+on&&holds(50*on)&&PlayerPages::Read(path.c_str())==ui.draftPages&&
            GamepadBridge::playerPages==ui.draftPages;
    };
    choices(true);failSwap=true;
    const int late=save();
    const bool partial=holds(50)&&value(L"LeftHanded")==1&&GamepadBridge::swapSticks;
    const int repeated=save();failSwap=false;
    choices(false);const int undo=save();
    bool restored=late==3&&partial&&repeated==3&&undo==0&&match(0);
    printf("%s SI-10 late failure=%d partial=%d repeat=%d undo=%d holdMask=%u live/disk restored=%d\n",
        restored?"PASS":"FAIL",late,partial,repeated,undo,m.holdMask,match(0));
    open();choices(true);
    const auto missing=path.parent_path()/L"retry-missing"/L"absent.ini";
    wcscpy_s(GamepadBridge::configPath,missing.c_str());
    const int missing1=save(),missing2=save();
    wcscpy_s(GamepadBridge::configPath,path.c_str());
    const int good=save();
    std::ifstream f(path,std::ios::binary);char prefix[4]{};f.read(prefix,4);
    bool normal=missing1==3&&missing2==3&&good==0&&match(1)&&!memcmp(prefix,"[VR]",4);
    printf("%s SI-10 missing INI=%d repeat=%d writable=%d all eight holds, hands, marker, cover, scope, reader, BOM-free\n",
        normal?"PASS":"FAIL",missing1,missing2,good);
    GamepadBridge::SetChannel(nullptr);
    return ok&&restored&&normal;
}
