#pragma once
#include "SharedPair.h"
#include "GamepadMapping.h"
#include "HitHaptics.h"
#include "ButtonBindings.h"
#include <openxr/openxr.h>
#include <cstring>
#include <cstdio>
#include <vector>

class ControllerInput {
    enum Id {Aim,LeftStick,RightStick,LeftTrigger,RightTrigger,LeftGrip,RightGrip,A,B,X,Y,LeftClick,RightClick,Menu,LeftGripPose,RightGripPose,LeftAim,RightHaptic,LeftHaptic,DpadUp,DpadDown,DpadLeft,DpadRight,Start,Count};
    XrActionSet actions{};
    XrAction action[Count]{};
    XrSpace aimSpace{},leftAimSpace{};
    XrSpace leftGripSpace{},rightGripSpace{};
    GamepadMapping::Mapper mapper;
    // Pose-binding watch (Chtiblue, November 2026): a custom SteamVR binding that
    // leaves out the hand poses gives working buttons but no hand positions.
    uint64_t noPoseSince{};bool noPoseTiming{};
public:
    // Which controller profiles to offer SteamVR (INI: IndexControllerProfile, FrameControllerProfile).
    // frame is true only if the runtime listed XR_VALVE_frame_controller_interaction and it was enabled.
    struct Profiles {bool index=true,frame=false;};
    // xrSuggestInteractionProfileBindings results, for the log; XR_ERROR_PATH_UNSUPPORTED = not offered.
    XrResult indexResult{XR_ERROR_PATH_UNSUPPORTED},frameResult{XR_ERROR_PATH_UNSUPPORTED};
    const char* frameProfile{""};
    // Set once per run when buttons work but no hand pose is bound for 3 seconds.
    bool posesMissing{},posesMissingReported{};
    static constexpr uint64_t PosesMissingMs=3000;
    // Pure timing rule, checked in GripTransportChecks.
    static bool PosesMissingDue(uint64_t& since,bool& timing,bool buttons,bool anyPose,uint64_t now) {
        if(!buttons||anyPose){timing=false;return false;}
        if(!timing){timing=true;since=now;return false;}
        return now>=since && now-since>=PosesMissingMs;
    }
    GamepadMapping::Input raw{};
    // Valid but inferred positions can still draw hands. Gesture motion needs tracking.
    bool rightGripTracked{},leftGripTracked{};
    void SuppressMapping(){mapper.Reset();}
    void Reset() {
        if(aimSpace)xrDestroySpace(aimSpace);
        if(leftAimSpace)xrDestroySpace(leftAimSpace);
        if(leftGripSpace)xrDestroySpace(leftGripSpace);
        if(rightGripSpace)xrDestroySpace(rightGripSpace);
        if(actions)xrDestroyActionSet(actions);
        aimSpace=leftAimSpace=XR_NULL_HANDLE;actions=XR_NULL_HANDLE;
        leftGripSpace=rightGripSpace=XR_NULL_HANDLE;
        for(auto& a:action)a=XR_NULL_HANDLE;
        rightGripTracked=leftGripTracked=false;
        mapper.Reset();noPoseTiming=false;
    }
    void SetLeftClickDelayMs(uint64_t ms){mapper.SetLeftClickDelay(ms);}
    bool Init(XrInstance instance,XrSession session,Profiles profiles={}) {
        XrActionSetCreateInfo set{XR_TYPE_ACTION_SET_CREATE_INFO};
        strcpy_s(set.actionSetName,"motion_controller");strcpy_s(set.localizedActionSetName,"VR gamepad and weapon");
        if(XR_FAILED(xrCreateActionSet(instance,&set,&actions)))return false;
        struct Binding {const char* name;XrActionType type;const char* path;};
        const Binding bindings[Count]={
            {"right_weapon_aim",XR_ACTION_TYPE_POSE_INPUT,"/user/hand/right/input/aim/pose"},
            {"left_stick",XR_ACTION_TYPE_VECTOR2F_INPUT,"/user/hand/left/input/thumbstick"},
            {"right_stick",XR_ACTION_TYPE_VECTOR2F_INPUT,"/user/hand/right/input/thumbstick"},
            {"left_trigger",XR_ACTION_TYPE_FLOAT_INPUT,"/user/hand/left/input/trigger/value"},
            {"right_trigger",XR_ACTION_TYPE_FLOAT_INPUT,"/user/hand/right/input/trigger/value"},
            {"left_grip",XR_ACTION_TYPE_FLOAT_INPUT,"/user/hand/left/input/squeeze/value"},
            {"right_grip",XR_ACTION_TYPE_FLOAT_INPUT,"/user/hand/right/input/squeeze/value"},
            {"button_a",XR_ACTION_TYPE_BOOLEAN_INPUT,"/user/hand/right/input/a/click"},
            {"button_b",XR_ACTION_TYPE_BOOLEAN_INPUT,"/user/hand/right/input/b/click"},
            {"button_x",XR_ACTION_TYPE_BOOLEAN_INPUT,"/user/hand/left/input/x/click"},
            {"button_y",XR_ACTION_TYPE_BOOLEAN_INPUT,"/user/hand/left/input/y/click"},
            {"left_click",XR_ACTION_TYPE_BOOLEAN_INPUT,"/user/hand/left/input/thumbstick/click"},
            {"right_click",XR_ACTION_TYPE_BOOLEAN_INPUT,"/user/hand/right/input/thumbstick/click"},
            {"menu",XR_ACTION_TYPE_BOOLEAN_INPUT,"/user/hand/left/input/menu/click"},
            {"left_hand_grip_pose",XR_ACTION_TYPE_POSE_INPUT,"/user/hand/left/input/grip/pose"},
            {"right_hand_grip_pose",XR_ACTION_TYPE_POSE_INPUT,"/user/hand/right/input/grip/pose"},
            {"left_movement_aim",XR_ACTION_TYPE_POSE_INPUT,"/user/hand/left/input/aim/pose"},
            {"right_hit_haptic",XR_ACTION_TYPE_VIBRATION_OUTPUT,"/user/hand/right/output/haptic"},
            {"left_hit_haptic",XR_ACTION_TYPE_VIBRATION_OUTPUT,"/user/hand/left/output/haptic"},
            // Steam Frame only: Touch has no D-pad or second menu button.
            {"dpad_up",XR_ACTION_TYPE_BOOLEAN_INPUT,nullptr},{"dpad_down",XR_ACTION_TYPE_BOOLEAN_INPUT,nullptr},
            {"dpad_left",XR_ACTION_TYPE_BOOLEAN_INPUT,nullptr},{"dpad_right",XR_ACTION_TYPE_BOOLEAN_INPUT,nullptr},
            {"start",XR_ACTION_TYPE_BOOLEAN_INPUT,nullptr}
        };
        // suggested[i] is the Touch binding of action i (the simple profile reuses some).
        std::vector<XrActionSuggestedBinding> suggested(Count),touch;
        for(int i=0;i<Count;i++) {
            XrActionCreateInfo info{XR_TYPE_ACTION_CREATE_INFO};info.actionType=bindings[i].type;
            strcpy_s(info.actionName,bindings[i].name);strcpy_s(info.localizedActionName,bindings[i].name);
            if(XR_FAILED(xrCreateAction(actions,&info,&action[i])))return false;
            if(!bindings[i].path)continue;
            XrPath path{};if(XR_FAILED(xrStringToPath(instance,bindings[i].path,&path)))return false;
            suggested[i]={action[i],path};touch.push_back(suggested[i]);
        }
        XrPath profile{};
        if(XR_FAILED(xrStringToPath(instance,"/interaction_profiles/oculus/touch_controller",&profile)))return false;
        XrInteractionProfileSuggestedBinding suggestion{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
        suggestion.interactionProfile=profile;suggestion.countSuggestedBindings=static_cast<uint32_t>(touch.size());suggestion.suggestedBindings=touch.data();
        if(XR_FAILED(xrSuggestInteractionProfileBindings(instance,&suggestion)))return false;
        // Retain basic aim/menu support for runtimes exposing the simple profile.
        if(XR_SUCCEEDED(xrStringToPath(instance,"/interaction_profiles/khr/simple_controller",&profile))) {
            XrActionSuggestedBinding simple[]{suggested[Aim],suggested[Menu],suggested[LeftGripPose],suggested[RightGripPose],suggested[LeftAim],suggested[RightHaptic],suggested[LeftHaptic]};
            suggestion.interactionProfile=profile;suggestion.countSuggestedBindings=7;suggestion.suggestedBindings=simple;
            xrSuggestInteractionProfileBindings(instance,&suggestion);
        }
        // Each further profile is optional: a runtime that rejects one keeps the others.
        auto offer=[&](const char* name,const char* const (&paths)[Count]) {
            XrPath id{};if(XR_FAILED(xrStringToPath(instance,name,&id)))return XR_ERROR_PATH_UNSUPPORTED;
            std::vector<XrActionSuggestedBinding> list;
            for(int i=0;i<Count;i++){
                if(!paths[i])continue;
                XrPath path{};if(XR_FAILED(xrStringToPath(instance,paths[i],&path)))return XR_ERROR_PATH_UNSUPPORTED;
                list.push_back({action[i],path});
            }
            XrInteractionProfileSuggestedBinding s{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
            s.interactionProfile=id;s.countSuggestedBindings=static_cast<uint32_t>(list.size());s.suggestedBindings=list.data();
            return xrSuggestInteractionProfileBindings(instance,&s);
        };
        // Valve Index (parked candidate of November 21): A/B exist on both hands, so the
        // left pair stands in for X/Y; no menu button, so a firm left-trackpad press is Menu.
        if(profiles.index)indexResult=offer("/interaction_profiles/valve/index_controller",IndexPaths);
        // Steam Frame (Steamworks "Steam Frame Input" page): without its own profile SteamVR
        // remaps it onto Touch and joins several buttons into one (ccdeltabeta, November 25).
        // Native layout: right A/B/X/Y act as an Xbox pad's A/B/X/Y, left View is the Touch
        // menu button (short Back, long Start), right Menu is Start, left D-pad is the D-pad.
        if(profiles.frame) {
            frameProfile="/interaction_profiles/valve/frame_controller_valve";
            frameResult=offer(frameProfile,FramePaths);
            if(XR_FAILED(frameResult)){frameProfile="/interaction_profiles/valve/frame_controller";frameResult=offer(frameProfile,FramePaths);}
        }
        XrSessionActionSetsAttachInfo attach{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
        attach.countActionSets=1;attach.actionSets=&actions;
        if(XR_FAILED(xrAttachSessionActionSets(session,&attach)))return false;
        XrActionSpaceCreateInfo space{XR_TYPE_ACTION_SPACE_CREATE_INFO};space.action=action[Aim];space.poseInActionSpace.orientation.w=1;
        if(XR_FAILED(xrCreateActionSpace(session,&space,&aimSpace)))return false;
        space.action=action[LeftAim];
        if(XR_FAILED(xrCreateActionSpace(session,&space,&leftAimSpace)))return false;
        space.action=action[LeftGripPose];
        if(XR_FAILED(xrCreateActionSpace(session,&space,&leftGripSpace)))return false;
        space.action=action[RightGripPose];
        return XR_SUCCEEDED(xrCreateActionSpace(session,&space,&rightGripSpace));
    }
    template<class Spaces> Spaces TrackingSpaces(XrSpace world,XrSpace head)const{
        return {world,head,aimSpace,leftAimSpace,rightGripSpace,leftGripSpace};
    }
    void Sample(XrSession session,XrSpace local,XrTime time,bool focused,Transport::Tracking& tracking) {
        raw={};
        rightGripTracked=leftGripTracked=false;
        tracking.leftController={};tracking.rightController={};tracking.gamepad={};tracking.controllerButtons=0;
        tracking.leftGrip={};tracking.rightGrip={};
        if(!aimSpace || !focused){mapper.Reset();noPoseTiming=false;return;}
        XrActiveActionSet active{actions,XR_NULL_PATH};
        XrActionsSyncInfo sync{XR_TYPE_ACTIONS_SYNC_INFO};sync.countActiveActionSets=1;sync.activeActionSets=&active;
        if(xrSyncActions(session,&sync)!=XR_SUCCESS){mapper.Reset();noPoseTiming=false;return;}
        bool anyPose=false;
        XrActionStateGetInfo info{XR_TYPE_ACTION_STATE_GET_INFO};info.action=action[Aim];
        XrActionStatePose pose{XR_TYPE_ACTION_STATE_POSE};
        if(XR_SUCCEEDED(xrGetActionStatePose(session,&info,&pose)) && pose.isActive) {
            anyPose=true;
            XrSpaceLocation location{XR_TYPE_SPACE_LOCATION};
            if(XR_SUCCEEDED(xrLocateSpace(aimSpace,local,time,&location)) && (location.locationFlags&3)==3) {
                memcpy(&tracking.rightController.aim,&location.pose,sizeof(Transport::Pose));tracking.rightController.valid=1;
            }
        }
        auto grip=[&](Id id,XrSpace source,Transport::GripPose& out) {
            if(!source)return;
            XrActionStateGetInfo get{XR_TYPE_ACTION_STATE_GET_INFO};get.action=action[id];
            XrActionStatePose activePose{XR_TYPE_ACTION_STATE_POSE};
            if(XR_FAILED(xrGetActionStatePose(session,&get,&activePose)) || !activePose.isActive)return;
            anyPose=true;
            XrSpaceLocation location{XR_TYPE_SPACE_LOCATION};
            constexpr XrSpaceLocationFlags required=XR_SPACE_LOCATION_POSITION_VALID_BIT|XR_SPACE_LOCATION_ORIENTATION_VALID_BIT;
            if(XR_FAILED(xrLocateSpace(source,local,time,&location)) || (location.locationFlags&required)!=required)return;
            static_assert(sizeof(location.pose)==sizeof(out.pose));
            memcpy(&out.pose,&location.pose,sizeof(out.pose));out.valid=1;
            const bool tracked=(location.locationFlags&XR_SPACE_LOCATION_POSITION_TRACKED_BIT)!=0;
            if(id==RightGripPose)rightGripTracked=tracked;
            if(id==LeftGripPose)leftGripTracked=tracked;
        };
        Transport::GripPose leftAim{};grip(LeftAim,leftAimSpace,leftAim);
        tracking.leftController={leftAim.pose,leftAim.valid};
        grip(LeftGripPose,leftGripSpace,tracking.leftGrip);
        grip(RightGripPose,rightGripSpace,tracking.rightGrip);
        GamepadMapping::Input input;
        auto boolean=[&](Id id) {
            info.action=action[id];XrActionStateBoolean state{XR_TYPE_ACTION_STATE_BOOLEAN};
            if(XR_FAILED(xrGetActionStateBoolean(session,&info,&state)) || !state.isActive)return false;
            input.active=true;return state.currentState!=0;
        };
        auto scalar=[&](Id id) {
            info.action=action[id];XrActionStateFloat state{XR_TYPE_ACTION_STATE_FLOAT};
            if(XR_FAILED(xrGetActionStateFloat(session,&info,&state)) || !state.isActive)return 0.f;
            input.active=true;return state.currentState;
        };
        auto stick=[&](Id id,float& x,float& y) {
            info.action=action[id];XrActionStateVector2f state{XR_TYPE_ACTION_STATE_VECTOR2F};
            if(XR_SUCCEEDED(xrGetActionStateVector2f(session,&info,&state)) && state.isActive){input.active=true;x=state.currentState.x;y=state.currentState.y;}
        };
        input.a=boolean(A);input.b=boolean(B);input.x=boolean(X);input.y=boolean(Y);
        input.leftClick=boolean(LeftClick);input.rightClick=boolean(RightClick);input.menu=boolean(Menu);
        input.dpadUp=boolean(DpadUp);input.dpadDown=boolean(DpadDown);input.dpadLeft=boolean(DpadLeft);input.dpadRight=boolean(DpadRight);
        input.start=boolean(Start);
        input.leftTrigger=scalar(LeftTrigger);input.rightTrigger=scalar(RightTrigger);
        input.leftGrip=scalar(LeftGrip);input.rightGrip=scalar(RightGrip);
        stick(LeftStick,input.leftX,input.leftY);stick(RightStick,input.rightX,input.rightY);
        tracking.controllerButtons=input.active?((input.leftClick?1u:0u)|(input.rightClick?2u:0u)):0u;
        raw=input;
        if(!posesMissing && PosesMissingDue(noPoseSince,noPoseTiming,input.active,anyPose,tracking.tick))posesMissing=true;
        tracking.gamepad=mapper.Update(input,tracking.tick);
    }
    // The controller profile SteamVR is using for each hand, for the log.
    void CurrentProfiles(XrInstance instance,XrSession session,char* out,size_t size) const {
        char names[2][XR_MAX_PATH_LENGTH]{};const char* hands[2]{"/user/hand/left","/user/hand/right"};
        for(int i=0;i<2;i++){
            strcpy_s(names[i],"none");XrPath hand{};XrInteractionProfileState state{XR_TYPE_INTERACTION_PROFILE_STATE};uint32_t length{};
            if(XR_SUCCEEDED(xrStringToPath(instance,hands[i],&hand)) && XR_SUCCEEDED(xrGetCurrentInteractionProfile(session,hand,&state)) && state.interactionProfile!=XR_NULL_PATH)
                if(XR_FAILED(xrPathToString(instance,state.interactionProfile,XR_MAX_PATH_LENGTH,&length,names[i])))strcpy_s(names[i],"unknown");
        }
        snprintf(out,size,"left=%s right=%s",names[0],names[1]);
    }
    // Which button names the settings menu shows, from the right hand's profile (else the left's).
    ButtonBindings::Names Names(XrInstance instance,XrSession session) const {
        auto kind=ButtonBindings::Names::Touch;
        for(const char* hand:{"/user/hand/right","/user/hand/left"}){
            XrPath path{};XrInteractionProfileState state{XR_TYPE_INTERACTION_PROFILE_STATE};char name[XR_MAX_PATH_LENGTH]{};uint32_t length{};
            if(XR_FAILED(xrStringToPath(instance,hand,&path))||XR_FAILED(xrGetCurrentInteractionProfile(session,path,&state))||state.interactionProfile==XR_NULL_PATH)continue;
            if(XR_FAILED(xrPathToString(instance,state.interactionProfile,XR_MAX_PATH_LENGTH,&length,name)))continue;
            return NamesFor(name);
        }
        return kind;
    }
    static ButtonBindings::Names NamesFor(const char* profile) {
        if(!strcmp(profile,"/interaction_profiles/valve/index_controller"))return ButtonBindings::Names::Index;
        if(!strcmp(profile,"/interaction_profiles/valve/frame_controller_valve")||!strcmp(profile,"/interaction_profiles/valve/frame_controller"))return ButtonBindings::Names::Frame;
        return ButtonBindings::Names::Touch;
    }
    // Per-profile paths, indexed by Id; nullptr = not bound on that controller.
    static constexpr const char* IndexPaths[Count]={
        "/user/hand/right/input/aim/pose","/user/hand/left/input/thumbstick","/user/hand/right/input/thumbstick",
        "/user/hand/left/input/trigger/value","/user/hand/right/input/trigger/value",
        "/user/hand/left/input/squeeze/value","/user/hand/right/input/squeeze/value",
        "/user/hand/right/input/a/click","/user/hand/right/input/b/click",
        "/user/hand/left/input/a/click","/user/hand/left/input/b/click",
        "/user/hand/left/input/thumbstick/click","/user/hand/right/input/thumbstick/click",
        "/user/hand/left/input/trackpad/force",
        "/user/hand/left/input/grip/pose","/user/hand/right/input/grip/pose","/user/hand/left/input/aim/pose",
        "/user/hand/right/output/haptic","/user/hand/left/output/haptic",
        nullptr,nullptr,nullptr,nullptr,nullptr
    };
    // GamepadMapping sends B as the pad's Y and Y as the pad's B (Touch's top buttons),
    // so the Frame's B is bound to the Y action and its Y to the B action.
    static constexpr const char* FramePaths[Count]={
        "/user/hand/right/input/aim/pose","/user/hand/left/input/thumbstick","/user/hand/right/input/thumbstick",
        "/user/hand/left/input/trigger/value","/user/hand/right/input/trigger/value",
        "/user/hand/left/input/squeeze/value","/user/hand/right/input/squeeze/value",
        "/user/hand/right/input/a/click","/user/hand/right/input/y/click",
        "/user/hand/right/input/x/click","/user/hand/right/input/b/click",
        "/user/hand/left/input/thumbstick/click","/user/hand/right/input/thumbstick/click",
        "/user/hand/left/input/view/click",
        "/user/hand/left/input/grip/pose","/user/hand/right/input/grip/pose","/user/hand/left/input/aim/pose",
        "/user/hand/right/output/haptic","/user/hand/left/output/haptic",
        "/user/hand/left/input/dpad_up/click","/user/hand/left/input/dpad_down/click",
        "/user/hand/left/input/dpad_left/click","/user/hand/left/input/dpad_right/click",
        "/user/hand/right/input/menu/click"
    };
    // Hit haptics: word is RenderInfo::hitHaptics from the game. Only while focused, as for input.
    HitHaptics::Reader hapticReader;uint64_t hapticPulses{};
    bool Vibrate(XrSession session,bool left,uint8_t strength) {
        if(!actions||!strength)return false;
        XrHapticActionInfo info{XR_TYPE_HAPTIC_ACTION_INFO};info.action=action[left?LeftHaptic:RightHaptic];
        XrHapticVibration vibration{XR_TYPE_HAPTIC_VIBRATION};
        vibration.duration=HitHaptics::DurationNs(strength);vibration.frequency=XR_FREQUENCY_UNSPECIFIED;
        vibration.amplitude=HitHaptics::Amplitude(strength);
        return XR_SUCCEEDED(xrApplyHapticFeedback(session,&info,reinterpret_cast<const XrHapticBaseHeader*>(&vibration)));
    }
    // Compare with the last menu snapshot even when a frame is blocked, so returning
    // to play cannot replay a buzz from a menu, recenter or unfocused session.
    void ApplyAugHaptics(XrSession session,Transport::AugFeedback previous,const Transport::MenuState& menu,
                         bool allowed,uint64_t now){
        if(!allowed||menu.eligible||menu.pointerEligible||!Transport::Fresh(menu.gameTick,now))return;
        if(!menu.pages.on(PlayerPages::AugVibration))return;
        auto fresh=[&](uint64_t tick,uint64_t prior){return tick&&tick!=prior&&now>=tick&&now-tick<250;};
        if(fresh(menu.augFeedback.right,previous.right))Vibrate(session,false,140);
        if(fresh(menu.augFeedback.left,previous.left))Vibrate(session,true,140);
    }
    void ApplyHitHaptics(XrSession session,bool focused,uint32_t word) {
        uint8_t strength[2]{};hapticReader.Read(word,strength);
        if(!actions||!focused)return;
        for(int hand=0;hand<2;hand++) {
            if(!strength[hand])continue;
            if(Vibrate(session,hand==HitHaptics::Left,strength[hand]))++hapticPulses;
        }
    }
};
