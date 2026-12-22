    {
        using namespace SettingsMenu;
        State ui; Transport::MenuState gm{}; GamepadMapping::Input input{};input.active=true;
        gm.pages={0xfff,30,42};gm.degrees=30;gm.worldScale=gm.activeWorldScale=300;
        auto click=[&](Rect r){
            input.rightTrigger=0;ui.Update(true,true,true,float(r.x+30),float(r.y+25),input,gm);
            input.rightTrigger=1;ui.Update(true,true,true,float(r.x+30),float(r.y+25),input,gm);
        };
        click(Entry);click(Tab(TabMovement));click(WorldScale);
        assert(ui.scalePage&&ui.draftScale==300);
        click(ScalePlus);assert(ui.draftScale==301);
        click(ScaleMinus);assert(ui.draftScale==300&&!ui.Dirty());
        click(ScaleReset);assert(ui.draftScale==316);
        click(EyeDown5);assert(ui.draftPages.eyeCm==5&&ui.draftScale==316);
        click(EyeMinus);click(EyeUp5);click(EyePlus);assert(!ui.draftPages.eyeCm);
        click(EyeReset);assert(!ui.draftPages.eyeCm);
        click(EyeMinus);assert(ui.draftPages.eyeCm==1);
        click(ScaleMinus);assert(ui.draftScale==315);
        click(Discard);assert(ui.draftScale==300&&!ui.draftPages.eyeCm);
        ui.scalePage=true;
        ui.draftScale=10;click(ScaleMinus);assert(ui.draftScale==10);
        ui.draftScale=1000;click(ScalePlus);assert(ui.draftScale==1000);
        click(ScaleReset);click(EyeDown5);click(Save);assert(ui.requestedScale==316&&ui.requestedPages.eyeCm==5);
        for(unsigned cm:{140u,160u,179u,200u})for(float scale:{300.f,316.f,320.f}){
            const float delta=StandingEye::offset(cm,scale,566.5f);
            assert(std::abs((566.5f+delta)/scale-cm*.01f)<.0001f);
            assert(StandingEye::offset(cm,scale,295)==0);
            assert(StandingEye::offset(cm,scale,295+(566.5f-295))==delta);
        }
        assert(!StandingEye::offset(0,316,566.5f)&&!StandingEye::offset(160,1000,566.5f));
        assert(StandingEye::display(160,316)==-19);
        assert(StandingEye::display(StandingEye::adjust(160,316,-1),316)==-20);
        for(float scale:{10.f,300.f,316.f,320.f,1000.f}){
            int code=0;
            for(int i=0;i<60;++i){
                code=StandingEye::adjust(code,scale,-1);
                assert(StandingEye::supported(code,scale));
            }
            for(int i=0;i<100;++i){
                int offset=StandingEye::display(code,scale);
                assert(std::abs(StandingEye::offset(code,scale,566.5f)*100.f/scale-offset)<.001f);
                code=StandingEye::adjust(code,scale,1);
                assert(StandingEye::supported(code,scale));
            }
        }
        assert(StandingEye::adjust(StandingEye::adjust(0,316,5),316,-5)==0);
        puts("PASS relative height returns exactly to Jensen, signed adjustments and legacy display");
        puts("PASS independent standing height, scale, manual and physical stance, reset and limits");
        printf("PASS world scale: single steps, bounds, discard, reset and save 316\n");
    }
    {
        using namespace SettingsMenu;
        State ui; Transport::MenuState gm{}; GamepadMapping::Input input{};input.active=true;
        gm.pages={0xfff,30,42};gm.degrees=30;gm.worldScale=gm.activeWorldScale=300;
        auto click=[&](Rect r){
            input.rightTrigger=0;ui.Update(true,true,true,float(r.x+30),float(r.y+25),input,gm);
            input.rightTrigger=1;ui.Update(true,true,true,float(r.x+30),float(r.y+25),input,gm);
        };
        click(Entry);click(Tab(TabView));click(ViewRow(6));
        assert(ui.tab==TabReading&&ui.HelpRows()==8&&!ui.Dirty());
        click(MainRow(0));click(MainRow(1));click(MainPlus(4));assert(ui.Changes()==1&&ui.draftPages.device==30);
        click(MainRow(0));click(MainRow(1));click(MainRow(2));click(MainRow(3));assert(ui.Changes()==1);
        click(MainRow(1));click(MainRow(6));click(MainRow(7));assert(ui.Changes()==1);
        click(MainRow(6));click(MainRow(7));click(MainRow(2));click(MainRow(3));
        click(MainPlus(4));click(MainMinus(5));assert(ui.Changes()==5&&ui.draftPages.device==31&&ui.draftPages.news==41);
        click(Back);assert(ui.tab==TabView);click(Tab(TabMovement));click(PageLink);
        assert(ui.tab==TabRoom&&ui.HelpRows()==9);
        click(ViewRow(8));assert(ui.draftPages.on(PlayerPages::Stabilize)&&ui.RoomChanged());
        click(ViewRow(8));assert(!ui.RoomChanged());
        for(int i=0;i<ui.HelpRows();++i)click(ViewRow(i));
        assert(!ui.draftPages.on(PlayerPages::Stabilize));
        assert(ui.Changes()==12&&ui.RoomChanged()&&ui.ReadingChanged()&&ui.draftPages.on(PlayerPages::Crouch));
        click(Back);assert(ui.tab==TabMovement);click(Discard);assert(!ui.Dirty()&&ui.draftPages==gm.pages);
        assert(ui.HelpRows()==8);
        click(MainRow(7));assert(ui.Changes()==1&&ui.Dirty()&&ui.draftPages.on(PlayerPages::Independent)&&!ui.RoomChanged());
        assert(ui.draftPages.valid()&&ui.draftPages.flags==(gm.pages.flags|PlayerPages::bit(PlayerPages::Independent)));
        click(MainRow(7));assert(!ui.Dirty()&&!ui.draftPages.on(PlayerPages::Independent));
        puts("PASS independent tracking toggles without changing roomscale, gestures or body");
        click(PageLink);click(MainRow(0));click(Tab(TabView));click(ViewRow(6));
        ui.draftPages.news=150;ui.draftPages.device=20;click(MainPlus(5));click(MainMinus(4));
        click(Save);assert(ui.saving&&ui.requestedPages.news==150&&ui.requestedPages.device==20&&!ui.requestedPages.on(PlayerPages::Walking));
        gm.acknowledged=ui.request;gm.result=3;input.rightTrigger=0;ui.Update(true,true,true,0,0,input,gm);
        assert(!ui.saving&&ui.Dirty()&&ui.open);
        printf("PASS Reading and Roomscale navigation, dependencies, size limits, discard, cross-tab save and retry\n");
    }
    {
        using namespace SettingsMenu;
        State ui;Transport::MenuState gm{};GamepadMapping::Input input{};input.active=true;
        gm.pages={0,30,42};gm.degrees=30;gm.worldScale=gm.activeWorldScale=300;
        auto click=[&](Rect r){
            input.rightTrigger=0;ui.Update(true,true,true,float(r.x+30),float(r.y+25),input,gm);
            input.rightTrigger=1;ui.Update(true,true,true,float(r.x+30),float(r.y+25),input,gm);
        };
        click(Entry);click(Tab(TabControls));assert(ui.HelpRows()==8);
        click(MainRow(7));assert(ui.tab==TabControls&&!ui.Dirty()); // No wheel data from an older DLL.
        click(PageLink);
        assert(ui.tab==TabGestures&&ui.HelpRows()==5&&!ui.Dirty());
        click(MainRow(0));click(MainRow(2));click(MainRow(4));
        assert(ui.Changes()==3&&ui.GesturesChanged()&&!ui.ReadingChanged()&&!ui.RoomChanged());
        assert(ui.draftPages.on(PlayerPages::AugRight)&&!ui.draftPages.on(PlayerPages::AugLeft));
        assert(ui.draftPages.on(PlayerPages::AugSilent)&&ui.draftPages.on(PlayerPages::AugVibration));
        assert(!ui.draftPages.on(PlayerPages::AugTyphoon));
        click(Back);assert(ui.tab==TabControls);click(Discard);assert(!ui.Dirty());
        click(PageLink);
        for(unsigned n=1;n<=5;++n){
            click(MainPlus(0));
            assert(unsigned(PlayerPages::assigned(ui.draftPages.flags,PlayerPages::AugRight))==n%5);
        }
        for(unsigned n=1;n<=5;++n){
            click(MainMinus(0));
            assert(unsigned(PlayerPages::assigned(ui.draftPages.flags,PlayerPages::AugRight))==5-n);
        }
        assert(!ui.Dirty());
        for(int n=0;n<2;++n)click(MainPlus(1));
        click(MainMinus(3));
        click(MainRow(4));click(Tab(TabMovement));click(Save);
        assert(ui.saving&&ui.requestedPages.flags==(PlayerPages::bit(PlayerPages::AugLeft)|
               PlayerPages::bit(PlayerPages::AugTyphoon)|PlayerPages::bit(PlayerPages::AugVibration)));
        printf("PASS Aug gestures: independent sides, vibration, reading disabled, discard and save across tabs\n");
    }
    // Combined options retain custom INI pairs until explicitly changed.
    {
        using namespace SettingsMenu;
        State ui;Transport::MenuState gm{};GamepadMapping::Input input{};input.active=true;
        gm.menuPointer=3;gm.menuScroll=2;gm.handPointers=HandPointer::Both;
        gm.degrees=30;gm.worldScale=gm.activeWorldScale=300;
        auto click=[&](Rect r){input.rightTrigger=0;ui.Update(true,true,true,float(r.x+30),float(r.y+25),input,gm);input.rightTrigger=1;ui.Update(true,true,true,float(r.x+30),float(r.y+25),input,gm);};
        click(Entry);click(Tab(TabView));click(Pointers);assert(ui.tab==TabPointers&&ui.HelpRows()==3&&!ui.Dirty());
        ui.Submit();assert(!ui.requestedMenuPointer&&!ui.requestedMenuScroll);ui.saving=ui.committed=false;
        click(MenuPointerRow);click(MenuScrollRow);assert(ui.draftMenuPointer==1&&ui.draftMenuScroll==1&&ui.Changes()==2);
        click(Back);assert(ui.tab==TabView&&ui.Changes()==2);click(Pointers);click(Discard);
        assert(ui.draftMenuPointer==3&&ui.draftMenuScroll==2&&!ui.Dirty());
        click(MenuPointerRow);click(MenuPointerRow);click(MenuScrollRow);click(Save);
        assert(ui.requestedMenuPointer==2&&ui.requestedMenuScroll==1&&ui.saving);
        gm.acknowledged=ui.request;gm.result=3;input.rightTrigger=0;ui.Update(true,true,true,0,0,input,gm);
        assert(!ui.saving&&ui.committed&&ui.Dirty());click(Save);assert(ui.saving&&ui.requestedMenuPointer==2);
        gm.acknowledged=gm.saved=ui.request;gm.result=0;input.rightTrigger=0;ui.Update(true,true,true,0,0,input,gm);assert(!ui.open&&!ui.saving);
        ui={};gm.menuPointer=gm.menuScroll=0;click(Entry);click(Tab(TabView));click(Pointers);click(MenuPointerRow);click(MenuScrollRow);
        assert(!ui.Dirty()&&!ui.draftMenuPointer&&!ui.draftMenuScroll);
        printf("PASS pointer options: parent/subpage navigation, custom values, unavailable rows, discard, shared save, failure and retry\n");
    }
    // Use real pointer events against the new navigation, independent draft stores and save mailboxes.
    {
        using namespace SettingsMenu;
        State ui;Transport::MenuState gm{};GamepadMapping::Input input{};input.active=true;
        gm.degrees=30;gm.snapEnabled=1;gm.worldScale=gm.activeWorldScale=300;gm.scopeZoom=4;
        gm.bindings=ButtonBindings::Defaults;gm.leftHanded=gm.swapSticks=gm.handHit=gm.weaponHit=1;
        gm.hitSpeed=50;gm.hitSound=20;gm.objectSound=10;gm.hudSize=100;gm.sprint=5;
        gm.throwAim=3;gm.throwMarker=2;gm.coverFollow=2;gm.immersiveScope=1;gm.handHud=gm.activeHandHud=2;gm.dialogueAvailable=1;
        gm.quickBar=1;gm.crosshair=CoverCrosshair::Third;gm.handPointers=HandPointer::Both;
        gm.brightness=ImageAdjust::Encode(0);gm.contrast=ImageAdjust::Encode(0);gm.interaction=2;gm.movement=1;
        auto click=[&](Rect r){input.rightTrigger=0;ui.Update(true,true,true,float(r.x+30),float(r.y+25),input,gm);input.rightTrigger=1;ui.Update(true,true,true,float(r.x+30),float(r.y+25),input,gm);};
        auto open=[&]{ui={};click(Entry);assert(ui.open&&!ui.Dirty());};
        open();click(DeveloperEntry);assert(!ui.developer); // hidden gate
        click(Response);click(Plus);assert(ui.Changes()==2);click(Back);assert(ui.exitConfirm&&ui.open);
        click(Back);assert(!ui.exitConfirm&&ui.Changes()==2);click(Discard);assert(ui.open&&!ui.Dirty());
        click(Back);assert(!ui.open);
        open();click(TurnMode);click(Plus);assert(ui.draft==30);click(TurnMode);click(Plus);assert(ui.draft==45);
        click(Tab(TabControls));click(LeftHandedRow);assert(ui.draftLeftHanded&&ui.draftBindings[8]==TriggerRT&&ui.draftBindings[9]==TriggerLT);
        click(SwapSticksRow);click(HoldDelaysRow);click(HoldPlus(0));assert(ui.holdPage&&ui.draftHold[0]==50);
        click(Back);assert(!ui.holdPage&&ui.draftHold[0]==50);const auto assigned=ui.draftBindings;
        click(Interaction);assert(ui.draftInteraction==4);
        click(Interaction);assert(ui.draftInteraction==1);
        click(Interaction);assert(ui.draftInteraction==2);
        click(Interaction);click(Interaction);assert(ui.draftInteraction==1);
        assert(ui.draftBindings==assigned&&ui.draftLeftHanded);
        click(Grenades);assert(ui.tab==TabGrenades);
        for(uint32_t v:{4u,2u,1u}){click(ThrowAimRow);assert(ui.draftThrowAim==v);}
        click(ThrowMarkerRow);assert(ui.draftThrowMarker); // inactive for native aim
        click(ThrowAimRow);click(ThrowMarkerRow);assert(ui.draftThrowAim==3&&!ui.draftThrowMarker);
        click(Back);assert(ui.tab==TabControls&&ui.draftHold[0]==50);
        click(Tab(TabView));click(HudSizeMinus);click(QuickBarRow);click(Pointers);assert(ui.tab==TabPointers);click(HandPointerRow);click(Back);click(CrosshairRow);
        assert(ui.draftHudSize==95&&ui.draftQuickBar==2&&ui.draftHandPointers==HandPointer::Off&&ui.draftCrosshair==CoverCrosshair::Both);
        click(Camera);assert(ui.tab==TabCamera);click(ZoomPlus);assert(ui.draftZoom==4); // disabled scope
        click(ScopeRow);click(ZoomPlus);click(CoverFollowRow);click(Dialogue);
        assert(ui.draftZoom==4.5f&&!ui.draftCoverFollow&&ui.draftDialogue);
        click(Back);assert(ui.tab==TabView&&ui.draftZoom==4.5f);
        click(Tab(TabHands));click(HitSpeedPlus);assert(ui.draftHitSpeed==50);
        click(WeaponHitRow);click(HitSpeedPlus);assert(ui.draftWeaponHit==2&&ui.draftHitSpeed==55);
        click(HandHitRow);assert(ui.draftHandHit==2);
        input.rightTrigger=0;ui.Update(true,true,true,240,float(MainRowY(5)+20),input,gm);assert(ui.helpRow==0); // blank rows retain help
        click(Tab(TabImage));click(BrightnessPlus);click(ContrastMinus);assert(ui.draftBrightness==5&&ui.draftContrast==-5);
        click(Save);assert(ui.saving&&ui.requestedLeftHanded==2&&ui.requestedHoldMask==1&&ui.requestedHudSize==95);
        assert(ui.requestedZoom==4.5f&&ui.requestedHitSound==0&&ui.requestedObjectSound==0);
        // A separate developer save cannot submit or reset pending player values.
        gm.devEnabled=1;gm.devStartup=gm.devConfigured=1;open();click(Response);const auto draft=ui.draftResponse;
        click(DeveloperEntry);assert(ui.developer&&!ui.DevDirty()&&ui.Dirty());
        click(MainRow(0));assert(ui.devDraft==0&&gm.devStartup==1);click(Save);
        assert(ui.devSaving&&ui.devRequest==1&&ui.request==0&&ui.devMask==1&&ui.devValues==0&&ui.draftResponse==draft);
        gm.devAcknowledged=ui.devRequest;gm.devResult=3;input.rightTrigger=0;ui.Update(true,true,true,0,0,input,gm);
        assert(!ui.devSaving&&ui.DevDirty()&&ui.developer);click(Save);assert(ui.devRequest==2);
        gm.devAcknowledged=gm.devSaved=2;gm.devResult=0;gm.devConfigured=0;input.rightTrigger=0;ui.Update(true,true,true,0,0,input,gm);
        assert(!ui.devSaving&&!ui.DevDirty()&&ui.Dirty()&&ui.draftResponse==draft&&gm.devStartup==1);
        // Former tab rectangles do nothing. The old +/- positions belong to
        // the visible full-width diagnostic toggles, never to sound settings.
        click(DevNext);click({240,128,550,56});click({810,128,550,56});
        assert(ui.developer&&ui.devPage==1&&ui.HelpRows()==DevRows&&!ui.DevDirty());
        click(DevPrevious);click(MainMinus(0));click(MainMinus(1));assert(ui.devDraft==3);
        click(MainPlus(0));click(MainPlus(1));assert(!ui.DevDirty());
        click(MainRow(2));assert(ui.devDraft==4);
        click(Back);assert(ui.devExitConfirm);click(Back);assert(!ui.devExitConfirm&&ui.DevDirty());
        click(Discard);assert(!ui.DevDirty()&&ui.Dirty());click(Back);assert(!ui.developer&&ui.Dirty());
        click(Save);assert(ui.request==1&&ui.requestedResponse==draft&&!ui.requestedHitSound&&!ui.requestedObjectSound);
        // All diagnostic pages, including the final two-row page, are reachable.
        gm.devAcknowledged=gm.devSaved=0;gm.devConfigured=0;open();click(DeveloperEntry);
        for(unsigned i=0;i<DeveloperSettings::Count;++i){
            if(i&&i%DevRows==0)click(DevNext);
            const auto before=ui.devDraft;click(MainRow(int(i%DevRows)));
            if(i==16)assert((before^ui.devDraft)==(1u<<16));
            if(i==17)assert((before^ui.devDraft)==DeveloperSettings::FailureBit);
            if(i==18)assert((before^ui.devDraft)==(1u<<17));
        }
        assert(ui.devDraft==DeveloperSettings::Mask&&ui.HelpRows()==2);
        click(DevNext);assert(ui.HelpRows()==2);click(MainRow(2));assert(ui.devDraft==DeveloperSettings::Mask);
        click(Save);assert(ui.devMask==DeveloperSettings::Mask);
        auto wire=gm;wire.devHitSound=25;wire.devObjectSound=35;ui.DevPublish(wire);
        assert(wire.devRequest==ui.devRequest&&wire.devMask==ui.devMask&&wire.devValues==ui.devDraft);
        assert(!wire.devHitSound&&!wire.devObjectSound);
        const auto audioIni=std::filesystem::absolute(out/L"developer-custom-sound.ini");
        const std::string custom="HandHitSound=0\nHandHitSoundVolume=737\nObjectHitSound=1\nObjectHitSoundStrength=413\n";
        {std::ofstream f(audioIni,std::ios::binary);f<<"[VR]\n"<<custom;}
        DeveloperSettings::Writer diagnostics;
        diagnostics.Queue(audioIni.c_str(),wire.devRequest,wire.devMask,wire.devValues,wire.devHitSound,wire.devObjectSound);
        assert(diagnostics.job.get().ok);
        std::ifstream savedAudio(audioIni,std::ios::binary);
        std::string contents((std::istreambuf_iterator<char>(savedAudio)),{});
        contents.erase(std::remove(contents.begin(),contents.end(),'\r'),contents.end());
        assert(contents.starts_with("[VR]\n")&&contents.find(custom)!=std::string::npos);
        puts("PASS DEV opens diagnostics, former tabs inert, all pages save without sound requests or custom sound edits");
        // Clamps, disabled features and inherited values below a menu's floor.
        gm.devEnabled=0;open();click(Tab(TabHands));click(HandHitRow);
        for(int i=0;i<40;++i)click(HitSpeedPlus);assert(ui.draftHitSpeed==HitSpeedMax);
        for(int i=0;i<40;++i)click(HitSpeedMinus);assert(ui.draftHitSpeed==HitSpeedMin);
        click(Tab(TabView));for(int i=0;i<20;++i)click(HudSizeMinus);assert(ui.draftHudSize==50);
        click(Tab(TabImage));for(int i=0;i<30;++i)click(BrightnessPlus);assert(ui.draftBrightness==50);click(ImageReset);assert(ui.draftBrightness==0&&ui.draftContrast==0);
        gm.handHit=gm.weaponHit=gm.hitSpeed=gm.hudSize=0;gm.brightness=gm.contrast=0;open();click(Tab(TabHands));click(HandHitRow);click(WeaponHitRow);click(HitSpeedPlus);assert(!ui.Dirty());
        assert(HandHitSound::WireUp(100)==125&&HandHitSound::WireDown(125)==100&&HandHitSound::WireDown(5)==1&&HandHitSound::WireUp(200)==200);
        assert(ObjectHitSound::WireUp(50)==60&&ObjectHitSound::WireDown(2)==1&&ObjectHitSound::WireUp(100)==100);
        printf("PASS redesigned menu: categories, dependencies, draft retention, guarded exits, independent developer saves and all diagnostic pages\n");
    }
    // Whitelisted INI persistence preserves unrelated keys, comments, and UTF-8 BOM-free bytes.
    {
        const auto file=std::filesystem::absolute(out/L"developer-settings.ini");
        {std::ofstream f(file,std::ios::binary);f<<"; preserve comment\n[VR]\nDeveloperMenu=1\nWorldUnitsPerMetre=325\nScopeGestureLog=0\nUnknownSetting=preserve\n[Buttons]\nRightA=X\n";}
        constexpr auto reserve=WaterEffects::GuardBit;
        constexpr auto trial=WaterEffects::TrialBits;
        static_assert(!(trial&(reserve|WaterEffects::TraceBit|DeveloperSettings::AugLogBit)));
        assert(DeveloperSettings::Read(file.c_str())==(reserve|DeveloperSettings::FailureBit));
        assert(DeveloperSettings::Save(file.wstring(),DeveloperSettings::FailureBit,0));
        assert(DeveloperSettings::Save(file.wstring(),trial,trial));
        assert(DeveloperSettings::Read(file.c_str())==(reserve|trial));
        assert(DeveloperSettings::Save(file.wstring(),trial,0));
        constexpr auto traces=(1u<<22)|(1u<<23)|WaterEffects::TraceBit;
        assert(DeveloperSettings::Read(file.c_str())==reserve);
        assert(DeveloperSettings::Save(file.wstring(),traces,traces));
        assert(DeveloperSettings::Read(file.c_str())==(reserve|traces));
        assert(DeveloperSettings::Save(file.wstring(),traces,0));
        assert(DeveloperSettings::Read(file.c_str())==reserve);
        assert(DeveloperSettings::Save(file.wstring(),reserve,0));
        assert(GetPrivateProfileIntW(L"VR",L"WaterEffectReserve",99,file.c_str())==0);
        assert(DeveloperSettings::Read(file.c_str())==0);
        printf("PASS absent keys enable water reserve and failure records, traces independent, explicit opt-out persists\n");
        assert(DeveloperSettings::Save(file.wstring(),1u<<10,1u<<10,25,15));
        assert(DeveloperSettings::Read(file.c_str())==(1u<<10));
        constexpr uint32_t arrow=DeveloperSettings::ArrowBit;
        DeveloperSettings::Writer writer;
        writer.Queue(file.c_str(),72,trial,trial,0,0);
        auto arm=writer.job.get();
        assert(arm.ok&&arm.configured==((1u<<10)|trial)&&DeveloperSettings::Read(file.c_str())==(1u<<10));
        writer.Queue(file.c_str(),73,trial,0,0,0);
        auto cancel=writer.job.get();
        assert(cancel.ok&&cancel.configured==(1u<<10));
        printf("PASS water trial arm and cancel stay session-only and preserve other settings\n");
        writer.changed=1u<<10;
        assert(!writer.ApplyArrow({true,arrow}));
        writer.changed=arrow;
        assert(!writer.ApplyArrow({false,0}));
        assert(writer.ApplyArrow({true,arrow}) && writer.ApplyArrow({true,0}));
        printf("PASS live arrow applies on successful on/off saves only, independent of logs\n");
        assert(DeveloperSettings::Save(file.wstring(),arrow,arrow));
        assert(GetPrivateProfileIntW(L"VR",L"BodyDirectionArrow",0,file.c_str())==1);
        assert(DeveloperSettings::Read(file.c_str())==((1u<<10)|arrow));
        assert(GetPrivateProfileIntW(L"VR",L"RoomscaleLog",99,file.c_str())==99);
        assert(DeveloperSettings::Save(file.wstring(),arrow,0));
        assert(DeveloperSettings::Read(file.c_str())==(1u<<10));
        printf("PASS body direction arrow: independent developer switch survives reload without enabling logs\n");
        assert(GetPrivateProfileIntW(L"VR",L"WorldUnitsPerMetre",0,file.c_str())==325);
        assert(GetPrivateProfileIntW(L"VR",L"HandHitSoundVolume",0,file.c_str())==250);
        std::ifstream f(file,std::ios::binary);std::string bytes((std::istreambuf_iterator<char>(f)),{});
        assert(bytes.starts_with("; preserve comment")&&bytes.find("UnknownSetting=preserve")!=std::string::npos&&bytes.find("RightA=X")!=std::string::npos);
        assert(!DeveloperSettings::Save(file.wstring(),0,0,0,101));
        assert(!DeveloperSettings::Save(file.wstring(),0,0,2));
        assert(!DeveloperSettings::Save((out/L"no-such-parent"/L"developer.ini").wstring(),1,1));
        printf("PASS developer persistence: allow-list, separate sound keys, unrelated configuration retained, invalid values and failed writes rejected\n");
    }
