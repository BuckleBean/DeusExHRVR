#pragma once
#include "SharedPair.h"

// Count what reaches xrEndFrame. No readback, and no per-frame file I/O.
// This cannot say what the streaming client decoded or the user saw.
struct WheelFrameStats {
    struct Counts {
        uint64_t first{},last{},gaps{},maxGapUs{};
        unsigned frames{},reused{},incomplete{},screen{},lostHead{},skipped{},empty{},errors{};
    };
    Counts closed{},held{};
    uint64_t lastSource{},lastTime{};

    template<class Report> void Finish(Report report){
        if(held.frames)report(closed,held);
        *this={};
    }

    template<class Report>
    void Observe(const Transport::RenderInfo& info,uint64_t frame,bool fresh,uint64_t nowUs,
                 bool tracked,bool shouldRender,unsigned layers,bool ended,Report report){
        if(!(info.coverState&Transport::WheelFrameLog)){*this={};return;}
        const bool open=(info.coverState&Transport::WheelFrameOpen)!=0;
        if(!open&&held.frames){
            report(closed,held);
            closed={};held={};
        }
        // A repeated host image has a synthetic source number. Only fresh
        // game frame numbers establish a gap in the sequence.
        auto& c=open?held:closed;
        if(lastTime&&nowUs>lastTime&&nowUs-lastTime>c.maxGapUs)c.maxGapUs=nowUs-lastTime;
        lastTime=nowUs;
        if(fresh){
            if(lastSource&&frame>lastSource+1)c.gaps+=frame-lastSource-1;
            lastSource=frame;
        }else ++c.reused;
        if(!c.frames)c.first=lastSource;
        c.last=lastSource;
        ++c.frames;
        if(!tracked)++c.lostHead;
        if(!info.mode)++c.screen;
        else if(info.mode!=1||info.eyeMask!=3||!info.tracking.valid)++c.incomplete;
        if(!ended)++c.errors;
        else if(!shouldRender)++c.skipped;
        else if(!layers)++c.empty;
    }
};
