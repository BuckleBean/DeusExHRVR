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
    // Computer email panes, board gestures and physical glass are independent.
    const auto oldMail=mailScroll.exchange(true),oldDrag=boardDrag.exchange(true);
    const auto oldStop=computerStop.exchange(true);
    auto mail=s;mail.resource=9582;mail.meshPose=DeviceSurface::computerAxes(matrix.m,mail.axes);
    auto canvas=s;canvas.resource=9581;canvas.kind=DeviceSurface::Kind::Board;
    canvas.axes[7]=209.35f;canvas.axes[11]=115.275f;
    for(int hand:{0,1})for(float scale:{240.f,316.f,420.f}){
        State input;
        Frame f{mail,3000};f.scale=scale;
        auto send=[&](float z,float x=.4f,float y=.4f,bool ack=true,bool allow=true){
            f.tick+=10;
            f.tips[hand]={{x,y,15},z};
            return input.step(f,f.tick,ack,allow);
        };
        assert(send(.024f).hand==hand&&!send(0).down);
        // Press on the very first confirmed contact, before any movement
        // or lift. The bridge uses the down edge for the haptic pulse.
        auto contact=send(0);
        assert(contact.down&&contact.hand==hand&&input.holding()&&!contact.wheel);
        for(int i=0;i<40;++i){auto a=send(0);assert(!a.down&&!a.wheel);}
        const float stride=.5f*inch*scale/(2*mail.axes[11]);
        assert(!send(0,.4f,.4f-stride*.55f).wheel);
        assert(!send(0,.4f,.4f-stride*1.1f).wheel);
        auto scroll=send(0,.4f,.4f-stride*1.65f);
        assert(!scroll.down&&scroll.wheel==-1&&scroll.sample.hit.x==.4f&&scroll.sample.hit.y==.4f);
        assert(!send(0,.8f,.4f-stride*2.1f).wheel);
        auto across=send(0,.8f,.4f-stride*2.7f);
        assert(across.wheel==-1&&across.sample.hit.x==.4f);
        assert(send(0,.8f,.4f-stride*1.6f).wheel==1);
        assert(!send(.009f,.4f,.4f+stride*2).wheel);
        assert(!send(.009f).down);
        assert(!send(0).down&&send(.009f).down);
        assert(!send(.01f).down&&!send(0).down&&!send(.02f,.4f,.4f,true,false).down);
        // The initial press and release stay at the first contact. Lifting
        // across either pane must not add a wheel step or second click.
        for(float drift:{-stride*1.125f,stride*1.125f})for(bool lateral:{false,true}){
            input={};send(.03f);send(0);
            const auto dx=lateral?drift:0.f,dy=lateral?0.f:drift;
            auto tap=send(0);
            assert(tap.down&&!tap.wheel&&tap.sample.hit.x==.4f&&tap.sample.hit.y==.4f);
            auto up=send(.009f,.4f+dx,.4f+dy);
            assert(!up.down&&!up.wheel&&up.sample.hit.x==.4f&&up.sample.hit.y==.4f);
            assert(!send(.02f).down);
            input={};send(.03f);send(0);
            assert(!send(.009f,.4f+dx,.4f+dy,false).down);
            auto delayed=send(.015f,.4f+dx,.4f+dy);
            assert(delayed.down&&!delayed.wheel&&delayed.sample.hit.y==.4f);
        }
        // A second contact on the release tick must be sampled separately.
        input={};send(.03f);send(0);assert(send(.009f).down);
        auto priorUp=send(0,.4f,.41f);
        assert(!priorUp.down&&priorUp.sample.hit.y==.4f);
        auto next=send(.009f,.4f,.41f);
        assert(!next.down&&next.sample.hit.y==.41f);
        auto second=send(.02f);
        assert(second.down&&second.sample.hit.y==.41f&&!send(.02f).down);
        // Previously, drift at the confirmed press sent a scroll on lift.
        input={};send(.03f);send(0);
        assert(!send(0,.4f,.4f+stride*1.1f,false).down);
        auto fast=send(0,.4f,.4f+stride*1.1f);
        assert(fast.down&&!fast.wheel&&fast.sample.hit.y==.4f);
        auto end=send(.009f,.4f,.4f-stride*1.1f);
        assert(!end.down&&!end.wheel&&!send(.02f).down);
        for(float direction:{-1.f,1.f}){
            auto move=[&](float steps,float depth=0.f){
                auto a=send(depth,.4f,.4f+direction*steps*stride);
                assert(!a.down);return a.wheel;
            };
            // A jump and rebound, even after a long hold, cannot scroll.
            input={};send(.03f);send(0);assert(send(0).down);
            assert(!move(1.1f)&&!move(-.07f)&&!move(0,.009f));
            input={};send(.03f);send(0);assert(send(0).down);
            for(int j=0;j<20;j++)assert(!move(3));
            assert(!move(0)&&!move(0,.009f));
            // Isolated shifts separated by pauses are not a single slide.
            input={};send(.03f);send(0);assert(send(0).down);
            for(int j=1;j<=4;j++)for(int pause=0;pause<16;pause++)assert(!move(j*.55f));
            assert(!move(0,.009f));
            // Motion up to the old threshold, then withdrawal. Even a
            // large final displacement in either direction is ignored.
            input={};send(.03f);send(0);assert(send(0).down);
            for(int j=1;j<=11;j++)assert(!move(.1f*j));
            assert(!move(2,.003f)&&!move(3,.009f));
            // Sideways and inward motion are not deliberate vertical travel.
            input={};send(.03f);send(0);assert(send(0).down);
            for(int j=1;j<=5;j++)assert(!send(0,.4f+j*.03f,.4f+direction*stride*.55f*j).wheel);
            input={};send(.03f);send(0);assert(send(0).down);
            for(int j=1;j<=5;j++)assert(!move(j*.55f,-.009f*j));
            // Multiple menu ticks for one pose supply no extra evidence.
            input={};send(.03f);send(0);assert(send(0).down);
            assert(!move(.55f));
            for(int j=2;j<=5;j++){
                f.tips[hand].hit.y=.4f+direction*stride*.55f*j;
                assert(!input.step(f,f.tick,true).wheel);
            }
            assert(!move(1.1f)&&move(1.65f)==int(direction));
            auto stop=send(0,.4f,.4f+direction*stride*3,true,false);
            assert(!stop.down&&!stop.wheel&&!move(4));
        }
        // The reading pane owns a swipe started there. Lift ends the
        // gesture, and the next press can target a different pane.
        input={};send(.03f,.8f);send(0,.8f);assert(send(0,.8f).down);
        for(int j=1;j<=4;j++)assert(!send(0,.8f,.4f+stride*.32f*j).wheel);
        assert(send(0,.8f,.4f+stride*1.6f).wheel==1);
        auto body=send(0,.2f,.4f+stride*2.7f);
        assert(!body.down&&body.wheel==1&&body.sample.hit.x==.8f);
        assert(!send(.009f,.2f).wheel&&!send(0,.2f).down&&send(0,.2f).down);
        input={};send(.03f);send(0);assert(send(0).down);
        auto cancel=send(0,.4f,.4f-stride*2,true,false);
        assert(!cancel.down&&!cancel.wheel&&!send(0).down);
        mailScroll=false;
        input={};send(.03f);send(0);assert(send(0).down);
        for(int j=1;j<=8;j++)assert(!send(0,.4f,.4f+stride*.55f*j).wheel);
        assert(!send(.009f).down);
        mailScroll=true;
        input={};send(.03f);send(0);send(.009f,.4f,.4f,false);
        assert(!send(.02f,.4f,.4f,true,false).down&&!send(.02f).down);
        input={};send(.03f);send(0);
        assert(!send(0,.4f,.2f,false).wheel);
        f.source=canvas;assert(!send(0).down);
        send(.025f);send(0);assert(send(0).down);
        assert(send(0,.405f).sample.hit.x==.4f);
        auto drag=send(0,.45f,.37f);
        assert(drag.down&&drag.sample.hit.x==.45f&&drag.sample.hit.y==.37f);
        assert(!send(.009f,.45f,.37f).down);
        send(0,.45f,.37f);assert(send(0,.45f,.37f).down);
        assert(!send(0,.45f,.37f,true,false).down&&!send(0).down);
        std::array<Matrix,223> palette{};palette.fill(matrix);
        auto palm=hand?101u:130u;
        Tip t{{.5f,.5f,10},-.01f};
        stopAtGlass(mail,t,palette.data(),palm,scale);
        auto displacement=[&](unsigned bone){
            return std::hypot(palette[bone].m[13],palette[bone].m[14])/scale;
        };
        for(unsigned i=palm-1;i<=palm+15;++i)assert(std::abs(displacement(i)-.01f)<1e-5f);
        assert(!displacement(palm-2)&&!displacement(palm+16)&&t.depth==-.01f);
        stopAtGlass(canvas,t,palette.data(),palm,scale);
        assert(std::abs(displacement(palm)-.01f)<1e-5f);
    }
    mailScroll=oldMail;boardDrag=oldDrag;computerStop=oldStop;
    puts("PASS email press before lift, delayed samples, fast repeats, swipe after press and scrolling disabled");
    puts("PASS deliberate email slides, separate panes, no scroll on press drift, rebound, stale poses or withdrawal");
    puts("PASS email pane swipes and taps, board pan, interrupted presses, computer glass, both hands and three scales");
    {
        Transport::Tracking grips{};grips.valid=1;
        assert(!ModelHandAlignment::DeviceGrips(grips,true));
        grips.leftGrip.valid=1;
        assert(ModelHandAlignment::DeviceGrips(grips,true)==Transport::LeftTracked);
        assert(!ModelHandAlignment::DeviceGrips(grips,false));
        grips.rightGrip.valid=1;
        assert(ModelHandAlignment::DeviceGrips(grips,true)==(Transport::LeftTracked|Transport::RightTracked));
        grips.leftGrip.valid=0;
        assert(ModelHandAlignment::DeviceGrips(grips,true)==Transport::RightTracked);
        puts("PASS independent device grips, disabled left hand and grip recovery");
        Session visit;
        int merchant{},another{};
        visit.movie(Page::Shop,true,&merchant);visit.begin();
        assert(!visit.pointer());
        visit.begin(false,true);const auto serial=visit.pointer();assert(serial);
        visit.movie(Page::Shop,false,&another);assert(visit.pointer()==serial);
        visit.movie(Page::Login,true,&another);assert(!visit.pointer());
        visit.movie(Page::Login,false,&another);assert(!visit.pointer());
        visit.begin(false,true);assert(visit.pointer());
        visit.movie(Page::Shop,true,&another);assert(!visit.pointer());
        visit.begin(false,true);visit.movie(Page::Shop,false,&another);assert(!visit.pointer());
        puts("PASS trade owner, opt-in, overlaps, replacement, stale close and teardown");

        const auto savedVisit=session.shopVisit.exchange(s.tag);
        const auto savedTouch=DeviceSurface::shopTouch.exchange(true);
        Source shop{s.tag,1,ShopPanel::movie,DeviceSurface::Kind::Monitor,1000};
        assert(DeviceSurface::identify(shop.resource,30,0x701fda,1024,1024,shopMask)==shop.kind);
        assert(DeviceSurface::identify(shop.resource,30,0x701fda,1024,1024,shopMask|alarmMask)!=shop.kind);
        assert(!accepts(shop));
        shop.meshPose=true;
        const auto head=CameraMath::HorizontalDirection(matrix,matrix);
        for(float scale:{240.f,316.f,420.f}){
            assert(ShopPanel::place(head,scale,shop.axes)&&accepts(shop));
            assert(!ShopPanel::place(head,scale,shop.axes,13)&&!ShopPanel::place(head,scale,shop.axes,31));
            for(unsigned distance=14;distance<=30;++distance){
                float axes[12]{};
                assert(ShopPanel::place(head,scale,axes,distance));
                for(int j=0;j<3;++j){
                    const float forward=(axes[j]-shop.axes[j])/(scale*ShopPanel::inch);
                    assert(std::abs(forward-(float(distance)-19)*head.m[8+j])<.0001f);
                    assert(axes[4+j]==shop.axes[4+j]&&axes[8+j]==shop.axes[8+j]);
                }
            }
            const auto a=shop.axes;
            assert(std::abs(a[7]/scale-16*ShopPanel::inch)<.00001f);
            assert(std::abs(a[11]/scale-9*ShopPanel::inch)<.00001f&&a[2]+a[10]<0);
            for(float x:{.02f,.5f,.98f})for(float y:{.02f,.5f,.98f}){
                DeviceSurface::Ray r{};auto tip=matrix;
                for(int j=0;j<3;++j)r.direction[j]=tip.m[12+j]=a[j]+(2*x-1)*a[4+j]+(1-2*y)*a[8+j];
                const auto hit=DeviceSurface::board(a,r);
                const auto finger=project(shop,tip,{0,0,0},scale);
                assert(hit.valid()&&std::abs(hit.x-x)<.00001f&&std::abs(hit.y-y)<.00001f);
                assert(std::abs(finger.depth)<.00001f&&std::abs(finger.hit.x-x)<.00001f&&std::abs(finger.hit.y-y)<.00001f);
            }
        }
        shortLift=true;
        for(int hand:{0,1}){
            State input;Frame f{shop,2000};
            auto tap=[&](float z){f.tick+=10;f.tips[hand]={{.5f,.5f,10},z};return input.step(f,f.tick,true);};
            assert(tap(.04f).hand==hand&&!tap(.001f).down&&tap(.001f).down&&!tap(.001f).down);
            assert(!tap(.010f).down&&!tap(.001f).down&&tap(.001f).down);
        }
        const auto priorSwipe=shopScroll.load(),priorMail=mailScroll.load();
        for(bool swipe:{false,true})for(int hand:{0,1})for(int direction:{-1,1}){
            shopScroll=swipe;mailScroll=!swipe;
            State input;Frame f{shop,3000};f.scale=420;
            auto move=[&](float distance,float depth=0.f,bool ack=true){
                f.tick+=10;f.tips[hand]={{.5f,.5f+direction*distance/18.f,15},depth};
                return input.step(f,f.tick,ack);
            };
            assert(move(0,.03f).hand==hand&&!move(0).down&&!move(0,0,false).down);
            const auto tap=move(0);
            assert(tap.down&&tap.hand==hand&&!tap.wheel);
            for(float y:{0.f,.2f,.4f,.6f}){
                auto a=move(y);assert(!a.wheel&&!a.down);
            }
            const auto first=move(.8f);
            assert(!first.down&&first.wheel==(swipe?direction:0));
            if(swipe)assert(first.sample.hit.y==.5f);
            assert(!move(1.f).wheel&&move(1.4f).wheel==(swipe?direction:0));
            assert(!move(2.4f,.009f).wheel&&!move(2.4f).down&&move(2.4f).down);
        }
        const auto priorCategories=shopCategories.exchange(true);
        for(int hand:{0,1})for(int direction:{-1,1})for(float scale:{240.f,316.f,420.f}){
            assert(ShopPanel::place(head,scale,shop.axes));
            for(int mode=0;mode<8;++mode){
                shopScroll=mode!=1;shopCategories=mode!=2;
                const auto& src=mode==3?mail:shop;
                mailScroll=true;
                State input;Frame f{src,4000};f.scale=scale;
                int taps=0,steps=0,changes=0;
                auto move=[&](float x,float y,float z=0.f,bool ack=true){
                    f.tick+=10;
                    f.tips[hand]={{.5f+direction*x/32,.5f+y/18,15},z};
                    const auto a=input.step(f,f.tick,ack);
                    taps+=a.down;
                    steps+=a.wheel;
                    if(a.category){
                        assert(!a.down&&!a.wheel&&a.hand==hand&&a.sample.hit.x==.5f&&a.sample.hit.y==.5f);
                        assert(a.category==-direction);
                        ++changes;
                    }
                };
                move(0,0,.03f);move(0,0);move(0,0,0,false);move(0,0);
                assert(taps==1&&!steps&&!changes);
                if(mode==4)for(int j=1;j<=5;++j)move(0,.2f*j); // first vertical step locks out categories
                if(mode==5)move(4,0); // one jump never suffices
                if(mode==6)move(0,0,.009f); // after lift
                if(mode==7)for(int j=1;j<=6;++j)move(.2f*j,.17f*j); // diagonal
                if(mode<5)for(int j=1;j<=4;++j)move(.2f*j,mode==4?1.f:0.f);
                assert(!changes);
                if(mode<5)for(int j=5;j<=12;++j)move(.2f*j,mode==4?1.f:0.f);
                if(mode==0){
                    for(int j=10;j>=-10;--j)move(.2f*j,0);
                    for(int j=1;j<=8;++j)move(0,.2f*j);
                }
                assert(taps==1&&changes==(mode==0)&&steps==(mode==4));
            }
        }
        puts("PASS shop categories: both hands and directions, one per contact, diagonal, reversal, lift, vertical lock and opt-outs");
        shopCategories=priorCategories;
        shopScroll=priorSwipe;mailScroll=priorMail;
        puts("PASS 14 through 30 inch shop placements, immediate taps, independent swipes, both directions and repeat on lift");
        DeviceSurface::shopTouch=false;assert(!accepts(shop));
        DeviceSurface::shopTouch=savedTouch;session.shopVisit=savedVisit;
        puts("PASS shop reach, ray and fingertip agreement, both hands, repeat taps and opt-out");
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
