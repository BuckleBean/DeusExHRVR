#pragma once
#include <windows.h>
#include <cstdint>
#include <string>
#include <mutex>
#include <future>
#include <chrono>
#include "HandHitSound.h"
#include "ObjectHitSound.h"

// Explicit allow-list. Logs use startup values. The facing arrow applies on save.
namespace DeveloperSettings {
struct Diagnostic {const wchar_t* key;const wchar_t* label;const wchar_t* help;};
inline constexpr Diagnostic Diagnostics[]={
 {L"HandDiagnosticLog",L"Hand poses / rendering",L"Hand mesh, draw and muzzle diagnostics.\nStarts collection on the next launch."},
 {L"HandWeaponMotionLog",L"Hand / weapon motion",L"Tracks hand and weapon motion.\nEnable only for a motion investigation."},
 {L"HandPunchLog",L"Hand / weapon hits",L"Hits, refused hits and missed swings.\nRequires the relevant hit feature."},
 {L"HandTakedownLog",L"Hit takedown diagnostics",L"Native hit / takedown diagnostics.\nDepends on the tested hit path."},
 {L"HandPushLog",L"Hand pushes",L"Contact and movement of pushed objects.\nAt most 6,000 lines."},
 {L"BodyPushLog",L"Native body pushes",L"Observes the game's walk-into-object push.\nAt most 4,000 lines."},
 {L"ForgivingAimLog",L"Interaction targeting",L"Records forgiving aim selection.\nRequires the interaction aim feature."},
 {L"InteractionDiagnosticLog",L"Interaction probes",L"Adds native targeting probes.\nAt most 300 samples; restart required."},
 {L"InteractionTimingLog",L"Interaction timing",L"Interaction timing and carry events.\nReplaces its log each launch."},
 {L"ScopeKeepsAimLog",L"Scope retained aim",L"Records aim at scope entry.\nAt most 200 lines."},
 {L"ScopeGestureLog",L"Scope raise-to-eye",L"Why raising the gun did not open the scope.\nAt most 600 lines."},
 {L"TwoHandedWeaponsLog",L"Two-handed weapons",L"Requires two-handed weapons enabled.\nRecords its diagnostic observations."},
 {L"LeftHandedLog",L"Left-handed poses",L"Requires left-handed mode enabled.\nAt most 400 lines."},
 {L"SprintDirectionLog",L"Sprint direction",L"Records sprint direction decisions.\nApplies on the next launch."},
 {L"FirstPersonTakedownsLog",L"First-person takedowns",L"Requires experimental first-person takedowns.\nDoes not enable that experiment."},
 {L"BobTrace",L"Camera motion trace",L"Per-frame camera measurements.\nCan affect frame time; leave off for play."},
 {L"RuntimeDiagnosticLog",L"Runtime / controllers",L"Runtime and controller observations.\nRestart both game and companion."},
 {L"DisplayFollowLog",L"Display recovery",L"Records display replacement after focus loss.\nThe setting is cached until restart."},
 {L"SoundTraceLog",L"Native sound trace",L"Installs sound observation hooks at launch.\nAt most 20,000 lines; leave off for play."},
 {L"BodyDirectionArrow",L"Body direction arrow",L"Shows Jensen's facing.\nUp means aligned.\nNo logging required."}
};
inline constexpr unsigned Count=sizeof(Diagnostics)/sizeof(Diagnostics[0]);
inline constexpr uint32_t ArrowBit=1u<<19; // BodyDirectionArrow in Diagnostics
inline constexpr uint32_t Mask=(1u<<Count)-1;
inline std::mutex& FileMutex(){static std::mutex value;return value;}
inline uint32_t Read(const wchar_t* path){uint32_t bits=0;for(unsigned i=0;i<Count;++i)if(GetPrivateProfileIntW(L"VR",Diagnostics[i].key,0,path))bits|=1u<<i;return bits;}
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
  job=std::async(std::launch::async,[file,mask,bits,h,o]{bool ok=Save(file,mask,bits,h,o);return Result{ok,Read(file.c_str())};});
 }
 bool Poll(Result& r){if(!job.valid()||job.wait_for(std::chrono::seconds(0))!=std::future_status::ready)return false;try{r=job.get();}catch(...){r={false,0};}return true;}
};
}
