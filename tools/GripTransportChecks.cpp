// Exercise the production ControllerInput against a deterministic OpenXR mock.
// No headset/runtime is loaded by this executable.
#include "ControllerInput.h"
#include <map>
#include <string>
#include <stdexcept>
#include <cstdio>
#include <fstream>
#include <iterator>
#include <set>

void Check(bool b,const char* why){if(!b)throw std::runtime_error(why);}
namespace Mock {
std::map<XrAction,std::string> names;
std::map<XrPath,std::string> paths;
std::map<XrSpace,XrAction> spaces;
struct State {bool active=true;XrResult stateResult=XR_SUCCESS,locateResult=XR_SUCCESS;XrSpaceLocationFlags flags=3;XrPosef pose{{0,0,0,1},{0,0,0}};};
std::map<std::string,State> states;
std::set<std::string> bindings;
uintptr_t next=1;
XrResult sync=XR_SUCCESS;
unsigned locateCalls{},destroyedSpaces{};
unsigned buzzes{};
std::string buzzHand;
float buzzAmplitude{};
int64_t buzzDuration{};
XrSpace expectedBase=(XrSpace)(uintptr_t)900;
constexpr XrTime expectedTime=123456789;
}
extern "C" {
XRAPI_ATTR XrResult XRAPI_CALL xrApplyHapticFeedback(XrSession,const XrHapticActionInfo* info,const XrHapticBaseHeader* data){
    if(data->type!=XR_TYPE_HAPTIC_VIBRATION)return XR_ERROR_VALIDATION_FAILURE;
    const auto* buzz=reinterpret_cast<const XrHapticVibration*>(data);
    Mock::buzzHand=Mock::names.at(info->action);
    Mock::buzzAmplitude=buzz->amplitude;Mock::buzzDuration=buzz->duration;
    ++Mock::buzzes;
    return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL xrCreateActionSet(XrInstance,const XrActionSetCreateInfo*,XrActionSet* out){*out=(XrActionSet)(uintptr_t)1;return XR_SUCCESS;}
XRAPI_ATTR XrResult XRAPI_CALL xrDestroyActionSet(XrActionSet){return XR_SUCCESS;}
XRAPI_ATTR XrResult XRAPI_CALL xrCreateAction(XrActionSet,const XrActionCreateInfo* i,XrAction* out){*out=(XrAction)Mock::next++;Mock::names[*out]=i->actionName;return XR_SUCCESS;}
XRAPI_ATTR XrResult XRAPI_CALL xrStringToPath(XrInstance,const char* s,XrPath* out){*out=Mock::next++;Mock::paths[*out]=s;return XR_SUCCESS;}
XRAPI_ATTR XrResult XRAPI_CALL xrSuggestInteractionProfileBindings(XrInstance,const XrInteractionProfileSuggestedBinding* b){
    for(uint32_t i=0;i<b->countSuggestedBindings;i++)Mock::bindings.insert(Mock::paths[b->interactionProfile]+":"+Mock::paths[b->suggestedBindings[i].binding]);return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL xrGetCurrentInteractionProfile(XrSession,XrPath,XrInteractionProfileState* out){out->interactionProfile=XR_NULL_PATH;return XR_SUCCESS;}
XRAPI_ATTR XrResult XRAPI_CALL xrPathToString(XrInstance,XrPath p,uint32_t cap,uint32_t* n,char* out){auto& v=Mock::paths[p];*n=uint32_t(v.size()+1);if(cap<*n)return XR_ERROR_SIZE_INSUFFICIENT;strcpy_s(out,cap,v.c_str());return XR_SUCCESS;}
XRAPI_ATTR XrResult XRAPI_CALL xrAttachSessionActionSets(XrSession,const XrSessionActionSetsAttachInfo*){return XR_SUCCESS;}
XRAPI_ATTR XrResult XRAPI_CALL xrCreateActionSpace(XrSession,const XrActionSpaceCreateInfo* i,XrSpace* out){
    Check(i->poseInActionSpace.orientation.w==1 && i->poseInActionSpace.position.x==0,"action space must have identity offset");
    *out=(XrSpace)Mock::next++;Mock::spaces[*out]=i->action;return XR_SUCCESS;
}
XRAPI_ATTR XrResult XRAPI_CALL xrDestroySpace(XrSpace s){Check(Mock::spaces.erase(s)==1,"space destroyed twice");++Mock::destroyedSpaces;return XR_SUCCESS;}
XRAPI_ATTR XrResult XRAPI_CALL xrSyncActions(XrSession,const XrActionsSyncInfo*){return Mock::sync;}
XRAPI_ATTR XrResult XRAPI_CALL xrGetActionStatePose(XrSession,const XrActionStateGetInfo* i,XrActionStatePose* out){auto& s=Mock::states[Mock::names[i->action]];out->isActive=s.active;return s.stateResult;}
XRAPI_ATTR XrResult XRAPI_CALL xrLocateSpace(XrSpace source,XrSpace base,XrTime time,XrSpaceLocation* out){
    Check(base==Mock::expectedBase && time==Mock::expectedTime,"poses must share base and predicted display time");++Mock::locateCalls;
    auto& s=Mock::states[Mock::names[Mock::spaces.at(source)]];out->pose=s.pose;out->locationFlags=s.flags;return s.locateResult;
}
XRAPI_ATTR XrResult XRAPI_CALL xrGetActionStateBoolean(XrSession,const XrActionStateGetInfo*,XrActionStateBoolean* out){out->isActive=1;out->currentState=0;return XR_SUCCESS;}
XRAPI_ATTR XrResult XRAPI_CALL xrGetActionStateFloat(XrSession,const XrActionStateGetInfo*,XrActionStateFloat* out){out->isActive=1;out->currentState=.25f;return XR_SUCCESS;}
XRAPI_ATTR XrResult XRAPI_CALL xrGetActionStateVector2f(XrSession,const XrActionStateGetInfo*,XrActionStateVector2f* out){out->isActive=1;out->currentState={.1f,.2f};return XR_SUCCESS;}
}
void CheckAugHaptics(ControllerInput& input){
    using namespace PlayerPages;
    const auto session=(XrSession)(uintptr_t)1;
    Transport::MenuState menu{};
    menu.gameTick=2000;
    Transport::AugFeedback prior{};
    auto frame=[&](bool allowed=true){
        input.ApplyAugHaptics(session,prior,menu,allowed,2020);
        prior=menu.augFeedback;
    };
    menu.pages={augs|bit(AugVibration),30,42};
    menu.augFeedback.right=1950;frame();frame();
    Check(Mock::buzzes==1&&Mock::buzzHand=="right_hit_haptic","right live feedback once");
    Check(Mock::buzzDuration==41000000&&Mock::buzzAmplitude>.54f&&Mock::buzzAmplitude<.56f,"short gesture pulse");
    menu.augFeedback.left=1960;frame();frame();
    Check(Mock::buzzes==2&&Mock::buzzHand=="left_hit_haptic","left live feedback once");
    menu.augFeedback.right=1970;frame(false);frame();
    menu.eligible=1;menu.augFeedback.left=1980;frame();menu.eligible=0;frame();
    menu.pointerEligible=1;menu.augFeedback.left=1985;frame();menu.pointerEligible=0;frame();
    menu.pages.flags=augs;menu.augFeedback.right=1990;frame();
    menu.pages.flags=augs|bit(AugVibration);frame();
    menu.augFeedback={1500,2050};frame();
    menu.gameTick=500;menu.augFeedback.right=1995;frame();menu.gameTick=2000;frame();
    Check(Mock::buzzes==2,"no muted, stale, future, blocked or replayed feedback");
    menu.pages.flags=augs|bit(AugPractice);menu.augFeedback={2000,2000};frame();frame();
    Check(Mock::buzzes==4&&!input.hapticPulses,"practice still buzzes independently of live and hit haptics");
    printf("PASS OpenXR gesture vibration: both hands, fresh once, mute, screen, focus and practice\n");
}
Transport::Tracking Fixture(){
    Transport::Tracking t{};t.id=0x1020304050607080ull;t.tick=1000;t.valid=1;
    t.head.orientation.w=1;t.head.position={1,2,3};
    t.rightController={{{0,0,0,1},{.1f,.2f,.3f}},1};
    t.leftController={{{0,0,0,1},{-7,2,1}},1};
    t.leftGrip={{{.1f,.2f,.3f,.9f},{-1,-2,-3}},1};
    t.rightGrip={{{-.1f,-.2f,-.3f,.9f},{4,5,6}},1};
    t.controllerButtons=3;t.gamepad.valid=1;t.gamepad.buttons=0x1234;return t;
}
int main(int argc,char** argv){try{
    auto bound=[](const char* profile,const char* path){return Mock::bindings.contains(std::string(profile)+":"+path);};
    const char* index="/interaction_profiles/valve/index_controller";const char* frame="/interaction_profiles/valve/frame_controller_valve";
    {
        ControllerInput off;Check(off.Init((XrInstance)(uintptr_t)1,(XrSession)(uintptr_t)1,{false,false}),"initialize without extra profiles");
        Check(!bound(index,"/user/hand/right/input/aim/pose")&&!bound(frame,"/user/hand/right/input/aim/pose"),"IndexControllerProfile=0 / no Frame extension offer neither profile");
        Check(!bound("/interaction_profiles/oculus/touch_controller","/user/hand/left/input/dpad_up/click"),"Touch gets no Frame-only binding");
        off.Reset();Mock::bindings.clear();Mock::destroyedSpaces=0;
    }
    ControllerInput input;
    Check(input.Init((XrInstance)(uintptr_t)1,(XrSession)(uintptr_t)1,{true,true}),"initialize actions");
    CheckAugHaptics(input);
    Check(ControllerInput::NamesFor("/interaction_profiles/valve/index_controller")==ButtonBindings::Names::Index&&ControllerInput::NamesFor("/interaction_profiles/valve/frame_controller_valve")==ButtonBindings::Names::Frame&&ControllerInput::NamesFor("/interaction_profiles/valve/frame_controller")==ButtonBindings::Names::Frame&&ControllerInput::NamesFor("/interaction_profiles/oculus/touch_controller")==ButtonBindings::Names::Touch&&ControllerInput::NamesFor("")==ButtonBindings::Names::Touch,"menu names follow the profile in use");
    Check(input.indexResult==XR_SUCCESS&&input.frameResult==XR_SUCCESS&&!strcmp(input.frameProfile,frame),"Index and Frame profiles offered");
    for(auto profile:{index,frame})
        for(auto path:{"/user/hand/right/input/aim/pose","/user/hand/left/input/aim/pose","/user/hand/left/input/grip/pose","/user/hand/right/input/grip/pose","/user/hand/right/output/haptic","/user/hand/left/output/haptic"})
            Check(bound(profile,path),"Index/Frame profile missing a pose or haptic binding");
    Check(bound(index,"/user/hand/left/input/a/click")&&bound(index,"/user/hand/left/input/trackpad/force"),"Index: left A/B stand in for X/Y, trackpad press for menu");
    for(auto path:{"/user/hand/left/input/dpad_up/click","/user/hand/left/input/dpad_down/click","/user/hand/left/input/dpad_left/click","/user/hand/left/input/dpad_right/click",
                   "/user/hand/left/input/view/click","/user/hand/right/input/menu/click","/user/hand/right/input/x/click","/user/hand/right/input/y/click","/user/hand/right/input/b/click"})
        Check(bound(frame,path),"Frame: every button is bound separately");
    {   // Frame face buttons follow an Xbox pad's positions: its Y is the pad's Y, its B the pad's B.
        GamepadMapping::Mapper m;GamepadMapping::Input in{};in.active=true;in.b=true;
        Check(m.Update(in,10).buttons==XINPUT_GAMEPAD_Y,"the B action (bound to Frame Y) sends the pad's Y");
        in={};in.active=true;in.y=true;Check(m.Update(in,20).buttons==XINPUT_GAMEPAD_B,"the Y action (bound to Frame B) sends the pad's B");
        in={};in.active=true;in.dpadLeft=true;in.start=true;Check(m.Update(in,30).buttons==(XINPUT_GAMEPAD_DPAD_LEFT|XINPUT_GAMEPAD_START),"Frame D-pad and Menu reach the pad");
    }
    {   // Pose watch: 3 s of working buttons with no pose bound, reset by a pose or by idle buttons.
        uint64_t since{};bool timing{};
        Check(!ControllerInput::PosesMissingDue(since,timing,true,false,1000)&&!ControllerInput::PosesMissingDue(since,timing,true,false,3999),"no warning before 3 s");
        Check(ControllerInput::PosesMissingDue(since,timing,true,false,4000),"warning after 3 s of buttons without poses");
        Check(!ControllerInput::PosesMissingDue(since,timing,true,true,4100)&&!ControllerInput::PosesMissingDue(since,timing,true,false,4200)&&!ControllerInput::PosesMissingDue(since,timing,true,false,7100),"a bound pose restarts the wait");
        Check(!ControllerInput::PosesMissingDue(since,timing,false,false,9000)&&!ControllerInput::PosesMissingDue(since,timing,true,false,9001),"no buttons, no timing");
    }
    for(auto profile:{"/interaction_profiles/oculus/touch_controller","/interaction_profiles/khr/simple_controller"})
        for(auto path:{"/user/hand/right/input/aim/pose","/user/hand/left/input/aim/pose","/user/hand/left/input/grip/pose","/user/hand/right/input/grip/pose"})
            Check(Mock::bindings.contains(std::string(profile)+":"+path),"profile missing pose binding");
    auto& aimState=Mock::states["right_weapon_aim"];auto& leftGripState=Mock::states["left_hand_grip_pose"];auto& rightGripState=Mock::states["right_hand_grip_pose"];auto& leftAimState=Mock::states["left_movement_aim"];
    {   // A binding without poses (all four inactive) is reported once after 3 s; with poses, never.
        Transport::Tracking w{};auto at=[&](uint64_t tick){w.tick=tick;input.Sample((XrSession)(uintptr_t)1,Mock::expectedBase,Mock::expectedTime,true,w);};
        at(100);at(5000);Check(!input.posesMissing,"poses bound: no warning");
        aimState.active=leftGripState.active=rightGripState.active=leftAimState.active=false;
        at(6000);at(8999);Check(!input.posesMissing,"no warning before 3 s");at(9000);Check(input.posesMissing,"buttons without poses for 3 s are reported");
        aimState.active=leftGripState.active=rightGripState.active=leftAimState.active=true;
    }
    auto& left=Mock::states["left_hand_grip_pose"];auto& right=Mock::states["right_hand_grip_pose"];auto& aim=Mock::states["right_weapon_aim"];
    left.pose.position={-1,-2,-3};right.pose.position={4,5,6};aim.pose.position={7,8,9};
    Transport::Tracking t{};t.tick=1000;
    auto sample=[&](bool focus=true){input.Sample((XrSession)(uintptr_t)1,Mock::expectedBase,Mock::expectedTime,focus,t);};
    auto& leftAim=Mock::states["left_movement_aim"];leftAim.pose.position={-7,2,1};
    sample();Check(t.leftController.valid&&t.leftController.aim.position.x==-7,"left aim transported independently");
    leftAim.flags=1;sample();Check(!t.leftController.valid&&t.rightController.valid,"invalid left aim does not disable right aim");
    leftAim.flags=3;sample(false);Check(!t.leftController.valid,"left aim cleared on focus loss");
    sample();
    Check(t.leftGrip.valid && t.rightGrip.valid && t.rightController.valid,"all three poses valid");
    Check(!input.rightGripTracked&&!input.leftGripTracked,"inferred grips distinguished for diagnostics");
    right.flags|=XR_SPACE_LOCATION_POSITION_TRACKED_BIT;sample();
    Check(input.rightGripTracked&&!input.leftGripTracked,"grip tracking is per hand");
    left.flags=right.flags;sample();
    Check(input.rightGripTracked&&input.leftGripTracked,"both grip positions tracked");
    sample(false);Check(!input.rightGripTracked&&!input.leftGripTracked,"focus loss clears gesture tracking");
    left.flags=right.flags=3;sample();
    Check(t.leftGrip.pose.position.x==-1 && t.rightGrip.pose.position.x==4 && t.rightController.aim.position.x==7,"poses independently copied without offsets");
    for(auto flags:{XrSpaceLocationFlags(0),XrSpaceLocationFlags(1),XrSpaceLocationFlags(2)}){
        left.flags=flags;sample();Check(!t.leftGrip.valid && t.leftGrip.pose.position.x==0 && t.rightGrip.valid && t.rightController.valid,"partial left tracking cleared independently");
    }
    left.flags=3;right.active=false;sample();Check(t.leftGrip.valid && !t.rightGrip.valid && t.rightController.valid,"inactive right grip does not disable aim");
    right.active=true;aim.active=false;sample();Check(!t.rightController.valid && t.leftGrip.valid && t.rightGrip.valid,"grips independent of aim");aim.active=true;
    left.stateResult=XR_ERROR_RUNTIME_FAILURE;sample();Check(!t.leftGrip.valid && t.rightGrip.valid,"pose query failure");left.stateResult=XR_SUCCESS;
    right.locateResult=XR_ERROR_RUNTIME_FAILURE;sample();Check(t.leftGrip.valid && !t.rightGrip.valid,"locate failure");right.locateResult=XR_SUCCESS;
    sample();unsigned calls=Mock::locateCalls;sample(false);
    Check(!t.leftGrip.valid && !t.rightGrip.valid && !t.rightController.valid && !t.gamepad.valid && Mock::locateCalls==calls,"focus loss clears sample without querying poses");
    sample();Mock::sync=XR_SESSION_NOT_FOCUSED;sample();Check(!t.leftGrip.valid && !t.rightGrip.valid && !t.rightController.valid,"unfocused sync result clears poses");
    Mock::sync=XR_ERROR_RUNTIME_FAILURE;sample();Check(!t.leftGrip.valid && !t.rightGrip.valid,"sync failure clears poses");Mock::sync=XR_SUCCESS;
    sample();Check(t.leftGrip.valid && t.rightGrip.valid && t.rightController.valid,"tracking recovers");
    input.Reset();input.Reset();Check(Mock::destroyedSpaces==4 && Mock::spaces.empty(),"all spaces cleaned up once");sample();Check(!t.leftGrip.valid && !t.rightGrip.valid,"reset clears sampling");
    Transport::Header h{};h.magic=Transport::Magic;h.version=Transport::Version;h.pid=123;
    Check(Transport::Compatible(&h,123),"matching transport");h.version=5;Check(!Transport::Compatible(&h,123),"v5 must be rejected");h.version=Transport::Version;
    h.version=44;Check(!Transport::Compatible(&h,123),"pre-gesture transport rejected");h.version=Transport::Version;
    h.version=45;Check(!Transport::Compatible(&h,123),"motion-only transport rejected");h.version=Transport::Version;
    Check(!Transport::Compatible(&h,124) && !Transport::Compatible(nullptr,123),"wrong process/null rejected");
    auto fixture=Fixture();Transport::WriteTracking(&h,fixture);Transport::Tracking out{};Transport::TrackingReader reader;
    Check(reader.Read(&h,out,1000) && !memcmp(&out,&fixture,sizeof(out)),"mailbox preserves both grip poses");
    h.trackingLock=1;Check(reader.Read(&h,out,1249) && out.leftGrip.valid,"brief contention retains fresh sample");
    Check(!reader.Read(&h,out,1250),"stale sample rejected");h.trackingLock=0;
    fixture.tick=1251;fixture.leftGrip={};Transport::WriteTracking(&h,fixture);
    Check(reader.Read(&h,out,1251) && !out.leftGrip.valid && out.rightGrip.valid,"new invalid left pose overrides cache");
    Check(!reader.Read(nullptr,out,1252) && !reader.latest.rightGrip.valid,"disconnected mailbox clears cache");
    if(argc==3){
        fixture=Fixture();
        if(std::string(argv[1])=="--write"){
            std::ofstream file(argv[2],std::ios::binary);file.write(reinterpret_cast<const char*>(&fixture),sizeof(fixture));Check(bool(file),"write cross-architecture fixture");
        }else if(std::string(argv[1])=="--read"){
            std::ifstream file(argv[2],std::ios::binary);std::string bytes((std::istreambuf_iterator<char>(file)),{});
            Check(bytes.size()==sizeof(fixture) && !memcmp(bytes.data(),&fixture,sizeof(fixture)),"cross-architecture fixture mismatch");
        }else Check(false,"unknown mode");
    }
    printf("PASS %zu-bit: both grip bindings, independent validity, focus/loss/recovery, cleanup, v5 rejection, mailbox expiry and ABI (%zu/%zu/%zu)\n",sizeof(void*)*8,sizeof(Transport::Tracking),sizeof(Transport::RenderInfo),sizeof(Transport::Header));return 0;
}catch(const std::exception& e){fprintf(stderr,"FAIL: %s\n",e.what());return 1;}}
