    {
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
        printf("PASS native cursor policy: game visibility intent, restoration, hide/frame delay, epochs and stale/frame-mismatched acknowledgments\n");
    }
