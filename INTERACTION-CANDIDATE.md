# Interaction candidate: hand-takedown energy and XP

This experimental build implements single-target takedown energy costs and XP for
hand/weapon hits, plus the separate native NPC-contact experiment. It has not been
tested in the headset. It does not start a cinematic or add standalone sound clips.

These settings are in `[VR]`, default to `0`, and require a restart after an INI
edit. There are no new menu entries for these experimental options.

- `HandHitTakedowns=1`: applies native single lethal/nonlethal energy costs to
  enabled hand/weapon hits. Insufficient energy blocks damage and uses native
  feedback. A valid hit reserves energy before dispatch, then awards eligible
  base/nonlethal XP and configured takedown bonuses after confirmed death/knockout.
  Existing ordinary outcome XP is not awarded twice. Already rewarded or zero-XP
  targets do not generate bonus XP. Hits carry single-takedown damage attribution;
  empty hands remain nonlethal, and weapon lethality follows the existing setting.
  Set `0` for the previous physical-hit behavior with no added energy/XP handling.
  This setting does not turn on `HandPunch` or `WeaponHit` by itself.

  A rejected outcome returns this hit's energy through the native refill function,
  capped at native capacity; it does not rewind the recharge timer. The timeout
  counts target health-update time and waits for pending native knockout processing.
  Target unloading refunds only a validated player in the same world. A replaced
  player/world receives no stale writes. Other damage or an unexpected outcome
  suppresses extra takedown XP; a landed blow that downs the target keeps its cost.
  If native signatures/hooks are unavailable, enabled parity refuses hits rather
  than falling back to free takedowns.

- `HandTakedownLog=1`: writes `DeusExHRVR-hand-takedown.log`, replacing the previous
  log on first use, capped at 2,000 lines. Records native takedown energy spending,
  native XP reception (including total XP before/after), eligible reward candidates,
  and physical-hit reward flags immediately before/after dispatch and later health
  updates. It does not award XP or consume energy. Set `0` to remove these hooks
  and stop this log on the next launch.
- `HandNpcBump=1`: empty-hand contact can send the game's native NPC bump event.
  It requires a deliberate approach of at least 0.3 metres/second, valid VR tracking,
  line of sight, and an allowed living NPC. Existing `HandPunchCivilians` and body
  contact settings apply. Both hands share a per-NPC contact latch; notifications
  require a new approach and at least 1.5 seconds since the previous notification.
  Set `0` to disable it. `HandPunchLog=1` or `HandTakedownLog=1` records sent bumps.
  This feature requests an AI reaction; it does not force displacement or a fall.

With hits enabled, an eligible fast punch takes precedence over the bump experiment.
With `HandPunch=0` and `WeaponHit=0`, the bump experiment can be evaluated without
physical-hit knockouts. The experiment does not enable either damage setting.

## What remains to verify in game

For rewards, compare a normal nonlethal takedown and a hand knockout on separate,
previously undefeated enemies. Observe energy and XP, and retain the diagnostic
log. A normal lethal takedown versus a lethal weapon hit is the corresponding
lethal comparison. These cannot use the same already-rewarded target. The log will
show the reservation/completion, reward eligibility and any ordinary XP already
accounted for, plus whether the XP events reach progression.
It does not prove achievement parity or prove that an unrelated nearby event was
caused by the physical hit; match event timing and target identities when reviewing.

For contact, begin with hits disabled. Observe a standing NPC and an NPC sitting,
leaning or working: what reaction occurs, whether feet move naturally, and whether
the NPC resumes the previous behavior. Check repeated approaches and contact near
a wall. No displacement is also a useful result: native contact notification alone
may provide awareness without an authored physical recoil.

Offline checks exercise the actual accounting and hit-dispatch code with fake
native memory/events, plus signatures, compilation and contact suppression. They
cannot establish in-game HUD timing, sound, achievement/mission consequences,
animation quality or NPC activity recovery. Sound and haptic enhancements remain
follow-up work; native damage attribution alone is not proof of audio parity.
