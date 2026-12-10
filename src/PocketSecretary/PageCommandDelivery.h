#pragma once
#include "ReaderTextDelivery.h"
#include "PageCommand.h"

namespace SecretaryExperiment {

// Call only for the current owned, ready movie at the validated game-thread
// mutation boundary. This adapter does not establish ownership or synchronization.
// Close invokes script, which can synchronously call the owner's callback:
// that callback must request cancellation, never destroy the movie inline.
inline bool DeliverPageCommand(const TextApi& api,void* liveOwnedWrapper,PageCommand command){
    if(!liveOwnedWrapper||!api.invoke||!api.drop)return false;
    MovieValue arg{};
    arg.type=3;
    switch(command){
        case PageCommand::Previous:arg.number=37;break;
        case PageCommand::Next:arg.number=39;break;
        case PageCommand::Close:arg.number=98;break;
        default:return false;
    }
    MovieValue result{};
    const bool invoked=api.invoke(liveOwnedWrapper,"_root.IReader_mc.doKeyDown",&result,&arg,1);
    if((result.type&0x40)&&result.interfacePtr){
        void* p{};std::memcpy(&p,&result.number,sizeof(p));
        api.drop(result.interfacePtr,&result,p);
    }
    // A failed Invoke may have performed side effects. Do not retry automatically.
    // True is invocation acceptance, not proof of paging or closure.
    return invoked;
}
}
