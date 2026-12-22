// Included by SettingsBridgeChecks. No desktop or game input.
static void CheckKeypadTouch(){
    using namespace KeypadTouch;
    using namespace DeviceScreen;
    constexpr unsigned routeA=256|Surface;
    for(auto flags:{routeA,routeA|Hit,routeA|Miss}){
        assert(touchPermission(flags,routeA,true,0)==TouchReady);
        assert(touchPermission(flags,routeA,false,0)==0);
        assert(touchPermission(flags,routeA,true,.05f)==0);
        assert(touchPermission(flags,512|Surface,true,0)==0);
        assert(touchPermission(flags|Board,routeA,true,0)==TouchReady);
        assert(!touchPermission(flags|Board,routeA,true,.8f));
        assert(route(flags|TouchReady)==routeA);
        const auto reserved=reserveTouch(flags);
        assert(touching(reserved)&&!contact(reserved)&&!(reserved&Miss)&&route(reserved)==routeA);
        assert(touchPermission(reserved,routeA,true,1)==TouchReady);
        assert(!touchPermission(reserved,routeA,false,1)&&!touchPermission(reserved,512|Surface,true,1));
        assert(touching(reserved|Board)&&touchPermission(reserved|Board,routeA,true,.8f)==TouchReady);
        assert(!touching(routeA|Board|Hit|Pad)); // actual controller zoom
    }
    auto matrix=CameraMath::Rotation({0,0,0,1});
    Source s{256,1,9622,DeviceSurface::Kind::Monitor,1000};
    assert(!keypad(s));
    s.meshPose=DeviceSurface::smallAxes(matrix.m,s.axes);assert(keypad(s));
    // A fingertip just right of the centre of 9 also landed inside the
    // 1280x720 code card's Hack button when both movies used the same UV.
    Sample nine{s,{382.f/512,374.f/512,20},1000,true};
    assert(nine.hit.x*1280>927&&nine.hit.x*1280<1060&&nine.hit.y*720>501&&nine.hit.y*720<554);
    assert(cursorY(nine)<.5f&&nine.hit.x==382.f/512&&nine.hit.y==374.f/512);
    auto ray=nine;ray.finger=false;assert(cursorY(ray)==ray.hit.y);
    // The stage button is to the right of the keypad. Its cursor and
    // wall coordinates must never be routed to the same target.
    const auto hack=KeypadTouch::button(926.95f,500.95f,133.1f,53.4f);
    assert(std::abs(hack.x-(1.06f+(993.5f-767)/512))<1e-6f);
    assert(std::abs(hack.y-(.5f+(527.65f-511)/512))<1e-6f);
    assert(hack.contains({hack.x,hack.y,20})&&!hack.contains(nine.hit));
    assert(!hack.contains({hack.x+hack.halfX+.001f,hack.y,20}));
    assert(!hack.contains({hack.x,hack.y-hack.halfY-.001f,20}));
    assert(!KeypadTouch::button(927,501,0,53).halfX&&!KeypadTouch::button(0,501,133,53).halfX);
    for(int hand:{0,1}){
        State gestureTest;
        Frame input{s,1000};
        auto tap=[&](bool onButton,float depth,bool delivered=true){
            input.tick+=10;
            input.tips[hand]={onButton?Contact{hack.cursorX,hack.cursorY,20}:nine.hit,depth,onButton};
            return gestureTest.step(input,input.tick,delivered);
        };
        assert(tap(true,0).hand<0);
        const auto hover=tap(true,.03f);
        assert(hover.hand==hand&&!hover.down&&hover.sample.hack&&cursorY(hover.sample)==hack.cursorY);
        assert(hover.sample.wallHit().y<.2f&&nine.wallHit().y==nine.hit.y);
        assert(!tap(true,.001f).down&&!tap(true,0,false).down);
        const auto pressed=tap(true,0);
        assert(pressed.down&&pressed.sample.hack&&pressed.sample.wallHit().y<.2f);
        assert(!tap(true,0).down&&!tap(true,0).down);
        // Neither a crossing nor a pending press can be handed to 9, or vice versa.
        for(bool from:{false,true}){
            tap(from,.025f);
            assert(!tap(!from,0).down&&!tap(!from,0).down);
            tap(from,.025f);
            assert(!tap(from,0).down&&!tap(!from,0).down&&!tap(!from,0).down);
        }
    }
    // Start with a pointer already on Hack. A failed placement must
    // cancel the fingertip hover and press, but still allow button-up.
    for(int phase:{0,1,2}){
        NativeMenuPointer::CursorState cursor;
        cursor.engaged=cursor.armed=cursor.positioned=true;
        cursor.lastX=955;cursor.lastY=526;cursor.down=phase==2;
        DWORD sent{};
        cursor.Update(true,phase==1,nine.hit.x,cursorY(nine),955,311,false,.02f,
            [](LONG,LONG){return false;},[]{return true;},
            [&](DWORD flags){sent=flags;return true;},true,false,true);
        assert(!cursor.engaged&&!cursor.down&&sent==(phase==2?MOUSEEVENTF_LEFTUP:0u));
    }
    auto sweep=nine;
    for(int y=0;y<512;++y){
        sweep.hit.y=float(y)/512;
        assert(cursorY(sweep)>=0&&cursorY(sweep)<=.5f);
    }
    for(auto resource:{9621u,9580u,9581u,DeviceSurface::alarmMovie}){
        auto other=s;other.resource=resource;assert(!keypad(other));
        auto untouched=nine;untouched.source=other;assert(cursorY(untouched)==nine.hit.y);
    }
    auto locked=s;locked.displayOnly=true;assert(!keypad(locked));
    // New surfaces use their full interactive face, including the top
    // corners. A fresh mesh (or confirmed board) is required.
    const auto priorBoard=DeviceSurface::confirmedBoard.exchange(s.tag);
    const bool priorLift=shortLift;
    const bool priorPoint=earlyPoint;
    auto checkPoint=[&](const Source& page){
        earlyPoint=true;
        const auto range=KeypadTouch::reach(true);
        assert(range.amount(7*inch)==0&&range.amount(5*inch)==1);
        assert(std::abs(range.amount(6*inch)-.5f)<.00001f);
        for(int hand:{0,1}){
            State input;
            Frame f{page,2000};
            auto move=[&](float inches,bool hidden,bool hover=false){
                f.tick+=10;
                f.tips[hand]={{.5f,.5f,20},inches*inch};
                auto a=input.step(f,f.tick,true);
                assert(input.reserved()==hidden&&!a.down&&(a.hand==hand)==hover);
            };
            move(7.1f,false);move(7,true);move(6,true);move(5,true);
            move(2.25f,true);move(2,true,true);
            move(7.5f,true);move(8,true);move(8.1f,false);
            move(7.5f,false);move(6,true);
            f.tips[1-hand]={{.5f,.5f,20},6*inch};
            move(9,true);
            f.tips[1-hand]={};move(9,false);
        }
    };
    checkPoint(s);
    // A repeat needs a new inward crossing, not a different button. Exercise
    // stationary repeated digits and moving between targets with the same lift.
    auto checkLift=[&](const Source& page,bool onCard=false){
        for(bool shorter:{false,true})for(int hand:{0,1}){
            shortLift=shorter;
            State input;
            Frame f{page,2000};
            const float height=shorter?.008f:.016f;
            auto step=[&](float z,int key){
                f.tick+=10;
                f.tips[hand]={onCard?Contact{hack.cursorX,hack.cursorY,20}:
                    Contact{key==1?.275f:.5f,.41f,20},z,onCard};
                return input.step(f,f.tick,true);
            };
            assert(step(.008f,1).hand<0&&!step(0,1).down&&!step(0,1).down);
            unsigned code=0;
            for(int key:{1,1,2,2}){
                auto hover=step(code?height:.016f,key);
                assert(hover.hand==hand&&!hover.down);
                assert(!step(.001f,key).down);
                auto hit=step(.001f,key);
                assert(hit.down&&hit.hand==hand&&hit.sample.hack==onCard);
                code=code*10+(onCard?key:hit.sample.hit.x<.4f?1:2);
                assert(!step(.001f,key).down);
                for(int i=0;i<10;++i)assert(!step(i%2?0.f:height-.0001f,key).down);
            }
            assert(code==1122);
            // Contact loss cannot carry the shorter lift into a new approach.
            f.tips[hand]={};f.tick+=10;input.step(f,f.tick,true);
            assert(step(.008f,2).hand<0&&!step(0,2).down&&!step(0,2).down);
        }
    };
    checkLift(s);checkLift(s,true);
    for(unsigned id:{9580u,9582u,9583u,22558u,9581u,9621u,DeviceSurface::alarmMovie}){
        auto page=s;page.resource=id;page.meshPose=false;
        assert(!DeviceSurface::touchSurface(page));
        if(id==9581){
            page.kind=DeviceSurface::Kind::Board;
            page.axes[7]=209.35f;page.axes[11]=115.275f;
            auto stale=page;stale.tag+=256;assert(!DeviceSurface::touchSurface(stale));
        }else if(DeviceSurface::computer(id)){
            page.meshPose=DeviceSurface::computerAxes(matrix.m,page.axes);
        }else page.meshPose=DeviceSurface::smallAxes(matrix.m,page.axes,id);
        assert(DeviceSurface::touchSurface(page));
        checkPoint(page);checkLift(page);
        auto background=page;background.displayOnly=true;assert(!DeviceSurface::touchSurface(background));
        for(int hand:{0,1}){
            State input;
            Frame f{page,2000};
            auto send=[&](float z,float x=.03f,bool delivered=true){
                f.tick+=10;
                f.tips[hand]={{x,.04f,15},z};
                return input.step(f,f.tick,delivered);
            };
            assert(send(0).hand<0&&send(.03f).hand==hand&&!send(0).down&&!send(0,.03f,false).down);
            auto tap=send(.001f);assert(tap.down&&tap.hand==hand&&tap.sample.hit.y==.04f);
            assert(!send(0).down&&!send(0).down);
            assert(!send(.02f).down&&!send(0,.9f).down&&!send(0,.9f).down);
            assert(!send(.02f,.9f).down&&!send(0,.9f).down);
            f.source=background;assert(send(0,.9f).hand<0&&!input.reserved());
        }
    }
    shortLift=priorLift;
    DeviceSurface::confirmedBoard=priorBoard;
    earlyPoint=false; // previous pose and cursor distances remain available
    auto unsupported=s;unsupported.resource=41780;assert(!DeviceSurface::touchSurface(unsupported));
    const auto laser=KeypadTouch::button(141.95f,160.95f,133.1f,53.4f,false);
    assert(laser.x>1&&std::abs(laser.x-hack.x)<1e-5f&&std::abs(laser.y-hack.y)<1e-5f);
    auto center=project(s,matrix,{0,48.34536,8.68074+3.16},316);
    assert(std::abs(center.depth-.01f)<1e-6f&&center.hit.x==.5f&&center.hit.y==.5f);
    for(int hand:{0,1}){
        State state;
        Frame frame{s,1000};
        auto move=[&](float depth,bool delivered=true,float x=.5f,bool allow=true){
            frame.tick+=10;
            frame.tips[hand]={{x,.55f,20},depth};
            return state.step(frame,frame.tick,delivered,allow);
        };
        assert(move(-.005f).hand<0); // already touching on entry
        assert(move(.03f).hand==hand&&!move(.01f).down);
        assert(!move(0).down&&!move(0,false).down); // require a native query
        auto press=move(-.01f,true,.7f);
        assert(press.down&&press.hand==hand&&press.sample.hit.x==.5f);
        auto up=move(0,true,.7f);assert(!up.down&&up.sample.hit.x==.5f);
        assert(cursorY(press.sample)<.5f&&cursorY(press.sample)==cursorY(up.sample)&&up.sample.hit.y==.55f);
        for(int i=0;i<30;++i)assert(!move(i%2?.01f:0,true,i%2?.7f:.3f).down);
        assert(!move(.019f).down&&!move(.001f).down&&move(.001f).down&&!move(0).down);
        assert(move(.02f,true,.5f,false).hand<0&&move(.02f).hand<0&&move(0).hand<0);
        assert(move(.06f).hand<0&&move(.022f).hand==hand);
        assert(!move(0).down);
        frame.source.tag+=256;
        assert(move(0).hand<0); // new visit cannot inherit a pending click
        assert(move(.025f).hand==hand&&!move(0).down);
        frame.tips[hand]={};assert(state.step(frame,frame.tick,true).hand<0);
        assert(move(0).hand<0);
        assert(move(.022f).hand==hand);
        frame.tick+=130;assert(move(0).hand<0);
        assert(move(.02f,true,.05f).hand<0&&move(0).hand<0);
        assert(move(.108f).hand<0&&!state.reserved());
        assert(move(.08f).hand<0&&!state.reserved());
        assert(move(.065f).hand<0&&state.reserved());
        assert(move(.045f).hand==hand&&state.reserved());
        assert(move(.095f).hand<0&&state.reserved());
        frame.tips[hand]={};frame.tick+=40;
        assert(state.step(frame,frame.tick,true).hand<0&&state.reserved());
        frame.tick+=60;assert(state.step(frame,frame.tick,true).hand<0&&!state.reserved());
    }
    earlyPoint=priorPoint;
    State state;
    Frame frame{s,2000};
    int clicks=0;
    for(float depth:{.025f,0.f,-.002f,0.f,.01f,0.f}){
        frame.tick+=10;
        frame.tips[0]={{.3f,.56f,10},depth};frame.tips[1]={{.7f,.56f,10},depth};
        if(state.step(frame,frame.tick,true).down)++clicks;
    }
    assert(clicks==1);
    GameMenuPointer::State trigger;
    trigger.Update(true,true,0,true,false);
    trigger.Update(true,false,.85f,false,false); // pulled in touch range
    trigger.Update(true,true,.85f,true,false);
    assert(!trigger.down&&!trigger.nativeTrigger);
    trigger.Update(true,true,0,true,false);
    trigger.Update(true,true,.85f,true,false);assert(trigger.down);
    printf("PASS %zu-bit keypad touch: separate Hack and wall coordinates, pointer preserved, failed placement cancels touch\n",sizeof(void*)*8);
    printf("PASS %zu-bit Hack button: card placement, either hand, hover, tap, neutral wall hit and no transfer to or from 9\n",sizeof(void*)*8);
    printf("PASS %zu-bit device touch: hacking, computer pages, laser and alarm panels, edges, display-only, large jumps, held contact and both hands\n",sizeof(void*)*8);
    printf("PASS %zu-bit keypad priority: approach and withdrawal, dropout, reserved RT, fresh pull, focus and page handoff\n",sizeof(void*)*8);
    printf("PASS %zu-bit repeat taps: 1122, both hands, all devices, short and original lift, first approach, held contact and tracking loss\n",sizeof(void*)*8);
    printf("PASS %zu-bit early pointing: 7 inch cursor handoff, 5 inch extension, unchanged hover, 8 inch release, either hand, all devices and opt-out\n",sizeof(void*)*8);
    printf("PASS %zu-bit keypad touch: both hands, rollover before click, pinned release, repeat, slide, overlap, controls, stale pose, page and tracking loss\n",sizeof(void*)*8);
}
