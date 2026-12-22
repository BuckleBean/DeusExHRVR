#pragma once
#include <windows.h>
#include <cstdint>
#include <string>
#include <mutex>
#include <future>
#include <chrono>
#include "HandHitSound.h"
#include "ObjectHitSound.h"
#include "WaterEffects.h"

// Explicit allow-list. Indices also identify status bits in both processes.
namespace DeveloperSettings {
struct Diagnostic {const wchar_t* key;const wchar_t* label;const wchar_t* help;};
inline constexpr Diagnostic Diagnostics[]={
 {L"HandDiagnosticLog",L"Hand poses / rendering",L"Hand mesh, draw and muzzle diagnostics.\nCounts VR frames around wheel use."},
 {L"HandWeaponMotionLog",L"Hand / weapon motion",L"Tracks hand and weapon motion.\nEnable only for a motion investigation."},
 {L"HandPunchLog",L"Hand / weapon hits",L"Hits, refused hits and missed swings.\nRequires the relevant hit feature."},
 {L"HandTakedownLog",L"Hit takedown diagnostics",L"Native hit / takedown diagnostics.\nDepends on the tested hit path."},
 {L"HandPushLog",L"Hand pushes",L"Contact and movement of pushed objects.\nAt most 6,000 lines."},
 {L"BodyPushLog",L"Native body pushes",L"Observes the game's walk-into-object push.\nAt most 4,000 lines."},
 {L"ForgivingAimLog",L"Interaction targeting",L"Records forgiving aim selection.\nRequires the interaction aim feature."},
 {L"InteractionDiagnosticLog",L"Interaction probes",L"Adds native targeting probes.\nAt most 300 samples per session."},
 {L"InteractionTimingLog",L"Interaction timing",L"Interaction timing and carry events.\nIncludes carry events."},
 {L"ScopeKeepsAimLog",L"Scope retained aim",L"Records aim at scope entry.\nAt most 200 lines."},
 {L"ScopeGestureLog",L"Scope raise-to-eye",L"Why raising the gun did not open the scope.\nAt most 600 lines."},
 {L"TwoHandedWeaponsLog",L"Two-handed weapons",L"Requires two-handed weapons enabled.\nRecords its diagnostic observations."},
 {L"LeftHandedLog",L"Left-handed poses",L"Requires left-handed mode enabled.\nAt most 400 lines."},
 {L"SprintDirectionLog",L"Sprint direction",L"Records sprint direction decisions.\nUp to 1,500 lines."},
 {L"FirstPersonTakedownsLog",L"First-person takedowns",L"Requires experimental first-person takedowns.\nDoes not enable that experiment."},
 {L"BobTrace",L"Camera motion trace",L"Per-frame camera measurements.\nCan affect frame time; leave off for play."},
 {L"RuntimeDiagnosticLog",L"Runtime / controllers",L"Log runtime and\ncontroller details,\nfailed searches and\nrefusal counts."},
 {L"DisplayFollowLog",L"Display recovery",L"Records display replacement after focus loss.\nWaits for display changes."},
 {L"SoundTraceLog",L"Native sound trace",L"Records native sound events.\nAt most 20,000 lines; leave off for play."},
 {L"BodyDirectionArrow",L"Body direction arrow",L"Shows Jensen's facing.\nUp means aligned.\nNo logging required."},
 {L"RoomscaleLog",L"Roomscale",L"Recent movement and turns.\nAlso requests ladder recording."},
 {L"LadderInteractionLog",L"Ladder interactions",L"Recent climb attempts.\nRoomscale also keeps this active."},
 {L"QuickSaveLog",L"Quicksave events",L"Controller taps, F5 and save notices.\nDoes not read save files."},
 {L"CrashTraceLog",L"Crash and freeze trace",L"Frames, memory, stalls and exceptions.\nHandled exceptions may also appear."},
 {L"WaterEffectReserve",L"Water effect reserve",L"Skip secondary water splashes below\n512 free slots. Experimental."},
 {L"WaterCleanupLog",L"Effect cleanup trace",L"Samples effect ages and free slots.\nUp to 12,000 samples per session."},
 {L"AugGestureLog",L"Aug gesture grips",L"Grip positions and commands.\nUp to 600 lines per session."},
 {L"WaterCleanupTrial",L"Water cleanup trial",L"Ask one old splash to finish under pressure.\nOne attempt per arm, this session only."},
 {L"ImpactCleanupTrial",L"Impact cleanup trial",L"Observe natural expiry, then stop one visual.\nOne attempt per arm, this session only."},
 {L"FullBodyLog",L"Full arms / body",L"Record joints, stretch and per-eye draws.\nUp to 2,400 samples. No visual changes."},
 {L"FrameTimingLog",L"Frame timing",L"Track camera and headset timing. No images.\nUp to 300,000 rows per process."},
 {L"FeatureFailureLog",L"Feature failures",L"Log feature stops,\nblocked pages and\npicture failures.\nOn by default."}
};
inline constexpr unsigned Count=sizeof(Diagnostics)/sizeof(Diagnostics[0]);
inline constexpr unsigned FullBodyLog=29;
inline constexpr unsigned FrameTimingLog=30;
// Bit 31 in devHostAck is a timing error. This setting uses only the separate
// configuration, request and active masks. The host reads the INI at exit.
inline constexpr unsigned FeatureFailureLog=31;
inline constexpr uint32_t FailureBit=1u<<FeatureFailureLog;
static_assert(FullBodyLog==WaterEffects::Impact+1 && FrameTimingLog==FullBodyLog+1 &&
              FeatureFailureLog==FrameTimingLog+1 && Count==FeatureFailureLog+1 && Count<=32);
// Place Feature failures next to Runtime without changing any existing wire bit.
inline constexpr unsigned MenuIndex(unsigned row){
    if(row==17)return FeatureFailureLog;
    return row>17&&row<=FeatureFailureLog?row-1:row;
}
inline constexpr unsigned AugLog=26;
inline constexpr uint32_t AugLogBit=1u<<AugLog;
inline constexpr uint32_t ArrowBit=1u<<19; // BodyDirectionArrow in Diagnostics
inline constexpr uint32_t Mask=UINT32_MAX>>(32-Count);
template<class Menu> const wchar_t* Status(const Menu& m,uint32_t bit){
    if(!m.devReady)return L"Connecting";
    if(m.devErrors&bit)return L"Error";
    if(bit==(1u<<FrameTimingLog)&&(m.devActive&bit)){
        if(m.devFull&bit)return L"Full";
        if(m.devHostAck&(1u<<31))return L"Host stopped";
        if(!(m.devHostAck&bit))return L"Syncing";
    }
    if(bit==(1u<<16)&&((m.devHostAck^m.devActive)&bit))return L"Syncing";
    if(bit&WaterEffects::TrialBits)return m.devActive&bit?L"Armed":m.devRecorded&bit?L"Attempted":L"Off";
    if(bit==ArrowBit)return m.devActive&bit?L"On":L"Off";
    if(!(m.devActive&bit)){
        if((bit==1u<<21)&&(m.devActive&(1u<<20)))return L"Unavailable";
        return m.devConfigured&bit?L"Unavailable":L"Off";
    }
    if(m.devFull&bit)return L"Full";
    if(bit==1u<<21&&!(m.devConfigured&bit))return L"Via roomscale";
    if(bit==1u<<16||bit==1u<<24||bit==FailureBit)return L"Enabled";
    return m.devRecorded&bit?L"Recording":L"Armed";
}
inline std::mutex& FileMutex(){static std::mutex value;return value;}
inline uint32_t Read(const wchar_t* path){
    uint32_t bits=0;
    for(unsigned i=0;i<Count;++i){
        const bool fallback=i==FeatureFailureLog||(i==WaterEffects::Guard&&WaterEffects::GuardDefault);
        if(GetPrivateProfileIntW(L"VR",Diagnostics[i].key,fallback,path))bits|=1u<<i;
    }
    return bits;
}
inline bool Valid(uint32_t mask,uint32_t bits,uint32_t hit,uint32_t object){return !(mask&~Mask)&&!(bits&~Mask)&&(!hit||HandHitSound::ValidWire(hit))&&(!object||ObjectHitSound::ValidWire(object));}
inline bool Save(const std::wstring& path,uint32_t mask,uint32_t bits,uint32_t hit=0,uint32_t object=0){
 if(!Valid(mask,bits,hit,object))return false;
 std::lock_guard lock(FileMutex());
 auto put=[&](const wchar_t* key,uint32_t v){wchar_t s[32];swprintf_s(s,L"%u",v);return WritePrivateProfileStringW(L"VR",key,s,path.c_str())!=0;};
 bool ok=true;
 for(unsigned i=0;i<Count;++i)if(mask&(1u<<i))ok=put(Diagnostics[i].key,(bits>>i)&1)&&ok;
 if(hit){ok=put(L"HandHitSound",hit!=HandHitSound::WireOff)&&ok;if(hit!=HandHitSound::WireOff)ok=put(L"HandHitSoundVolume",hit*10)&&ok;}
 if(object){ok=put(L"ObjectHitSound",object!=ObjectHitSound::WireOff)&&ok;if(object!=ObjectHitSound::WireOff)ok=put(L"ObjectHitSoundStrength",object*10)&&ok;}
 // Cache flush has no useful success return for an ordinary INI; verify values below.
 WritePrivateProfileStringW(nullptr,nullptr,nullptr,path.c_str());
 if((Read(path.c_str())&mask)!=(bits&mask))ok=false;
 if(hit&&(GetPrivateProfileIntW(L"VR",L"HandHitSound",2,path.c_str())!=unsigned(hit!=HandHitSound::WireOff)||(hit!=HandHitSound::WireOff&&GetPrivateProfileIntW(L"VR",L"HandHitSoundVolume",0,path.c_str())!=hit*10)))ok=false;
 if(object&&(GetPrivateProfileIntW(L"VR",L"ObjectHitSound",2,path.c_str())!=unsigned(object!=ObjectHitSound::WireOff)||(object!=ObjectHitSound::WireOff&&GetPrivateProfileIntW(L"VR",L"ObjectHitSoundStrength",0,path.c_str())!=object*10)))ok=false;
 return ok;
}
struct Writer {
 struct Result{bool ok;uint32_t configured;};std::future<Result> job;
 uint32_t sequence{},hit{},object{},changed{};
 bool ApplyArrow(const Result& result)const{return result.ok && (changed&ArrowBit)!=0;}
 bool Busy()const{return job.valid();}
 void Queue(const wchar_t* path,uint32_t seq,uint32_t mask,uint32_t bits,uint32_t h,uint32_t o){
  sequence=seq;changed=mask;hit=h;object=o;std::wstring file(path);
  job=std::async(std::launch::async,[file,mask,bits,h,o]{
      // A menu arm is valid only for this process. Never persist it for next launch.
      constexpr auto trial=WaterEffects::TrialBits;
      bool ok=Save(file,mask,bits&~trial,h,o);
      return Result{ok,(Read(file.c_str())&~trial)|(bits&mask&trial)};
  });
 }
 bool Poll(Result& r){if(!job.valid()||job.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return false;try{r=job.get();}catch(...){r={false,0};}return true;}
};
}
