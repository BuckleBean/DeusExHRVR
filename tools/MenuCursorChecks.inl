    {
        Transport::Header mailbox{};Transport::MenuReader reader;Transport::MenuState sample{};
        mailbox.menu.hostTick=100;mailbox.menu.cursorRequest=7;
        assert(reader.Read(&mailbox,sample,100)&&sample.cursorRequest==7);
        mailbox.menuLock=1;
        assert(reader.Read(&mailbox,sample,101)&&sample.cursorRequest==7);
        assert(!reader.Read(&mailbox,sample,600)); // contention cannot renew freshness
        mailbox.menuLock=0;mailbox.menu.hostTick=601;mailbox.menu.cursorRequest=0;
        assert(reader.Read(&mailbox,sample,601)&&!sample.cursorRequest);
        assert(!reader.Read(nullptr,sample,602));
        mailbox.menuLock=1;assert(!reader.Read(&mailbox,sample,602));
        printf("PASS cursor mailbox: contention retains fresh request, timeout releases, explicit close and channel reset invalidate it\n");
        MenuCursorPolicy::Intent state;
        assert(!state.Acquire(true)&&state.held&&state.Get(false));
        assert(!state.Set(true)&&state.Get(false)); // native show is deferred, intent retained
        assert(!state.Set(false)&&!state.Get(false));
        assert(!state.Release()&&!state.held); // never force show if the game requested hide
        assert(state.Set(true)&&state.Get(true));
        assert(!state.Acquire(true)&&state.Release());
        assert(!state.Acquire(false)&&!state.Release()); // already hidden on entry
        MenuCursorPolicy::Acknowledgment ack;
        assert(!ack.Observe(7,true,100)); // texture was rendered before the hide call
        assert(!ack.Observe(7,true,100));
        assert(ack.Observe(7,true,101));
        assert(!ack.Observe(8,true,102)); // new opening invalidates old acknowledgment
        assert(!ack.Observe(8,false,103));
        assert(!ack.Observe(8,true,104)&&ack.Observe(8,true,105));
        assert(!ack.Observe(0,true,106)&&!ack.request);
        assert(MenuCursorPolicy::Allows(8,8,105,105,true));
        assert(!MenuCursorPolicy::Allows(8,7,105,105,true));
        assert(!MenuCursorPolicy::Allows(8,8,105,104,true));
        assert(!MenuCursorPolicy::Allows(8,8,105,106,true));
        assert(!MenuCursorPolicy::Allows(8,8,105,105,false));
        assert(!MenuCursorPolicy::Allows(0,0,105,105,true));
        assert(MenuCursorPolicy::Translucent(true,false,false)&&!MenuCursorPolicy::Translucent(false,false,true)); // setting alone, no suppression
        assert(!MenuCursorPolicy::Translucent(true,true,false)&&MenuCursorPolicy::Translucent(true,true,true)); // suppression keeps its cursor-free gate
        printf("PASS native cursor policy: game visibility intent, restoration, hide/frame delay, epochs and stale/frame-mismatched acknowledgments\n");
    }
