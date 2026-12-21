#pragma once
#include <windows.h>
#include <cstdint>
#include <cstdio>

// Common file protocol. Only the small ticket crosses the shared-pair mutex.
// Use a new file for each shot so the 32-bit game never maps a whole session.
namespace InterfaceCapture {
constexpr unsigned magic=0x31434649, armed=0x49430000, limit=24;
// Tickets 25 and 26 remain Inventory previews. Newspaper draws and their
// matching previews use 27 and 28 even after every other budget is spent.
constexpr unsigned newspaper=512u, firstNews=limit+3, lastTicket=firstNews+1;
constexpr unsigned rows=12288, lines=768, points=320, side=512;
struct Header { unsigned word[32]; };
struct Mapping {
    void* data{};
    Mapping()=default;
    Mapping(const Mapping&)=delete;
    ~Mapping(){close();}
    void close(){if(data)UnmapViewOfFile(data);data=nullptr;}
    Header* open(const wchar_t* type,unsigned pid,unsigned frame,unsigned id,DWORD bytes){
        close();
        wchar_t file[160]{};
        swprintf_s(file,L"DeusExHRVR-interface-%lu-%lu-%llu-%s-%02u.bin",DWORD(pid),
            GetCurrentProcessId(),GetTickCount64(),type,id);
        HANDLE f=CreateFileW(file,GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ,nullptr,
            CREATE_NEW,FILE_ATTRIBUTE_NORMAL,nullptr);
        if(f==INVALID_HANDLE_VALUE)return nullptr;
        HANDLE m=CreateFileMappingW(f,nullptr,PAGE_READWRITE,0,bytes,nullptr);
        CloseHandle(f);
        if(!m)return nullptr;
        data=MapViewOfFile(m,FILE_MAP_WRITE,0,0,0);CloseHandle(m);
        if(!data)return nullptr;
        auto h=static_cast<Header*>(data);
        *h={{magic,pid,frame,id,GetTickCount(),bytes}};
        return h;
    }
};
// The hacking intro lasts at least 1250 ms in the archived movie. Time and
// changes in primitive count are triggers, never assertions about a window.
struct Plan {
    unsigned previous=~0u,used{},hacks{},menus{},devices{},other{},stage{},baseline{};
    unsigned news{};
    ULONGLONG start{},last{},lastHack{};
    bool departed{},changed{};
    unsigned next(ULONGLONG now,unsigned flags,unsigned pages,unsigned boards){
        if(used>=limit&&news>=2)return 0;
        // Ignore overlapping device movies as long as hacking stays open.
        const unsigned key=(flags&32)?32u:(flags&1023)|(((pages&16)?16u:pages)<<10);
        const bool edge=key!=previous;
        if(edge){
            departed=previous!=~0u&&(previous&1);
            start=now;stage=baseline=0;changed=false;previous=key;
        }
        const auto age=now-start;
        if(flags==(64u|newspaper)){
            if(news<2&&age>=(stage?2050u:650u)){
                ++stage;
                return 50+news++;
            }
            return 0;
        }
        if(used>=limit)return 0;
        unsigned reason=0;
        if(flags&32){
            // First complete frame, settled panel, then stable content.
            constexpr unsigned delay[]={0,330,1650};
            if(menus<4&&stage<3&&age>=delay[stage]){++menus;reason=20+stage++;}
        }else if((flags&1)&&(pages&16)){
            lastHack=now;
            constexpr unsigned delay[]={100,850,1480,2150,3300,5200,8000,12600,20000};
            if(hacks<10){
                if(stage<9&&age>=delay[stage])reason=1+stage++;
                else if(!changed&&age>2100&&baseline&&boards&&now-last>=220&&
                        (boards+12<baseline||boards>baseline+12)){reason=10;changed=true;}
                if(age>=1400&&age<2100&&boards)baseline=boards;
                if(reason)++hacks;
            }
        }else if(flags&1){
            if(devices<5&&!stage&&age>=(pages?360u:950u)){++devices;++stage;reason=30;}
        }else if(!flags&&departed&&lastHack&&now-lastHack<1800&&age>=60&&!stage&&menus<4){
            ++stage;++menus;reason=23;
        }else if(flags&&other<5&&!stage&&age>=420){
            ++other;++stage;reason=40;
        }
        if(reason){last=now;++used;}
        return reason;
    }
};
}
