# Interaction diagnostic candidate

This is the first experimental build for hand-takedown parity and native NPC
contact. It has not been tested in the headset. XP awards, energy costs and sounds
are unchanged in this build. Reward accounting is pending the comparison below.

Both new settings are in `[VR]`, default to `0`, and require a restart after an INI
edit. There are no new menu entries in this diagnostic candidate.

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

## What the in-game comparison needs to establish

For rewards, compare a normal nonlethal takedown and a hand knockout on separate,
previously undefeated enemies. Observe energy and XP, and retain the diagnostic
log. A normal lethal takedown versus a lethal weapon hit is the corresponding
lethal comparison. These cannot use the same already-rewarded target. The log will
show whether the hand-hit target's reward eligibility, attribution gate, or
already-accounted-for state differs, and whether an XP event reaches progression.
It does not prove achievement parity or prove that an unrelated nearby event was
caused by the physical hit; match event timing and target identities when reviewing.

For contact, begin with hits disabled. Observe a standing NPC and an NPC sitting,
leaning or working: what reaction occurs, whether feet move naturally, and whether
the NPC resumes the previous behavior. Check repeated approaches and contact near
a wall. No displacement is also a useful result: native contact notification alone
may provide awareness without an authored physical recoil.

Offline checks validate signatures, compilation and contact suppression; they
cannot establish the quality of animation, AI recovery, or the missing XP gate.
