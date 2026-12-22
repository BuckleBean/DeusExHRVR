# DeusExHRVR

Experimental VR mod for **Deus Ex: Human Revolution — Director's Cut**, using the game's native AMD HD3D stereo renderer. **Both eyes are rendered in the same game frame. No AER.**

Gameplay stereo, headset tracking, HUD alignment, motion-controlled weapon aiming, controller buttons, and selectable interaction/walking directions have been tested in-headset. Automatic widescreen menus and several lighting, shadow and sky corrections are included. This remains an experimental prerelease; weapon visibility at extreme viewing angles and untested missions/effects still need broader testing.

Version 0.9.2 adds **optional arms and full body**, a hand-centered weapon wheel, live in-world computer screens, physical crouching and adjustable player height. Walking path following and a targeted graphics crash workaround are on by default. Existing settings are preserved on upgrade.

Version 0.9.1 adds **assignable augmentation gestures** and improves roomscale recovery after interrupted movement. See **VR Settings > Controls > Aug gestures** to change or disable individual gestures.

Pick up a pocket secretary or loot one from a character to read its gold page in your hand. E-books and newspapers follow the hand you used to interact. Jensen follows your physical turns and steps during ordinary gameplay. These features are enabled by default. Existing INI choices take precedence.

In **VR Settings > Controls**, choose Head, Right Hand or Both Hands for interaction. The update also improves ladder interactions, terminal keyboards, keypads and shop menus. Use **F8 Single** or **F8 Burst** beside Recenter for screenshots after you resume gameplay.

**Known issue.** One player reported black headset images with the RivaTuner Statistics Server overlay active. If affected, try disabling the overlay for the game. Compatibility remains under investigation.

Version 0.8.7 brings a **lens scope**: raise a scoped gun to your eye and the magnified view sits inside the scope, with the world still around it (on by default; VR Settings > View & HUD > Camera & scope > Scope switches it between LENS, FULL VIEW, the older whole-headset view, and OFF). It also brings a **controller pointer** in the inventory, map and objectives and on computers, keypads and hacking, **right-stick scrolling** there (notes, e-mails, map and hacking zoom), and both as switches in VR Settings > View & HUD > Pointers & menus. Leaving a game menu no longer turns the player. Diagnostic logs are now off by default. Version 0.8.6 brought controller vibration, Steam Frame and Valve Index button layouts (see *Steam Frame and Valve Index controllers*), the redesigned VR settings panel and the game's own menu arrow.

Version 0.8.5 makes **hand hits recoverable**: with Hand hits on (VR Settings > Hands), a lighter hit knocks a person down and the game wakes them a few seconds later, after which they go back to what they were doing; a hard hit without enough takedown energy does the same instead of failing. Hand and weapon hits now use takedown energy and give takedown XP. **Hit sound** and **Object sound** are on by default at 1000% (VR Settings > Hands). See *Hitting people* below.

Version 0.8.4 adds a **sprint direction** (VR Settings > Movement): sprint where your head or either hand points, or the way you walk, which is now the default. The picture in the headset now **comes back after the game loses focus** and returns. **Hitting people** with a fast swing of your hand or weapon is an experimental option, off by default (VR Settings > Hands). A **held weapon pushes loose objects**, as an empty hand does.

Version 0.8.3 fixes raising the gun to your eye with both hands on it: the immersive scope now starts on where the gun's barrel points, not where the right controller points, so a two-handed hold works.

Version 0.8.2 is a small update from player reports. **HUD size** (VR Settings > Image > HUD size, 50-100%) brings the prompts, objectives and messages that stay in front of you in toward the middle of your view; the wrist pieces are not affected. **Hands before Jensen has a weapon**: in the "6 months later" return to Sarif Industries, before Pritchard, the hands now follow your controllers instead of hanging at his sides. **Scope reticles stay with the crosshair off**: with Crosshair set to Off, the scope markings were hidden too; they now stay, as in the game with its own Show Reticle turned off.

Version 0.8.1 is about hands and objects. **Hand nudges**: an empty hand pushes boxes, barrels and other loose objects by moving into them, and **carried objects stay where you grabbed them**, turning with your wrist; both are on by default (`HandPush=0` and `CarriedAttachment=0` turn them off). The **immersive scope** now comes up exactly where the gun was pointing and stays level with your head. A **left-handed mode** (VR Settings > Hands) mirrors the gun, its hand, two-handed holds, the scope and the wrist HUD to the left and moves fire to the left trigger; the same tab adds **Swap sticks** and **hold delays** for each button. Also a fix for sprint being taken by a two-handed hold.

Version 0.8.0 is about your hands. **Interaction is far more forgiving**: you no longer have to aim precisely, and a prompt stays through small hand movements. **Either hand can interact**, carry and throw. Carried objects and bodies **follow the hand that grabbed them and throw where it points**. **Fingers close with the grip** on both hands. **Two-handed weapons**: hold left grip with your left hand on the gun, and it takes the game's own grip and helps steer the barrel. Also new: a **first-person crosshair** option, **brightness and contrast** in the headset, a **Quickbar** setting, a guard that keeps your view **below low ceilings in vents** while crouched, a fix for the **VR settings panel flickering under SteamVR**, and an experimental resolution multiplier. See [Hands and interaction](#hands-and-interaction).

The **hand HUD** is on by default. In **VR Settings → View & HUD**, choose **HANDS** or **DEFAULT** for HUD placement. With **HANDS** selected, use **Wrist layout** to arrange the minimap and Mark & Track. Save & Back applies both settings. **Grenades** are thrown where your right hand points, and holding the throw button shows a ring where the grenade will first land — let go to throw; a quick press still throws at once. **Rockets** fire straight along the barrel in your hand. **Cover** is reworked: the gun stays in Jensen's hands and aims where your controller points, with a crosshair at the point it is aimed at, and the cover camera swings around Jensen to follow your aim, left-right and up-down, the way the mouse moves it. Scope rendering problems with the **immersive scope** and controller hands both on are fixed, and **Scope zoom** (3–12) is now in the VR settings menu. With **Stay in first person** for conversations, the game's depth-of-field blur is turned off while the view is held. The VR SETTINGS button has moved to the upper right corner and is slightly see-through, like the game's own menu buttons.

The VR settings panel has five tabs: **Movement**, **Controls**, **Combat**, **View & HUD**, and **Image**. Controls contains handedness, stick swap, bindings, hold delays and interaction method, with a grenade subpage. View & HUD groups HUD placement, wrist layout, HUD size, quickbar, crosshair and hand pointers, with a camera/scope subpage. **Recenter** is available in the heading. **Save & Back** applies player changes across tabs; **Discard Changes** restores the draft without closing. Each subpage shows its path in the title (for example CONTROLS / GRENADES), and its back button is named for the tab it returns to, keeping edits; **Close** on a main tab leaves VR Settings, offering Save, Discard or Keep Editing if there are unsaved changes. Values with **< >** arrows change each time you select them. The help panel explains each setting and disabled dependencies.

- **View & HUD > Reading** controls in-hand reading, pocket secretaries (including loot and gold styling), device and newspaper widths, and hiding the weapon and crosshair. Save to use the changes on your next reading. Turning off in-hand reading restores the original e-book and newspaper display and keeps secretaries in the Media Log.
- **Movement > Roomscale** controls physical walking, rotation and crouching, head-centered turns, snap realignment, third-person alignment and left grip on ladders. Save and resume gameplay to apply changes.
- **Physical crouching** is optional (`PhysicalCrouch=0` by default). Start upright. Lower your headset about 35 cm to crouch, then rise to within 18 cm of your starting height to stand when there is room. Your view follows your headset throughout the movement. The ceiling guard still applies in low passages. While physically crouched, Sprint and extra crouch presses are ignored. Release those controls before using them again after standing. If you crouch with the button first, deeper bends move your view less to keep it above the floor. Physical walking can stay off.
- If a feature was disabled at startup, the menu marks options that need **Restart Game** to enable them. Inactive options keep their saved values.

**Developer tools (hidden by default):** set `DeveloperMenu=1` under `[VR]` and restart to reveal **DEV** in VR Settings. DEV opens Diagnostics directly, with 32 switches including the facing arrow, Roomscale and Ladder interactions. Save applies changes during play. Select a row to see its current status, saved preference and draft. Armed waits for data, Recording indicates activity, Full means the session limit was reached, and Unavailable means the required feature or underlying observer is missing. Roomscale also requests the ladder stream. To stop both, switch both off. Each keeps a current log and a rotated .previous.log for long sessions. Save both before starting another game. Saving diagnostics leaves unfinished player edits and sound settings alone. Set `DeveloperMenu=0` to hide it again; this is not a master logging switch. Optional visual styling: `MenuTranslucency=1` enables a restrained translucent shell, keeping controls, text and confirmations opaque. It defaults to `0` pending headset checks for native-cursor overlap, motion and readability. `NativeMenuCursor=1` (default) uses the game's own menu arrow. If `DeusExHRVR-menu.cursor` is not beside the game INI, the companion reads the arrow from the player's own installed game files (`BIGFILE.000`) at startup and saves it there; nothing is downloaded and the mod bundles no game artwork. `NativeMenuCursorExtract=0` turns that automatic step off (an existing cursor file is still used). If extraction fails, the log says why and the built-in arrow is used; an invalid cursor file also falls back to the built-in arrow (delete it and restart the companion to make a new one). `NativeMenuCursor=0` always uses the built-in arrow. `MenuCursorSuppression=1` opts into the native cursor override (default `0`; restart game and companion). It preserves the game's visibility requests while the focused VR Settings panel is open, and releases the override on close, focus loss or stale companion input. With `MenuCursorSuppression=1`, translucency also requires a matching acknowledgment for the displayed game frame, otherwise the panel stays opaque; with it off, `MenuTranslucency=1` alone makes the panel translucent and the game's own cursor may show through. The moving opaque pointer patch has been removed. This native integration is not yet headset tested. Cursor-artwork and translucency settings require a companion restart. From a source checkout (the `tools` folder is not in the release package), the same file can be made by hand with `python tools/extract_menu_cursor.py GAME_DIRECTORY GAME_DIRECTORY/DeusExHRVR-menu.cursor`; the tool only reads the installed game and writes the named new file. Cursor scale and tip alignment still need headset validation.


Version 0.6.0 turns snap turning with the game's own look angle instead of injected mouse movement, which is what made it feel unlike smooth turning; adds a **Gentler** walking response beside Normal and Gentle; and offers the **conversation camera** in the settings panel, which holds the view at Jensen's own eyes during a conversation — experimental, off by default, and its camera behaviour is unverified. Jensen's fingers now close gently while Interact is held with an empty hand, and the installed configuration enables that. Version 0.5.1 built out that panel. It adds a **Recenter** action with a three-second countdown you can cancel, **world scale** you can change while playing — *Save & Back* applies it when tracked gameplay resumes, with a reset button — a **Gentle** walking response that softens partial stick deflection without touching direction or full-speed input, a choice of what **interaction aiming** follows, and a one-press return to the **default gameplay bindings**. The panel itself is now centered, with a shared layout and native-styled presentation across its pages. Version 0.5.0 added an **in-game VR settings panel**, opened from a VR Settings button beside Options on the title and pause screens — no controller chord to learn. From it you can set the turn style and snap angle, choose whether walking follows your head or either hand, and remap the controller buttons, all without editing a file or restarting. **`MovementDirection=LeftController` walks where your left hand points**, which leaves your weapon hand free to aim. The panel also brings mouse-style pointing to the game's own menus. Version 0.4.0 drew Jensen's hands at your controllers, with no calibration required, and added three options that take the VR view from your aiming input rather than the game's animated camera — the motion that made this game hard to play in VR — plus Carnuntum's fix for guns vanishing when equipped during a level load, the HRDCfix stutter fix, and an optional fixed conversation camera, shipped off. Version 0.3.0 added per-weapon grip calibration, the SteamVR OpenXR sRGB compatibility fix, controller menu chords, and the immersive sniper scope, now on by default. The imported Luma lighting/color work remains experimental and disabled by default; its compiled shaders are not in the release package. XeGTAO is disabled following headset flicker and performance regressions. Walking around your play space moves your view and hands; whether Jensen's in-game position and collision follow it has not been established.

## Download and install

Download the packaged build from [Releases](https://github.com/BuckleBean/DeusExHRVR/releases). GitHub's automatic source ZIP does not contain compiled DLLs.

This is a fork of [farmerarmor/DeusExHRVR](https://github.com/farmerarmor/DeusExHRVR), continuing from upstream v0.3.0.

Supported game: **Steam Director's Cut 2.0.66.0**, executable SHA256:

```text
8266B6B4A5BF25F2F4E8DE068AA3720F6289C962BB1C2BB70A7B1C111BA510A1
```

Other executable versions and the original non-Director's Cut release are not supported by this build. Requires Windows, DirectX 11, a PC-connected headset, and an active OpenXR runtime. The initial test used the Oculus runtime. Installation does not change the system runtime.

1. Extract the release archive.
2. Close Deus Ex and connect the headset.
3. Open PowerShell in the extracted `DeusExHRVR` folder and run the following, replacing the example with your installation path:

   ```powershell
   powershell -ExecutionPolicy Bypass -File .\install.ps1 -GameDirectory "E:\SteamLibrary\steamapps\common\Deus Ex Human Revolution Director's Cut"
   ```

4. Launch `DXHRDC.exe` and load a save. Gameplay enters full VR automatically. Press **F9** to recenter if needed.

On a first install the installer also writes `DeusExHRVR.ini` beside `DXHRDC.exe`, containing the configuration the mod is tested with: controller hands, the motion-sickness fixes, the comfort options, snap turn, and motion-controlled weapons. **If you already have a `DeusExHRVR.ini`, the installer leaves it alone** — upgrading never changes your settings, and never reads them.

**Snap turn is on, and it is a matter of taste.** It replaces the right stick's smooth, accelerating camera turn with an instant step, because smooth turning makes many people sick in VR — but plenty of people dislike snapping and are fine with smooth. To go back to the game's original turning, open `DeusExHRVR.ini`, set `SnapTurn=0`, and restart. Nothing else depends on it. To keep snapping but change the step, set `SnapTurnDegrees` (30 by default, 45 is a common alternative).

To change anything else, edit `DeusExHRVR.ini` and restart the game. `DeusExHRVR.ini.example` is a reference for individual settings; `DeusExHRVR.ini.comfort` is a copy of the configuration the installer writes. Deleting a line returns that option to its default, which for most of them means off. `InteractionAim` accepts `Mouse`, `Headset` or `Controller`, and `MovementDirection` accepts those plus `LeftController`, which walks where your left hand points and is the one most VR players expect — `Controller` uses the right hand, which is also your weapon hand, so aiming steers you. `SprintDirection` (VR Settings > Movement) takes the same values for sprinting, or `Walking`; with that or without the line sprinting goes the way `MovementDirection` walks, and `Mouse` leaves it to where Jensen's body faces. Most of these can now be set from the in-game VR settings panel instead; `WorldUnitsPerMetre` controls world scale and defaults to 316. Upgrading replaces both the game DLL and its companion together.

Run the installer as the Windows user who plays the game. It backs up replaced files and original graphics settings to `DeusExHRVR-backup` in the game folder. It enables DX11/native stereo and disables VSync and antialiasing for the tested configuration.

Keep the companion in the game's `DeusExHRVR/DeusExHRVRHost.exe` subfolder so it cannot load the game's 32-bit proxy DLLs.

### Optional matched frame diagnostic

**Capture from VR Settings.** Choose **F8 SINGLE** beside Recenter for one capture 3 seconds after resuming gameplay, or **F8 BURST** for three captures at 3, 5 and 7 seconds. Close VR Settings or use Save & Back, then resume. Each capture saves both eyes from the game and companion together in `DeusExHRVR-captures` with the usual F8 diagnostics. Saving may briefly pause the game and a burst can use several hundred MB.

Select **CANCEL F8** to cancel any remaining captures. Choosing the other mode replaces the pending sequence. Menus and stalls interrupt the countdown. After gameplay resumes, the first shot waits 3 seconds and any remaining burst shots wait 2 seconds each. A pending request expires after 90 seconds without a shot. Keyboard F8 keeps its existing behavior.

Set `LinkedPairCapture=1` in `[VR]` and restart. Press F8 once while the game is drawing. The game tags the next delivered stereo frame for both processes. Pending requests expire after one second of stalled delivery. In `DeusExHRVR-captures` compare `native-N-left/right.bmp` (game image before any shared-only scope overlay) with `pair-N-left/right.bmp` (companion input) for the same N and run. Compare the `Linked native` and `Linked companion` lines in `DeusExHRVR-transport.log` and `DeusExHRVR.log`. With `read=1` the nonBlack counts exclude the top two marker pixels and ignore alpha. The grid is a sampled color checksum. `files=1` confirms both files on that side were written. Use a menu or unscoped view. A missing file is inconclusive. A capture can pause rendering and save large images of what is visible. Review before sharing. Set `LinkedPairCapture=0` (default) and restart for independent F8 behavior.

## Headset resolution and refresh rate

Connect the headset before launching. The mod queries the active OpenXR runtime at startup and renders each eye at its recommended resolution, including the runtime's current resolution setting. It does not upscale the old desktop-sized image. Restart the game after changing the headset's resolution setting. If the startup query fails, the mod logs the failure and retains the game's original resolution for that run.

Complete native stereo pairs are paced by OpenXR frame requests. The desktop mirror uses a windowed, nonblocking presentation path so desktop VSync and a 60 Hz monitor do not throttle VR. The headset's selected refresh rate is retained; the mod does not switch it to the highest available rate. Runtime reprojection and GPU/CPU limits can still lower the rate of newly rendered frames.

**VR Settings > Image > Render resolution** is visible by default. This experimental setting starts at 100% of the runtime recommendation and goes up to 125% in 5% steps. Save and restart the game to apply it. At 125% the game renders about 56% more pixels. Higher resolutions can cause stutter, memory exhaustion or crashes in this 32-bit game. Return to 100% if you have trouble. For custom values, edit `ExperimentalRenderScale` under `[VR]` (1.0 to 2.0). Values outside the menu steps stay INI-only and are preserved when saving other settings.

The initial live check confirmed 1344 × 1600 per eye and approximately 90 native pairs/submissions per second on a headset set to 90 Hz. Gameplay and HUD appearance were confirmed in-headset. This is one tested configuration, not a guarantee of that performance at higher resolutions.

## Controls

### Motion controllers

These are the buttons you will use to play. They emulate Xbox controller 1 when `MotionControls=1`, with no virtual-controller driver required; the layout is the game's own default Xbox mapping with Y and B exchanged. Keyboard, mouse and a physical gamepad all keep working alongside them.

| Motion controller | Xbox input / default game action |
| --- | --- |
| Left stick / click | Move / crouch |
| Right stick / quick click | Camera turn / iron sight or scope |
| Left trigger | LT / take cover |
| Right trigger | RT / fire |
| Left grip | LB / sprint. With a left-hand prompt: interact. With your hand on a drawn gun: hold it two-handed |
| Right grip | RB / throw grenade |
| Left X | X / interact or reload |
| Left Y | B / non-lethal takedown; hold for lethal takedown |
| Right A | A / jump |
| Right B | Y / holster or draw; hold for quick inventory |
| Hold right-stick click + left stick | D-pad: up cloaking, down smart vision, left move silently, right Typhoon |
| Left menu: release before 1.5 seconds | Back / in-game menu |
| Hold right stick click + left X | Back / in-game menu |
| Hold right stick click + left Y | Start / pause menu |
| Left menu: hold at least 1.5 seconds | Start / pause menu, once per hold |

Any of these can be remapped — see [Remapping buttons](#remapping-buttons).

**Augmentation gestures**

In **VR Settings > Controls > Aug gestures**, select a location repeatedly to cycle through Smart Vision, Cloak, Move Silently, Typhoon and Off. Save and resume to apply. You can assign the same aug to multiple locations. Existing button shortcuts still work.

Move into position before squeezing the side grip. Leave a gap beside the headset. **Typhoon always requires a 0.4-second hold** in the same position. Squeeze once for the other augs. Release before repeating.

| Controller position | Default action | INI key under [VR] |
|---|---|---|
| Right hand by right temple | Smart Vision | `AugGestureRight` |
| Left hand by left temple | Cloak | `AugGestureLeft` |
| Left hand by right shoulder | Move Silently | `AugGestureSilent` |
| Right hand by left shoulder | Typhoon | `AugGestureTyphoon` |

All four gestures start enabled. Existing explicit assignments take precedence. Each key accepts 0 for Off, 1 for the location's default, 2 for Smart Vision, 3 for Cloak, 4 for Move Silently or 5 for Typhoon.

For the shoulder gestures, face forward and reach across your chest to the opposite shoulder. The mod estimates shoulder positions from the headset. Releasing early or moving away cancels Typhoon. Gripping elsewhere keeps its usual action, even if you then raise your hand. The sides stay the same in left-handed mode. You can keep walking, and the usual button shortcuts still work.

**Gesture vibration** is on by default. A short buzz in the hand you used confirms the mod sent your command. Typhoon gives feedback only after the hold completes. The game still checks energy and unlocks. You can switch the buzz off in Aug gestures or set `AugGestureVibration=0` under `[VR]`.

Changes apply on Save without restarting. The game handles unlocks, energy and aug availability.

For temporary troubleshooting, **DEV > Diagnostics > Aug gesture grips** (`AugGestureLog=1` under `[VR]`) records controller positions relative to the headset, tracking status, estimated stance from camera height, suppression, vibration requests, grip presses, decisions and outgoing buttons in `DeusExHRVR-aug-gestures.log` in the game folder. It also records a status line after ten seconds without a press, up to 600 lines per session. Switch it off and save after testing. The default is `AugGestureLog=0`.

**Steam Frame and Valve Index controllers.** The mod offers SteamVR a layout for each, so it no longer relies on SteamVR's remapping to Touch. On a Steam Frame (when the installed SteamVR offers the Frame profile) the right A, B, X and Y act as the Xbox A, B, X and Y; the left D-pad is the D-pad; the left View button acts as the left menu button in the table above; and the right Menu button is Start. Without this profile SteamVR joins the Frame's right B, X and Y into one button and its D-pad left, up and right into another. On a Valve Index the left A and B act as left X and Y, and a firm press on the left trackpad acts as the left menu button. The VR settings panel's button remapping names the buttons of the controller SteamVR reports in use (for example RIGHT Y on a Frame, LEFT A on an Index); other controllers keep the Touch names. The Frame's D-pad, View and Menu buttons are not remappable. Turn either off with `FrameControllerProfile=0` or `IndexControllerProfile=0` under `[VR]` (restart to apply). One player has confirmed the Steam Frame layout; the Valve Index layout has not been tested on that hardware.

**Custom SteamVR bindings.** If a custom SteamVR controller binding is active for this game and leaves out the hand poses, the buttons still work but the hands and guns do not follow the controllers. Set the game's binding in SteamVR back to the default. With `ControllerBindingLog=1` (default; `0` turns it off), `DeusExHRVR.log` lists the controller profiles offered and in use and warns once per run when buttons work for 3 seconds with no hand pose bound.

### Keyboard

| Key | Action |
|---|---|
| F3 | Toggle per-eye projected light/shadow transforms (on by default) |
| F4 | Toggle per-eye shader camera inputs (on by default; requires F7) |
| F6 | Toggle tracked VR and capture a neutral head pose |
| F7 | Toggle the shared lighting-depth correction (on by default) |
| F9 | Recenter |
| F8 | Save both-eye images, camera trace, and any armed rolling recording locally |
| F10 | Toggle the rolling stereo-frame recorder (off by default) |

Full VR is enabled by default and starts automatically when gameplay loads. F6 manually toggles between full VR and the virtual screen. Gameplay accepts keyboard/mouse, physical gamepad, or the motion controllers through the game's Xbox input path.

Two independent `[VR]` settings choose where interaction targeting and walking point:

```ini
InteractionAim=Headset
MovementDirection=Headset
```

Each accepts `Mouse`, `Headset`, or `Controller` (the right controller's aim). Omitted settings default to `Mouse`, retaining native mouse/gamepad look direction. Interaction aim selects doors and items independently of the gun. Walking uses horizontal heading only; looking up/down does not tilt movement. Controller direction works with the gun holstered and does not require the weapon experiment. Menus, virtual-screen modes and unavailable tracking retain native direction. Restart after changing settings. These direction options are experimental and need in-game validation.

Terminal interaction, hacking, the main/pause/game-over menus, sniper scope aiming, and prerecorded video playback automatically use the 16:9 virtual screen. Full VR resumes afterward unless you disabled it with F6. The screen appears in front of your current head position; VR rendering retains the headset resolution and refresh rate.

Set `LockVerticalCamera=1` under `[VR]` in `DeusExHRVR.ini` to keep mouse/gamepad aiming pitch out of the full-VR camera. The gun still aims vertically, while the VR camera uses a level base plus your headset pitch. Horizontal look stays available. Virtual-screen modes, including scoped aiming, retain the native camera. The option defaults to `0` (off); restart the game after changing it.

Set `MotionControls=0` under `[VR]` to disable all motion-controller features, including controller tracking, the weapon experiment, and controller-based interaction/walking. Headset VR and `Headset` direction settings stay available; `Controller` directions fall back to native mouse/gamepad direction. `MotionControls=1` enables controller features selected by the other settings and is the default for compatibility. Restart after changing it.

`LeftStickClickDelayMs` under `[VR]` sets how long the left stick click must be held before it registers, so that a stray tap does nothing. The installed configuration sets it to `0`, which sends the click immediately; `150` is the original behaviour and is what you want if the left click is mapped to crouch, since it lets a two-click chord arrive together.

Install the matching game DLL and host together: this build uses **transport version 41**, which carries the left controller's aim pose, grip amounts, the settings-menu channel and the current menu settings. A mismatched pair refuses to connect rather than misreading each other, so you get no VR at all instead of a corrupted one — the installer stops if the game or the companion is running, and puts your previous files back if it cannot replace all of them. If it reports an error, close whatever is using the files and run it again.

### Adjusting a weapon's grip by hand

**Only relevant with `ControllerHands=0`.** The installed configuration enables the hands, which take the gun's position from the game's own hand-to-weapon relationship and need no measured offset; `WeaponCalibration` is set to `0` to match. This section is here for setups not using the hands.

**With the hands enabled, `WeaponCalibration=1` has no effect.** The weapon's own grip, read from the game's animation, replaces a stored offset rather than adding to it, so the gesture below will appear to do nothing and a saved offset will not move the gun. If you want to position weapons by hand, set `ControllerHands=0` as well.

Use full VR with motion-controlled weapons enabled and keep the weapon out of scope mode. Press both thumbsticks and hold for one second, until the gun stops following your hand (a system tone also signals this). Keep holding and move/rotate your right controller into the grip position you want. Release either thumbstick to save, then release the other. Each weapon type keeps its own position and rotation offset in `DeusExHRVR-weapons.ini` beside the game executable, including across restarts. The gun, firing line, muzzle effects and immersive scope share that offset. Repeat to readjust; delete that file while the game is closed to reset all weapons.

The gesture consumes controller movement, turning, firing and button actions until both sticks are released. Tracking loss, menus, recentering or weapon changes cancel an unfinished calibration.

`ImmersiveScope=1` (the default since 0.8.7; 0 turns it off) keeps native scoped weapons in full VR. With motion-controlled weapons enabled, raise the right controller near your eye and point forward to enter the scope; lower it to exit. The magnified view follows controller aim, using the rifle's firing line as a shared optical viewpoint for both eyes. `ScopeMagnification=4` controls zoom (1-12). It can also be changed in the VR settings menu, which offers 3-12: below 3 the game's black scope surround leaves the edges of the view uncovered (seen on a Quest 3). This alignment has been tested in-headset with the sniper rifle. The default remains the automatic virtual screen (`ImmersiveScope=0`). Restart after changing these settings.

`ExperimentalMotionControls=1` enables a right-controller weapon experiment when `MotionControls=1`. It moves the equipped gun's render pose and supplies the controller muzzle to the player's firing-direction calculation. Motion-controller buttons use the Xbox bindings below; keyboard/mouse and physical gamepad input also remain available. `ControllerHideArms=1` (default) hides the player's actor/arms mesh during controller aiming. It falls back to normal weapon handling in virtual-screen modes or when controller tracking is unavailable. `ControllerMuzzleForwardMetres` sets the muzzle distance ahead of the controller (default `0.25`). Restart after changing these options. This remains experimental; alignment, shot impacts and different weapon models need in-game verification.

The motion-controller button layout is in [Controls](#motion-controllers) above. `MotionControls` provides the buttons; `ExperimentalMotionControls` controls the weapon pose separately.

While right-stick click is held, the left stick sends only D-pad input. Diagonals choose the dominant direction. A quick right-stick click under 350ms still toggles scope on release if no D-pad direction was used; a longer hold sends no scope click. Menu short presses are delayed until release so a long press opens only pause. Tracking/focus loss releases the emulated inputs. `MotionControls=0` disables button emulation together with all other controller features; restart to apply. Native rumble is not yet mapped to VR haptics. F8 includes a private input diagnostic log.

For an intermittent visual problem, press F10 before waiting for it, then F8 immediately after it appears. The recorder retains 360 reduced-size stereo pairs (about four seconds at 90 Hz), together with their tracking and submission data. It uses about 106 MB while armed; saving with F8 can briefly pause playback. Images and camera-history CSV files stay in the local `DeusExHRVR-captures` folder. F10 turns recording off again.

The HUD uses a shared plane projected through the recorded eye poses. Alignment of the health bar, minimap, and item bar has been confirmed in-headset.

Shared lighting-depth reconstruction uses the same eye frusta as world geometry. This fixes the tested hanging yellow lights; other light and shadow effects still have known stereo issues. F7 provides a live comparison while those remaining effects are investigated.

In **VR Settings > Movement > Scale & Height**, adjust **Player Height** by feel. If the floor feels too far away, use minus to lower yourself. Use plus to feel taller. The buttons move you by 1 or 5 cm. **Reset to Default** returns you to Jensen's original height (0 cm). Select **Save & Back** and resume play.

Your view, hands and weapon move together. The visible body adapts while the game keeps its original collision and stance rules. Physical crouching retains the adjustment. If a low ceiling pushes your view down, + Arms and + Body use only the extra height that still fits. Button crouching lowers your view to the game's low viewpoint even at the shortest setting. The available range depends on world scale. The panel warns you if a change in scale puts a saved height outside that range.

The setting is `PlayerHeightOffsetCm` under `[VR]`. Older `StandingEyeCm` values remain effective until you adjust or reset player height. The panel shows their nearest whole centimetre relative to Jensen.

Adjust **World scale** on the same page by one unit per press. **Save & Back** applies the change when you resume play. **Discard & Back** keeps the previous setting. Saved calibration files are preserved, but apparent alignment can change with scale. **Reset 316** returns to the default, close to the game's native scale of 316.05 units per metre. Missing or invalid entries use 316. Existing valid settings, including 300, are preserved.

For manual edits, open your existing `DeusExHRVR.ini` beside `DXHRDC.exe`. If missing, copy `DeusExHRVR.ini.comfort` to `DeusExHRVR.ini`. Use `DeusExHRVR.ini.example` only to look up individual settings. Copying the entire example disables motion-controlled hands. Keep the `[VR]` section header; a setting outside that section is ignored. Restart the game after changing it:

```ini
[VR]
WorldUnitsPerMetre=316
```

The accepted range is 10–1000; this is a validation range, not a tested comfort range. Higher values make the world appear smaller and increase close-range stereo depth; lower values make it appear larger and reduce depth. Hands and weapons also appear larger at lower values. Physical head and hand translation use the same scale. Native interaction distances remain fixed in game units, so scale also affects how close you must physically stand to interact. To confirm that your edit was read, check `unitsPerMetre=` in the latest `Camera hooks` line in `DeusExHRVR-camera.log`.

The game's stereo separation/convergence sliders do not calibrate tracked VR: that path uses the headset eye poses and `WorldUnitsPerMetre`. The original stereo settings remain relevant to the untracked screen mode.

`LevelRecenter=1` under `[VR]` (default) keeps only the heading of the head pose captured when tracking starts and on F9. A head tilted slightly up or down at that moment no longer tilts the world for the rest of the session; position, including height, is still taken from the captured pose. Set it to `0` for the previous behavior. The effect is most visible with `LockVerticalCamera=1`, where the native look pitch no longer masks the tilt.

`LevelMenu=1` under `[VR]` (default) levels the in-game menu (map, objectives, inventory) and loading screens. The tabbed menu opens level at your current heading. With `GameMenuLiveView=1` you can still turn and lean. Frozen loading screens level after 10 frames to avoid reacting to a brief stall. Set `LevelMenu=0` to keep the original tilt.

`MainMenuApartment=1` under `[VR]` (default) puts the main menu on Jensen’s TV seven feet away. Turn or lean to look around the apartment. Recenter to face the TV again. The usual pointer, controller and VR Settings work on the screen. Set `MainMenuApartment=0` to use regular screens for both the title and Game Over.

`GameOverApartment=1` (default) puts the live Game Over menu on the same TV at night. Use the pointer or controller as usual, even while the room fades in. Returning directly to the main menu brings daylight back over 0.8 seconds. Pause and loading stay unchanged. Set `GameOverApartment=0` under `[VR]` to keep the daytime title and use the regular Game Over screen. The companion checks both switches twice a second while either menu is showing. Game Over uses the regular screen if the enhanced apartment or its night lighting is unavailable.

`MainMenuApartmentQuality=1` (default) adds sunlight, shadows and stereo reflections. The room preloads during startup. If you reach the menu first, the room fades in around the live TV. The companion keeps the scenery in system memory for return trips and releases its graphics resources after you leave. Set `MainMenuApartmentQuality=0` for the original 1440 × 1440 room with lower graphics memory use.

In **VR Settings → Image**, use **Apartment resolution** and **Apartment MSAA** to tune the enhanced room. Choose **Save & Back** to apply them at the main menu. The scenery can briefly fade back in. The TV text, pointer, Pause and gameplay keep their own resolution.

- `MainMenuApartmentResolution=100` sets each eye to the headset’s recommended dimensions, within runtime limits. Choose 50–100% in steps of 5.
- `MainMenuApartmentMSAA=2` smooths edges on fresh installs. Choose 4× for more smoothing or Off (`0`) for a single sample. Existing settings stay in place. Older files without this entry still use 4×.
- **Apartment god rays** (`MainMenuApartmentGodRays=1`) adds golden shafts of light through the windows. Switch it off in **VR Settings → Image** and choose **Save & Back** to reduce GPU work while keeping the darker lighting. Changing just this option leaves the room in place.
- `MainMenuApartmentDim=1` reduces the light on the walls, ceiling and furniture. Set it to `0` under `[VR]` for the brighter room. Set both lighting options to `0` to restore the previous enhanced lighting. The title checks them twice a second.
- `MainMenuApartmentOptimize=1` (default) skips hidden surfaces during shading, reuses vertices, checks nearby lights and skips empty sections of the window beams. Reflections still update separately for each eye. Set it to `0` under `[VR]` to reload the previous enhanced renderer at the same resolution, MSAA and lighting settings. The title checks this setting twice a second.
- The renderer skips reflections when the floor, windows or coffee table are outside an eye’s view. Set `MainMenuApartmentCullReflections=0` under `[VR]` to draw all three for both eyes on every frame.

Two optional settings under `[VR]` apply at the title within half a second.

- `MenuShortcutCache=1` reuses the last image of the idle VR Settings button on the title screen. Pointing at it or opening Settings resumes drawing. The cursor, TV and tracking stay live. Set `0` to draw the shortcut every frame.
- `ApartmentTimingLog=0` keeps apartment timing off by default. Set `1` to compare initial and returning title visits in `DeusExHRVR-apartment-*.csv` in the game folder. Records coarse viewing direction relative to the TV, movement, game frame timing, runtime waits, settings redraws and delayed GPU measurements for the TV, room and reflections. No screenshots, raw positions or controller inputs. Use `python tools/ApartmentReport.py <file>` on a completed recording. Add `--seconds` for startup and per-second detail. Long gaps mean over 1.5 times the requested frame interval between submissions. The headset can display frames at a different rate. GPU times can overlap CPU work. Reflections are included in room time. Set `0` after testing.

The 64-bit companion reads the scenery from the installed Director’s Cut archives in the background. The menu works while the room loads. Lighting is reconstructed, and the room is static. No save or gameplay session is needed. If the scenery or an extra stereo layer is unavailable, the regular menu remains usable.

`LevelScreen=1` under `[VR]` (default) places the regular virtual screen used by Pause, videos and other flat screens upright, 2 m straight ahead at head height, keeping only the heading of the head pose when it is placed. Set it to `0` to place it tilted with the head. The apartment stays upright.

`YawOnlyCamera=1` under `[VR]` takes the VR rendering base from the game camera's heading and position only, so the headset supplies all pitch and roll. It goes further than `LockVerticalCamera`, which removes look pitch but keeps the camera's own pitch and roll, including the walk animation's tilt. Aiming, the gun and virtual-screen modes are unaffected. Defaults to `0`; restart after changing it.

`NativeLookPitchLock=1`, `NativeLookHeading=1` and `NativeCameraPosition=1` under `[VR]` keep the game's own walk, sprint and equip animation out of the VR view. The game builds its camera from an animated skeleton, so that animation reaches the view as motion you did not make; when a save's own look angle is steep, the heading extracted from that camera becomes several times more sensitive to small rotations and the result is the whole scene swaying as you move. Rather than filtering the animated camera, these take the view from the aiming state upstream of it: the first zeroes the native aiming pitch through the game's own setter so the heading stays well conditioned, the second takes the VR heading from the aiming yaw, and the third takes the camera's horizontal position from the player's own position. Each defaults to `0`; restart after changing them. All three require `MotionControls` and `YawOnlyCamera`, apply only during normal gameplay with the player's own camera — menus, conversations, cover, ladders and scoped aiming keep the existing behavior — and disable themselves on a game build whose code they do not recognize. `NativeCameraPosition` additionally requires `NativeLookHeading`. `DeusExHRVR-camera.log` reports how many frames each supplied and how much motion was removed. Reported to remove the symptom completely on the tested setup; if you get motion sick in VR, `DeusExHRVR.ini.comfort` turns them on along with the rest of the comfort options.

The VR settings menu's **Conversation camera** offers **Game camera** (default) and **Stay in first person**. Choose **Save & Back** to apply and persist it without restarting; Discard leaves it unchanged. The first-person option holds a recent validated gameplay viewpoint while head tracking remains active and Jensen's own model is hidden. It preserves the captured standing/crouching height. If no trustworthy viewpoint is available, that conversation uses the normal game camera instead. Pausing, recentering, changing world scale, or losing the tracked gameplay view can release a hold. Returning to gameplay has a maximum two-second hold. Cover and takedowns do not trigger this feature. The menu shows Unavailable if the required conversation hooks fail validation. The corresponding INI key is `FixedDialogueCamera=0` or `1` under `[VR]`; after editing the INI by hand, restart. From 0.7.0, while the view is held the game's depth-of-field blur is turned off for the conversation (your saved graphics setting is not changed), and comes back when the hold ends; one blurred frame can show as the conversation starts. First person has been tested in-headset with ordinary NPC conversations, and the blur removal in one of them.

It defaults to `0`. Before v0.6.0 the held view could end up at floor height in some conversations, because the held pose was taken at the body's origin height rather than at eye height. Since v0.6.0 a view is held only if it is a recent gameplay view at a plausible eye height above the body; otherwise that conversation uses the game's own camera.

Social boss conversations and briefings use the same camera path and have not been tested.

> **Known limitation — height easing at conversation camera cuts.** With the game's own conversation camera, a player has reported that after each cut the view starts too low and rises slowly. A likely mechanism has been reproduced offline — `StanceHold` smoothing the height across the cut — but it is not confirmed as the cause, and it is not fixed in this version.

`StanceHold=1` under `[VR]` takes the VR camera's height from the player's own origin plus a held eye height, rather than following the game camera's vertical motion. It removes the walk animation's bounce and the stance-height steps described below.

```ini
StanceHold=1
StanceHoldTrigger=60    ; game units; gap that counts as a real stance change
```

Measured against the player entity over 9000 frames on the supported build: the camera's X and Y track the entity's origin closely, to 0.2 units in that sample, so the camera's vertical behaviour is what needs handling here. (Horizontal offsets do appear during some motion - see `SideSwayHoldMs` below and `NativeCameraPosition` above - but they are a separate problem from the stance height.) That height above the origin is a *stance* height, not a smooth signal - the game raises it about 15 units while crouch-walking and lowers it about 25 while sprinting, then steps back when you stop. Those steps are 3-5 cm of vertical head movement and read as a bounce; averaging can smooth such a step but can never cancel a sustained offset.

Holding the height instead makes gait offsets and walking bob invisible, while a real stance change - crouched and standing differ by about 300 units - is followed at the speed of the game's own crouch/stand transition (about 1000 units/s, measured) until the camera settles. `StanceHoldTrigger` separates the two: gait offsets are 15-25 units and walking bob is about 2. Defaults to `0`. Ladders, cover, vaulting and elevators have not been tested with it yet.

`SideSwayHoldMs` under `[VR]` does the same for sideways motion. While running, the game sways the camera side to side relative to the player's own position, about 1 cm peak to peak, once per step and once per stride, while the body itself travels straight (measured over two 46-second runs; standing, the camera sits exactly on the body, and running leans it about 3 cm forward). With `SideSwayHoldMs=667` - one running stride - the VR camera stays on the player's path at the camera's average offset over the last 667 ms, which cancels the sway without lag because that offset barely changes while moving; in the measured runs it removed about 85-90% of the stride sway and nearly all of the step sway. It also removes the camera's step-by-step forward-and-back surge relative to the body, since the body's own path is the smoother of the two. Offsets larger than 15 cm (camera cuts, cover and similar) pass through untouched, and the VR camera is never held more than 4 cm from the game's camera, so deliberate camera moves can't lag behind. Defaults to `0` (off).

`SleepFix=1` under `[VR]` applies the stutter fix from [HRDCfix](https://github.com/imring/HRDCfix) by imring (MIT). One of the game's wait loops calls `Sleep(1)` while it waits; the game never raises the Windows timer resolution, so each call can last a whole timer tick (about 15.6 ms, nearly two frames at 120 Hz). The fix changes it to `Sleep(0)`, which only yields. Applying it from the VR mod avoids HRDCfix's DX11 ASI loader, which installs as `d3d11.dll` and would replace the mod's own proxy. The loop's bytes are checked before patching. Defaults to `0` (off).

Optional heading-swing filtering smooths the walk animation's left-right swing of the camera heading out of the VR view, without touching the game's own camera. It needs `YawOnlyCamera=1`. Each setting is a time window in milliseconds and defaults to `0` (off):

```ini
HeadSwayYawMs=667       ; heading swing, walking
HeadSwayYawMs2=526      ; heading swing, second rhythm (sprinting)
```

The filter reports the time-average of the heading over the last window, extrapolated by half a window so steady turning is not delayed; a periodic swing whose period divides the window averages out. The correction is limited to `HeadSwayYawLimit` (1.5 degrees); a larger difference means the average no longer describes the camera, so the correction is dropped and averaging restarts. Snap turns and other heading jumps over 3 degrees in one frame pass straight through. Loads, teleports and pauses reset the filter. Only gameplay is filtered; other camera modes pass through.

`BobTrace=1` writes one line per frame to `DeusExHRVR-bob.csv` (camera position and heading, stick input, head pose; capped at 36000 lines) for measuring the walk animation on other hardware. The values above came from such a trace of walking and sprinting in the first hub. Tracing costs frame time - leave it at `0` for play.

`SnapTurn=1` under `[VR]` replaces the right stick's smooth camera turn during gameplay with a snap turn. A flick within 60 degrees of horizontal turns the view instantly by `SnapTurnDegrees` (default 30); the stick must return near center before the next flick. Menus, terminals and scoped aiming keep the native right stick.

This experimental candidate applies the angle through the game's native aiming setter, on the game thread. It sends no mouse movement and does not pause left-stick movement. Requests are consumed once, expire after 100 ms, and are rejected when gameplay ownership, tracking or focus is invalid. There is no mouse fallback if the native hook cannot be validated. Headset behavior remains unverified.

`SnapTurnMouseCounts` remains in legacy settings serialization for rollback compatibility but does not control turning and is no longer self-calibrated. `SnapTurnPauseMs` and `SnapTurnHideQuickBar` are unused by direct snapping. Normal walking is the recommended comparison against smooth turn; walking curves have not been changed in this candidate.

### Remapping buttons

To change what a motion-controller input sends:

1. Open `DeusExHRVR.ini` beside `DXHRDC.exe` (copy `DeusExHRVR.ini.comfort` there first if you don't have one).
2. Add a `[Buttons]` section for gameplay, a `[ScreenButtons]` section for everything else, or both.
3. Under it, add one line per input you want to change, in the form `Input=Target`, for example `LeftGrip=Y`.
4. Save the file and restart the game.

Motion-controller buttons can be remapped in `DeusExHRVR.ini` without touching the game's own bindings. `[Buttons]` applies during gameplay and scoped aiming. `[ScreenButtons]` applies to menus, Search when looting bodies, readers, terminals, hacking, videos, game over and loading screens. You can still snap turn while reading.

**Menu defaults in v0.9.2** match the Xbox prompts on Quest. Press left Y to hack when prompted for Y, right B to go back, right A for A and left X or right grip for X. The native Steam Frame profile keeps its matching face buttons. The Index uses right A/B for A/B and left A/B for X/Y. Other controls keep their gameplay defaults.

Existing `[ScreenButtons]` assignments take priority. Restoring gameplay defaults in VR leaves them intact. To restore the previous Quest menu layout, set `RightB=Y`, `LeftY=B` and `RightGrip=RB` in `[ScreenButtons]`.

```ini
[Buttons]
RightA=A
RightB=Y
LeftX=X
LeftY=B
LeftGrip=LB
RightGrip=RB
LeftStickClick=LS
RightStickClick=RS
LeftTrigger=LT
RightTrigger=RT
```

Inputs are `RightA`, `RightB`, `LeftX`, `LeftY`, `LeftGrip`, `RightGrip`, `LeftStickClick`, `RightStickClick`, `LeftTrigger`, `RightTrigger`, plus `RightStickUp` and `RightStickDown` in `[Buttons]` (below). Targets are `A`, `B`, `X`, `Y`, `LB`, `RB`, `LS`/`L3`, `RS`/`R3`, `LT`, `RT`, `Back`, `Start`, `DPadUp`, `DPadDown`, `DPadLeft`, `DPadRight`, `QuickSave`, `HandCalibrate`, or `None`. `QuickSave` presses F5, the game's quicksave key, which has no gamepad binding (for example `LeftXHoldMs=500` with `LeftXTap=QuickSave`). Triggers may be mapped to buttons and buttons to triggers. `<Input>HoldMs=250` makes that input send its target only after it has been held that long, so accidental taps send nothing; with a hold delay set, `<Input>Tap=A` sends a different target as a 120 ms pulse when the input is released early. Unrecognized names are logged and ignored. Restart after editing the INI manually. The left menu button is not remappable: a tap sends Back (in-game menu) and a hold of 1.5 seconds sends Start (pause), as in the table above.

In the VR settings panel, **Button Remapping** opens a large action list with one assigned-control column. Scroll with the arrows or left stick. Select an assignment, release the pointer trigger, then press and release the desired controller button, trigger, or right-stick up/down. For an existing delayed button, tap or hold it to choose that gesture; the delay itself is retained. A confirmation shows the proposed control, its displaced action and the action's previous assignments. Confirming changes the draft and replaces that action's other custom assignments, leaving one chosen binding. Existing duplicates remain unchanged until you explicitly rebind their action. Save & Back applies and persists; Discard & Back abandons the draft. Settings returns to the main panel without losing the draft. Left menu or Cancel exits capture. Simultaneous button chords are not captured. Separate screen bindings, fixed menu/calibration chords and stick axes remain unchanged. Action names describe the default native game layout. The DLL and companion from the same build are required; saved assignments work without restarting.

`RightStickUp` and `RightStickDown` under `[Buttons]` can hold a button while the right stick is pushed within 30 degrees of vertical during gameplay (for example `RightStickUp=A` to jump and `RightStickDown=LS` to crouch). This gives up vertical stick aiming, which you don't need when aiming with the controller (`ExperimentalMotionControls=1`). It works with snap turn or smooth turn. With `SnapTurn=0`, setting either key takes the stick's vertical axis for these buttons and leaves the horizontal axis for smooth turning; a push inside the 30-degree cone also holds the turn, so jumping or crouching doesn't drift the view. Menus, terminals and the scope keep the native right stick.

### Example layout: a fist with either hand

On the default layout each grip also presses a button (left grip sprints, right grip throws a grenade), so closing a hand into a fist does something in the game. This layout, used while testing hand hits, leaves the left grip free and moves sprint, grenades and jump to other inputs. Copy it under `[Buttons]` in `DeusExHRVR.ini` and restart:

```ini
[Buttons]
LeftGrip=None
RightGrip=X
LeftStickClick=LB
RightA=RB
RightAHoldMs=300
RightATap=B
RightB=Y
LeftX=Start
LeftXHoldMs=500
LeftXTap=QuickSave
LeftY=Back
RightStickClick=RS
LeftTrigger=LT
RightTrigger=RT
RightStickUp=A
RightStickDown=LS
```

| Motion controller | With this layout |
| --- | --- |
| Left grip | Nothing on its own, so the left hand can make a fist. It still interacts when the left hand has the prompt, and holds a drawn gun two-handed |
| Right grip | X / interact or reload |
| Left stick click | LB / sprint |
| Right A | Hold 0.3 s: RB / grenade (the landing ring shows while held; let go to throw). Quick tap: B / non-lethal takedown |
| Right B | Y / holster or draw |
| Left X | Quick tap: quicksave (F5). Hold 0.5 s: Start / pause menu |
| Left Y | Back / in-game menu |
| Right stick up / down | A / jump, LS / crouch |

## Controller hands

With motion controls enabled the mod draws Jensen's hands at your controllers, instead of showing the arms the game animates. An equipped weapon is carried with the right hand, using the game's own hand-to-weapon relationship, so the gun sits in the hand the way the game intends rather than at a learned offset. The installed configuration turns this on; the settings are:

```ini
ExperimentalMotionControls=1
ControllerHands=1
ControllerHandsMode=15
ControllerHandsModelAlignment=1
ControllerHandsWeapon=1
ControllerHandsLeft=1
WeaponCalibration=0
```

`ControllerHands` defaults to `0`. Restart the game after changing any of them.

**No calibration is required.** `ControllerHandsMode=15` with `ControllerHandsModelAlignment=1` takes the hand position from the player model's own skeleton, so there is no gesture to perform, no file to build, and nothing to redo if you change controllers. `ControllerHandsCalibrate=0` and `WeaponCalibration=0` keep the older measured paths out of the way; they are not needed here and are not recommended.

The left hand needs the 64-bit companion that carries the left controller's pose. The DLL and companion are installed together and must match — an upgrade replaces both. `ControllerHandsLeft=0` leaves the right hand alone.

`ControllerHandsNeutralWrist=1` (the default) holds the wrist at the model's own resting angle to the palm. Without it the wrist keeps the animation the game is playing underneath, which shows up as the wrist wiggling while you sprint and sitting at a different angle for each weapon. Set it to `0` to see the game's animated wrist instead.

### When the hands step aside

The game moves its camera out of Jensen's eyes for several things: taking cover, climbing ladders, lying down, and some scripted shots that ride an animation bone. Hands at your controllers only make sense while you are looking out of his eyes, so in those modes the mod steps aside and the game draws Jensen normally.

`ControllerHandsSuspendModes` is a bit mask over the game's camera modes and defaults to `342` — cover, ladders, the animation-bone camera, lying down and the orbit camera. First-person combat and iron sights are not included, and the conversation and hacking cameras have their own handling. There is rarely a reason to change it.

**In cover** (from 0.7.0) the gun stays in Jensen's hands and aims where your right controller points, with a white crosshair at the point it is aimed at; the crosshair marks the centre of the game's spread, not its size. The cover camera swings around Jensen to follow your aim (`CoverCameraFollow=1`, the default; `0` keeps it still). Pushing the left stick forward brings Jensen up into his aiming posture, as in the game. Real leaning has not been examined.

### If a player model is not recognized

The hands are built against the exact layout of the player model. The game does not use one model throughout: a second player model, with 162 bones instead of 223, appears from **M1 - Searching for Proof** (Chapter 9, Corporate Warfare) onward at Tai Yong Medical. Both are supported.

If a model turns up that the mod does not recognize, it does not guess at it. The hands are not drawn, Jensen's body is hidden, and the weapon is carried at your controller on its own. Aiming, firing and muzzle effects keep working, so the game stays playable — but this is a degraded state, not a second way to play, and you should not meet it in normal use. The mod keeps retrying about once a second, so a supported model is picked up again on the next load or chapter change without restarting the game.

**If you lose your hands and they do not come back,** the mod has met a model it cannot build against. `DeusExHRVR-hand-only.log` identifies it:

```
handOnly version=3 ready=0 rejected=12 rejectionStage=1 observedBones=...
observedLayout=... observedIndices=...
```

`observedBones`, `observedLayout` and `observedIndices` describe the model that was refused. Those three values are what a new model needs to be added, so include that line when reporting it.

## Hands and interaction

- **Temporary diagnostics** are off by default. Under DEV > Diagnostics, save Quicksave events (`QuickSaveLog`) or Crash and freeze trace (`CrashTraceLog`) independently. Both are also available under `[VR]` with 1 for on and 0 for off. The switches apply live from the menu.
- **Graphics crash workarounds** (both on by default). Under `[VR]`, `AnimationBufferUpdate=1` uses an alternate upload method for the 2,688-byte animation buffer. `InstanceBufferUpdate=1` does the same for the separate 128-byte instance buffer. Both buffers have appeared in graphics driver crashes. Set `AnimationBufferUpdate=0` or `InstanceBufferUpdate=0` to restore just that buffer's original method. The game checks once per second and switches on the next successful upload. A failed switch keeps the previous usable method. Crash prevention in play remains unconfirmed.
- **Instance buffer diagnostic.** `InstanceBufferTrace=1` keeps a rolling 16 KiB file named `DeusExHRVR-buffer-*.bin` in the game folder. It records instance upload routes and timing, thread, eye and draw information. On the matching 32-bit Direct3D and NVIDIA versions it also compares driver function offsets. No pictures or controller poses. `InstanceBufferTrace=0` stops recording and leaves the file for review. This diagnostic defaults to off and is independent of both workarounds and Crash and freeze trace. The game checks it once per second. No restart required.
- **Quicksave cleanup** is on by default, including when an older INI omits `QuickSaveCleanup`. If loading leaves a specific EMP effect inactive and blocking saves, the mod waits for the effect's normal duration and outstanding work to finish, then asks the game to remove it. It never forces a save. Set `QuickSaveCleanup=0` under `[VR]` to disable future requests. Logging is off by default. `QuickSaveLog=1` records restoration, cleanup decisions and save events in `DeusExHRVR-quicksave.log` without reading save files.
- **Water effect reserve** (`WaterEffectReserve`) is on by default, including when upgrading an older INI. Below 512 free object slots, the mod skips new secondary splashes from two droplet effects to reduce the risk of a crash. Other objects can still exhaust the pool. Set `WaterEffectReserve=0` to restore the game's usual behavior.
- **Full arms / body** (`FullBodyLog`) in DEV > Diagnostics records up to 2,400 samples of player movement, animation and rendering in `DeusExHRVR-full-body-*.log`. With + Arms or + Body it records joint positions, arm rotation, wrist bend, forearm shape and draws for each eye. It compares the elbow guide and actual elbow swivel and records the largest step the elbow took between frames relative to the torso. Elbows are estimated from the hand and shoulder. The log also records how far the forearm bends off its axis near the wrist, how far that section slides along the arm and the distance between the wrist pivot and the center of the recessed joint. The log measures bend toward the knuckles separately from the angle between the palm and the ridged band. It distinguishes bending toward or away from the palm from tilting toward the thumb or little finger. It tracks forearm length, how far the joint extends beyond the hand rim and how far the elbow travels while the hand is nearly still. It also records the largest frame-to-frame change in the preferred elbow angle (`guideStep`), the width across the end of the forearm band (`seamSpan`), the largest fractional change in any edge of the wrist joint (`jointStrain`) and how far the sleeve ends behind the bend (`cuffSetback`, zero for the shirt). `ridgeError` measures how far the band tilts away from the forearm in degrees. `palmRollGap` records how many degrees the palm turns beyond the band. `wristGroups` identifies hand draws that used the adjusted vertices. Cumulative counts of submitted poses, rendered groups, fallbacks and refused draws help investigate flicker between samples. Each wrist also reports the smallest and largest surface area ratios on the sleeve or exposed forearm, including triangles as small as 0.25 cm² at rest, the sharpest increase in fold angle between neighbouring triangles, and counts of patches below half area and folds exceeding 60° of added bend. These describe the generated mesh, including areas outside the view. `elbowArc` adds the signed turns of the elbow around the moving shoulder-to-wrist line between samples, in degrees. In + Arms, `chestEdgeDistance` and `chestEdgeGaze` give the nearest edge distance in game units and the smallest angle to the edge in degrees on each side. These values include hidden points. The retired shoulder cap fields read `-1`. `motionMs` measures the time between camera poses. `sameFrameSteps` counts new poses that shared both a frame number and a clock tick with the preceding pose. `chestTurn` gives the additional chest rotation in degrees. `elbowOut` measures the horizontal distance in game units from the shoulder-to-wrist line on each side. Negative values indicate inward bends. + Body records travel speed in game units per second (`travelSpeed`), knee bend and the largest knee and horizontal ankle steps relative to the body. Each prepared pose reports elapsed microseconds for the model, pose, geometry and private buffer (`prepareUs`) and its vertex buffer size (`vertexBytes`). This excludes the detailed measurement scan and GPU draw time. `gripBlend` tracks how far the support hand has moved onto the weapon, from zero to one. `nativeSprint` reports the game’s sprint state. `sprintInput` records the raw button, which can also mean left grip. `peakShoulder` measures the largest shoulder movement relative to the eyes in body axes. Turn it on before the movements you want to capture. Save to apply. It defaults off (`FullBodyLog=0`) and leaves the body selection unchanged.
- **Effect cleanup trace** (`WaterCleanupLog`) is off by default. It writes up to 12,000 samples per session to `DeusExHRVR-water.log`, recording free slots, request counts, ages and cleanup flags. It also records the largest object groups, new arrivals still present, water job states and any trial outcome. It groups effect names and objects with observed effect jobs by type, separates placements from other instances, and records survivor ages, job state, returns and reuse. Counts can miss objects created and removed between samples.
- **Impact cleanup trial** (experimental, default `ImpactCleanupTrial=0`) arms one attempt for this session in DEV > Diagnostics or on next launch with `1`. With 640 or more free slots it waits for a matching natural release before asking one near-expiry impact visual to finish. Reloading clears observations and preserves unused permission. Switch off and save to cancel. Enable Effect cleanup trace separately for results.
- **Water cleanup trial** (`WaterCleanupTrial=0` by default) is experimental. Set to `1` for the next VR launch or arm in DEV > Diagnostics for this session. Below 640 free slots it may ask one verified old splash to finish. The game handles release. The trial disarms after one attempt. Switch it off and save to cancel a pending attempt. An issued request cannot be undone. Logging, trial and the existing reserve switch independently. Turning off the trace does not cancel the trial.
- `DeusExHRVR-quicksave.log` records button timing, the game’s F5 state, save eligibility, queue delays, counter events, submission and HUD save notifications. Notifications alone cannot verify disk writes. The mod never opens save files for this trace.
- `DeusExHRVR-crash.log` records frame progress, camera changes and available memory. Each trace allows 24,000 lines per process. The companion logs extended gaps and game dialog categories in `DeusExHRVR.log` when XR continues. `DeusExHRVR-faults-*.bin` retains up to 256 first-chance exception records in 8 KiB per session. These contain numeric addresses and codes, including handled exceptions. No memory dumps or dialog text are saved. A hang, forced exit or missed popup can leave no exception record.

These are new in 0.8.0 and on by default unless noted. Each has an off switch in `DeusExHRVR.ini` under `[VR]`; restart after editing the file.

- **Forgiving aim** (`ForgivingAim=1`, needs `InteractionAim=Controller`). The game also considers the usable object closest to where you are pointing, within `ForgivingAimDegrees` (15), and a prompt stays through small hand movements. The game's own reach still applies.
- **Counter interactions** (`CounterInteractionAssist=1` in `[VR]`). If pointing across a counter misses, keep pointing at the merchant or bartender. With controller aim, Forgiving Aim and Interaction From Eye enabled, the mod can try a visible point on the upper body of supported characters. The game still decides whether to offer an interaction. Set to `0` and restart to disable this retry.
- **One interaction path.** Every update looks at both hands and picks one target: the item a hand is on, then the item a hand points at. Your hand chooses; the game is asked about that item from your headset and then your hand (`InteractionFromEye=1`), so its visibility check matches what you see. `ForgivingAimLog=1` writes the reason for each miss to `DeusExHRVR-interaction-path.log`.
- **Temporary surface diagnostics.** Set `InteractionSurfaceLog=1` under `[VR]` and restart with Forgiving Aim enabled. The game folder's `DeusExHRVR-interaction-surface.log` records recent target distances, angles and selection around Interact presses (including mapped grip) and ladder entry. Each enabled launch replaces the file, with up to 256 event groups. Set `InteractionSurfaceLog=0` (default) and restart to turn it off.
- **Physical movement (experimental).** Under `[VR]`, enable `PhysicalRotation=1` for one-to-one horizontal headset turning in normal gameplay, or `PhysicalWalking=1` to request horizontal walking beyond about 14 cm of lean. Both default to 1. Change either in Movement > Roomscale. Uses the same first-person setup as head-centered turning below. Walking yields to stick movement and sprint. The headset estimates body movement, so a long lean can count as walking. Use open, level space away from edges. The camera can still pass through walls. F9 recenters. `RoomscaleLog=1` records follow requests and measured motion.
- **Follow walking path** (on by default) in Movement > Roomscale. With Physical walking on, Jensen follows bends and matches longer strides. Short leans retain the usual 14.5 cm allowance. After about 42 cm of horizontal travel within 0.7 seconds Jensen can follow up to 2.1 m/s and settle closer under you. A deep lean can look like a step. Obstacles can still separate you from Jensen, especially near ledges. Turn this off and save to restore the previous behavior (`WalkPathFollow=0`). Stabilize walking remains independent.
- **Independent tracking (experimental)** in Movement. With `IndependentTracking=1`, the companion can start preparing the next view during image delivery when the game has already used the current one. The camera only takes a complete, ready update for both eyes and tracked hands. This may help with judder during physical movement. It cannot recover a missing game image. Save and resume to apply. Off by default. Set `IndependentTracking=0` to restore the original timing. Update the game DLL and companion together.
- **Frame timing** in DEV > Diagnostics (`FrameTimingLog=1`, off by default) records camera reads, stereo pairs and OpenXR timing in two process-specific `DeusExHRVR-frame-timing-*.csv` files. Up to 300,000 rows each. No screenshots. Use alongside Roomscale for walking tests and switch both off afterwards.
- **Automatic slowdown diagnostic** (`[VR] SlowFrameLog=1`, default off). Play normally. The game keeps a rolling timing history, a smoother comparison and up to two sustained slowdowns in one `DeusExHRVR-slow-*.bin` file under 4 MiB per process in the game folder. It records game and render thread CPU time and cycles, call durations including graphics uploads and desktop presentation, and delayed GPU scene and copy timestamps where supported. No pictures, positions or controller input. It needs neither Frame timing nor a hotkey. The measurements add some work and cannot identify every driver wait. Set `SlowFrameLog=0` after testing. The game checks the INI once per second during camera updates.
  When a fast recovery fills the recording, it ends the sample early to preserve the start of the slowdown. On every fourth offered frame it counts model selection, forwarded hand and body runs, state changes, indexed draws and completed updates of all seven engine constant buffers. The game reports the two eyes separately, with scope and other work in separate groups. It times a rotating sample of one in 17 model, state and DrawIndexed calls. Selection excludes forwarded model draws. Native state excludes the nested buffer loop. Calls that touch several buffers have one shared time. Byte counts use the supported game's fixed sizes and completed dirty flags, without reading graphics data back. GPU timestamps cover up to 24 tracked scene draws and the first single-eye draw of each eye. Results arrive later without waiting. An unsupported observer or incomplete timing sample is omitted from the corresponding totals.
  New recordings count unsuccessful player lookups with a valid stream and split small indexed draws (up to 300 indices) and larger ones by model, terrain and other identified engine paths. The report pairs a state setup with the corresponding draw and shows unpaired calls separately. Depth writes, known lighting shaders and equal-depth reads describe the game's intended state before overrides. They cannot prove two draws are interchangeable. These counters use the same `SlowFrameLog` switch.
- **Combined rendering diagnostic** (`[VR] RenderPrepLog=5`, default off). Play normally. This adds native lighting, ambient occlusion generation and bloom composition measurements to mode 4. It leaves the picture and shading rates unchanged. For each seven frame numbers, one uses additional GPU timers, one adds pixel and primitive counts and five use the usual mode 4 measurements. Results are checked later without waiting. Set `RenderPrepLog=0` to stop. For a matching record of image reuse, enable `FrameTimingLog=1` separately and turn it back to `0` afterward. Both switches apply live. They remain set across launches.
  Use `python -B tools/SlowFrameReport.py FILE.bin --pass-csv NEW.csv` after exit. Compare similar workloads within the same CPU sampling mode. The CSV includes complete pairs from selected windows, which can overlap. It excludes allocation frames and incomplete measurements. Missing or unidentified effects stay blank. Times span consecutive known state bindings and can include other work. Pixel counts are shader invocations, including repeated shading. Neither measurement predicts the speed of foveation.
- **Both eyes during ordinary play** (`[VR] RenderPrepLog=4`, default off). Play normally and exit as usual. Set `RenderPrepLog=0` to stop recording. Mode 4 includes the game loop and graphics resource timing below and uses the same bounded file. It leaves the first eight camera intervals after a break out of slow-window selection. After that a main draw of at least 12 ms can also trigger a recording. The rolling sample still runs during warmup. No images or object identities are saved. The optional observers install on first use and pass through when disabled.
  After exit run `python -B tools/SlowFrameReport.py FILE.bin --eye-csv NEW.csv`. Use each sequence once across overlapping samples. The paired report requires matching ordinary views, full observer coverage and a following camera. Each eye's first view has counts, elapsed time and render-thread cycles in groups of 128 state calls plus any remainder. The models and terrain groups each require at least 96 corresponding submissions, with models classified first. The rest are mixed. First, peak and last describe locations in these same groups. Do not add them again. Compare workload counts before comparing times. Matching counts do not prove identical content.
  One pair in four skips individual clocks while retaining group measurements. Other pairs rotate a one-in-32 selection of outer calls, including their nested work. Sample means and maxima are in microseconds, excluding timed children. They cover model and terrain setup, the interval from preparation to submission on matched material paths, submission, the mod and native state work, the seven-buffer update loop and immediate-context DrawIndexed. Blank sample times indicate no observation. These timings include probe cost and cannot assign all driver time or reconstruct a missed individual call. GPU results, when available, overlap CPU work.
- **Game loop and graphics resource diagnostic** (`[VR] RenderPrepLog=3`, default off). Play normally. The game keeps a timing file under 4 MB, including a rolling sample, up to two slow stretches and a lighter comparison when available. Ordinary play can trigger a recording on a single camera interval of 20–100 ms or a block of 24 averaging at least 12 ms with at least 18 at 11 ms or longer. Longer gaps reset the detector. Set `RenderPrepLog=0` to stop it. No image or shader contents are saved.
  After exit run `python -B tools/SlowFrameReport.py FILE.bin --loop-csv NEW.csv`. Compare rows with full coverage (8191) and count each sequence once across samples. When `split=1`, the `split_` columns divide the measured time from the end of scene creation through submission, the next tick, actors and physics to the camera hook. The separate `before_hook_ms` includes timing maintenance at camera entry. The two frame waits and job waits can overlap the measured stages. Do not add them to the split. Each eye's first scene has totals and maxima for pending resources and queue requests. The slowest call can include a matching pixel or vertex shader creation on a worker. A missing match is unknown. Timings include measurement overhead. Low thread cycles during a delay alone cannot distinguish scheduling from blocking.
- **Camera to scene diagnostic** (`[VR] RenderPrepLog=2`, default off). Play normally. The game keeps the same bounded slow file and a lighter comparison automatically. Set `RenderPrepLog=0` to stop it. Mode 2 replaces the detailed draw samples with elapsed time and game-thread cycles for effects, interface updates, cloth completion and processing, object cleanup, native scene preparation and frame assembly through the first tracked creation. Remaining work is listed separately. Menus and camera updates marked as scoped do not arm the diagnostic. Settings are checked during play. The optional timing hooks are installed on first use and pass through when off.
  Run `python -B tools/SlowFrameReport.py FILE.bin --scene-csv NEW.csv` after exit. The summary uses complete ordinary pairs with full coverage (2046). The CSV flags other or unpaired views, including extra scope replays. Join time includes work the calling thread performed itself and time inside native job waits, even waits that returned immediately. A helped job can enter another wait. Do not add nested columns. The file contains timing metadata only. It cannot measure every worker's CPU time. Timer overhead is included.
- **Early player check** (`[VR] EarlyModelFilter=1` by default). The game can skip the hand and body lookup for unrelated models. It still draws them normally. Possible matches, including previously hidden models, keep all existing checks. Set `EarlyModelFilter=0` to restore the full lookup. The setting applies during play.
- **Targeted rendering diagnostic** (`[VR] RenderPrepLog=1`, default off). Play normally, then set `RenderPrepLog=0` after the test. It uses the same bounded slow file and takes priority over `SlowFrameLog` if both are on. It checks settings once a second during camera updates. It retains up to two sustained slow stretches starting at a 12 ms average with at least 18 of 24 camera intervals at 11 ms or longer. Shorter stretches can appear in the rolling sample.
  Every fourth offered frame samples the first scene of each eye. Alternate samples time model submission and graphics buffer updates separately. Model timing follows one in 31 eligible calls through state setup and submission. Gaps between consecutive models from the same handler can include traversal, bone preparation, matrices and material selection. Buffer timing samples one in 17 calls per group, separating the first 256 transform-only calls, later ones, mixed calls and other calls by incoming flags. It preserves all draws and uses no image capture. Run `python -B tools/SlowFrameReport.py FILE.bin --prep-csv NEW.csv` for raw counts, sampled ticks, timer frequency and duration ranges. The report excludes scope and flagged capture pairs from its ordinary averages. Measurements include timer overhead and cannot isolate individual driver waits.
  Run `python -B tools/SlowFrameReport.py FILE.bin --draw-csv NEW.csv` for the summary and decoded per-group counts and timings. Frame totals appear once per frame. Comparison rows may overlap another bank. The summary excludes interface shots and non-stereo frames from the detailed comparisons. The original `--csv` option exports the raw rows. Both exports require new filenames. The reader also accepts older recordings without draw detail.
- **Walking recovery.** With `PhysicalWalking=1`, Jensen can catch up to your headset after you release the stick, stop sprinting or return to gameplay. After an obstruction he briefly pauses before retrying. This can move him while you stand still. Allow room around ledges. Set `WalkRecovery=0` under `[VR]` and restart to disable recovery independently.
- **Stabilize walking** in Movement > Roomscale reduces world sliding when Jensen continues moving briefly after a physical step. Requires Physical walking. Works with Follow walking path on or off. Save and resume to apply. On by default. Set `WalkStabilize=0` to turn it off. With `RoomscaleLog=1`, look for `continued=1` and the elapsed time in `continuationMs`.
- **Walking corrections (experimental).** With `PhysicalWalking=1`, `WalkSlideCredit=1` counts bounded diagonal slides that still make forward progress. `SnapPositionFollow=1` lets a snap turn start a short walk toward your headset when the horizontal gap exceeds about 14 cm. This can move Jensen even while you stand still. Test on level ground away from drops. The game handles collision, so a gap can remain. Stick movement or sprint interrupts the correction. Both switches default to 1. Set either to 0 to disable it and restart.
- **Roomscale alignment (experimental).** Under `[VR]` use `SnapRealign=1` to align Jensen to your facing on a snap, `AlignThirdPerson=1` to center horizontal position and facing once on ladder and native third-person takedown entry, and `DialogueContinuity=1` to retain the fixed conversation view through the shop. `BodyDirectionArrow=1` adds a diagnostic arrow below center during first-person gameplay. Up means Jensen faces where you look. The three alignment options default to 1. The arrow defaults to 0. Restart after INI edits. The body direction arrow in DEV > Diagnostics takes effect on Save. Use head-centered turning to keep the snap pivot at your head. Scripted camera motion can still turn the view.
- **Head-centered turning (experimental).** `HeadCenteredTurning=1` is the default under `[VR]`. With motion controls, NativeLookHeading, YawOnlyCamera and LevelRecenter enabled, normal first-person snap and smooth turns pivot around the headset. With physical follow off, physical movement still leaves Jensen in place. Repeatedly walking and turning can increase the offset from his body. F9 resets the offset. Set `HeadCenteredTurning=0` and restart to restore the original pivot. Logging is independent.
- **Roomscale diagnostics.** Use DEV > Diagnostics > Roomscale or set `RoomscaleLog=1` before starting the game. This records headset offset, game position, camera headings, mapped Interact presses and ladder queries in `DeusExHRVR-roomscale.log`. Near 80,000 samples the completed segment becomes `DeusExHRVR-roomscale.previous.log` and recording continues. With Forgiving Aim enabled this also requests ladder recording. Both streams use the same clock and contain local movement and input data.
- **Ladder diagnostics.** Use DEV > Diagnostics > Ladder interactions or set `LadderInteractionLog=1` before launch with Forgiving Aim enabled. `DeusExHRVR-ladder.log` records grip changes, mapped Interact, ladder checks, hand distances when available and climb transitions. Near 16,000 samples the completed segment becomes `DeusExHRVR-ladder.previous.log`. Disabling Roomscale leaves separately requested ladder recording running. Both preferences default off. A new launch starts fresh current files when enabled.
- **Left grip on ladders (experimental).** With right-handed controls, controller interaction aim, Forgiving Aim and left-hand interaction enabled, squeeze the left grip when the game offers a climb. Sprint and unassigned grips both use the game's ladder range with no extra hand distance or aiming test. Ordinary interactions take priority. A sprint already held stays active until release. Other custom actions and tap/hold bindings keep their behavior. Set `LeftGripLadder=0` under `[VR]` and restart to disable (default 1). Logging is optional.
- **Interaction from the visible hand** (`InteractionFromHand=1`, needs `ForgivingAim=1`). An empty hand points from the palm along the fingers, tilted `InteractionHandTiltDegrees` (15) toward the palm. A hand holding a gun points along the barrel. `0` restores the controller's aim direction.
- **Hand pointers** (`HandPointers=Off` by default; VR Settings > View & HUD > Hand pointers). A ring shows where each hand's interaction line lands: cyan for right, amber for left. `Off`, `Right`, `Left` or `Both`.
- **Controls tab** (VR Settings). Left-handed mode on or off, applied at once when saved; switching it on also moves fire to the left trigger if the triggers are the plain layout (and back when switched off). Swap sticks (`SwapSticks=1`, default `0`): move with the right stick, turn with the left; the stick clicks keep their own bindings. Hold delays: for each button, how long it must be held before it acts (0-1000 ms in 50 ms steps in the menu; `<Button>HoldMs` under `[Buttons]` accepts up to 5000); with a delay, a quick tap can be given its own action in Button Remapping. The DLL and companion must be from the same build.
- **Left-handed mode** (`LeftHanded=1`, default `0`). Mirrors right-handed play to the left: Jensen's own left hand holds at the left controller, posed as the mirror image of what his right hand would do, and his right hand rests at the right controller. Nothing is drawn reversed. The gun is held as the mirror image of the right-handed hold, and shots leave from where it appears; it is treated as symmetric, so its lettering still reads the right way. Immersive scopes engage when the left controller comes up to your eye, and cover aiming, grenade throws (`ThrowAim=Controller`) and the gun's interaction line follow the left hand too. Two-handed weapons work mirrored: the right hand takes the weapon with the right grip, which then does not send its own button, and the left grip keeps Interact and its own button (sprint by default). The wrist HUD changes wrists: ammo, consumable and the aug cross on the left (gun) wrist; health, energy, radar and Mark & Track on the right. Switching it on in VR Settings > Controls applies after saving and moves fire to the left trigger (if your triggers are the plain layout); in the settings file the same is `LeftTrigger=RT` and `RightTrigger=LT` under `[Buttons]`. The sticks are unchanged unless you turn on Swap sticks. While scoped the gun, shots and scope view stay mirrored (`LeftHandedScopeMirror=1`, default; `0` leaves them unmirrored while scoped). A carried object is thrown with the carrying hand's own trigger in either layout. If the right controller is not tracked, the hands are hidden rather than drawn on the wrong side. `LeftHandedLog=1` writes `DeusExHRVR-left-handed.log` (at most 400 lines; every 2 s, how many hand poses were mirrored and why any were not, scoped and unscoped); `0` (default) turns it off. Changes in the settings file need a restart.
- **Hand nudges**: `[VR] HandPush=1` (default) lets an empty hand push boxes, barrels, dumpsters and similar objects by moving into them, the way walking into them does, without a grip press. On by default; restart after changes. Each hand searches a small sphere (`HandPushCm`, default 8, range 3 to 20) set up like the game's own body search, which finds the physical objects the walk push moves; they are a different kind of object from the ones the pickup prompt works with. An object is pushed only while the hand moves toward it, horizontally along the hand's movement, at the hand's position (so a hand high on a barrel can tip it), through the game's own wake and force calls. Quick swipes count. By default it is never harder than the game's walk push (at most 1200, and at most 4 times the object's mass); `HandPushStrength` (default 1, range 0.25 to 4) scales that limit. With `HandPushShove=1` (the default; `0` turns it off), the moment a hand first touches an object it also takes the hand's sideways speed at once, through the same game call a carried throw uses: objects of mass 75 or less move about as fast as the hand, heavier ones proportionally less (a dumpster about a fifth). It never slows an object already moving faster. Each search covers the hand's whole path since the previous tracking sample, and a contact is judged where the hand met the object, so fast swipes do not pass through between samples; hand speeds above 8 m/s are detected but push no harder than 8 m/s. Heavy objects keep the game's augmentation check. It supports either empty hand, skips carrying and two-handed holds, and never moves the player or stops the visible hand. Fast swings, camera jumps, stale tracking and an unrecognised game build stop it. `HandPushLog=1` writes `DeusExHRVR-hand-push.log` (at most 6000 lines): which checks blocked pushing each second, what each hand touched and why a push was or wasn't made, and whether pushed objects moved. `BodyPushLog=1` writes `DeusExHRVR-body-push.log` (at most 4000 lines), an observation of the game's own walk push, including each walked-into object's speed frame by frame for 0.6 s after first contact; it never pushes. Both default to `0` (off). Disable with `HandPush=0` and restart. It does not work while a weapon is out.
- **Story character protection** is on by default. Megan Reed, David Sarif, Frank Pritchard, Athene Margoulis and Lyle Rogers ignore the mod's punches, weapon strikes, shoves and hand bumps. Other characters and normal game combat keep their existing rules. Set `ProtectStoryCharacters=0` in `[VR]` to restore the previous behavior. The mod reads it at launch and when saving VR settings. With hand interactions enabled, `HandPunchLog=1` records nearby protected characters and contact results in `DeusExHRVR-hand-punch.log`. Set it back to `0` after testing.
- **Hitting people** (experimental, off by default; VR Settings > Combat): a fast swing of an empty hand knocks a person out without the takedown animation (`[VR] HandPunch=1`), and a held weapon does the same (`WeaponHit=1`), killing enemies unless `WeaponHitLethal=0`. These send the game's own damage message, so its protections and resistances apply; walls block hits. `HandPunchCivilians=0` limits hits to enemies. `HandPunchSpeed` (4) is how fast your hand must move in metres per second, with or without a weapon (*Swing speed needed* in the menu, 2 to 14); raise it if hits happen by accident. `HandPunchReachCm` (35) is the distance to where the person stands; `HandPunchBody=1` also measures to their body, for seated people. A held weapon pushes loose objects (`WeaponPush=1`). `HandHitSound=1` (experimental, on by default; `0` turns it off) plays the game's own hand-impact sound where a hand or weapon hit lands; `HandHitSoundVolume` (1000) is its volume in percent of the game's level for that sound, 50 to 2000. `ObjectHitSound=1` (experimental, on by default; `0` turns it off): pushing a loose object with a hand or weapon makes that object's own impact sound, louder for a faster hand; `ObjectHitSoundStrength` (1000, 10 to 1000) scales it. Change these four sound settings in the INI and restart the game. `HitHaptics=1` (on by default; `0` turns it off) vibrates the controller of the hand, or of the hand holding the weapon, when a hit on a person lands; `ObjectHitHaptics=1` (on by default; `0` turns it off) gives a lighter pulse when a hand or weapon pushes a loose object, firmer for a faster hand, once per contact; `HitHapticsStrength` (100, 10 to 100) is their strength in percent. These are settings-file only (no menu entry yet) and need a restart. `SoundTraceLog=1` (diagnostic, off by default) writes `DeusExHRVR-sound-trace.log`, every sound the game starts. `HandPunchLog=1` writes `DeusExHRVR-hand-punch.log`. The menu applies its changes at once; restart after editing the file.
- **Recoverable knockdowns** (experimental, on by default; needs Hand hits or Weapon hits): `[VR] HandKnockdown=1` adds lighter bare-hand shoves that knock a person down; their routine is queued as soon as they start getting up, and the get-up is left to finish on its own so the routine starts straight after it (if it has not, it is asked for again up to four times), and rebuilt the way the game first set it up if it still does not. `HandKnockdownStayPut=1` (default) restarts the routine where they got up instead of letting the game move them back to its saved spot (that move came with the collapse); 0 allows the move. `HandKnockdownMidEnd=1` (default) ends the get-up once they stand steady, the game's ordinary way (not as a cancel), so the routine follows at once; 0 lets the get-up run to its end. `HandShoveWake=1` (default, experimental) replaces that with the game's own knockout and, 4 s later, the game's own wake-up (action "WakeUp", or "WakeUpRagdoll"), then their routine; no takedown energy is spent; 0 uses the knockdown and get-up above. `HandShovePause=1` (default, experimental) pauses the person's routine the game's own way just before that knockout, so it can resume after the wake-up instead of being wiped; 0 leaves it unpaused. `HandShoveRepeat=1` (default) keeps that routine when someone is knocked down again while still getting up, allows light shoves on them then, and lets go of a follow that has not updated for 30 s; 0 turns this off. `HandShoveIdle=1` (default) asks someone with nothing playing after the wake-up (no routine, or one that did not resume) to play "Idle"; 0 turns this off. A hard hit always reaches the game, even while the mod is following a shove. `HandKnockdownNoEnergy=1` (default 1) also knocks down on a hard hand/weapon hit that cannot afford takedown energy. It enables the native energy/XP accounting too. Only NPCs with a validated starting activity are attempted. Someone left behind while down (you move far away) may stay down. A police officer may not return to their routine after waking; in testing, one turned hostile instead, as after any attack. `HandKnockdown=0` disables it at next launch. See [behavior, limitations and diagnostics](https://github.com/BuckleBean/DeusExHRVR/blob/main/INTERACTION-CANDIDATE.md).
- **Physical takedown energy and XP** (experimental; on whenever `HandKnockdown=1`, which is the default): `[VR] HandHitTakedowns=1` adds native single-target energy costs and eligible takedown rewards to enabled hand/weapon hits. No energy means no takedown. XP waits for a confirmed outcome and does not duplicate ordinary XP already awarded. `HandHitTakedowns=0` restores the previous physical-hit behavior with no added energy/XP handling. Optional `HandTakedownLog=1` records accounting and native XP/energy calls; `0` disables that log. The separate `HandNpcBump=1` experiment requests native NPC contact reactions with an empty hand; `0` disables it. `HandHitTakedowns` and `HandNpcBump` default to `0` (takedown energy still applies while `HandKnockdown=1`) and need a restart. See [candidate details and verification](https://github.com/BuckleBean/DeusExHRVR/blob/main/INTERACTION-CANDIDATE.md).
- **Hand contact** (`HandContactInteract=1`, needs `InteractionAim=Controller`). Nearby usable items are prioritized whichever way the hand points, using `HandContactCm` (15) as the contact distance. Anything farther away uses forgiving aim. `HandContactExact=1` adds surface searches to help with long items; the distance also includes a small weight for the item's centre. The game's reach and hit checks still run, and a wall still blocks the line. Set `HandContactExact=0` for centre-distance contact only, or `HandContactInteract=0` to disable contact priority.
- **Your hand's item comes first** (`HandContactThroughItems=1`, needs `HandContactExact=1`). If another usable item, such as an open locker door, is in the way of the item under your hand, the game checks again without it. Walls still block; a closed door may not. `0` turns it off.
- **Interaction timing log** (`InteractionTimingLog=0`, off by default). `1` writes `DeusExHRVR-interaction-timing.log` with one summary a second, carry start and end, and when the carried-throw code runs.
- **Steadier hand selection.** When both hands touch the same item, the current hand keeps the prompt until the other hand is clearly closer or the first loses contact. Set `HandContactStableHand=0` under `[VR]` and restart to restore closest-hand selection on every update.
- **Touch after pointing.** If pointing at another item failed while the first still had the prompt, touching the new item gives the game up to two more chances to select it. The usual reach and obstruction checks still apply. Set `HandContactRetry=0` under `[VR]` and restart to disable these retries.
- **Interaction method** (VR Settings > Controls). **Head** selects using the headset. **Right Hand** selects using the right controller only. **Both Hands** (standard installation) lets either hand select objects with Forgiving Aim enabled. Save & Back applies the change during play. Controller methods use `InteractionAim=Controller` with `LeftHandInteract=0` for Right Hand or `1` for Both Hands. Head uses `InteractionAim=Headset`. Custom Mouse and LeftController settings show FROM CONFIG until you choose a method. Weapon hand, button assignments and hand pointer visibility are separate settings.
- **Either hand interacts** (`LeftHandInteract=1`). If your left hand has the prompt, left grip acts as Interact. Carrying with the left hand moves the throw to the left trigger (`LeftHandCarryThrow=1`).
- **Dropping a body or object** (`CarryGripDrop=1` by default). Release the pickup grip and squeeze the carrying hand's grip again to drop, even after the prompt disappears. This takes priority over that grip's gameplay binding while carrying. Other Interact buttons still work, including a right grip mapped to X during a left-hand carry. Requires Forgiving Aim to identify the carrying hand. Throw settings are independent. To restore the previous grip behavior, set `CarryGripDrop=0` under `[VR]` and save in VR Settings or relaunch the game.
- **Carried-object aim** (`CarriedThrowAim=1`). Boxes and carried bodies throw along the controller aim of the hand that grabbed them. Point that controller, then press its throw trigger; strength remains the game's own, not your swing speed. This needs motion controls and `ForgivingAim=1` to identify grab ownership. Missing tracking falls back to native camera aim. Set `CarriedThrowAim=0` and restart to restore native direction. Grenade aiming is separate.
- **Rigid-object attachment** (`CarriedAttachment=1`, the default; requires `CarriedItemAtHand=1` and forgiving aim). Captures the selected rigid object's original orientation and grip point before native pickup. A nearby physical contact on that exact body is preferred; otherwise the accepted selection hit is used. The object turns with the wrist around that point, with the picked point at the grip origin unless a fitted box grip is available. Attached placement supplies the same position and rotation before the game's obstruction check. Pulling uses the native handle with the attachment rotation. Unavailable capture retains existing holding. `CarriedOpaque=1` (default) suppresses the native carried-object fade in attachment mode; `0` preserves it. Other render overrides are unchanged, so full opaque depth behavior is not yet verified. Grip-to-drop, trigger-to-launch and ragdoll dragging retain their existing controls. Restart after changes. `CarriedAttachment=0` is the off switch. Optional existing `InteractionTimingLog=1` records capture/readiness; `0` disables logging.
- **Box grips** (`CarriedBoxGrip=1` by default). With rigid attachment, tracked model hands, grip closing and interaction curl enabled, the grabbing hand braces against a box or curls around a reachable edge. A close pickup on a verified box shape lets the surface rest against the palm. The fingers keep their pose when you release the pickup grip. Uncertain fits and other shapes keep the usual hold. Pickup, grip-to-drop, throwing and body dragging use the same controls. Set `CarriedBoxGrip=0` under `[VR]` and save in VR Settings or relaunch to restore the original hold. The existing optional `InteractionTimingLog=1` includes box fit details. Leave it at `0` for normal play.
- **Carried objects and body dragging at your hand** (`CarriedItemAtHand=1`). Rigid objects retain the picked surface point, with a `CarriedItemHandCm` (3) gap from the grabbing palm. Their rotation remains controlled by the game. If the surface cannot be captured, placement falls back to a fixed palm offset. Bodies use the grabbing hand as the native drag constraint's target, without the object gap. Tracking loss or an excessive displacement retains native positioning. `CarriedItemAtHand=0` disables both changes. Optional `InteractionTimingLog=1` records contact capture and up to six placement samples per carry phase per grab; `0` disables this log.
- **Fingers follow the grip** (`HandGripClose=1`) on both hands, whenever that hand is empty.
- **The immersive scope keeps your aim** (`ScopeKeepsAim=1`, default). With the hands on, the gun follows Jensen's hand animation; in the scope that animation is set aside, and the view used to fall back to the stored grip or `DeusExHRVR-weapons.ini` offset, which could point a few degrees away and tilt the world. Now the gun's hold just before the scope is kept through it, for the view and the shots. `0` restores the stored offsets. The scope picture also follows your head's roll (`ScopeLevelWithHead=1`, default; `0` keeps the gun's own roll), so tilting your head no longer tilts the world in the scope. `ScopeKeepsAimLog=1` writes `DeusExHRVR-scope-aim.log` (one line per scope entry, at most 200; `0`, the default, turns it off).
- **Two-handed weapons** (`TwoHandedWeapons=1`). With a weapon drawn, put your left hand on the gun and hold left grip. The hand takes the game's own pose on that weapon; let go to release. The PEPS and stun gun stay one-handed. While holding, the barrel swings around your right hand to follow your left (`TwoHandedAim=1`; `0` keeps the right hand aiming alone). On the pistol and revolver the left hand supports the gun and the right hand keeps aiming. In both cases the wrist HUD stays on the visible hands, and a steering hold carries through an immersive scope while you keep gripping. Sprinting cancels the two-handed hold and aim. The hand follows its controller during sprint and its entry/exit animations; release and press the grip again afterward to take the weapon.
  **On the default layout left grip is also sprint.** With your left hand near a drawn gun, squeezing grip holds the gun instead of sprinting; move your hand away to sprint, or remap sprint.
- **Crosshair** (VR Settings > View > Crosshair: Off, 1st person, 3rd person or Both; `Crosshair=ThirdPerson` by default).
- **Quickbar** (VR Settings > View & HUD > Quickbar). Auto-hide or always shown; the tilde key also changes it.
- **Brightness and contrast** (VR Settings > Image, or `Brightness` and `Contrast`, -50 to 50). Changes preview while the menu is open. They affect the game image and its HUD, not the VR menu.
- **Raise-to-eye follows the barrel** (`ScopeGestureBarrel=1`, default). Raising the gun to your eye tests where the gun's barrel points. With your second hand on the gun, the barrel is steered along your hands and the right controller itself can point well away, so the scope did not start. `ScopeGestureBarrel=0` tests the controller's own direction as before.
- **Scope gesture log** (`ScopeGestureLog=1`, default 0). Writes `DeusExHRVR-scope-gesture.log` while the gun is near your face: where the controller is relative to your head and which raise-to-eye limit it misses. For headsets where raising the gun to the eye never starts the scope.
- **Scope reticles stay with the crosshair off** (`KeepScopeReticle=1`, default). With Crosshair set to Off, the scope, crossbow scope, metering scope and rocket launcher reticles were hidden too; they now stay, as in the game with its own Show Reticle turned off. `KeepScopeReticle=0` hides them as before.
- **Human hands** (`ControllerHandsHuman=1` by default under `[VR]`). Before surgery, the mod uses Jensen's human hands when the game provides his pre-surgery player model. + Arms adds the original sleeves and upper chest. + Body includes the coat and legs. In both modes the wrist bends inside the cuff to help the sleeve keep its shape. Auto uses the original wrist ends before surgery. Stacked and Side by side follow the hands. Set `BodyViewHuman=0` to keep just the human hands before surgery while retaining your later body selection. Set `ControllerHandsHuman=0` to skip this model without affecting augmented hands.
- **Weapon wheel** (hold Right B by default). The wheel opens at your weapon hand, even at your side. It tilts halfway from upright toward your head at opening. Look toward your hand to see the ring and the game's instructions below it. Both stay put while you move. Head tracking stays live while gameplay pauses.
  - In **VR Settings → Controls → Weapon wheel**, turn **Hand-centered wheel** on or off and adjust **Wheel size** from 14 to 30 inches in 2-inch steps. Save and reopen the wheel. The ring and prompts resize together. Hand travel stays the same. The default diameter is 18 inches (`HandWheelSizeInches=18` under `[VR]`). An unsupported size uses the default.
  - Move your hand like the left stick. Four inches from the center gives full deflection. All items are available, including grenades and consumables. Check the highlight before releasing the button. Left stick click clears a consumable selection. Moving the physical stick or using that click takes over for the rest of this opening.
  - Gameplay still pauses. Both tracked hands stay free and the held weapon is hidden. To steady a weapon with both hands afterward, release and squeeze the support grip again.
  - Under `[VR]`, `HandWheel=0` keeps the usual wheel and stick controls with moving hands. `WheelHands=0` disables both the free hands and the hand-centered wheel. Both settings default to 1 and are checked each time the wheel opens.
  - `HandWheelNoBlur=1` (default) skips the game’s background blur for the hand-centered wheel. Set it to `0` under `[VR]` to restore the blur on the next opening. The original wheel, other menus and global depth of field settings are unchanged.
  - `HandWheelSceneSync=1` (default) keeps the camera, hands and wheel on the same tracking sample while the game builds both eye views. Set it to `0` under `[VR]` to restore the previous timing on the next opening.
- **Hands before Jensen has a weapon** (`ControllerHandsUnarmed=1`, default). In the "6 months later" return to Sarif Industries Jensen carries no weapon, and the hands used to stay at his sides with the wrist HUD on an invisible hand. They now follow the controllers there too. `ControllerHandsUnarmed=0` restores the old behaviour.
- **HUD size** (VR Settings > View & HUD > HUD size, or `HudSize`, 50-100 percent; default 100, the original size). Shrinks the HUD that stays in front of you (interaction prompts, objectives and messages, or the whole HUD with HUD set to DEFAULT) toward the middle of your view. The wrist pieces are not affected, and the scope, in-game menu and wheel stay full size.
- **Pocket secretaries in your hand** (`PocketSecretaryInHand=1` by default). Turn off Pocket secretaries under View & HUD > Reading for log-only reading. A newly collected pocket secretary can open as an e-book page in the hand that interacted with it. The game still collects the object and adds its log entry normally. The page shows the captured subject, sender, recipient and message. Right trigger turns forward, left trigger turns back, and B/Y closes. The default `PocketSecretaryYellow=1` gives real secretaries a warm dark backing, thin gold outline/title, and ivory body. Styling is confined to the owned page; ordinary e-books and shared textures are unchanged. Background identity, geometry, drawing bounds and layer order are checked, with restoration attempted on failure. Turn off Gold styling for original styling. The header uses muted gold; control artwork uses a direct per-instance gold tint with ivory labels. The tint preserves alpha/transparency but replaces the original RGB shading. The close-button icon retains its original artwork colors so its B glyph stays distinct from the icon background. From/To lines use amber (#CDA04A) while the message stays ivory. Only their captured character range is formatted; text, font, and layout are preserved. A native length mismatch or ambiguous character range leaves metadata ivory. Header, controls and metadata apply independently, with readback and restoration checks. The unnamed scrollbar track is located and checked against its expected depth and dimensions before tinting. Button actions are unchanged. No earlier e-book reading is required, and later secretaries can open after the preceding page closes. Access-code discoveries, reading scripts and read state run after the page is confirmed drawn. Ambiguous hand input or failed ownership checks leave the message available through the normal log. Requires `ReaderInHand=1`. This setting takes precedence over the synthetic experiment below. Optional diagnostics use `PocketSecretaryBoundaryLog=1` (default `0`, restart) to write `DeusExHRVR-pocket-secretary-boundary.log`; the loot trace records opening, transfer, journal, cleanup and page eligibility without message text. Set `PocketSecretaryBoundaryLog=0` and restart to stop recording. Logging off or an unwritable log does not disable the feature or its safety checks. Set `PocketSecretaryInHand=0` and restart to disable pickup hooks. The preparation bounds pending messages to eight and page callback storage to 256 per launch. A world change during an active page can quarantine its ownership and require a restart for further hand pages; normal log reading remains available. Reader artwork remains retained until exit; the extra message-database reference is released after the page and read-effect script finish. If the native ready callback arrives before its loader is published, a proven pickup completes through the normal native flush after publication, once only.
- **Pocket secretaries from loot** (`PocketSecretaryLootInHand=1`, default). With `PocketSecretaryInHand=1`, confirmed secretary transfers through the loot interface wait until that interface and its input ownership are released, then use the same gold reader and controls. The hand is captured when the loot interface opens, using ordinary readers' hand selection, and stays fixed while navigating loot. Normal looting is unchanged. Zero/failed transfers, missing journal entries, cancelled sessions and reloads cannot display an old message. Multiple messages use the existing bounded queue and open sequentially. Unsupported transfer shortcuts leave the message in the normal log. Turn off From loot under Reading to disable this extension while keeping direct world-pickup reading.
- **Independent secretary-page experiment** (`PocketSecretaryIndependentExperiment=0`, default; restart required). With `1` and `PocketSecretaryInHand=0`, the first ordinary e-book reading arms one synthetic message per launch. After that book closes and its cleanup completes, the experiment waits for a completed drawing pass and exclusive controller input before opening its own page in the same hand. It uses test text only; it does not collect a secretary or change journal/read flags. Right trigger or D-pad right turns forward, left trigger or D-pad left turns back, and either upper VR face button closes; physical gamepads use B to close. Held buttons are suppressed until released. Pending page work can wait up to 8 ms per frame for the validated drawing-completion event; idle reading adds no blocking wait. A timeout defers the work. With `PocketSecretaryBoundaryLog=1`, startup, boundary samples and bounded lifecycle outcomes go to `DeusExHRVR-pocket-secretary-boundary.log`; default `0` leaves existing logs untouched. Missing prerequisites refuse the attempt without retrying. `PocketSecretaryYellow=1` optionally recolors this page’s title/body to gold; `0` keeps the original colors. The synthetic page, trigger controls, closing and responsiveness were accepted in a headset test on December 10. With both page modes off, no extra page hooks or boundary log are installed; the separate lifecycle probe retains its own setting.
- **E-book lifecycle diagnostic** (`PocketSecretaryProbe=0`, default). With `1`, records ordinary e-book construction, controller attachment, callbacks, input registration/release, updates and deletion in `DeusExHRVR-pocket-secretary-probe.log`. Observation only: it does not open a secretary page or capture secretary pickups. Logging is bounded to 1,200 events per launch, with smaller per-page limits. Set `0` and restart to install no probe hooks and write no probe log.
- **Readables in your hand** (`ReaderInHand=1`, default). E-books and newspapers show their page in the hand you pressed interact with, held by its lower corner (lower-left in the left hand, lower-right in the right), with that corner at the tip of the hand model's thumb, instead of in front of you. Hold the controller as usual, pointing forward, and the page stands upright facing you; it is fixed to your hand, so pointing down tilts it back and rolling your wrist rolls it. Only the reader goes to your hand; prompts or messages the game shows at the same time stay in front of you (`ReaderOnly=1`; `0` moves everything to the hand, and so does the mod if it cannot single the reader out). `ReaderPage=0` goes back to the whole screen held up in the fist like a sign (`ReaderInHandCm` sets its width, 20-150, default 60). Page widths: `ReaderNewsWidthCm` (20-150, default 42) and `ReaderDeviceWidthCm` (default 30). The newspaper does not scroll in your hand; the whole article is on the page (`ReaderNoScroll=1`; `0` scrolls as in the game). It appears already settled: the newspaper's animations finish at once instead of growing it into place, and its fades are instant too (`ReaderNoIntro=1`; `0` lets them play). A button still held as you put a readable down is ignored until you let go, so the press that closes it does not also holster or draw your weapon (`ReaderCloseWaitsForRelease=1`; `0` as before). That hand pinches the page's corner between thumb and index finger while you read, the other fingers closed (`ReaderPinch=1`; `0` closes it into a fist with the corner at the thumb's tip; `ReaderFist=0` leaves the fingers as they are). The button prompts sit just below the page on the side away from that hand, for the e-book as for the newspaper, and the newspaper's Scroll prompt is hidden (`ReaderControlsOnBorder=1`; `0` leaves them where the game puts them). `ReaderPinchOverlapMm` (default `20`; `0` = off, up to `60`) slides the pinched page that many mm toward the hand to adjust how much of the corner you hold. While it is on your gun hand the gun is hidden and that hand holds the page as an empty hand would (`ReaderHidesGun=1`; `0` keeps the gun drawn and the hand in its grip), and the mod's crosshair is hidden too (`ReaderHidesCrosshair=1`; `0` keeps it). The wrist pieces stay on the wrists. Without a tracked hand it shows in front of you as before. `ReaderLog=1` writes a diagnostic log, `DeusExHRVR-reader.log` (default 0). `ReaderInHand=0` turns it all off.
- **Hand depth while reading.** Your hand can cover the text when it passes in front of the page. Fingers behind the page stay hidden. The game needs a tracked grip and matching depth information for that eye. If either is missing, the previous drawing order remains in use. In `[VR]`, `ReaderNewsDepth=1` controls newspapers and `ReaderDeviceDepth=1` controls e-books and pocket secretaries. Set either to `0` to restore the overlay on that type of reader. Both switches and `ReaderPinchOverlapMm` take effect the next time you open a page. Existing overlap settings are respected.
- **Ceiling guard** (`CeilingGuard=1`). While crouched, the view eases down to stay below low ceilings such as vents. `CeilingGuardCm` is the gap (20) and `CeilingGuardLookAhead=0` stops it checking just ahead of you.

**Known limitations:** your hand is not stopped by walls or doors, so you can sometimes reach through them and pick up what is behind. Carried boxes and other objects can still feel finicky, and because the game checks for obstacles at its original carry spot, they may pass through walls. Smoke and fog can tilt with your head. Interaction through glass, losing controller tracking during interaction, and frame rate in very crowded rooms have not been specifically tested.

**Experimental, off by default:** `FirstPersonTakedowns=1` keeps your view at Jensen's eyes during a takedown, turning with his body and showing only his arms. The game's animation still runs, so kills, knockouts, XP and energy work as normal. It can cause motion sickness, the view can clip through characters, and hands can be missing. Feedback is welcome.

### Experimental first-person body

In **VR Settings > View & HUD > First-person body**, select a row value, save and resume. The setting applies during ordinary first-person play with both tracked model hands. The game keeps control in third-person views.

| Choice | VR section of DeusExHRVR.ini | What you see |
| --- | --- | --- |
| Hands only | `BodyView=0` | Default. Turns off the experiment. |
| + Arms | `BodyView=1` | Shows both arms, shoulders and the connecting upper chest. Uses the same posture as + Body, with extra elbow guidance for hands hanging at your sides. |
| + Body | `BodyView=2` | Adds arms, clothing, torso and legs. Steps are estimated from movement. |

For the hand HUD, go to **VR Settings → View & HUD**, set **HUD placement** to **HANDS**, then choose **Wrist layout** and **Save & Back**. You can change the layout independently of **First-person body**.

| Wrist layout | Where to look | `[VR]` setting |
| --- | --- | --- |
| Auto | Hands only uses the original wrist ends for ammo, the selected item and radar. + Arms and + Body use Stacked. | `HandHudLayout=0` |
| Stacked | Turn your support hand palm up. The minimap sits above Mark & Track, opposite health and energy. | `HandHudLayout=1` |
| Side by side | Turn your support wrist to see a larger map beside Mark & Track. | `HandHudLayout=2` |

Stacked and Side by side follow you across all three body modes. Both put ammo above the selected item just below the base of your gun hand’s thumb. Augmentation shortcuts stay on the back of that hand. Left-handed mode swaps the displays. The coat can cover part of the band at steep aiming angles.

If the mod has no matching arm pose, Stacked and Side by side follow the hand itself. Auto falls back to the original wrist ends. The legacy override `HandHudWristBand=0` still forces wrist ends in all modes until you save a layout. To force wrist ends manually, use `HandHudLayout=3`. The old `HandHudSleeves` setting has no effect.

Both augmented outfits and the pre-surgery coat are supported. The mod estimates torso direction from the headset and both hands so you can look around while standing still. Stick turns rotate the body with you. Standing height uses Jensen's leg lengths, the game floor and the in-game eye position. Your physical height and shoulder positions are not measured. When you turn your palm, the forearm turns with it. The mod estimates where the elbow should go from the direction of your hand and the amount of wrist bend and sideways tilt. Ordinary bends take place just below the palm. The ridged section stays aligned with the forearm. The join follows the outlines of the palm and metal band. Both sides move over a recessed joint. At the end of its turning range, the palm can keep turning with the controller. The elbow helps with larger bends and can tuck in as you turn your hand outward. The shoulder follows long reaches. When both hands hold a weapon, the upper chest follows sideways reaches and the elbows bend down and out. Pulling the weapon closer lets the arms fold. This affects the visible arms and chest and leaves your aim unchanged. The coat sleeves sit farther back and retract as the wrist bends. Deep bends can still look mechanical, especially with the forearm exposed.

Requires `ControllerHands=1`, `ControllerHandsLeft=1`, `ControllerHandsMode=15` and `ControllerHandsModelAlignment=1`. Tracking loss, an unsupported model or an unreachable pose can temporarily remove the added geometry. Check for clipping, skating feet and frame rate changes. If needed, select Hands only or set `BodyView=0` with the game closed. The separate `FullBodyLog` diagnostic is optional. Before surgery, look for `layout=0008000f`, the human result lines (including material masks), and body groups for each eye. Mechanical wrist measurements do not apply to the original sleeves.

## Restore the original game

Close the game and run `uninstall.ps1` with the same game path:

```powershell
powershell -ExecutionPolicy Bypass -File .\uninstall.ps1 -GameDirectory "E:\SteamLibrary\steamapps\common\Deus Ex Human Revolution Director's Cut"
```

Close the VR companion too. The uninstaller stops without making changes if it is still running. It restores the original files and graphics settings and leaves `DeusExHRVR.ini`, any `DeusExHRVR*.cal` calibration files, the menu arrow `DeusExHRVR-menu.cursor`, logs, captures and `DeusExHRVR-backup` in the game folder. Upgrading or removing an older installation can also leave `DeusExHRVR-previous-<id>` with copies of the files it replaced. Reinstalling can keep earlier backups in `DeusExHRVR-backup-restored-<id>` or `DeusExHRVR-backup-incomplete-<id>`. Check these folders for files you want to keep before deleting them.

## How it works

The 32-bit game renders a double-height native texture: two complete headset-sized eyes stacked vertically. A D3D11 keyed mutex transfers the entire GPU pair to a 64-bit OpenXR companion on the same graphics adapter, which copies it into a two-slice OpenXR swapchain.

Tracking is attached to the engine scene and carried with the completed native pair. Projection submission requires both eyes to use the same recorded tracking sample. The companion signals the game after `xrWaitFrame`; bounded waits pace the producer and drop a whole pair on timeout. Live transport uses GPU copies; CPU readback is limited to F8 diagnostics. The original render pose remains attached to the image; further prediction and latency optimization remains future work.

## Build from source

Source checkout only: `tools/menu_install.py` is the retired installer from the December 2026 menu tests. It is kept so those installs can still be rolled back (`--game GAME_DIRECTORY --state INSTALLED_JSON --rollback`); `python tools/test_menu_install.py` runs its tests.

Requires Visual Studio 2022 C++ tools, a Windows SDK, CMake 3.24+, and Git. CMake fetches pinned OpenXR and MinHook sources. Use separate developer shells and build directories.

In an **x86** Visual Studio developer shell:

```powershell
cmake -S . -B build-x86 -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build-x86 --target atidxx32 d3d11_proxy atiadlxy DeusExHRVRCameraMathProbe
```

In an **x64** Visual Studio developer shell:

```powershell
cmake -S . -B build-x64 -G "NMake Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build-x64 --target DeusExHRVRHost DeusExHRVRProbe
```

Stage `d3d11.dll`, `atidxx32.dll`, and `atiadlxy.dll` from `build-x86/bin` into `dist`. Stage the x64 host from `build-x64/bin` into `dist/DeusExHRVR`. The installer requires this layout.

Offline builds can set `FETCHCONTENT_SOURCE_DIR_OPENXR` and `FETCHCONTENT_SOURCE_DIR_MINHOOK` to matching dependency checkouts; exact revisions are in CMakeLists.txt.

Validation tools:

- `DeusExHRVRCameraMathProbe`: camera-cache lifetime, tracking mailbox contention, pose conversion, inverse matrices, asymmetric eye frusta, and binocular HUD alignment. Pass a camera-history CSV path to replay scene creation/drawing through the cache.
- `DeusExHRVRProbe`: D3D11 pair bounds and GPU eye-array copies. Optional `--xr` renders red/green diagnostics; use x64 with the tested runtime.
- `DeusExHRVRTransportProbe`: optional x86 target exercising the complete GPU transport. Place the x64 companion in its `DeusExHRVR` subfolder.

Component probes do not replace headset gameplay testing. Logs and F8 images are written to the game folder. Review them before sharing; they are excluded from this repository and release packages.

## Credits and license

The stereo and adapter proxies derive from [effcol/wiz3D](https://github.com/effcol/wiz3D). Thanks also to the [cdcEngineDXHR](https://github.com/rrika/cdcEngineDXHR) reverse-engineering reference, Khronos OpenXR, and MinHook.

Distributed under LGPL 2.1. See [LICENSE](LICENSE), [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md), and `licenses/`. No game executable or game content is included.

### Optional development diagnostics

Normal play does not collect the retired walking-response diagnostics or run the
hand-settings polling worker. Hand settings in the INI are read at startup;
changes through the VR settings menu still apply live.

For a specific investigation, set the relevant `[VR]` key before launch.
`InteractionDiagnosticLog=1` for targeting probes, `HandDiagnosticLog=1` for hand
mesh/draw/muzzle observations and wheel frame counts, `RuntimeDiagnosticLog=1` for periodic runtime and
controller status, or `HandConfigLiveReload=1` to poll hand INI settings while
running. Each defaults to 0. `HandWeaponMotionLog` remains separately opt-in.
`MovementResponseLog` is retired and has no effect. Rendering, hand validation,
calibration, startup/error messages and explicitly requested captures remain.

**Feature failures** is on by default. To stop these records, set
`FeatureFailureLog=0` under `[VR]` or turn off **Feature failures** in
**VR Settings > DEV** and save. It sits below **Runtime / controllers**.
Both switches apply on Save. They work independently.

- `DeusExHRVR-failures.log` records the first reason pickup capture stops, a pocket
  secretary gets blocked, or a third failed interaction search disables contact
  targeting. An empty search is normal. If you enable this setting after a page
  was blocked, the next confirmed pickup that cannot open can report the cause.
  If pushing stops until restart, the log identifies the hand or weapon point
  involved and whether the search, cleanup or both failed. For carried objects,
  it records the first contact search fault and the first cleanup fault per
  launch while logging is on. A cleanup fault means the temporary collision
  shape may not have been returned to the game.
  The log also records the first failure to share a picture and when the game
  next delivers a pair of frames. That line alone cannot confirm what the headset
  displayed.
- `DeusExHRVR-host-exit.log` records a graphics error that ends the companion's
  transfer loop. It includes both process IDs, the texture generation, the failed
  step and any error code. The companion reads the saved switch at the failure,
  even before VR starts. A normal exit or a wait for a new frame adds no line.

**Runtime / controllers** (`RuntimeDiagnosticLog=0` by default) adds individual
failed searches, world resets while pickup capture remains disabled, and counts
of refused pages to the game log. A reset can explain an earlier shutdown even
if you enabled detailed logging later. Refusals are counted individually through
64 and then at each doubling. A full pickup queue can prevent later attempts
from reaching this check. Set both switches to `0` to stop both kinds of records.

Each file starts fresh before a new entry would take it past 256 KiB. The game
writes in the background, up to 256 events per launch. Neither file includes
message text. Recording a failure does not restore a disabled feature.

**Hand poses / rendering** in the developer settings also controls `HandDiagnosticLog` on Save.
While enabled, the companion summarizes frames before and during each weapon wheel hold in
`DeusExHRVR.log` on close. Counts cover reused images, gaps in game frame numbers, incomplete
stereo views, tracking and OpenXR submissions. The wheel close entry in `DeusExHRVR-camera.log`
counts game frames sampled with scene sync, mixed poses and missing eyes. This takes no pictures. Set `HandDiagnosticLog=0`
to disable these counts along with the hand diagnostics.

**Scope style** (VR Settings > View & HUD > Camera & scope > Scope: OFF, FULL VIEW or LENS;
`ScopeStyle=Lens` by default, or `FullView`; raise-to-eye scope on by default (`ImmersiveScope=1`),
which the same row switches). LENS is the lens scope below; FULL VIEW is the
immersive scope that fills the headset. The same page has **Lens steadying** (0-400%, steps of 25,
`ScopeLensSteadyStrength`) and **Lens shadow** (0-100, steps of 10, `ScopeLensShadow`), both
described below; they apply when saved. With `ScopeLens=0` the lens is not available and the
row offers OFF and FULL VIEW only.

**Scope through tracking dropouts** (`ScopeTrackingGrace`, milliseconds, 0-1000, default 250;
`0` = as before; in use with no problem reported, a dropout not deliberately tested). If the gun controller's tracking drops for a moment while
the lens or the full-view scope is up, the scope stays as it was, using the gun's last tracked
position, for up to that long. Before, the lens vanished at once and needed the gun held at the
eye again to come back, and the full-view scope switched to the flat picture. A longer loss still
falls back as before; opening a menu or changing weapon ends it at once. With `ScopeLensLog=1`
each change of scope state is noted in `DeusExHRVR-camera.log` ("scope state ...", at most 200
lines a launch).

**Mod crosshair hidden while the lens is up** (`ScopeLensHideCrosshair=1`, default 1; `0` = as
before; accepted in the headset). While the lens scope is shown, the mod's own crosshair is hidden so
it does not sit beside the scope's crosshair. The mod's crosshair marks where the gun points before
lens steadying, while the lens and the shots follow the steadied aim, so the two did not line up.
The scope's own crosshair inside the lens is the accurate one. The full-view scope is unchanged.

**Menu pointer moves the cursor, not the mouse** (`MenuPointerCursor=1`, default 1; `0` = as before;
part of the accepted menu pointer; `MenuPointerDeadZone`, percent of the screen, 0-20, default 2). The game reads
the mouse only as raw movement and adds every report as a move, so the pointer's mouse positions
turned the player after a menu and kept the game in mouse mode, which locked out the controller
buttons while the pointer was on the screen. The pointer now places the Windows cursor directly,
which the game does not see as movement. The game is switched to the mouse only when the pointer
moves past the dead zone (one tiny back-and-forth move that adds up to nothing) or clicks. Pressing a
controller button or pushing a stick hands the menu back to the buttons until the pointer moves past
the dead zone again.

**One press per menu action.** While you hold Xbox A or B, moving your pointing
hand won't switch the game to mouse mode and repeat the selection or Back action.
Release the button and move the pointer to resume. Trigger clicks still work.
This applies to the default menu cursor, including shops, inventory and pause
menus. Set `MenuPointerProtectAB=0` under `[VR]` and restart to disable it.

**Leaving a menu.** When a conversation opens a shop, release the button you used
to skip dialogue before using it to select Buy or Sell. Other buttons still work
immediately. A held Back button, pointer trigger or vertical scroll stays with the
menu until you release it or move the stick out of that scroll direction.
Set `MenuWaitForRelease=0` under `[VR]` and restart to disable these protections.

**Headset controls:** open **VR Settings > View & HUD > Pointers & menus**. This page groups the existing Hand pointers setting with **Menu pointer** and **Right stick scrolls**. Each new switch covers both the in-game menu and computers/keypads/hacking; Save & Back applies it immediately and saves both existing INI keys. Discard Changes restores the draft. Turning Menu pointer off leaves VR Settings, title, pause and game-over pointing available. If the paired INI keys differ, the row shows **Custom** and preserves that configuration until you choose On or Off. The panel controls and the pointer and scrolling features were accepted in the headset on December 7. DLL and companion must be updated together (transport 41).

**Live view in the tabbed menu** (`[VR] GameMenuLiveView=1`, default). In first person,
opening Inventory, Augmentations, Objectives, Map or Media Log pauses the action. The panel
stays where it opened while you turn or lean. The pointer aims at that same panel. Tracked
hands can move while your weapon is hidden. Your Hands only, + Arms or + Body choice still
applies. The weapon wheel, readers, title and pause screens keep their own behavior.

Set `GameMenuNoBlur=0` to keep the game's blur with live view. Set `GameMenuLiveView=0`
to restore the frozen view and original blur. Both settings default to 1 and are read
each time the menu opens. With `HandDiagnosticLog=1`, the GameMenu close line records
live views, stereo mismatches, missing eyes, hand poses, hidden weapon draws and skipped blur.

**In-game menu border** (`[VR] GameMenuHideBorder=1`, default). Hides the oversized black frame
outside the tabbed Objectives, Inventory, Augmentations, Map and Media Log panel when the game
draws the recognized frame. This leaves the panel backgrounds and controls intact.
Set `GameMenuHideBorder=0` to restore the frame. The setting is read each time
you open the menu. With `HandDiagnosticLog=1`, the GameMenu close line in `DeusExHRVR-camera.log`
reports the setting and the number of suppressed draws per eye. No picture capture is needed.

**Pointer on the in-game menu** (`GameMenuPointer=1`, default 1; `0` = off).
The right controller's pointer also works on the inventory, map and objectives screens, which are
drawn in 3D: aim at the screen to move the game's cursor and pull the right trigger to click. The
trigger is kept from the game while this menu is open. Controller buttons and sticks work as on the
other menus (see `MenuPointerCursor`). Not on readable notes or the weapon wheel. Scrolling with the
trigger is not supported.

**Right stick scrolls the in-game menu** (`StickScroll=1`, default 1; `0` = off).
On the inventory, map and objectives screens, pushing the right stick up or down sends mouse-wheel
steps: up scrolls up (and zooms the map in), down scrolls down. Holding it repeats, faster when
pushed all the way. That up/down push is not passed to the game as a stick movement.
`StickScrollTerminal=1` (default 1; `0` = as before; requires `StickScroll=1`) does the same on computers,
keypads and hacking, and there the right stick no longer moves the view at all (the mod cannot tell
those three screens apart).

**Live view at devices** (`[VR] DeviceLiveView=1`, default). When you use a keypad or
computer from first person, you can look around the room and move your hands.
The game still handles code entry, passwords and hacking timers. The trigger, buttons,
email scrolling and hacking zoom keep their existing controls. Shops use a
separate panel during trading. Dialogue keeps its usual view.

**Tracked hands at devices** (`[VR] DeviceHands=1`, default). Matching
player views share one tracked pose per frame, including the arms and body
when enabled. If one grip pose is unavailable, you can still use the other
hand on the screen. Arms and body resume when both grips are available.
The mod can retry at scene close if the model was unavailable earlier.
Set `DeviceHands=0` to rely on the game's normal player draw on the next interaction.

**Selective device draws** (`[VR] DeviceSelectiveHands=1`, default). After a
successful player request or its retry, skip later automatic copies of that
same tracked player. Earlier copies and genuine game requests remain eligible.
If the game skips its player request, the usual fallback remains available.
Set `DeviceSelectiveHands=0` for the previous per-view behavior on the next
interaction. Requires `DeviceHands=1`. Screen placement and controls stay the same.

**Keypads and dedicated terminals** (`[VR] DeviceKeypadSurface=1`, default).
The digits and terminal controls stay on the device as you turn or lean.
Aim the right controller at a key and pull RT, or use the existing controller
controls. The saved code appears beside the keys. Hacking uses its own board.
Set `DeviceKeypadSurface=0` to return to the previous floating keypad and
pointer on the next visit. Requires DeviceSurface and DeviceLiveView.

**Keypad touch prototype** (`[VR] DeviceKeypadTouch=1`, default). Open a wall
keypad as usual. Bring either controller close, point Jensen's index finger
at a key to highlight it and tap the glass. For repeated digits, lift to
about 5/16 inch from the glass and tap the same key again. No grip or trigger
press is needed. The pointer hides as the finger starts pointing at 7 inches. While
touching, the trigger cannot click a different key. The usual controller
buttons and stick still work. Once both hands are about 8 inches clear, the
pointer returns. Press RT again to click. The game handles the code,
Backspace and Close.

You can also tap **Hack** on the panel beside the keypad. Hover with either
index finger, then press straight in. Lift before moving between the keys
and Hack. The game decides whether hacking is available. Use the usual
controls or touch reachable points on the hacking board. Set `DeviceKeypadHackTouch=0` to disable
only this button on the next device visit. Default 1, requires DeviceFlatCode.

Set `DeviceKeypadTouch=0` to turn touch off or `DeviceKeypadHaptics=0` to
disable just the brief tap vibration. Both apply on the next device visit.
Uses the controller-driven hands and the normal terminal cursor. Requires
DeviceKeypadSurface, DeviceHands, ControllerHandsInteractCurl, HandGripClose,
TerminalPointer and MenuPointerCursor. Reach depends on your position.

**Fingertip input on devices** (prototype). Bring either index finger near
the visible control, then tap straight in. Lift to about 5/16 inch from the surface
between taps, whether you tap the same control or move to another one.
The finger starts straightening and the cursor hides at 7 inches. The finger
is fully extended at 5 inches. Pull both hands about 8 inches clear to resume
pointing. Use the pointer for distant targets and held clicks.
Stick navigation, scrolling and trigger zoom stay available. The game
still controls which actions are available. The tabbed menu is unchanged.

**Email.** Touch a row to open it and feel a single vibration on contact.
Keep your finger down and slide up or down to scroll the inbox. To scroll
the message, touch its text and slide. Scrolling starts with a steady
vertical slide of about ¾ inch. Each additional ½ inch scrolls one step.
The swipe stays in the area where it began. Lift to finish without another
click or scroll step.
On a computer, shallow presses visually stop at the glass without changing
the lift needed for the next tap.

**Hacking.** Touch open space on the grid, slide your finger while keeping
contact and lift to let go. This moves the game's canvas inside the board.
A short stationary press and release still selects a node or action.

**Shops.** From a conversation held at player height, trading opens a
32-inch-wide panel centered 19 inches ahead and 10 inches below eye level.
Set **Shop distance** in **VR Settings > View & HUD > Pointers & Menus**
to 14–30 inches in one-inch steps (`DeviceShopDistanceInches`). Save and
reopen the shop to use the new distance. The previous position was 17 inches.

A tap still acts immediately. To scroll, keep either fingertip on the list
or item details and slide up or down about 3/4 inch. Each additional 1/2 inch
sends another wheel step. On the item list, swipe left about an inch for
the next category or right for the previous one. Lift before changing
categories again. Once scrolling begins, the gesture stays on that axis.
Start on the content you want to scroll
because touching a Buy or Sell button still presses it. **Shop touch scrolling**
on the same settings page switches off just these swipes for the next visit.

It stays in place when you turn or lean. Use the same hands, pointer and
buttons as at a computer. The existing body setting still applies. The
game handles purchases and confirmations. Set `DeviceShopTouch=0` for the
original shop view. F9 recenters trading without leaving the conversation.
The panel and touch pause if either eye lacks the hand depth needed to draw
it safely. After 1.5 seconds without a protected picture the original shop
view takes over for the visit. The in-world view needs `FixedDialogueCamera`,
`DeviceLiveView` and `DeviceSurface`.

Each option below defaults to 1 in `[VR]`. Set it to 0 before the next
device visit to turn off just that part.

| Setting | Applies to |
| --- | --- |
| `DeviceBoardTouch` | Hacking boards, including boards opened from a panel |
| `DeviceComputerTouch` | Computer login, desktop, email and security screens |
| `DevicePanelTouch` | Alarm panels and dedicated laser terminals |
| `DeviceMailScroll` | Inbox and message swipes with computer touch |
| `DeviceComputerGlass` | Visual hand stop on computer screens with computer touch |
| `DeviceBoardDrag` | Dragging the hacking grid with board touch |
| `DeviceShopTouch` | In-world trading with the same hand controls as computers |
| `DeviceShopScroll` | Vertical scrolling and category swipes in shops |
| `DeviceShopCategorySwipe` | Sideways category changes when shop scrolling is on |
| `DeviceTouchHaptics` | Tap vibration on devices and shops, separate from keypads |
| `DeviceShortLift` | Shorter lift between taps on all devices, including keypads and Hack buttons. Set to 0 for the original 5/8 inch lift. |
| `DeviceEarlyPoint` | Earlier pointing and cursor handoff on all touch-enabled devices. Set to 0 for the previous distances. |

These use DeviceLiveView, DeviceSurface, DeviceHands, ControllerHandsInteractCurl,
HandGripClose, TerminalPointer and MenuPointerCursor. Alarm panels require
DeviceAlarmSurface. Dedicated terminals require DeviceKeypadSurface. The
separate Hack button beside a dedicated terminal requires DeviceFlatCode.
The keypad touch switches remain independent.

**Alarm panels** (`[VR] DeviceAlarmSurface=1`, default). Active and inactive
panels stay on the wall. Aim the right controller and press RT or use the
usual controller buttons. The game decides when you can reset, disable or
hack the alarm. While hacking, the board takes over pointing and zoom.
Set `DeviceAlarmSurface=0` to restore the previous alarm view on the next
visit. Requires DeviceSurface and DeviceLiveView.

**Computer screens and hacking** (`[VR] DeviceSurface=1`, default). Recognized computer
pages draw directly on the monitor. The hacking board stays where the game places
it in the room. The cursor and extra interface layers follow the active surface
when its position is known. Aim the right controller at the screen and pull RT
to click. To zoom out on the hacking map, point off the board or navigate with
the left stick, then hold RT. Release RT to zoom back in. Move the pointer
deliberately over the board to resume clicking. A held press keeps its original
action even if your hand crosses the edge.

**Hacking board depth** (`[VR] DeviceBoardDepth=1`, default). When a tracked
hand or body has written depth for the same eye and frame, the board tests
against that surface so a nearer hand can cover the map. Mask draws, the
desktop, other menus and input stay unchanged. Set `DeviceBoardDepth=0` for
the original board drawing order at the next interaction. Requires `DeviceSurface=1`.

**Device panel depth** (`[VR] DevicePanelDepth=1`, default).
Panels and notices placed on a recognized device surface can pass behind a
nearer hand. Requires `DeviceSurface=1` and matching player depth for that eye
and frame. Set `DevicePanelDepth=0` to restore the previous overlay behavior
at the next interaction. The main map has its own `DeviceBoardDepth` switch.
These switches leave pointing, zoom and panel positions unchanged.

**Hacking overlays and Inventory** (both settings default to 1 in `[VR]`).
`DeviceKeepBoardDepth` keeps foreground hand depth when the hacking board
resets its masks. It requires `DeviceBoardDepth=1` and a matching player
depth surface for the current eye. Set to `0` to restore the original clears.
`DeviceHideOutgoingBoard` hides the previous hacking board when the tabbed
menu opens at device exit. It requires `DeviceSurface=1` and a live tabbed
menu. Set to `0` to restore the previous transition. Both settings are
read at the next device interaction and work with capture off.

**Computer login** (`[VR] DeviceLoginPrompts=1`, default). Keep the login
box opening smoothly and the controller prompts visible when you point.
Use X for Access Keyboard or B for Disconnect. Both prompts also accept
pointer clicks and fingertip taps. The on-screen keyboard keeps its existing
controls. Set to 0 for the original login behavior on the next computer visit.
Requires DeviceLiveView, DeviceSurface, TerminalPointer and TerminalKeyboardPointer.

**Password field** (`[VR] DeviceLoginField=1`, default). Tap the entry strip
with either fingertip or click it with the VR pointer to open the same keyboard
as X. Enter beside the field still submits. Aim away and withdraw your hands
for desktop mouse selection. Set to 0 for the previous field behavior on the
next visit. Requires DeviceLoginPrompts. Finger taps also require DeviceComputerTouch.

**Saved passwords and codes** (`[VR] DeviceFlatCode=1`, default). The card
aligns with the computer monitor or sits beside the keypad or dedicated
terminal. Set `DeviceFlatCode=0` for the game's original angle and layout.
Applies at the next interaction with DeviceSurface enabled.

**Temporary notifications** (`[VR] DeviceNotifications=1`, default). XP and reward
messages appear above the active computer screen or hacking board. Saved passwords
stay on the screen. Set `DeviceNotifications=0` to restore the original message
placement on the next interaction. Requires `DeviceSurface=1`.

`TerminalPointer=0` still turns pointing off. Set `DeviceSurface=0` to go
back to the previous floating panel and pointer at the next interaction.
Unrecognized pages keep their previous placement.

Set `DeviceLiveView=0` to use the previous virtual screen on the next interaction.
The virtual screen also remains available when the camera or player cannot be identified.
`GameMenuHideBorder` controls the same outer frame if it appears here. With
`HandDiagnosticLog=1`, the camera log reports stereo pairs, hand poses, hidden weapon
draws and frame masks on exit.

**Shop diagnostics** (`[VR] DeviceShopLog=0`, default off). Set to `1` before
opening trading to record why the in-world shop appeared or fell back to
the original screen. Set to `0` for subsequent visits. Independent of
`DeviceStatusLog` and `InterfaceCapture`. One rolling 896 KiB file per
enabled game session, `DeusExHRVR-shop-*.bin` in the game folder, keeps
the last 4,096 records. It includes shop entry and exit, hand submission,
depth and camera checks per eye, shop texture, frame matching, transfer
and tap availability. It records no images, player input, purchases or
controller positions. Use `python tools/ShopLog.py <file>` for a summary
or add `--all` for individual records. A released pair confirms transfer
from the game. Only the player can confirm what appeared in the headset.

**Login, hand and rendering diagnostic** (`[VR] DeviceStatusLog=0`, default off).
Set to `1` to record page changes, login visibility, saved-card alignment,
monitor matching and hand and body draw decisions in live device views.
The game folder gets a rolling 320 KiB `DeusExHRVR-deviceStatus-*.bin`
and a 3 MiB `DeusExHRVR-devicePass-*.bin` per enabled run. The second file
samples draw order, lighting resources, eye targets, depth and stencil state
on page changes and about once per second. Version 2 records the board depth
decision and texture slot 6, used for deferred lighting on the observed player
materials. It records bindings only, without measuring brightness or reading
depth pixels. It records panel depth decisions and samples one tracking
update on return to gameplay within two seconds of exit. After hacking, the
status file follows a tabbed menu opened within two seconds. It records
camera readiness, menu anchoring, stereo, border and blur flags for up to
one minute with a limit of 384 entries. No images, credentials,
text, controller poses, button presses or process addresses are saved. Set
to `0` to disable both files at the next device entry. Independent of
DeviceTrace, SlowFrameLog and the buffer diagnostic.

**Automatic interface capture** (`[VR] InterfaceCapture=0`, default off).
Set to `1` for a diagnostic run. This saves **pictures that can show in-game
passwords, messages and other visible text** locally in the game directory.
It samples interfaces automatically without F8. Leave it off for ordinary
play. Set to `0` to stop new recordings within about one second. Existing
files remain. This is separate from DeviceStatusLog, SlowFrameLog and F8.

The recorder reserves samples for hacking, the tabbed menu, other device
pages and other screen modes. Two extra samples are reserved for newspapers
at about 0.65 and 2.05 seconds after opening. If you close the paper early,
the next newspaper can use the remaining sample. These work independently
of `ReaderNewsDepth`. Set `InterfaceCapture=0` to stop all automatic samples.
The limit is 26 draw sequences and 28 stereo previews per game process
(under 145 MiB total). The first two tabbed menu
openings can include an extra preview of the handoff frame. A selected
frame may take longer. Files are named `DeusExHRVR-interface-*.bin`.
Use `python tools/InterfaceReport.py FOLDER GAME_PID --out OUTPUT` to export
CSV and PNG files. Omit `--out OUTPUT` for a summary without image export.

Each trace records up to 12,288 immediate-context operations, including
unidentified draws, clear and copy calls, bound targets, shader inputs,
depth, stencil and blending. Selected surfaces have color samples across
the viewport at 60% of its height. The game can reuse resources or combine
several windows in one movie. An ID or a strip alone cannot identify a
specific window. Command lists appear as single submissions. The companion
samples the two eye textures after image adjustments and before release to
OpenXR. Separate overlay layers are flagged, and the headset compositor
and real-world camera are outside the capture.

**Device placement trace** (`[VR] DeviceTrace=0`, default off). Set to `1` for
the next live computer, keypad or hacking visit. This samples the camera, eye
projections, interface placement, render target sizes, pointing and stick input.
It saves numbers only, with no image capture or typed text. Leaving the device
writes `DeusExHRVR-device-*.bin` in the game folder (up to 4 MiB per visit,
eight visits per game launch). Set `DeviceTrace=0` to stop on the next visit.
The trace runs independently of hand, roomscale and general logging.

**Pointer on computers, keypads and hacking** (`TerminalPointer=1`, default 1, `0` = off).
The right controller can point at both the live panel and the virtual screen used for
computers, keypads and hacking. As on those menus, pulling the right trigger while pointing at the
screen is a click and is kept from the game.

The password keyboard keeps the VR pointer visible while aimed at the active keyboard,
including after letter clicks and Xbox backspace/navigation. Enter uses its L-shaped
visible key area; transparent artwork over nearby letters cannot submit a password.
The pointer stays available when you return to the login prompts. Losing the ray
or focus, leaving login or a stale update releases the cursor override.

**Terminal password keyboard** (`TerminalKeyboardPointer=1`, default 1; `0` restores native input
switching; restart required; requires `TerminalPointer=1`). While the virtual keyboard is open,
moving the pointer keeps it open. Click its characters or Enter, or continue using Xbox navigation
and buttons. The keyboard's footer actions also support clicks. The initial
login prompts have their own DeviceLoginPrompts switch. The mod uses the
game's existing key actions and does not read, store or log the password.

**Keypad pointer safeguard** (`KeypadPointerGuard=1` in `[VR]`). After the game updates the keypad, the pointer checks that the same keypad is still attached before reading its visibility. Set to `0` and restart to disable just this extra check.

**Keypad pointer coexistence** (`KeypadPointerCoexist=1`, default 1; `0` disables it;
restart required; requires `TerminalPointer=1`). While a keypad is shown, its VR pointer
stays visible alongside Xbox controls. Native digit clicks, backspace, automatic code
validation, lockout and hacking actions are preserved. Hidden keypads, focus/ray loss
and stale updates release the cursor override (within 250 ms if no further movie update).
Independent of the accepted terminal keyboard adaptation; no new diagnostic logging.

**Facing kept through game menus** (`MenuTurnGuard=1`, default 1; `0` = as before; not headset
tested; `MenuTurnGuardMs`, 0-1000, default 300). Leaving the game's menu used to turn the player
whenever the VR menu pointer had moved the mouse while the menu was up (shown by the menu facing log,
December 7). The game is paused while its menu is up, so the mod now keeps the player's facing as it
was before the menu, while the menu is up and for `MenuTurnGuardMs` after it closes. A snap turn in
that time is kept. Turning with a stick or the mouse is held back for those 0.3 seconds.
The view is also drawn from the kept facing in that time: the first headset run (December 7) showed
the game's turn still reached one frame, which Mark saw as the view snapping into place.

**Diagnostic logs off by default** (December 7). `MenuFacingLog`, `ScopeLensLog`, `ThrowLog` (one line per
grenade throw), `ProjectileLog` (one line per projectile shot), `RuntimePacingLog` (each runtime frame-rate
change, in `DeusExHRVR.log`) and `MenuPointerLog` (in-game menu pointer changes and stick-scroll steps) are 0
unless set to 1. `ControllerBindingLog` stays on: it writes a few startup lines and the missing-hand-pose warning.

**Menu facing log** (`MenuFacingLog=1`; default 0, off; a diagnostic). Writes
`DeusExHRVR-menu-facing.log` in the game folder: the player's facing just before a game menu or
the weapon wheel opens or closes, or the camera stops updating for over 0.2 s, and for 12 frames after, at most 800 lines a
launch. Each line also gives how many mouse moves the VR menu pointer has sent since launch, their
path (in 1/100 of the screen width) and the Windows cursor position, to test whether the pointer's
mouse movement is what turns the player, plus how many turns `MenuTurnGuard` has undone. It is there to find why leaving a menu sometimes turns the
player; it changes nothing.

**Lens scope** (`ScopeLens=1`, default 1 since December 7; accepted in the headset). With
the immersive scope on, raising a scoped gun to your eye no longer switches to the
game's full-screen scope. Instead the game draws the view along the gun once more each
frame (magnified by the scope magnification setting) and it appears as a round lens,
about 20 degrees across, in both eyes, centred where the barrel points. Not done yet:
the lens is not fitted to each weapon's scope, there is no reticle or scope shadow, and
the extra picture is drawn at full eye resolution (frame time goes up while the lens is
shown, about 2.5-3 ms on the developer's machine). With `ScopeLens=0` the immersive scope
works as before, and the game hook is not installed unless the probe below is on. If
the lens cannot be drawn, `DeusExHRVR-camera.log` says why once ("scope lens: not drawn").

*In the eyepiece* (`ScopeLensEyepiece=1`, default 1, only with `ScopeLens=1`; not headset
tested). For the guns whose eyepiece was measured from the game's models (sniper rifle,
silenced sniper rifle, tranquilizer rifle, crossbow, laser rifle), the lens is the
eyepiece's glass: it stays on the gun, and you see the magnified view through it, as
through a real scope. It is enlarged as it comes to your eye: true size from 30 cm away,
`ScopeLensEnlarge` times (default 2.5; 1 to 6, 1 = true size) at 10 cm or closer. Other
scoped guns, and `ScopeLensEyepiece=0`, keep the lens floating where the barrel points.
`ScopeLensPlacement=1` (default 1; accepted in the headset) places the eyepiece from the drawn
gun's own placement data: where the gun as drawn puts its eyepiece glass, relative to the
gun's muzzle. `0` uses the offsets measured from the gun's muzzle marker instead (the
placement of the December 6 build).
`ScopeLensMarkings=1` (default 1 since December 7; `0` = no markings in the lens) gives the
game's reticle the held gun's own scope markings while the lens shows, without entering the
game's scope. With `ScopeLensMarkingsLensOnly=1` (default 1) the markings
are kept out of your normal view and drawn only in the lens, centred on the gun's aim line, their
height reaching the lens rim; `ScopeLensMarkingsScale` (percent, default 100, 10-400) makes them
larger or smaller. For about the first second after the lens is first raised in a session the lens
shows no markings while the mod measures them. If they cannot be found or measured, they are put
back where the game draws them for that raise (as with `ScopeLensMarkingsLensOnly=0`). It writes
`DeusExHRVR-scope-markings.log` (under `ScopeLensLog`) and, with `ScopeLensMarkingsImages=1`
(default 0 since December 7; 1 = save pictures for diagnosis), one picture of the lens view per gun, 2.5 s after its markings were first
shown (`DeusExHRVR-scope-markings-<gun>.bmp`, at most 8 a launch).
`ScopeLensScreen=1` (default 1; accepted in the headset): the rocket launcher, which has no eyepiece,
gets the floating lens on the scope's line as a rectangle shaped like the game's targeting frame,
`ScopeLensScreenDegrees` wide (default 30, 10-60) and about half as tall, with the frame stretched
to its edges. `0` gives it the round floating lens. With `ScopeLensMarkingsImages=1` it also saves
one picture of the image sent to the headset, 2.5 s after the rectangle first shows
(`DeusExHRVR-scope-screen.bmp`, once a launch).
`ScopeLensNoSpread=1` (default 1, only with `ScopeLens=1`; accepted in the headset): shots you fire
while the lens shows go exactly along the scope's line, without the game's random spread (the lens
does not use the game's own scope, so the game would otherwise keep its unscoped spread). Only your
own shots are changed. `0` keeps the game's spread.
`ScopeLensShadow` (percent, 0-100, default 0; accepted in the headset): with your eye off the scope's
line, a real scope shows its dark housing (the "tube"). At `0` the lens always shows the scope
picture as if your eye were on the scope's line; `100` shows the housing as a real scope does
(the lens as it was before this setting); values between blend the two. Only the eyepiece lens:
the floating round lens and the rocket launcher's rectangle have no shadow.
`ScopeLensHideObjectives=1` (default 1, only with `ScopeLens=1`; accepted in the headset): the
objective markers (the game's objective locators) are hidden while the lens shows and come back
when you lower the gun. `0` keeps them. Logged in `DeusExHRVR-scope-markings.log` (under
`ScopeLensLog`).
`ScopeLensHideLaserBeam=1` (default) hides your weapon's laser-sight beam in every VR
scope, including the launcher's rectangular lens and Full View. The laser dot, crosshairs,
beam outside the scope and shot direction are unchanged. Set this to `0`, lower the
scope and raise it again to restore the beam.
`ScopeLensKeepMarkings=1` (default 1): while the lens shows, the scope
markings are kept whatever the Crosshair setting is. Before, with Crosshair set to 1st person or
Both, the markings disappeared from the lens whenever the mod's own crosshair showed. `0` = as before.
`ScopeLensSteady=1` (default 1; accepted in the headset) steadies the magnified picture against hand
shake: slow, small movement of the gun is smoothed, fast swings follow almost at once. Only the
picture inside the eyepiece is steadied; the eyepiece circle stays on the gun. `0` turns it off.
`ScopeLensSteadyStrength` (percent, 0-400, default 200) sets how much:
100 is the steadying first accepted, 200 is about twice as steady (a little more delay on slow
movement), 0 turns it off. With `ScopeLensSteadyShots=1` (default 1; `0` =
off) and `ScopeLensNoSpread=1`, shots fired while the lens shows follow the steadied picture, so
they land on the crosshair's centre; with `0` they go along the gun's own line.
`ScopeLensLog=1` (default 0, off; only with `ScopeLens=1`) writes
`DeusExHRVR-scope-lens.log`: a line when the lens appears or goes and every half second
while it shows (which gun, whether its eyepiece was used and placed from the drawn gun or
the measured offset, distance to it, lens size; each eye's distance to the eyepiece and how far
off the scope's line it is; the game's near clipping plane; the time between frames and the lens
view's own CPU time; when the lens appears, one more line with
the eyepiece as each part of the drawn gun would place it). The same switch writes
`DeusExHRVR-scope-shots.log`: one line per shot you fire (how far the game's random spread turned
it from the aim, whether that aim was the gun's line, whether the lens showed, and each eye's
distance to the eyepiece, and whether `ScopeLensNoSpread` removed the spread; at most 300 lines a launch), and
`DeusExHRVR-scope-reticle.log`: the reticle type the game asks for with each gun, in and out of
its own scope (a line when that changes; at most 300 lines a launch),
at most 400 lines a launch.

**Lens scope probe** (`ScopeLensProbe=1`, default 0; development only, not headset
tested). A first step toward a scope whose picture sits in the lens. While the
immersive scope is up, the game draws each scene one extra time before the left eye
and the probe keeps that extra picture. Nothing changes in the headset, but frame
time goes up while scoped. `ScopeLensProbeLog=1` (default, only with the probe; `0`
turns it off) writes `DeusExHRVR-scope-lens-probe.log`: the GPU time of the extra
pictures and of the left eye's own, per frame, at most 1,500 lines.
`ScopeLensProbeImages=1` (default, only with the probe; `0` turns it off) saves the
extra picture of every scene as `DeusExHRVR-scope-lens-probe-<n>-<scene>.bmp`
(quarter size) about half a second into the first two scope entries. The first
entry also saves the left eye's own picture of each scene (`...-eye.bmp`) for
comparison, and the frame that saves them stalls briefly. With
`ScopeLensProbe=0` the probe's game hook is not installed.
`ScopeLensProbe=2` instead draws the extra picture from the gun's scope (a narrow view
along the barrel, magnified by the scope magnification setting) while a scoped gun is
held outside the scope, and saves it about half a second and four seconds into the
hold. The log also says how far the gun's view was turned from the head's.

### Walking response

The VR menu offers **Normal / Gentle / Gentler**. Gentler gives the middle stick range more room: 20% through 80% processed input produces 20% through 55% output, with smooth joins and a deliberate rise to full output over the outer 20%. This replaces the earlier squared curve; it is less sluggish at low input and flatter through the middle. The outer range still accelerates more sharply to preserve maximum speed. Gentle retains its previous curve; Normal passes input through unchanged. These are continuous input curves, not measured walking speeds or four speed tiers. Full input and the sprint binding remain unchanged. Choose Save & Back to apply and persist; Discard keeps the previous setting. `[VR] MovementResponse=0/1/2` selects Normal/Gentle/Gentler; missing or invalid values use Normal.
