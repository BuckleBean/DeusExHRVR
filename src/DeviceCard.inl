// Called only on the live Scaleform update and render thread. Never read
// account data. The login movie, saved code and XP logger are separate.
namespace DeviceCard {
inline std::atomic<bool> enabled{};
inline std::atomic<uint64_t> taggedUntil{};
inline std::atomic<unsigned> taggedPage{};
struct Owner {uintptr_t root{};unsigned tag{};char path[224]{};};
thread_local Owner known{};
thread_local bool applying{};
void observe(void* controller){
    if(!enabled||applying||!controller||
       HudIsolationCheck::SafePointer(controller,0)!=reinterpret_cast<void*>(VA(0xab925c)))return;
    known={};
    auto wrapper=WheelWrapper(controller);
    if(!wrapper||HudIsolationCheck::KindOf(wrapper)!=HudIsolationCheck::Kind::Child)return;
    char prefix[160]{};
    HudIsolationCheck::SafeText(HudIsolationCheck::SafePointer(wrapper,0x50),prefix,sizeof prefix);
    auto root=HudIsolationCheck::SafePointer(wrapper,0x40);
    if(!prefix[0]||prefix[0]=='('||strlen(prefix)>=sizeof(prefix)-1||
       HudIsolationCheck::KindOf(root)!=HudIsolationCheck::Kind::Root)return;
    known.root=uintptr_t(root); // compare only, no retained dereference
    known.tag=DeviceScreen::session.pointer();
    constexpr char suffix[]=".CodeCollector";
    const auto n=strlen(prefix);
    const bool direct=n>=sizeof(suffix)-1&&!strcmp(prefix+n-(sizeof(suffix)-1),suffix);
    snprintf(known.path,sizeof known.path,"%s%s.codeBox_mc._yrotation",prefix,direct?"":suffix);
}
unsigned flag(void* root,const char* path){
    bool value{};
    return HudIsolationCheck::ReadFlag(root,path,value)?1u+unsigned(value):0u;
}
unsigned state(void* root,const char* path){
    double value{};
    return !HudIsolationCheck::Read(root,path,value)?0u:value==0?1u:value==1?2u:3u;
}
// Read only layout and visibility while this particular code box is flat.
// The icon and translated text can change the button's dimensions.
KeypadTouch::HackButton hackButton(void* root,const char* path,double y,bool keypad){
    char field[256]{};
    const int length=int(strrchr(path,'.')-path);
    auto property=[&](const char* suffix){
        snprintf(field,sizeof field,"%.*s.%s",length,path,suffix);
        return field;
    };
    auto number=[&](const char* suffix,double& v){return HudIsolationCheck::Read(root,property(suffix),v);};
    double alpha{},x{},bx{},by{},w{},h{};
    if(flag(root,property("_visible"))!=2||flag(root,property("button_mc._visible"))!=2||
       !number("_alpha",alpha)||alpha<=0||!number("button_mc._alpha",alpha)||alpha<=0||
       !number("_x",x)||std::abs(x-(keypad?1135.:350.))>=1.||
       !number("button_mc._x",bx)||!number("button_mc._y",by)||
       !number("button_mc._width",w)||!number("button_mc._height",h))return {};
    // CodeCollector's origin in the 1280 x 720 HUD is (39,39) twips.
    return KeypadTouch::button(float(x+bx+1.95),float(y+by+1.95),float(w),float(h),keypad);
}
void login(void* root,unsigned tag,unsigned frame){
    static thread_local unsigned lastTag{},lastFrame{};
    if(tag==lastTag&&frame-lastFrame<6)return;
    lastTag=tag;lastFrame=frame;
    // 0 unavailable, 1 false, 2 true. State 1 login, 2 lockout, 3 other.
    const unsigned flags=flag(root,"_root.MainAuthentication.m_controllerReady_bln")|
        (flag(root,"_root.MainAuthentication.loginWindow_mc._visible")<<2)|
        (flag(root,"_root.MainAuthentication.lockoutWindow_mc._visible")<<4)|
        (flag(root,"_root.MainAuthentication.loginWindow_mc.passwordBox_mc._visible")<<6)|
        (flag(root,"_root.MainAuthentication.loginWindow_mc.m_isKeyboardShown_bln")<<8);
    DeviceStatus::event(DeviceStatus::Login,frame,0,flags,
        state(root,"_root.MainAuthentication.m_authenticationState_num"),
        state(root,"_root.MainAuthentication.m_currentAuthenticationState_num"));
}
void before(void* root,const DeviceTrace::Origin& movie,DeviceTrace::Rotation& saved){
    const auto tag=DeviceScreen::session.pointer();
    if(!tag||applying)return;
    const unsigned frame=unsigned(frameId.load());
    if(DeviceStatus::live()&&(movie.resource==9580||movie.resource==9583||movie.resource==22558)){
        const auto page=DeviceSurface::current(tag,GetTickCount64());
        const bool matched=page.tag&&page.wrapper==movie.wrapper&&page.resource==movie.resource;
        const bool valid=HudIsolationCheck::KindOf(root)==HudIsolationCheck::Kind::Root;
        DeviceStatus::event(DeviceStatus::Movie,frame,0,movie.resource,movie.flags,unsigned(matched)|(unsigned(valid)<<1));
        if(movie.resource==9580&&valid)login(root,tag,frame);
    }
    if(!enabled||movie.call!=0x72d79c)return;
    const bool child=known.tag==tag&&known.root==uintptr_t(root);
    if(!child&&movie.resource!=87483)return;
    const auto page=DeviceSurface::current(tag,GetTickCount64());
    if(page.resource==DeviceSurface::alarmMovie||page.kind!=DeviceSurface::Kind::Monitor||!(page.axes[7]>0&&page.axes[11]>0)||
       HudIsolationCheck::KindOf(root)!=HudIsolationCheck::Kind::Root)return;
    // In the global HUD the controller can address a child of a shared
    // root. A standalone CodeCollector movie uses its own root instead.
    const char* path=child?known.path:"_root.CodeCollector.codeBox_mc._yrotation";
    double angle{};
    const bool compactScreen=DeviceSurface::smallDisplay(page.resource);
    const bool keypad=page.resource==9622;
    const bool touch=KeypadTouch::cardEnabled(page)&&DeviceSurface::touchSurface(page);
    if(!HudIsolationCheck::Read(root,path,angle)||!std::isfinite(angle)||
       std::abs(angle-(keypad?10.:-10.))>.01){
        if(touch)KeypadTouch::observeCard(page,{});
        DeviceStatus::event(DeviceStatus::Card,frame,0,1,child);
        return;
    }
    applying=true;
    strcpy_s(saved.path,path);
    saved.home=angle;
    if(!HudIsolationCheck::Write(root,path,0)){
        saved.path[0]=0;applying=false;
        if(touch)KeypadTouch::observeCard(page,{});
        DeviceStatus::event(DeviceStatus::Card,frame,0,2,child);
        return;
    }
    // Mark only the code box during submission. Its root can also own
    // the cursor, controller prompts and other unrelated HUD artwork.
    if(compactScreen){
        strcpy_s(saved.position,path);
        saved.position[strlen(saved.position)-strlen("rotation")]=0; // _yrotation -> _y
        if(HudIsolationCheck::Read(root,saved.position,saved.y)&&
           std::abs(saved.y-(keypad?440.:100.))<1.&&
           HudIsolationCheck::Write(root,saved.position,saved.y+DeviceSurface::codeShift)){
            taggedPage=tag;taggedUntil=GetTickCount64()+250;
        }else saved.position[0]=0;
        if(touch)KeypadTouch::observeCard(page,saved.position[0]?hackButton(root,path,saved.y,keypad):KeypadTouch::HackButton{});
    }
    if(DeviceStatus::live()){
        double check{};
        const bool flat=HudIsolationCheck::Read(root,path,check)&&std::abs(check)<.01;
        DeviceStatus::event(DeviceStatus::Card,frame,0,flat?3:4,child);
    }
}
void restore(void* root,const DeviceTrace::Rotation& saved){
    if(saved.position[0])HudIsolationCheck::Write(root,saved.position,saved.y);
    const bool restored=HudIsolationCheck::Write(root,saved.path,saved.home);
    if(DeviceStatus::live()){
        double check{};
        if(!restored||!HudIsolationCheck::Read(root,saved.path,check)||std::abs(check-saved.home)>.01)
            DeviceStatus::event(DeviceStatus::Card,unsigned(frameId.load()),0,5);
    }
    applying=false;
}
}
