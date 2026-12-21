// Standalone checks. Compile as x86 for the supported in-process menu stack.
#include "ApartmentView.h"
#include "ApartmentVisibility.h"
#include "ScreenMode.h"
#include <cassert>
#include <cstdio>
using namespace Apartment;
using namespace Transport;
void checkVisibility(){
    Vertex a{{4100,5100,4800},{0,0,1},0,0},b=a,c=a;
    b.p.x+=200;c.p.y+=200;
    auto seam=a,flipped=b;
    seam.u=1;flipped.n.z=-1;
    std::vector<Vertex> triangles{a,b,c,c,a,b,seam,flipped,c};
    auto compact=triangles;
    auto indices=Visibility::indexMesh(compact);
    assert(indices.size()==triangles.size()&&compact.size()==5);
    for(size_t i=0;i<indices.size();++i)
        assert(!std::memcmp(&compact.at(indices[i]),&triangles[i],sizeof(Vertex)));
    std::vector<Vertex> depth;
    for(unsigned id:{9087,9433,9680})Visibility::collect(depth,id,triangles);
    assert(depth.empty());
    Visibility::collect(depth,9411,triangles);
    assert(depth.size()==triangles.size());
    b.p.x=a.p.x+10;
    assert(!Visibility::occluder(a.p,b.p,c.p));
    assert(!Visibility::occluder({6600,5000,4800},{6600,5500,4800},{6600,5000,5200}));
    std::array<Light,12> lamps{};
    lamps[0]={{0,160,1960},20,{1,1,1},1};
    lamps[1]={{0,160,1960},20,{1,1,1},0};
    lamps[11]={{800,600,2100},180,{1,1,1},1};
    Visibility::LampGrid grid;
    grid.build(lamps);
    unsigned visited=0;
    for(unsigned z=0;z<2;z++)for(unsigned y=0;y<2;y++)for(unsigned x=9;x<=10;x++){
        assert(grid.masks[(z*64+y)*64+x]==1);
        ++visited;
    }
    assert(visited==8&&grid.masks[0]==0&&grid.masks[(1*64+3)*64+15]==(1u<<11));
    puts("PASS apartment depth exclusions, indexed seams and lamp grid boundaries");
}
void checkVisits(){
    Visit v;
    Tracking t{};t.valid=1;t.head.orientation.w=1;
    constexpr uint64_t start=2000000000ull;
    RenderInfo gap{},pause{};
    pause.coverState=ApartmentPicture(false,2,0,0,false);
    for(unsigned hz:{45,60,72,80,90,120,144}){
        const auto period=1000000000ull/hz;
        v.clear();t.displayTime=start;t.head.position.x=0;
        assert(v.enter(true,t,false)&&v.night==1);
        v.waiting=true;t.head.position.x=.5f;
        for(unsigned i=0;i<hz;i++){
            t.displayTime+=period;
            assert(v.enter(true,t,false)&&v.night==1&&v.tv.position.x==0);
            if(v.brightness(t.displayTime)>0)v.nightVisible=true;
        }
        assert(v.nightVisible&&!v.waiting);
        for(unsigned i=0;i<5;i++){
            t.displayTime+=period;
            v.leave(gap,t,false);
        }
        float last=1;
        for(unsigned i=0;i<=hz;i++){
            t.displayTime+=period;
            assert(v.enter(false,t,false)&&v.tv.position.x==0&&v.night<=last);
            if(!i)assert(v.night==1);
            last=v.night;
        }
        assert(last==0);
        assert(v.enter(true,t,false)&&v.tv.position.x==.5f);
    }
    for(int i=0;i<7;i++){
        v.clear();t.displayTime=start;t.head.position.x=0;
        assert(v.enter(true,t,false));
        v.nightVisible=true;t.head.position.x=1;
        if(i==0)v.leave(pause,t,false);
        if(i==1)t.displayTime+=250000001;
        if(i==2)v.leave(gap,t,true);
        if(i==3){t.valid=0;v.leave(gap,t,false);t.valid=1;}
        if(i==4)--t.displayTime;
        if(i==5){t.valid=0;assert(!v.enter(true,t,false));t.valid=1;}
        assert(v.enter(false,t,i==6)&&v.night==0&&v.tv.position.x==1);
    }
    v.clear();assert(v.enter(true,t,false));
    assert(v.enter(false,t,false)&&v.night==0); // never drew the room
    assert(v.enter(true,t,false));v.nightVisible=true;
    assert(v.enter(false,t,false)&&v.night==1);
    t.displayTime+=400000000;
    assert(v.enter(false,t,false)&&v.night==.5f);
    t.displayTime+=400000000;
    assert(v.enter(false,t,false)&&v.night==0);
    puts("PASS Game Over, five-frame gap at seven rates, 800 ms dawn, late room, interruption and recenter");
}
int main(){
    checkVisibility();
    checkVisits();
    constexpr uint64_t first=781234567890123ull;
    assert(arrival(first,first-1)==0.f&&arrival(first,first)==0.f);
    assert(arrival(first,first+200000000)==.5f);
    assert(arrival(first,first+400000000)==1.f);
    for(unsigned hz:{72,80,90,120,144}){
        float last=0;
        for(unsigned i=0;i<=hz;i++){
            auto stamp=first+1000000000ull*i/hz;
            float light=arrival(first,stamp);
            assert(light>=last&&light<=1.f&&arrival(first,stamp)==light);
            last=light;
        }
        assert(last==1.f);
    }
    puts("PASS title room fade and repeated timestamps at five refresh rates");
#ifdef _M_IX86
    // Synthetic manager matching the checked 32-bit executable layout.
    unsigned int mgr[7]{},a[2]{},b[2]{};
    uintptr_t base=uintptr_t(mgr)-(0xe126e4-0x400000);
    mgr[0]=base+0xabfcb0-0x400000;
    a[0]=base+0xabfeac-0x400000;b[0]=base+0xabfe14-0x400000;
    a[1]=b[1]=1;
    bool live=true;
    assert(!ScreenMode::Menu(base,live)&&!live);
    mgr[6]=uintptr_t(a);
    assert(ScreenMode::Menu(base,live)&&!live);
    mgr[6]=0;mgr[5]=1;mgr[1]=uintptr_t(a);
    assert(ScreenMode::Menu(base,live)&&live);
    a[1]=0;assert(ScreenMode::Menu(base,live)&&!live);
    a[1]=1;mgr[2]=uintptr_t(b);mgr[5]=2;assert(ScreenMode::Menu(base,live)&&!live);
    mgr[1]=uintptr_t(b);mgr[2]=uintptr_t(a);assert(ScreenMode::Menu(base,live)&&!live);
    mgr[5]=1;assert(ScreenMode::Menu(base,live)&&!live);
    mgr[5]=0;mgr[6]=uintptr_t(b);assert(ScreenMode::Menu(base,live)&&!live);
    mgr[5]=5;assert(!ScreenMode::Menu(base,live)&&!live);
    mgr[5]=1;mgr[0]=0;assert(!ScreenMode::Menu(base,live)&&!live);
    puts("PASS title, missing movie, retained title, Pause, nested stacks and invalid manager");
#endif
    unsigned cases=0;
    for(unsigned reason=0;reason<256;++reason)for(unsigned mode=0;mode<3;++mode)
    for(unsigned mask=0;mask<4;++mask)for(unsigned flags=0;flags<16;++flags){
        RenderInfo pair{};pair.mode=mode;pair.eyeMask=mask;
        pair.coverState=WheelFrameLog|ApartmentPicture(flags&1,reason,mode,mask,flags&14);
        assert(title(pair)==(reason==2&&mode==0&&mask==0&&flags==1));
        assert(gameOver(pair)==(reason==8&&mode==0&&mask==0&&flags==0));
        assert((screen(pair)==0)==(!reason&&!flags));
        ++cases;
    }
    RenderInfo conflict{};conflict.coverState=TitleScreen|GameOverScreen;
    assert(!title(conflict)&&!gameOver(conflict));
    printf("PASS %u picture combinations\n",cases);
    unsigned hits=0,projections=0;
    for(int degrees=-180;degrees<=180;degrees+=15)for(float tilt:{-.77f,0.f,.53f}){
        float a=degrees*.00872664626f;
        const float c=std::cos(a),s=std::sin(a),cp=std::cos(tilt/2),sp=std::sin(tilt/2);
        Pose head{{c*sp,s*cp,-s*sp,c*cp},{1.5f,.75f,-2.5f}};
        auto tv=place(head);
        assert(tv.orientation.x==0&&tv.orientation.z==0);
        assert(std::abs(std::hypot(tv.position.x-1.5f,tv.position.z+2.5f)-2.1336f)<.00001f);
        assert(std::abs(tv.position.y-.75f-rise)<.00001f);
        for(auto screen:{tv,SettingsMenu::PanelPose(tv)}){
            for(float u:{-.04f,.005f,.16f,.50f,.83f,.997f,1.04f})
            for(float v:{-.01f,.01f,.5f,.96f,1.01f}){
                auto p=SettingsMenu::Rotate(tv.orientation,{(u-.5f)*width,(.5f-v)*height,.8f});
                Pose aim{tv.orientation,{screen.position.x+p.x,screen.position.y+p.y,screen.position.z+p.z}};
                float x,y;bool ok=SettingsMenu::Hit(aim,screen,x,y,width,height);
                assert(ok==(u>=0&&u<1&&v>=0&&v<1));
                if(ok)assert(std::abs(x-u*1600)<.005f&&std::abs(y-v*900)<.005f);
                ++hits;
            }
        }
        for(float lean:{-.30f,0.f,.30f})for(float ipd:{-.032f,.032f}){
            Eye eye{head,-.82f,.94f,.80f,-.93f};
            auto delta=SettingsMenu::Rotate(tv.orientation,{lean+ipd,lean,lean/2});
            eye.pose.position={head.position.x+delta.x,head.position.y+delta.y,head.position.z+delta.z};
            auto frame=camera(tv,eye);
            for(float u:{-.5f,0.f,.5f})for(float v:{-.5f,0.f,.5f}){
                V3 vec=Scene::center+V3{u*scale*width,0,v*scale*height}-frame.eye;
                // Independent physical screen projection with a pitched viewer.
                float x=width*u-lean-ipd,y=rise+height*v-lean,z=distance+lean/2;
                float depth=z*std::cos(tilt)+y*std::sin(tilt);
                assert(std::abs(dot(vec,frame.forward)/scale-depth)<.00001f);
                assert(std::abs(dot(vec,frame.right)/scale-x)<.00001f);
                assert(std::abs(dot(vec,frame.up)/scale-(y*std::cos(tilt)-z*std::sin(tilt)))<.00001f);
                ++projections;
            }
        }
    }
    printf("PASS %u game/settings pointer rays and %u projected TV points\n",hits,projections);
}
