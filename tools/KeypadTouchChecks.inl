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
        assert(touchPermission(flags|Board,routeA,true,0)==0);
        assert(route(flags|TouchReady)==routeA);
        const auto reserved=reserveTouch(flags);
        assert(touching(reserved)&&!contact(reserved)&&!(reserved&Miss)&&route(reserved)==routeA);
        assert(touchPermission(reserved,routeA,true,1)==TouchReady);
        assert(!touchPermission(reserved,routeA,false,1)&&!touchPermission(reserved,512|Surface,true,1));
        assert(!touching(reserved|Board));
    }
    auto matrix=CameraMath::Rotation({0,0,0,1});
    Source s{256,1,9622,DeviceSurface::Kind::Monitor,1000};
    assert(!keypad(s));
    s.meshPose=DeviceSurface::smallAxes(matrix.m,s.axes);assert(keypad(s));
    for(auto resource:{9621u,9580u,9581u,DeviceSurface::alarmMovie}){
        auto other=s;other.resource=resource;assert(!keypad(other));
    }
    auto locked=s;locked.displayOnly=true;assert(!keypad(locked));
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
    printf("PASS %zu-bit keypad priority: approach and withdrawal, dropout, reserved RT, fresh pull, focus and page handoff\n",sizeof(void*)*8);
    printf("PASS %zu-bit keypad touch: both hands, rollover before click, pinned release, repeat, slide, overlap, controls, stale pose, page and tracking loss\n",sizeof(void*)*8);
}
