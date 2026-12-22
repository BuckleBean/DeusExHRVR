// A fresh mapping may reuse a UI sequence while the same game-side writer
// still holds the previous host's completion, or even its in-flight write.
static DWORD WINAPI MissingVibrationPad(DWORD,XINPUT_VIBRATION*){return ERROR_DEVICE_NOT_CONNECTED;}
static bool CheckSettingsRestart(const std::filesystem::path& dir){
    const auto path=std::filesystem::absolute(dir/L"restart-test.ini");
    {std::ofstream f(path);f<<"[VR]\nSnapTurn=1\nSnapTurnDegrees=30\nSnapTurnMouseCounts=300\n";}
    const auto missing=path.parent_path()/L"restart-missing"/L"absent.ini";
    Transport::Header host{};
    auto& m=host.menu;
    auto begin=[&](unsigned id,float angle,bool writable,bool editPages=false){
        GamepadBridge::SetChannel(nullptr);
        host.menu={};
        GamepadBridge::SetChannel(&host);
        wcscpy_s(GamepadBridge::configPath,path.c_str());
        GamepadBridge::LoadSnap();GamepadBridge::MenuTick(2);
        if(!writable)wcscpy_s(GamepadBridge::configPath,missing.c_str());
        m.blocked=1;m.hostTick=GetTickCount64();m.request=id;
        m.requestedDegrees=angle;m.requestedSnap=1;m.requestedWorldScale=300;
        m.requestedInteraction=m.interaction;m.requestedMovement=m.movement;
        if(editPages){m.requestedPages=m.pages;m.requestedPages.flags^=PlayerPages::bit(PlayerPages::InHand);}
        GamepadBridge::MenuTick(2);
        return m.acknowledged==id&&m.result==1&&m.saved!=id;
    };
    auto wait=[&]{
        for(unsigned i=0;i<400&&m.result==1;++i){Sleep(10);GamepadBridge::MenuTick(2);}
        return int(m.result);
    };
    auto disk=[&]{return GetPrivateProfileIntW(L"VR",L"SnapTurnDegrees",0,path.c_str());};
    auto reused=[&](unsigned id,bool writable,unsigned angle){
        const bool initial=begin(id,30,writable);
        const int old=wait();
        const auto start=GetTickCount64();
        const bool pending=begin(id,float(angle),true);
        Sleep(100);GamepadBridge::MenuTick(2);
        const int early=m.result;
        const bool delayed=early==1&&m.saved!=id&&disk()!=angle;
        // Keep ticking even if the buggy game has already reported a result.
        for(unsigned i=0;i<400&&(disk()!=angle||m.result==1);++i){Sleep(10);GamepadBridge::MenuTick(2);}
        Sleep(50);GamepadBridge::MenuTick(2);
        const bool ok=initial&&old==(writable?0:3)&&pending&&delayed&&GetTickCount64()-start>=480&&
            disk()==angle&&m.saved==id&&m.result==0;
        printf("%s SI-03 reused %u old=%d pending=%d at100ms=%d final=%u disk=%u\n",
            ok?"PASS":"FAIL",id,old,pending,early,unsigned(m.result),disk());
        return ok;
    };
    const bool success=reused(1,true,45);
    const bool failure=reused(2,false,60);
    pauseWrite=true;
    const bool started=begin(3,75,true);
    for(unsigned i=0;i<400&&!writePaused;++i)Sleep(10);
    const bool paused=writePaused;
    const bool pending=begin(3,90,true);
    pauseWrite=false;
    for(unsigned i=0;i<350&&disk()!=75;++i)Sleep(1);
    Sleep(50);GamepadBridge::MenuTick(2);
    const int stale=m.result;
    const bool safe=stale==1&&m.saved!=3&&disk()==75;
    for(unsigned i=0;i<400&&(disk()!=90||m.result==1);++i){Sleep(10);GamepadBridge::MenuTick(2);}
    const bool flight=started&&paused&&pending&&safe&&m.saved==3&&m.result==0&&disk()==90;
    printf("%s SI-03 prior in-flight write paused=%d old completion result=%d final=%u disk=%u\n",
        flight?"PASS":"FAIL",paused,stale,unsigned(m.result),disk());
    const bool last=begin(3,30,true);
    Sleep(80);GamepadBridge::MenuTick(2);GamepadBridge::SetChannel(nullptr);
    const bool detached=last&&m.result==1&&m.saved!=3&&disk()==90;
    for(unsigned i=0;i<400&&disk()!=30;++i)Sleep(10);
    const bool exitSafe=detached&&m.saved!=3&&disk()==30;
    printf("%s SI-03 detached at 80ms pending=%d no early saved report=%d\n",exitSafe?"PASS":"FAIL",last,detached);
    // A missing physical controller is normal in VR. A failed vibration
    // passthrough must not detach a live menu or discard pending page edits.
    const auto original=GamepadBridge::originalSet;
    GamepadBridge::originalSet=MissingVibrationPad;
    bool vibration=true;
    for(bool writable:{true,false}){
        GamepadBridge::playerPages=PlayerPages::Read(path.c_str());
        const auto pagesBefore=GamepadBridge::playerPages;
        const bool accepted=begin(7,45,writable,true);
        XINPUT_VIBRATION motors{100,200};
        GamepadBridge::SetHook(0,&motors);
        const int result=wait();
        const bool published=GamepadBridge::playerPages==m.requestedPages;
        const bool ok=accepted&&result==(writable?0:3)&&(m.saved==7)==writable&&published==writable&&
            (writable?disk()==45&&PlayerPages::Read(path.c_str())==m.requestedPages:
                GamepadBridge::playerPages==pagesBefore);
        printf("%s SI-03 rumble disconnected writable=%d result=%d saved=%u pageApplied=%d\n",
            ok?"PASS":"FAIL",writable,result,m.saved,published);
        vibration&=ok;
    }
    GamepadBridge::originalSet=original;
    GamepadBridge::SetChannel(nullptr);
    return success&&failure&&flight&&exitSafe&&vibration;
}
