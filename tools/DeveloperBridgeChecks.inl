    {
        // Real consumer: opt-in gate, fresh/eligible/blocked input, async persistence,
        // separate request sequence, and sound application only after a successful save.
        auto& m=h.menu;m.request=m.acknowledged;m.result=0;
        GamepadBridge::developerEnabled=false;GamepadBridge::developerStartup=1;GamepadBridge::developerConfigured=1;
        auto dev=[&](uint32_t seq,unsigned reasons=2){m.devRequest=seq;m.hostTick=GetTickCount64();m.blocked=1;GamepadBridge::MenuTick(reasons);};
        auto waitDev=[&]{for(int i=0;i<200&&m.devResult==1;++i){Sleep(5);GamepadBridge::MenuTick(2);}};
        m.devMask=1u<<10;m.devValues=1u<<10;dev(1);assert(m.devResult==2&&!m.devEnabled);
        GamepadBridge::developerEnabled=true;
        m.requestedDegrees=179;const float before=GamepadBridge::snapDegrees;
        m.devHitSound=25;m.devObjectSound=15;dev(2);assert(m.devResult==1&&m.devAcknowledged==2);
        waitDev();assert(m.devResult==0&&m.devSaved==2&&m.devStartup==1&&m.devConfigured&(1u<<10));
        assert(EngineCamera::liveLogs==(1u<<10)&&m.devActive==EngineCamera::liveLogs);
        assert(!wcscmp(DeveloperSettings::Status(m,1u<<10),L"Armed"));
        m.devRecorded=1u<<10;assert(!wcscmp(DeveloperSettings::Status(m,1u<<10),L"Recording"));
        m.devFull=1u<<10;assert(!wcscmp(DeveloperSettings::Status(m,1u<<10),L"Full"));
        m.devErrors=1u<<10;assert(!wcscmp(DeveloperSettings::Status(m,1u<<10),L"Error"));
        auto live=m;
        constexpr uint32_t room=1u<<20,ladder=1u<<21,runtime=1u<<16;
        live.devActive=room|ladder|runtime;live.devConfigured=room|runtime;
        assert(!wcscmp(DeveloperSettings::Status(live,ladder),L"Via roomscale"));
        assert(!wcscmp(DeveloperSettings::Status(live,runtime),L"Syncing"));
        live.devHostAck=runtime;
        assert(!wcscmp(DeveloperSettings::Status(live,runtime),L"Enabled"));
        live.devActive=room;
        assert(!wcscmp(DeveloperSettings::Status(live,ladder),L"Unavailable"));
        live.devActive=0;live.devConfigured=0;
        assert(!wcscmp(DeveloperSettings::Status(live,ladder),L"Off"));
        printf("PASS dependent ladder, unavailable, off and companion acknowledgement states\n");
        printf("PASS developer live save and independent recording status\n");
        assert(EngineCamera::hitSound==25&&EngineCamera::objectSound==15&&GamepadBridge::snapDegrees==before);
        assert(GetPrivateProfileIntW(L"VR",L"ScopeGestureLog",0,path.c_str())==1);
        EngineCamera::hitSound=30;dev(2);assert(EngineCamera::hitSound==30); // no duplicate application
        m.devObjectSound=101;dev(3);assert(m.devResult==2&&m.devSaved==2);m.devObjectSound=0;
        m.devMask=1;m.devValues=0;m.devHitSound=2;dev(4);assert(m.devResult==2);
        m.devHitSound=0;m.devObjectSound=0;dev(5,0);assert(m.devResult==2);
        m.devRequest=6;m.hostTick=1;GamepadBridge::MenuTick(2);assert(m.devAcknowledged==5);
        wcscpy_s(GamepadBridge::configPath,missing.c_str());m.devHitSound=35;dev(7);waitDev();
        assert(m.devResult==3&&m.devSaved==2&&EngineCamera::hitSound==30); // failed disk write never changes sound
        wcscpy_s(GamepadBridge::configPath,path.c_str());dev(8);waitDev();assert(m.devSaved==8&&EngineCamera::hitSound==35);
        constexpr auto augLog=DeveloperSettings::AugLogBit;
        assert(!(m.devConfigured&augLog));
        m.devHitSound=0;m.devMask=augLog;m.devValues=augLog;dev(9);waitDev();
        assert(m.devSaved==9&&(m.devConfigured&augLog)&&(m.devActive&augLog));
        assert(GetPrivateProfileIntW(L"VR",L"AugGestureLog",0,path.c_str())==1);
        m.devValues=0;dev(10);waitDev();
        assert(m.devSaved==10&&!(m.devConfigured&augLog)&&!(m.devActive&augLog));
        assert(GetPrivateProfileIntW(L"VR",L"AugGestureLog",1,path.c_str())==0);
        constexpr auto failures=DeveloperSettings::FailureBit;
        assert(m.devConfigured&failures);
        m.devMask=failures;m.devValues=0;dev(11);waitDev();
        assert(m.devSaved==11&&!(m.devConfigured&failures)&&!(m.devActive&failures));
        assert(GetPrivateProfileIntW(L"VR",L"FeatureFailureLog",99,path.c_str())==0);
        m.devValues=failures;dev(12);waitDev();
        assert(m.devSaved==12&&(m.devConfigured&failures)&&(m.devActive&failures)&&!(m.devActive&runtime));
        assert(GetPrivateProfileIntW(L"VR",L"FeatureFailureLog",99,path.c_str())==1);
        std::ifstream savedIni(path,std::ios::binary);std::string first;std::getline(savedIni,first);
        assert(first.starts_with("[VR]"));
        live=m;live.devHostAck=1u<<31;live.devActive|=1u<<DeveloperSettings::FrameTimingLog;
        assert(!wcscmp(DeveloperSettings::Status(live,failures),L"Enabled"));
        assert(!wcscmp(DeveloperSettings::Status(live,1u<<DeveloperSettings::FrameTimingLog),L"Host stopped"));
        puts("PASS Feature failures defaults on, saves off/on live, independent of runtime and timing, BOM-free [VR]");
        printf("PASS Aug gesture logging defaults off and switches on and off on Save\n");
        printf("PASS developer bridge: opt-in gate, independent mailbox, async save/retry, stale/refused requests, sound applied only after persistence\n");
    }
