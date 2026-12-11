#pragma once
#include "PickupNativeHooks.h"
#include "../PocketSecretaryHookPlan.h"
namespace SecretaryExperiment::PickupNativeBindings {
#if defined(_M_IX86)
namespace H=PickupNativeHooks;
// Generated from the pinned EXE by prepare-pickup-bindings.py. No installer.
inline const PocketSecretaryHookPlan::Hook requests[]={
    {0x776900,(void*)&H::Enqueue,&H::originals[unsigned(H::Kind::Enqueue)],"\x56\x57\x8b\x7c\x24\x0c\x8b\xf1",8},
    {0x776610,(void*)&H::Flush,&H::originals[unsigned(H::Kind::Flush)],"\x56\x8b\xf1\x83\xbe\x14\x28\x00",8},
    {0x6d3960,(void*)&H::Journal,&H::originals[unsigned(H::Kind::Journal)],"\x8b\x44\x24\x10\x8b\x54\x24\x0c",8},
    {0x671650,(void*)&H::WorldAcquire,&H::originals[unsigned(H::Kind::WorldAcquire)],"\x83\xec\x10\x56\x8b\xf1\x8b\x46",8},
    {0x66cf40,(void*)&H::InventoryAdd,&H::originals[unsigned(H::Kind::InventoryAdd)],"\x55\x8b\xec\x83\xe4\xf0\x83\xec",8},
    {0x4b3490,(void*)&H::Producer,&H::originals[unsigned(H::Kind::Producer)],"\x51\x56\x8b\xf1\x8b\x06\x8b\x50",8},
    {0x4ad6a0,(void*)&H::SlotUpdate,&H::originals[unsigned(H::Kind::SlotUpdate)],"\x81\xec\x3c\x01\x00\x00\xa1",7},
    {0x4ad620,(void*)&H::RingWrite,&H::originals[unsigned(H::Kind::RingWrite)],"\x83\xec\x08\x56\x57\x8b\x7c\x24",8},
    {0x4ad5a0,(void*)&H::SlotReset,&H::originals[unsigned(H::Kind::SlotReset)],"\x83\xec\x6c\xa1",4},
    {0x4aed60,(void*)&H::Dispatch,&H::originals[unsigned(H::Kind::Dispatch)],"\x56\x57\x8b\x7c\x24\x0c\x8b\xf1",8},
    {0x4ae430,(void*)&H::Evaluate,&H::originals[unsigned(H::Kind::Evaluate)],"\x53\x55\x8b\xe9\x33\xdb\x38\x5d",8},
    {0x7bb5f0,(void*)&H::Pickup,&H::originals[unsigned(H::Kind::Pickup)],"\x83\xec\x0c\x56\x8b\xf1\x8b\x86",8},
    {0x66af40,(void*)&H::InventoryLookup,&H::originals[unsigned(H::Kind::InventoryLookup)],"\x8b\x44\x24\x04\x50\xe8\x26\xd1",8},
    {0x7aecf0,(void*)&H::ActionRequest,&H::originals[unsigned(H::Kind::ActionRequest)],"\x83\xec\x30\x8b\x54\x24\x34\xd9",8},
    {0x6553c0,(void*)&H::ActionSubmit,&H::originals[unsigned(H::Kind::ActionSubmit)],"\x81\xec\x48\x01\x00\x00\xa1",7},
    {0x820600,(void*)&H::EventDispatch,&H::originals[unsigned(H::Kind::EventDispatch)],"\xe9\x1b\xfe\xff\xff\xcc\xcc\xcc",8},
    {0x654e30,(void*)&H::QueueFront,&H::originals[unsigned(H::Kind::QueueFront)],"\x56\x57\x8b\xf9\x8b\x0d",6},
    {0x654ec0,(void*)&H::QueueBack,&H::originals[unsigned(H::Kind::QueueBack)],"\x56\x57\x8b\xf9\x8b\x0d",6},
    {0x654f50,(void*)&H::QueuePop,&H::originals[unsigned(H::Kind::QueuePop)],"\x56\x8b\xf1\x8b\x06\x57\x8b\x38",8},
    {0x654fa0,(void*)&H::QueueClear,&H::originals[unsigned(H::Kind::QueueClear)],"\x57\x8b\xf9\x8b\x0f\x85\xc9\x74",8},
    {0x6550a0,(void*)&H::ManagerClear,&H::originals[unsigned(H::Kind::ManagerClear)],"\x80\x7c\x24\x04\x00\x56\x8b\xf1",8},
    {0x655900,(void*)&H::Promote,&H::originals[unsigned(H::Kind::Promote)],"\x83\xec\x30\x53\x56\x8b\xf1\x33",8},
    {0x7765a0,(void*)&H::InventoryCancel,&H::originals[unsigned(H::Kind::InventoryCancel)],"\x56\x57\x8b\xf9\x8b\xb7\x14\x28",8},
    {0x776750,(void*)&H::InventoryDestroy,&H::originals[unsigned(H::Kind::InventoryDestroy)],"\x56\x8b\xf1\x8b\x46\x04\x57\xc7",8},
    {0x6d59f0,(void*)&H::LootOpen,&H::originals[unsigned(H::Kind::LootOpen)],"\x53\x56\x57\x8b\x7c\x24\x10\x8b",8},
    {0x7f2c40,(void*)&H::LootBind,&H::originals[unsigned(H::Kind::LootBind)],"\x8b\x44\x24\x04\x89\x41\x30\x33",8},
    {0x6d55b0,(void*)&H::LootTransfer,&H::originals[unsigned(H::Kind::LootTransfer)],"\x83\xec\x0c\x53\x56\x57\x8b\xf9",8},
    {0x6d4bd0,(void*)&H::LootUpdate,&H::originals[unsigned(H::Kind::LootUpdate)],"\x56\x8b\xf1\x83\x7e\x08\x00\x0f",8},
    {0x6d4b70,(void*)&H::LootCloseEvent,&H::originals[unsigned(H::Kind::LootCloseEvent)],"\x56\x8b\xf1\x8b\x4c\x24\x08\x8b",8},
    {0x6d59d0,(void*)&H::LootClear,&H::originals[unsigned(H::Kind::LootClear)],"\x56\x8d\x71\x04\x8b\xce\xe8\x65",8},
};
static_assert(sizeof(requests)/sizeof(requests[0])==unsigned(H::Kind::Count));
#endif
}
