# Experiment 2026-12: native Linux build of the 32-bit Crysis client

Between 2026-12-20 and 2026-12-22 the original 32-bit Crysis client (GOG build 6156) was built as a native Linux
x86-64 program by static recompilation with the AntiStatic Recomp Toolkit, our diffs to it and our own host code,
on top of the server work ([2026-12-native-server.md](2026-12-native-server.md)). It starts at the main menu, plays
the intro video with its sound, loads the first level, hands control to the player, saves and loads, and quits
with exit status 0. The state published here is "deathfix" (program SHA-256
`0ad97c3b1bf6cfe70dd3a237a2e6ac049199218fdb5a47fa6347df95a7faff26`): the second merged build, "merged2" (program
SHA-256 `f8b7a62d1634600dbac87307cddf4feb950aa6e773dd9ce8363f87db5af7b8b8`), plus a translator fix for the one crash
merged2 had, when the player dies in the water (section 6). Most results below were measured on merged2; each says
which program it was taken on. An independent check of the fixed program confirmed the fix and found the
translator rule of the fix right but not complete (sections 6 and 8); a second clean-room build from the public
instructions reproduced the fixed program bit for bit (section 9); a third frame-rate measurement on the idle machine
gave the fixed program a 2.0 % lower mean at 1280x800, inside the run-to-run spread, which two runs per side neither
show nor exclude as a cost (section 4); and the desktop path was rehearsed inside the sandbox with another runner than
the published one (section 7). On 2026-12-24 the owner of the test machine played the fixed program on its real
desktop for the first time; two faults showed there, both open in the published state (section 7). All other
results of the fixed program are of 2026-12-22.

Names of work folders, tracks and runs below (for example `port/client/verify/merged2`, runs c02, g09-2, k4d-3)
refer to our unpublished work notes; they are kept as history and point at nothing in the repository.

Every number below comes from one of these reports, named per table or paragraph:

- **integrator's report**: the report of the engineer who merged the four round-2 tracks into merged2 (two sittings,
  2026-12-21 and 2026-12-22);
- **independent check**: another engineer's check of merged2, which worked from the integrator's folder and the
  tracks' original diffs, rebuilt the tree and ran its own tests and game runs (port/client/verify/merged2,
  2026-12-22);
- **first check**: the independent check of the first merged build (port/client/verify/merged, 2026-12-21);
- **IDLE-BENCH** and **IDLE-BENCH-2**: the two frame-rate measurements on the idle machine (2026-12-21 and
  2026-12-22);
- **death-crash report**: the investigation of the crash after the player's death, with its fix and the runs of the
  fixed program (2026-12-22);
- **check of the fix**: an independent check of the fixed program by an engineer who did none of the work on the fix,
  with its own guest tests, death runs and the third frame-rate measurement, **IDLE-BENCH-3**
  (port/client/verify/deathfix, 2026-12-22);
- **clean-room report**: a build of merged2 from the public instructions in a fresh work folder (2026-12-22);
- **second clean-room report**: a build of the fixed program from the public instructions as published here, in a
  fresh work folder (port/client/pubcheck3, 2026-12-22);
- **desktop rehearsal**: runs of the fixed program, and in one run a variant of it with a mode-list cap, on X servers,
  window managers and a sound server started inside the sandbox, with real X input events (port/client/desktop,
  2026-12-22);
- **owner's first session**: the owner of the test machine playing the fixed program on that machine's real desktop,
  with the lead's note on the session's log files and the owner's own messages (2026-12-24);
- **track reports**: the reports of the earlier tasks (launcher table, translation, Windows functions, d3dx9_34,
  first link, first frame, level, sound, input, and the round-2 tracks exit, sound, text and devices, gameplay).

The reports stay private, because they quote paths of the machine and long log excerpts. The host code, the diffs,
the launcher patch table, the scripts, the guest tests and the scripted-input files are in [port/](../../port/CLIENT.md),
with the steps to build the client from your own copy of the game. Generated C, built programs, logs, captured sound
and game files are not published.

All runs up to 2026-12-22 were made inside a bubblewrap sandbox on a headless weston compositor (the desktop
rehearsal: on X servers and a sound server started inside the sandbox), with sound going only to SDL's `dummy` or
`disk` driver or to a null sink of that sound server. In those runs nothing was shown on a desktop and nothing was
audible: pictures were judged by looking at them, sound only from software captures. The one exception is the
owner's first session of 2026-12-24 (section 7): still inside the sandbox, but on the machine's real X11 desktop and
its PipeWire sound server, played by the owner with real input devices (no scripted input). Except for the three
idle-machine measurements (section 4), the machine was shared with other jobs (the owner's session included), so
every time below that is not in section 4 is for orientation only, and no frame rate outside section 4 is given.

## Summary

- **It runs.** 27 modules are translated (80,458 functions, 6,685,119 instructions, 0 discovery errors) and compiled
  with the toolkit's runtime and our host code into one 64-bit program: 694 C files in all, 623 generated from the
  modules and 71 of the runtime, the bridge and our host code. There is no emulator and no Wine at run time.
- **The player's path works in one process**, by scripted input only (run c02): main menu, NEW GAME, the intro video
  with its 5.1 sound folded to stereo, the level `island`, the level intro, player control, looking, moving, quick
  save and quick load, the pause menu, back to the main menu, QUIT. The integrator's c02 with merged2 ended by itself
  with status 0 at 591 s; the fixed program's c02 ended with status 0 at 614.6 s (death-crash report), 669.0 s (check
  of the fix) and 573.7 s (second clean-room report); and a clean-room build of merged2 from the public instructions
  ran the same path to status 0. Firing was shown in separate runs: the gameplay track's
  control list and the independent check's play run (fire, F5, F9 and QUIT, status 0 by itself), which started from
  the level on the command line.
- **Exits are clean** (merged2): in the independent check 10 of 10 level runs ending by the console's `quit`, 3 of 3
  timedemos, the play run and a 15-minute session ended with status 0; in the integrator's runs 17 of 17 exits after a
  played level, including a 33-minute session. With the fixed program, every run of the death-crash report, of the
  check of the fix and of the second clean-room report ended with status 0 and 0 FATAL lines.
- **No game code is changed** beyond the launcher's 31 documented patch rows of a DX9 start and 35 neutralised
  relocation entries: 948 differing bytes = 913 + 35 + 0 unexplained (integrator, independent check, clean-room
  build, death-crash work). One function of Wine's C runtime, our stand-in for Microsoft's, is replaced (section
  5.1).
- **Frame rate on the idle machine** (island GPU timedemo, passes 1-3): on 2026-12-21 the first merged build gave
  53.8-54.6 fps at 1280x800 against 43.9-46.7 under Proton, one run per cell. On 2026-12-22, with the GPU held by its
  power limit, the first merged build and merged2 both gave about 46-49 fps in their steady runs; later that day
  merged2 gave 46.3-48.9 fps and the fixed program 45.3-48.4 fps, two runs each, alternately (at 1280x800 the fixed
  program's mean was 2.0 % lower, the mean lower in every pass, inside the spread; with two runs per side a
  difference of this size is neither shown nor excluded). Section 4 gives the conditions and the differences between
  the sides.
- **The crash after a death in the water (O1) is fixed** in the published program: in merged2 the game stopped with
  a FATAL error as it reloaded the last save. Cause: a translator defect in its model of the x87 stack; fix: diff
  0091. The fixed program came through 11 of 11 deaths in the death-crash report, and through every one of the 16
  deaths the check of the fix caused (drowning, `kill` in the sea, under water and on land), while merged2's program
  crashed 2 of 2 times on the same script. The check found the rule of 0091 right for this fault but not complete:
  4 of 5 small guest programs of its own fail with the fixed toolkit by the same mechanism; a scan of the generated C
  found no live instance in the 27 modules (section 6).
- **First session on the real desktop** (2026-12-24, the fixed program): the owner of the test machine played the
  level `island` past three enemy soldiers (the owner's report) on the machine's X11 desktop (Cinnamon,
  1920x1200) with PipeWire as the sound server, started with the rehearsal's sandboxed runner, which is not published
  (not with `run_desktop.sh`); 0 FATAL lines. "Everything looks nice" is the owner's judgement; nothing was reported
  about the sound. Two faults showed there, both open in the published state, with a fix being worked on: after a
  change of resolution in full screen the pointer stays held to the old size, so the lower menu items cannot be
  reached; switching with Alt+Tab felt very unresponsive to the owner (section 7, items 16 and 17).
- **Not done**: inland play, AI fights, vehicles, later levels, the DX10 renderer and the 64-bit modules; the
  published desktop runner itself (dry-run only), a Wayland desktop session, other graphics cards, play on the real
  desktop beyond the point the owner reached, and a judgement of the sound by ear (section 7).

## 1. What the client is

- **Modules (27).** The launcher `Crysis.exe` (C1-Launcher Game v7, as shipped in the GOG `Bin32`); the 22 game DLLs
  of the DX9 load list and `CryRenderNULL`; Wine's `msvcr80.dll` and `msvcp80.dll`, which stand in for Microsoft's C
  runtime as on the server; and Microsoft's `d3dx9_34.dll` from the DirectX June 2010 package, which the build
  extracts from the reader's own copy of that package. Five DLLs get the launcher's own byte patches before
  translation, as the launcher writes them into memory on Windows (table in [port/CLIENT.md](../../port/CLIENT.md)).
- **What stands in for Windows.** The toolkit's runtime (memory, threads, files, the registry, window and input on
  SDL3), the server's socket and Windows-function layers, and a client layer of our own (display modes, keyboard
  and clipboard, named kernel objects, the DirectDraw probe, msacm, shell functions). Functions that answer success
  without doing all of Windows' work are marked `SIMPLIFIED` in the code. In the independent check's play run 17
  marked functions were called (call counts); the integrator's list of the simplified answers the game received in
  c02 is in CLIENT.md (the two lists differ, because they count different things).
- **Graphics.** The game's own Direct3D 9 renderer, `CryRenderD3D9`, calls the toolkit's Direct3D 9 bridge, which
  passes the calls to DXVK 3.1.1 built natively for Linux, on Vulkan. The work machine has Intel Meteor Lake
  integrated graphics with Mesa's driver. The bridge changes what the game asked in three places: a full-screen
  device becomes a borderless window at the desktop's size; the mode list and the adapter mode are the host screen's
  (diff 0071); and a present interval of ONE becomes IMMEDIATE unless the runtime's `vsync` option is set.
- **Sound.** The game's FMOD Ex (`fmodex`, `fmod_event`, `fmod_event_net`, `CrySoundSystem`) and the renderer's CRI
  video player write into the runtime's DirectSound, which mixes into an SDL3 audio stream. FMOD chooses DirectSound
  by itself.
- **Input.** Keyboard and mouse go from SDL3 events to the game's window messages and DirectInput, as Windows
  delivers them. In the test runs the scripted input enters as SDL events (`src/port/port_input.c`, inert unless
  `CRYCLI_INPUT` is set); the physical devices and the compositor's own input were not part of any run before the
  owner's session on the real desktop (section 7).

![The main menu](../img/client/main-menu.jpg)

*The main menu of the native build (merged2 program `f8b7a62d...`), a back-buffer frame of the integrator's
options-tour run p01 (1280x800 window, sound off), scaled to 960x600. The world map in the background is the game's.*

## 2. From the first link to play, in short

| date | task | result (track reports) |
|---|---|---|
| 2026-12-20 | launcher table | the launcher's start-up patches for build 6156: 34 byte ranges, recovered twice (from the launcher's public source, parsed, and from the exe's own dispatcher run in an emulator), identical for all 13 builds the launcher accepts; a DX9 start without `-splash` gets 31 |
| 2026-12-20 | translation | 25 modules: 150 discovery errors and 151 untranslated instructions at first, 0 and 0 after 6 translator diffs |
| 2026-12-20 | Windows functions | a client layer with 42 stand-ins; 140 checks in a guest program |
| 2026-12-20 | d3dx9_34 | Microsoft's DLL translated as a guest module gives the same results as the original under Proton in 249 of 249 sections of a shader-compiler harness |
| 2026-12-20 | first link | 26 modules, 72,723 functions; the start stopped at "Renderer initialization", because `Direct3DCreate9` did not exist yet |
| 2026-12-21 | first frame | the device is created through the bridge and DXVK; the game draws its main menu; 179,485 frames in a 330 s run with 0 DXVK error lines; five faults fixed in our layers on the way |
| 2026-12-21 | round 1: level, sound, input | `island` loads from the command line and the timedemo runs to its end (one translator fault in the x87 stack tracking fixed, diff 0059); the menu music plays through DirectSound with no change to the sound path; the pointer, the menus, the console, QUIT, the resolution list, full screen and focus work in the menu |
| 2026-12-21 | first merged build | the three tracks in one program (`19cd10d5...`); its independent check mostly confirmed it (one picture description refuted), confirmed the known FATAL at every exit after a played level (11 of 11) and found two new defects: the caption "Seven days later…" showed three wrong glyphs, and a phantom gamepad made the prompts name pad buttons. START GAME stopped on a black screen, because the video player's 6-channel sound buffer was refused |
| 2026-12-21 | round 2: exit, sound, text and devices, gameplay | the four fixes of section 5, each on the first merged build; then merged into merged2 |
| 2026-12-22 | merged2 checked | the integrator's second sitting (idle frame-rate measurement, 33-minute session), the independent check, the clean-room build from the public instructions |
| 2026-12-22 | death crash | cause measured and fixed in the translator, diff 0091 (section 6); the fixed program `0ad97c3b...` is the published state; confirmed by an independent check and rebuilt bit for bit from the public instructions (sections 8, 9) |
| 2026-12-24 | first session on the real desktop | the owner of the test machine played the fixed program in `island` past three enemy soldiers (the owner's report), 0 FATAL lines; two faults open: the pointer held to the old size after a change of resolution in full screen, and switching with Alt+Tab felt very unresponsive to the owner (section 7) |

## 3. What works today, and the evidence

"Integrator" means the integrator's runs of merged2; "check" means the independent check's own runs, with a binary it
relinked itself to the same SHA-256. Every row is of merged2 (`f8b7a62d...`); the fixed program's own runs are in
section 6. Pictures were looked at by the person who reports them; the sound figures come from captures through SDL's
disk driver.

| what | integrator | independent check | how it was judged |
|---|---|---|---|
| main menu, NEW GAME, START GAME, the intro video, the level and its intro | 2 combined runs (c01, c02) and a video run (v2-weston) | 3 START GAME runs, each reached the level (loads 23.80, 21.67 and 62.47 s on a busy machine) | pictures; Game.log's load line |
| the video's 5.1 sound folded to stereo | c02: correlation 0.995 with the folded reference soundtrack, RMS -17.7 dBFS, peak -1.46 dBFS, no repeat in any 10 s step | run 1: aligned with the video's own soundtrack at one constant offset in 464 of 470 windows of 0.25 s; no inserted repeat | capture against the soundtrack decoded from the video file |
| the fold-down itself | | a guest test of its own: each of the 6 channels lands with the stated weight within 0.0001; LFE silent; output saturates at 1.0; 3 runs | single-frequency amplitudes per channel |
| the caption "Seven days later…" | the caption box of frame 2060 differs from the Proton picture of the same moment (taken by time) in 0 of 7,548 pixels | rows 100-799 of the frame identical to the Proton picture (maximum difference 0) | pixel comparison of back-buffer frames |
| first control, prompts that name keys | c02: "Move the mouse to look around.", "[ I ] - Night vision", "[ W ], [ A ], [ S ] and [ D ] to move" | the same five prompts in the play run; with no pad, 21 of 21 checks of XInput and DirectInput | pictures; a guest test |
| looking | every count sent was delivered; the game's own reads sum to the counts sent (run g13) | sent = delivered, relative mouse mode on; the sums of the game's reads not re-checked | runtime log; the game's GetDeviceState reads |
| moving, sprint, jump, fire, other controls | the gameplay track's control list re-run (g07), with crouch, prone, reload, weapon change, fire mode, zoom, night vision, binoculars, the suit menu and the map | move, sprint, jump and fire: ammunition 40 -> 27 -> 22; the other controls not checked | pictures with the HUD |
| quick save F5 and quick load F9 | c02: file written 0.5 s after the key; position and view back exactly | play run: F5 at 1352 1945 103, yaw -37; moved; after F9 1352 1944 103, yaw -37 | DevMode position overlay in pictures |
| pause-menu SAVE GAME and LOAD GAME | g12 | could not check | pictures, save file |
| objectives and map | | Tab held shows the OBJECTIVES panel and the STRATEGIC MAP | picture |
| a second level by the console's `map` | g08: island, village, island, village, island (loads 16.7-22.0 s) | could not check | Game.log |
| long play | g09-2: 33 minutes, 24 of them scripted play, status 0, 0 FATAL lines, guest memory 690 -> 738 MB then flat for 17 minutes | 15 minutes of scripted play, status 0, guest memory 690.9 -> 741.9 MB | the runtime's usage counter every 30 s |
| exits | console `quit` 2/2, `demo_quit` 5/5, BACK TO MENU then QUIT 3/3, SIGINT 7/7, all status 0 with 0 FATAL lines | console `quit` 10/10, timedemos 3/3, SIGINT once, menu QUIT in the play run and the session | `exit.txt`, runtime log |
| resolution list and full screen | at output scale 2 on a 2560x1440-pixel desktop: 22 modes, 2560x1440 applied and kept | 2560x1440 desktop: 22 modes, 2560x1440 applied and kept; a 5120x2880-pixel scale-2 desktop: 29 modes, 5120x2880 applied (keep dialog not answered: the console's quit came first) | back-buffer size, game.cfg |
| a software renderer | | llvmpipe (chosen with DXVK's variable `DXVK_FILTER_DEVICE_NAME=llvmpipe`) gives the same pictures as the Intel card at frames 300 and 600, apart from Intel's motion blur, the progress number at frame 300 (83 % against 85 %) and a few demo frames at frame 600 | picture comparison |

![The VIDEO MODE list](../img/client/video-mode-list.jpg)

*OPTIONS > SYSTEM SETTINGS > GRAPHICS, the VIDEO MODE list scrolled to its end: it ends with 2560x1440, the size of
the desktop the game runs on, which the bridge takes from the host screen. Back buffer (1024x768, the game's
first-time default) of the independent check's run vr-res-2560 on a 2560x1440 headless weston, program `f8b7a62d...`,
scaled to 768x576. The open list overlaps the page under it, as the game draws it.*

![The caption, native and Proton](../img/client/caption-native-and-proton.jpg)

*The level intro's caption "Seven days later…", the same 252x50-pixel area enlarged three times: above, frame 2060
of the integrator's run c02-caption (program `f8b7a62d...`); below, picture 22 of the original under Proton (window
only), taken at the same moment of the intro by time. In the source frames the two boxes are identical pixel for
pixel (this JPEG is lossy). Before the text fix of round 2 the native build showed three
wrong glyphs in place of the ellipsis.*

![First control](../img/client/first-control-prompt.jpg)

*First player control, in free fall over the island at night, with the prompt "[ I ] - Night vision" that names a
key. Back buffer, picture 014 of the independent check's START GAME run vs-start-2 (program `f8b7a62d...`, seeded
game.cfg, no overlay), scaled to 960x600.*

![Firing on the beach](../img/client/beach-firing.jpg)

*On the beach: the SCAR firing (tracers, shell cases, ammunition 27/200), the HUD and minimap, "Hold [ Mouse 3 ] -
Access suit controls". Back buffer, picture 018 of the independent check's play run vp-play (program `f8b7a62d...`),
scaled to 960x600. The DevMode overlay at the top right shows an FPS figure: that is not a measurement (shared
machine, call counting on).*

![Objectives and map on Tab](../img/client/objectives-tab.jpg)

*Tab held during the free fall: the OBJECTIVES panel and the STRATEGIC MAP. Back buffer, picture 004 of the
independent check's run vo-objectives (program `f8b7a62d...`), scaled to 960x600. The O key shows nothing; the game's
own prompt names Tab.*

## 4. Frame rate on the idle machine

Three measurements: the first two of earlier programs (the first merged build against the original under Proton, then
the first merged build against merged2), the third of merged2 against the published program (merged2 with the fix of
section 6), in its own table below. All three used the island GPU timedemo (`+exec benchmark_gpu`: 4 passes of 2,000
frames), one game at a time, on the laptop on AC power with Intel Meteor Lake integrated graphics, with the same user
`game.cfg` (sys_spec 3, MotionBlur 4) and Microsoft's d3dx9_34 on both sides. Pass 0 is the first pass after the level
loads.

| size | pass | original under Proton, 2026-12-21 | first merged build, 2026-12-21 | first merged build, 2026-12-22, runs b1 / b3 | merged2, 2026-12-22, runs b2 / b4 |
|---|---|---|---|---|---|
| 1280x800 | 0 | 14.61 fps | 50.01 fps | 29.12 / 46.71 fps | 45.65 / 29.40 fps |
| 1280x800 | 1 | 43.93 | 54.55 | 34.52 / 46.80 | 47.75 / 45.11 |
| 1280x800 | 2 | 45.75 | 54.13 | 43.52 / 47.45 | 48.27 / 48.38 |
| 1280x800 | 3 | 46.70 | 53.83 | 41.07 / 48.66 | 48.45 / 43.56 |
| 1920x1200 | 0 | 14.34 | 38.62 | 31.37 (b7) | 31.37 / 32.31 (b5 / b6) |
| 1920x1200 | 1 | 30.61 | 37.10 | 30.85 | 30.99 / 30.76 |
| 1920x1200 | 2 | 30.45 | 37.63 | 30.39 | 30.64 / 30.80 |
| 1920x1200 | 3 | 30.36 | 37.50 | 31.00 | 30.78 / 30.91 |

Conditions (IDLE-BENCH, IDLE-BENCH-2):
- 2026-12-21: one run per cell, so no spread; the 1-minute load average was below 0.5 before each run; sound on.
- 2026-12-22: the two native programs alternately within the same hour, two runs per cell except the first merged
  build at 1920x1200 (one run); before each run at least 240 s since the last one, the 1-minute load average below
  0.5 and the CPU package at most 60 C; sound on to SDL's dummy driver. GPU frequency, throttle reasons and
  temperatures were sampled every 2 s: in every run the GPU's package power limit (i915 `pl1`) was active in 59-82 %
  of the samples and held the GPU at 1000-1350 of 1850 MHz, after a first minute at 101-104 C. The platform power
  profile was "balanced". There is no Proton run of that day.
- On both days the desktop session stayed open during the runs.
- Level load by the game's own count: Proton 571.68 s and 577.41 s; native 20.72-22.58 s on both days.

What the figures show:
- merged2 is not slower than the first merged build. On 2026-12-22 each program had one steady run at 1280x800 (first
  merged build 46.7-48.7 fps, merged2 45.7-48.5 fps) and one run with a slow start (first merged build passes 0-1 at
  29-35 fps; merged2 pass 0 at 29.4 fps). The cause of the slow starts is not known. Means over passes 1-3, both runs:
  first merged build 43.7 fps, merged2 46.9 fps; the difference is inside the spread. At 1920x1200: 30.6-32.3 against
  30.4-31.4 fps.
- The native figures were 10-17 % lower on the second day than on the first (about 47-48 fps against 54 at 1280x800,
  about 31 against 37.5 at 1920x1200). The GPU's state on the first day was not recorded. INFERRED: the difference
  comes from the machine's power and thermal state.
- On the first day the native build was 7-11 fps ahead of Proton at 1280x800 and 6.5-7.2 fps ahead at 1920x1200 in
  passes 1-3. That gap is about as large as the native build's change from one day to the next, and there is one
  Proton run per cell, so it is not a firm result. Only columns of the same day compare like with like.

Differences that remain between the Proton and the native side: Proton drew into a window on the real X11 desktop,
the native builds into a headless weston inside the sandbox; Proton's 1920x1200 window was 1920x1180 because of the
desktop panel; Proton's sound went to the real mixer (muted there), the native sound to SDL's dummy driver; the
native runs had `+r_TexturesStreamPoolSize 512`; Proton's own DXVK build ran inside Wine, against DXVK 3.1.1 built
natively. The first merged build ends every run with the old exit FATAL (status 2) after the log is written; merged2
ended its four runs with status 0.

**Third measurement (IDLE-BENCH-3, check of the fix, 2026-12-22, 10:05-10:48): merged2 ("old", `f8b7a62d...`)
against the fixed program ("new", `0ad97c3b...`), run alternately within the same 45 minutes.** No Proton run.

| size | pass | merged2, run c1 | merged2, run c3 | fixed program, run c2 | fixed program, run c4 |
|---|---|---|---|---|---|
| 1280x800 | 0 | 45.20 fps | 47.00 fps | 45.44 fps | 44.52 fps |
| 1280x800 | 1 | 48.13 | 46.29 | 45.30 | 46.66 |
| 1280x800 | 2 | 47.47 | 48.59 | 47.62 | 47.45 |
| 1280x800 | 3 | 48.85 | 48.80 | 47.32 | 48.40 |
| 1920x1200 | 0 | 32.45 (c5) | | 30.11 (c6) | |
| 1920x1200 | 1 | 30.88 | | 29.33 | |
| 1920x1200 | 2 | 30.85 | | 30.84 | |
| 1920x1200 | 3 | 30.85 | | 30.88 | |

Conditions (IDLE-BENCH-3):
- the settings and gates of IDLE-BENCH-2, unchanged: the same seeded `game.cfg` (compared file by file), sound on to
  SDL's dummy driver, `+r_TexturesStreamPoolSize 512`, windowed in a headless weston at the run's size, no pictures;
  the two programs used the same library files and the same 27 modules;
- before each run at least 240 s since the last one, the 1-minute load average below 0.5, no other game process, the
  CPU package at most 60 C; no gate waited past 15 minutes. The checker was the only one running anything heavy; the
  desktop session stayed open;
- GPU frequency, throttle reasons and temperatures sampled every 2 s: the package power limit (i915 `pl1`) was active
  in 65-81 % of the samples of every run, the GPU's median frequency 1250-1300 of 1850 MHz, the CPU package up to
  101-104 C;
- the 1-minute load during the runs came from the game itself (median 1.4-1.7), except in run c6 (median 2.21,
  maximum 3.23);
- all six runs ran the four passes to the end with status 0, 0 FATAL lines and 0 DXVK error lines; level load by the
  game's count 20.74-21.43 s on both sides.

What the third measurement shows: at 1280x800 the fixed program's mean was 2.0 % lower, inside the run-to-run spread;
with two runs per side a difference of this size is neither shown nor excluded. At 1280x800 the 8 passes of each side
average 47.54 fps (standard deviation 1.31) for merged2 and 46.59 fps (1.36) for the fixed program, 2.0 % lower. The
ranges overlap in passes 0-2. In pass 3 both merged2 runs (48.80 and 48.85 fps) are above both runs of the fixed
program (47.32 and 48.40). The fixed program's mean is lower in all four passes, by 0.5-1.2 fps. Two runs per side
cannot resolve a difference of that size, so the cost is neither shown nor shown to be zero. At 1920x1200 passes 2-3
are equal (30.85 / 30.85 against 30.84 / 30.88); passes 0-1 are lower in c6, the run with the higher background load.
merged2 gave the same figures in its steady passes as in IDLE-BENCH-2 that morning. INFERRED: the 4 changed functions
do not run in the timedemo; what could differ is 0092's test on every call through a pointer and the code layout of
the relinked program. The only differences between the two sides are the two programs and the higher background load
of c6.

Timedemos run on the shared machine (one of merged2 with other settings on a throttled GPU; of the fixed program,
one in the death-crash report, one in the check of the fix and two in the second clean-room report) ran to their end
with status 0; their frame rates are not performance figures and are not given.

![The island timedemo](../img/client/timedemo.jpg)

*The island timedemo: the beach from above with palms, rocks and a boat. Back buffer at program frame 2500 of the
integrator's timedemo run e2b (program `f8b7a62d...`, 1280x800), scaled to 960x600. The numbers in the picture (the
timedemo's own lines at the top left, the DevMode overlay at the top right) are not measurements: that run had sound
off, the usage counter on, pictures taken, and a throttled GPU.*

## 5. What round 2 fixed

Each fix is in our layers, as a diff with a one-line reason; the number is the diff's name in
`port/toolkit-patches/client/`. Each was made on the first merged build by its track and checked again on merged2 by
the integrator and by the independent check.

### 5.1 Every exit after a played level ended in a FATAL (exit track; diffs 0078, 0079 and the HOOKS line)

- **Cause (exit track, measured by trace):** a DLL built with Visual C++ 2005 reads the bounds of its atexit table
  once and then walks it at DLL_PROCESS_DETACH. CrySystem's walk calls a function that registers one more entry.
  Wine's `msvcr80.dll` grows the table by one entry on every registration, so the table moved under the walk, and the
  walk then called a word that is not code.
- **Rule followed:** Microsoft's runtime grows the table in large steps (by the smaller of its current count and 512
  entries, else by 4), so a registration during the walk does not move it. Wine's `msvcr80.dll` is our stand-in for
  Microsoft's runtime, not game code. Its `__dllonexit` (at 0x1100fd30) is replaced by `crt_dllonexit` in the
  runtime (`runtime/win32/crt_onexit.c`), which follows Microsoft's rule and grows the table through the same DLL's
  own `realloc`. The build config has `HOOKS = {0x1100fd30: 'crt_dllonexit'}`; it is the only hook in the program,
  and there are none in the game's modules.
- **Evidence:** the exits of section 3; in c02, 994 registrations, 12 grown, 0 failed. A guest test with the VC8
  pattern: 50 of 50 FATAL before the fix, 50 of 50 PASS after it. One case still crashes (section 7).

### 5.2 START GAME stopped on a black screen (sound track; diffs 0080, 0081, 0082)

- **Cause (first merged build's report and check):** the CRI video player in `CryRenderD3D9` asks for a 6-channel
  48 kHz `WAVE_FORMAT_EXTENSIBLE` sound buffer for the intro video `Intro.sfd`; the runtime's `dsound.c` accepted only
  stereo 16-bit and refused it, and the game stayed on a black screen.
- **Rule followed:** DirectSound accepts secondary buffers in PCM 8 to 32 bit and 32-bit float, 1 to 8 channels, as
  `WAVEFORMATEX` and `WAVE_FORMAT_EXTENSIBLE`. Diff 0080 accepts them and folds them down to the stereo output: front
  left and right 1, centre 0.7071 to both sides, LFE 0, back left and right 0.7071 to their side; the mix saturates.
  Diff 0081: a `Lock` of 0 bytes succeeds with empty regions (the video player asks for it 3 times a frame when it has
  nothing to write). Diff 0082: FMOD looks for `C:\WINDOWS\system32\d3d9.dll` to decide that DirectX 9 is present;
  that path now exists as an empty read-only entry, marked SIMPLIFIED and logged once per run, so FMOD runs its
  DirectSound output in DirectX 9 mode (INFERRED to be what it does on a Windows machine with DirectX 9; nothing was
  run on Windows). FMOD's float output format
  (`s_FormatType = 5`) then plays as well (integrator's run p14).
- **Evidence:** the video and its sound in every START GAME run (section 3); the sound track's DirectSound guest test
  20 of 20 PASS, and 20 of 20 again in the integrator's run alone on the quiet machine.

### 5.3 The caption's ellipsis, the phantom pad, the wheel and the cursor (text and devices track; diffs 0084 to 0089)

- **Code pages (0085).** Cause (first check): the runtime's `MultiByteToWideChar` ignored its code-page argument and
  always decoded Windows-1252, so the UTF-8 ellipsis E2 80 A6 came out as three characters. Rule: code pages 1252,
  437, 850, 20127 and UTF-8 answered as Windows answers them (UTF-8 errors by the maximal-subpart rule); other code
  pages are refused, and `IsValidCodePage` says so. SIMPLIFIED: no best-fit table, no composition. In
  `runtime/win32/codepage.c`; the tables are written from Python's codecs by `client/tools/gen_cp_tables.py`.
  Evidence: the caption picture above; 248 of 248 checks in a guest test, and the independent check's own 83 of 83
  strict vectors.
- **No phantom pad (0086, 0087).** Cause: XInput user 0 was always reported connected, so the game named pad buttons
  in its prompts. Rule: XInput users answer `ERROR_DEVICE_NOT_CONNECTED` unless a controller is connected; joystick
  events are taken without keyboard focus, as XInput reads them. Evidence: the key prompts in section 3; a virtual
  pad's state and rumble reach the game (the integrator; not checked independently).
- **Mouse wheel and key state (0088).** `WM_MOUSEWHEEL`, the `MK_` key state in mouse messages and the X buttons are
  posted as Windows posts them. The wheel reaches the game; no list scrolls by it (section 7, O2).
- **Cursors (0089).** `LoadCursor`, `SetCursor`, `ShowCursor`, the class cursor and `WM_SETCURSOR` as Windows does
  them; the game's own cursor resource is loaded and shown through SDL. SIMPLIFIED: pixels that invert the screen are
  drawn black (Crysis's cursor has none).
- Diff 0084 is a measurement (`--log text` records the code pages and callers of text conversions).

### 5.4 The view stopped turning at the window's edge (gameplay track; diff 0090)

- **Cause:** the game reads the mouse through a non-exclusive DirectInput device and hides its cursor with
  `ShowCursor`. The host pointer stopped at the window's edge, so the view stopped turning.
- **Rule followed:** while a non-exclusive DirectInput mouse is acquired, the cursor is hidden (ShowCursor's counter
  below 0) and the window is active, the runtime uses SDL's relative mouse mode, so motion is not bounded by the
  window. In the level the mode is on, in the menus off (measured in c02).
- **Evidence:** the look counts of section 3. The diff was re-cut by the integrator over 0089, which changed the
  same function; the re-cut differs from the track's diff by 3 comment lines.

### 5.5 Settings and test aids

The runs used only settings the game offers: console variables on the command line (`+r_Fullscreen 0 +r_Width
+r_Height`, `+r_TexturesStreamPoolSize 512`, `-DEVMODE` for the position overlay, `+map island +hud_startPaused 0`,
`+s_SoundEnable 0`, `+exec benchmark_gpu`), a seeded `game.cfg` in the private user folder as the game wrote it
under Proton, `game.cfg` lines added by two of the integrator's runs (`s_OutputConfig = 2` in p11, `s_FormatType = 5`
in p14), the game's own save games, the console's `quit`, `map` and `kill`, and the game's own skip_cutscene key. No
cheat was used. One run setting outside the game: the independent check's software-renderer run chose llvmpipe with
DXVK's variable `DXVK_FILTER_DEVICE_NAME=llvmpipe`. Diffs tagged `[test aid]`, `[measurement]`, `[log text]` and
`[diagnostic]` in `series-client` leave what the game sees unchanged by default; `[test aid]` diffs are inert unless
their option or variable is set. Some of the others act by default without changing what the game sees, for example
host thread names (0065), the discovery lists the translation always writes (0026) and log text (0079).

## 6. The crash after the player's death (O1), and its fix (diff 0091)

**In merged2 and earlier:** when the player drowned, or was killed by the console's `kill` while in the sea, the game
showed "Loading last save game in N seconds", and when the count reached 0 it stopped with `FATAL: call at 3953d4dc
returned to 00000000 instead of 3953d4e1` (esp 400dba11, ebp 0) and exit status 2. It was first seen 3 times (once in
the integrator's level-switch run, twice in the gameplay track's runs); the independent check reproduced it on its
first try, and the death-crash work 5 of 5 times by drowning and once by `kill` in the sea with merged2's program,
each time when the countdown reached 0. A `kill` in the free fall did not reach it (one run). INFERRED from these two
causes: any death in the water takes this path.

**Cause (death-crash report, MEASURED):** a translator defect in the model of the x87 stack.
- The translator keeps the x87 stack in C locals in some functions (5,337 of the 10,809 that use it, in merged2's
  translation) and in a record of the CPU in the others, and it assumes that a call through a pointer leaves the
  stack as it was. It checks that assumption at run time only in functions that keep their stack in locals.
- CryAISystem's function at 0x31014df0 calls a physics method through a pointer that returns a float in ST0, then
  compares it with zero and pops it. Under the assumption that is a net pop, so the function was given an effect of
  -1; on the CPU it is 0. The function keeps its stack in the CPU record, so nothing checked it, but its caller at
  0x3114ae40 keeps its stack in locals and set the emulated top one below empty at its return.
- The emulated x87 has no tag word: `fxam` reports "empty" only when the top is 0. The next call of Wine
  `msvcr80`'s `_CIpow` (from CryNetwork, during the reload) spills ST(0) until `fxam` reports empty: 7 phantom values
  into its 0x44-byte frame, and the 7th overwrites the saved frame pointer. `_CIpow` itself returns normally, but
  with that wrong frame pointer; its caller in CryNetwork then restores its stack from it and returns to address 0.
- The chain was found with a diagnostic that watches the x87 top (diff 0092, off by default; `CRYCLI_X87_WATCH=1`) and
  an instrumented build of CryAISystem, and it is reproduced by a small guest program with no game code,
  `port/client/tests/x87delta`: 5 of 5 FATAL with merged2's toolkit, 5 of 5 PASS (15 checks each) with the fixed one.
- The same class of fault, a float returned through a call through a pointer, had been found once before, when the
  level first loaded in round 1 (a tail call through a pointer; diff 0059).
- INFERRED, not established: the AI code at 0x3114c5a0 runs a check that only applies to a body in the water.

**The fix (diff 0091, in the published program):** in the translator (`translator/codegen.py`), after the effects
have settled, a function that makes a call through a pointer with an assumed effect and then reads below its entry
depth gets an unknown effect, and its callers keep their x87 stack in the CPU record, which always follows the CPU.
In the 27 modules 112 functions get the unknown effect; the code changes in 4 functions, all in CryAISystem; 628 of
633 generated files are byte-identical to merged2's, 5 changed. No game code, data or Windows function changes; the
byte check is unchanged (948 = 913 + 35 + 0). Diff 0092 adds the diagnostic, off by default.

**Evidence for the fix, death-crash report:** the fixed program (SHA-256 `0ad97c3b...`) came through 5 of 5
drownings, 3 of 3 console kills in the sea and 3 of 3 kills in the free fall: each showed the countdown, "SAVE GAME
LOADED SUCCESSFULLY", the level intro again (the last save is the level start), and ended by the console's `quit`
with status 0. In 9 of the 11 the report says the player was in control again (the other 2 used a first version of
the script that pressed W during the replayed intro; for one of the 9 the report's table records only the exit). A
drowning run with the x87 watch on reported no drift. The self-test (92/92, 419/419), the byte check, the guest tests
(client-runtime 10/10, `_CIpow` 8/8, DirectSound 20/20, `__dllonexit` with the same verdicts as merged2, `x87delta`
5/5) and the c02 path (status 0 at 614.6 s) passed with it.

**Evidence for the fix, check of the fix (MEASURED; the check wins where the two differ):**
- Deaths: every death the check caused with the fixed program was followed by the countdown, the game's reload and
  more play, and every run ended with status 0 and 0 FATAL lines: 5 drownings with the death-crash report's timing, 2
  more drownings followed by the swim to the beach, 3 console kills in the sea, 2 kills that ended under water at a
  rock, 2 kills on the beach, and 2 drownings inside a 33-minute session. Move, look, W and F9 worked after every
  reload. merged2's program on the same drowning script stopped with this FATAL 2 of 2 times, right after the
  countdown. The kill in the free fall was not repeated: that part is the death-crash report's own result, not
  independently confirmed.
- Identity: 0091 and 0092 applied to fresh copies of merged2's toolkit and host sources give the work copies exactly;
  exactly the 4 named functions changed in the generated C (535 of the 539 functions in the 5 changed files have
  identical text); the 7 changed objects (the 5 generated files and 2 runtime files), compiled again, are
  byte-identical to the work build's, and a relink from the work objects gives the same SHA-256. Byte check and hooks
  as merged2; self-test 92/92 and 419/419.
- Cause: in merged2's generated C exactly these 4 functions, and no other function that keeps its stack in locals in
  the 27 modules, set the top below their entry depth at their returns; in the fixed program none does. 0x31014df0
  does 1 push and 2 pops after its call through a pointer. Not checked by the check: that 0x3114ae40 is what runs at
  the countdown in merged2 (it needs the diagnostic build); the count of 112 is the translator's log, not recounted.
- No regression: client-runtime tests 10/10, code pages 248 checks, `_CIpow` with 7 argument sets 33/33 each,
  `__dllonexit` with the same verdicts, DirectSound 10/10 run alone, `x87delta` 5/5 FATAL with merged2's toolkit and
  5/5 PASS with the fixed one; START GAME, the console's `quit` after a level 3/3, c02 (669.0 s, sound captured), a
  second level by `map village`, a timedemo and the 33-minute session (9 F5 and 8 F9 presses) all with status 0.
  With the x87 watch on, these 4 runs reported 0 drifts; a guest program that does drift showed that the watch works.
- Frame rate on the idle machine: the mean 2.0 % lower at 1280x800, inside the run-to-run spread; neither shown nor
  excluded with two runs per side (section 4).

**Second clean-room report:** the program built from the public instructions ran d01 and d02 (section 10) to the
countdown, "SAVE GAME LOADED SUCCESSFULLY", the replayed intro and status 0, 2 of 2. That is a rebuild with smoke
runs, not a check of the fix.

**What stays open there: the rule of 0091 is right for this fault and not complete** (check of the fix, MEASURED).
- 0091 gives the unknown effect only to a function that makes the call through a pointer itself and reads below its
  entry. The same construct one call further away is missed. Of five guest programs the check wrote around that
  construct (no game code), four fail with the fixed toolkit by the same mechanism, 5 of 5 times each (the emulated
  top moves 0 -> 1, then the same kind of FATAL), while the same assembly keeps the x87 top on the real CPU 5 of 5
  times: a float returned through a pass-on wrapper (`call eax; ret`) and read by a direct caller; a wrapper with a
  `jmp` between the call and its `ret`; a thunk `jmp eax` to the float function; two pass-on wrappers in a row. The
  fifth, a call through a pointer in a loop inside the reader, passes.
- The x87 effects still assumed in the 27 modules, as the check counted them (translator log or a scan of the
  generated C):

| where the effect is assumed | count | checked at run time |
|---|---|---|
| a call through a pointer in a function that keeps its stack in locals | 12,950 sites | yes: a wrong effect stops the program with a FATAL that says so |
| a call through a pointer, not in tail position, whose float could reach a `ret` unread, in a function that keeps its stack in the record | 66,053 sites of that shape (most return nothing on the x87) | no |
| a call through a pointer in tail position (pass-on functions) | 21,498 functions, 14,703 tail sites | only in direct callers that keep their stack in locals |
| an exit by an indirect jump (`jmp` through a register or memory) | 1,973 sites, of them 1,582 unresolved register jumps | no |
| a call or tail jump through the import table into the runtime | 2,097 imports, 684 names, counted as effect 0 | no; INFERRED from the names that none returns a float in ST0 |
| host code calling guest code (window procedures, threads, DLL entry points, timers, sound and input callbacks, exception handlers) | about 40 places | no: the x87 top is neither set nor checked |
| resumption after `catch` or `setjmp` | 18 `setjmp` calls | the resumed functions keep their stack in the record (INFERRED equal to the CPU) |

- The reading shape exists in this build: 13 functions that keep their stack in the record (in Cry3DEngine,
  CryAISystem and d3dx9_34) read ST0 right after a direct call of a function whose float can only come from a call
  through a pointer or an indirect jump; their effects are probably wrong (INFERRED). A scan of the generated C found
  no live instance: none of them reaches a caller that keeps its stack in locals, and no function of that kind in the
  27 modules sets the top below its entry depth. So this build is not affected; a translator change, another build
  configuration or another game can make one live.
- The death-crash report had written that the other assumed effects were not seen to cause harm. The check refuted
  that as stated: they cause the same failure in guest programs, though no live instance was found in the 27
  modules.
- Completing the rule is the next translator change (carry an "assumed" mark with each effect and treat a reader
  below its entry after such a call as unknown, with the check's five cases as its test). It is not done. A run-time
  stop when the x87 top is not 0 at a frame's Present was proposed as a cheap net; not done either.
- The emulated x87 still has no tag word, so any drift of the top would again reach the 16 `_CI*` spill loops of
  Wine's `msvcr80`; modelling the tag word means a cost on every x87 push and pop and a full recompile, a design
  decision, and it would be a mitigation, not a fix.
- The diagnostic 0092 is in the published program, off by default, at the cost of one test of a global on every call
  through a pointer.
- What the original does after a death was not compared with a Proton run. The pictures around the death are open
  points of section 7 (the black picture at the sea impact, F5 in the water).
- The published native server build uses a toolkit with the same x87 model (the assumption is in the pinned toolkit
  itself); it predates this fix and has not been examined for it.

## 7. What does not work, and open points

1. **O1, the crash after a death in the water:** fixed in the published program by diff 0091 (section 6), confirmed
   by the check of the fix. The rule of 0091 is not complete (four of five guest cases of the check fail with the
   fixed toolkit; no live instance in the 27 modules), and the x87 tag word stays unmodelled (section 6).
2. **The main menu after leaving a level has no world map** in its background; the first menu of every run shows it
   (integrator's c02 picture 059, confirmed by the independent check). Whether the original does the same is not
   known; not investigated.
3. **Pauses at quick load.** In the independent check's play run, 5.66 s without a frame at F9; in its 15-minute
   session 16 pauses of 1.08-2.69 s, each starting at an F9, and 1.28 s at the return to the menu; in the
   integrator's g09-2 one pause above 1 s after control, 1.87 s at the first F9. How much of this comes from the
   shared machine is not known.
4. **Host memory grows while the guest's is flat.** In g09-2 the host RSS rose from 1,276 to 1,424 MB, still about
   1.7 MB a minute while the player stood idle; the independent check saw about 1 MB per 30 s. Cause not
   investigated.
5. **One case of the exit fix still crashes:** if the atexit table is exactly full when a registration comes during
   the detach walk, Microsoft's rule grows it too and the block may move: 50 of 50 FATAL in the guest test (20 of 20
   in the independent check). The game was not seen to reach it.
6. **O2, the mouse wheel:** it reaches the game, but no list in the options and not the console scrolls by it. The
   owner checked the original under Proton on 2026-12-22 and saw the same, so it is taken as the game's own behaviour.
   That check was reported by the integrator and repeated by nobody; the independent check's own wheel test was
   inconclusive, because its list needed no scrolling.
7. **O4, a sound repeat in the intro video:** 0.5 s of the video's sound repeated once in runs that saved back-buffer
   pictures during the video (such a picture holds the game's thread for 0.46-0.74 s); the sound track found that
   after the repeat the sound stays 0.5 s behind the picture. Not seen in runs without such pictures; not reproduced
   by the independent check, which took no back-buffer pictures during the video (weston pictures only).
8. **O5:** the logo videos at start-up are not played, because the launcher's own DisableIntros rows are in the
   translated CryGame; the launcher's `-splash` variant would need another module set and a full translation. The 5.1
   speaker setting cannot be reached: the game takes the speaker layout from the system's answer, which is stereo;
   this needs a design decision.
9. **Full-scale samples:** the captured sound had 0 samples at full scale in the video and the level intro, and 63 in
   the later play of c02 (the game's own mix; the first merged build found clipping in FMOD's own output too).
10. **F5 in the water wrote no save** (check of the fix): in its 8 runs that drowned or were killed in the sea, F5
    pressed in the water left only the level-start save, so F9 reloaded the level start; F5 under water at a rock (2
    runs) and in the 33-minute session did write one, and F5 on land wrote one every time. Not compared with the
    original (INFERRED: a rule of the game's own, for example right after a load).
11. **One fully black picture at the sea impact, with both programs** (check of the fix): in three drowning runs
    of the fixed program the picture at the splash was fully black (the HUD too), at the first splash and at the
    replayed one. Pictured every second, both programs show one fully black picture at the first splash and a normal
    one 1-3 s later; so it is not from the fix. The
    Proton reference picture at the splash (pictures 6.6 s apart) is very dark but not black. Not compared with the
    original at the same instant. Blue frames with vertical streaks at the splash (two runs), and soft coloured
    streaks or blotches over the dark countdown pictures once their contrast is stretched (both programs, and
    Proton's countdown picture), are INFERRED to be the game's own blurred under-water light; not proven identical.
12. **On X11 the resolution list holds the modes SDL reports, also those above the desktop's size** (desktop
    rehearsal): on a rootful Xwayland with a 1920x1200 screen the list ended at 5120x2880, and choosing it gave a
    5120x2880 back buffer scaled down into the screen (it worked, at 14.7 million pixels a frame). On Wayland the list
    ended at the desktop's size. A cap at the desktop's size exists in our work folder as a diff, measured there (the
    list then ends at 1920x1200); it is not in the published state. On the real desktop's Xorg at 1920x1200 (owner's
    first session) the runtime offered the game 38 modes (39 from SDL, where xrandr lists 18 for the panel: the other
    modes come from SDL, not from the X server's list), the largest 1920x1200; the menu's own list was not recorded.
    Not compared with the original.
13. **Without a sound session manager the start hangs** (desktop rehearsal): with PipeWire but no WirePlumber, 0
    frames in 120 s; the main thread waited on a futex while SDL's PipeWire threads existed (INFERRED: inside SDL's
    PipeWire open), with no timeout.
14. **A resolution given on the command line is not saved by the game** (desktop rehearsal): after a start with
    `+r_Width 1920 +r_Height 1200`, `game.cfg` still said 1024x768; a size chosen in the menu is saved: with the
    fixed program, `game.cfg` after the run held 5120x2880 on X11 (f1) and 1920x1200 on Wayland (w1). Not compared
    with the original.
15. **A press and release inside one game frame is lost by the menu** (desktop rehearsal, synthetic input only): an
    `xdotool click` did nothing, a press of 150-200 ms works (INFERRED: the game samples the button once per frame).
    Not compared with the original.
16. **After a change of resolution in full screen the pointer stays held to the old size** (owner's first session, the
    fixed program; open in the published state; a fix is being worked on and is not in it). The game started full
    screen at its default 1024x768 and the owner chose 1920x1200 in the menu; the owner then reported that the pointer
    could not go below the save and load items of the pause menu, so OPTIONS, BACK TO MENU and QUIT could not be
    reached, and asked for the game to be closed. MEASURED in the runtime's log: the game confines the pointer with
    the same 1024x768 rectangle (448,197 to 1472,965: centred across the 1920x1200 screen, 19 points above its centre)
    before and after the change; before it, the runtime turned that into the letterboxed picture (160,0, 1600x1200 of
    the window), after the device's reset to 1920x1200 into the top left 1024x768 of the window, every time the game
    took the pointer. INFERRED, being checked: the game still takes its window to be 1024x768, because our emulated
    window keeps the size the game gave it at start, while on Windows a full-screen Direct3D 9 device resizes its
    window to the new mode at the reset. The rehearsal's logs already show it: after the change through the menu the
    runtime confined the pointer to 0,0 1024x768 of the window in f2 (X11, the cap variant) and w1 (Wayland, the fixed
    program), and to 0,60 384x288 after 5120x2880 in f1. It was not noticed then. The test driver's QUIT clicks in f2
    and w1 landed on the OPTIONS screen and were put down to a driver mistake (INFERRED now: probably this fault). A
    start with the size already saved has not been tried on the real desktop.
17. **Switching with Alt+Tab felt very unresponsive** (the owner's report, first session, the fixed program; open in
    the published state; a fix is being worked on and is not in it). The owner reported that switching with Alt+Tab
    felt very unresponsive. MEASURED in the runtime's log: 8 "host focus lost" and 7 "host focus gained" lines. While
    the window was not focused, the runtime logged a stall line (a second or more without a frame) after every single
    frame, as in the rehearsal. The runtime reads the host's events once per frame, so an event that arrives while the
    window is not focused (the focus coming back, a key) can wait until the next frame before it is handled (INFERRED
    from the two; the log stamps an event only when it is read). The focus losses themselves came while the game ran
    at its normal pace, and at each of them the pointer was freed within 3 ms of the logged loss (at 7 of the 8 in the
    same millisecond). Whether this slow pace is the game's own behaviour while it is not the active application is
    not established.
18. **Not exercised:** inland play, AI fights (the owner's session went past three enemy soldiers; how they were met
    is not recorded), vehicles, later levels (loaded only by the console's `map`: `village` twice in one run of
    merged2 and once with the fixed program); multiplayer and a client connecting to the native server; on the real
    desktop: the published desktop runner `run_desktop.sh` itself (dry-run only; the owner's session used the
    rehearsal's runner), play beyond the point the owner reached, a judgement of the sound by ear, and a start with a
    resolution already saved; a Wayland desktop session; other graphics cards; a hardware gamepad; play of
    several hours; the DX10 renderer and the 64-bit modules. Nothing was run on Windows.
19. **Not defects:** a pure white screen about 53 to 67 s after the level starts is the game's own transition (the
    original under Proton shows it); the O key shows nothing because the game's objectives key here is Tab, as its own
    prompt says.

**The desktop path, rehearsed** (desktop rehearsal, 2026-12-22, the fixed program with its libraries and modules, and
in one run, f2, a variant of it with a mode-list cap). What was exercised: SDL's x11 video driver on an X server, real
X input events, full screen on X11 and on Wayland, and SDL's pipewire and pulseaudio audio drivers playing to a null
sink. Everything in the rehearsal ran inside the sandbox, on X servers, window managers and a sound server started
there; nothing in it used the real desktop, a real audio device or a person at the controls. The owner's runner,
which holds machine-specific paths and is not published (x11, pipewire else pulseaudio, `+r_TexturesStreamPoolSize
512`; of the desktop session, only the X server's socket and authority file, the sound server's sockets and the
graphics card passed in; no network; the system's files and the work folder read-only; one folder writable), was
rehearsed in four runs; the other game runs used the engineer's own sandboxed test runners (on X11 with SDL's x11
driver; on Wayland the headless runner). The published `run_desktop.sh` starts the program outside the sandbox and
lets SDL choose its video and audio driver; it has only been dry-run.
- X11: Xvfb cannot present the Intel card's Vulkan output (no DRI3); a rootful Xwayland on a headless weston can, and
  all X11 game runs of the rehearsal and the four rehearsals of the runner used it at 1920x1200 with metacity
  (Cinnamon's muffin stops rootful Xwayland). With SDL's x11 driver in a 1280x800 window: main menu, NEW GAME, the
  intro video, the island, the free fall, the pause menu, BACK TO MENU, QUIT, status 0 at 339 s.
- Real pointer and keyboard events through the X server (XTest, no scripted input of ours): menu hover and clicks;
  in play the pointer grabbed and hidden; looking, also past the window's edge (judged from pictures, the points
  delivered not counted); W, S, A, D; firing (ammunition 40 -> 23); Escape to the pause menu with the pointer free
  and back; a loss of focus in play opens the game's own pause menu; QUIT, status 0.
- Full screen at 1920x1200 on X11 and on Wayland: a borderless window at the screen's size, the screen's mode never
  changed; a fresh profile's 1024x768 letterboxed with 160-pixel bars. With the fixed program on X11 (f1): the list
  ends at 5120x2880; choosing it was applied and kept. Focus away and back: no hang, no lost device. Minimized for
  about 3 minutes at about 1 frame per second: no hang (the restore was not done; the test driver lost the window).
  On Wayland (w1): 1920x1200 was chosen in the menu, applied and kept. On X11, choosing 1920x1200 and minimize then
  restore were shown only with a work program that adds the mode cap (the fixed program plus one runtime diff, not
  published; f2). Wayland focus changes were injected through SDL only.
- A sound server: a private PipeWire 1.0.5 with WirePlumber 0.4.17 and PipeWire-Pulse, null sink. With both SDL
  drivers the menu music (about -28 to -35 dBFS RMS), the intro video (-15 to -25), the level (-17 to -24) and the
  menus reached the sink, status 0; the level's peak reached 0 dBFS once in each run. Judged by capture only.
- The runner was rehearsed four times against a stand-in desktop in a nested sandbox: full screen to the menu and
  QUIT, a stop by its own option, and Ctrl+C twice (one wrong exit status of the runner found and fixed in it).
- The real desktop's X server, read from its own log before the owner's session, runs the modesetting driver with
  glamor on the Intel card and has the extensions Present and DRI3. Until 2026-12-24 the game had never been started
  on that desktop.

**The first session on the real desktop** (owner's first session, 2026-12-24, the fixed program `0ad97c3b...` with
its libraries and modules). MEASURED from the session's log files, except where marked.
- Started by the owner with the rehearsal's sandboxed runner, which is not published, not with `run_desktop.sh`: the
  X server's socket and authority file, the sound server's sockets and the graphics card passed into the sandbox;
  SDL's x11 video driver and pipewire audio driver; the only game argument `+r_TexturesStreamPoolSize 512`; a new
  user folder.
- The desktop: one screen at 1920x1200, 60 Hz, an X11 session with Cinnamon (the lead's note; not in the session's
  files); the sound server PipeWire 1.0.5 (as its PulseAudio interface reports; the game was given SDL's pipewire
  driver), whose default output is the machine's own sound device. The runtime offered the game 38 display modes (39
  from SDL), up to the desktop's 1920x1200; the menu's own list was not recorded.
- The game started full screen at its default 1024x768, as a borderless window at the desktop's size with the
  picture letterboxed; the screen's mode was not changed. The owner chose 1920x1200 in the menu: the device was reset
  to a 1920x1200 back buffer, and `game.cfg` at the end held 1920x1200, full screen.
- The owner played the level `island` past three enemy soldiers (the owner's report), with no scripted input, and
  wrote that "everything looks nice". That is the owner's judgement, not a measurement. FMOD started its DirectSound
  output; nothing was said about the sound in this session (not asked, not reported), so the sound has still not been
  judged by ear.
- 0 FATAL lines in the runtime's log. The session ended after about 20 minutes because the owner could not reach the
  lower menu items (item 16) and asked for the game to be closed; it was stopped with the runner's own stop option
  (SIGINT), which the runtime logs as a normal quit, and the runner's exit status was 0.
- Other work ran on the machine during the session, so no time or frame count from it is a performance figure.

## 8. What the independent checks confirmed, refuted and could not check

Confirmed (independent check, merged2):
- **No shortcut.** Every round-2 diff read in full. 948 differing bytes = 913 launcher rows + 35 relocation entries +
  0 unexplained; `d3dx9_34.dll` identical to Microsoft's file; one hook in all of the generated C, in Wine's
  `msvcr80`; the game modules' generated C byte-identical to the first merged build's. No diff answers the game with
  canned data, skips a game function or feeds the renderer or the sound system anything the game did not produce.
- **Rebuild.** The toolkit and host sources rebuilt from the recorded base plus each diff taken from its origin
  folder: identical. 71 objects not generated from the modules (runtime, bridge with its d3d9gen wrappers, host
  code) and 19 generated objects recompiled: identical. Relinked: the same
  SHA-256 `f8b7a62d...`, 124,250,880 bytes. Self-test 92 of 92 and 419 of 419; client-runtime tests 10 of 10;
  `_CIpow` 8 cases of 33 of 33; `__dllonexit` as reported.
- **Its own tests of the fixes**: code pages 83 of 83 strict vectors, the 6-channel fold-down exact per channel, no
  pad 21 of 21.
- **Its own game runs**: listed in section 3. The IDLE-BENCH-2 table matches its 7 evidence folders in every pass,
  minimum, load, status and power-limit sample count.

Refuted: no claim of the integrator about merged2. (The first check, of the first merged build, refuted one picture
description: a picture said to show a frozen menu after START GAME was entirely black.)

Answered: the objectives key (O3): Tab shows the objectives, which the integrator had not tried.

Could not check, so these rest on the integrator's runs or the tracks' only: the 20-run DirectSound series (not run
on the busy machine; the check's own fold-down test passes), the virtual pad, a click whose press and release fall
in one frame, wheel scrolling, the pause-menu save and load, the level switches, the integrator's 2560x1440-pixel
scale-2 case, the menu music's correlation and FMOD's float format, the capture-device enumeration, O4, every
performance figure (busy machine), whether the original also loses the main menu's world map, the exact sums of the
game's GetDeviceState reads when looking (run g13), and the controls beyond move, sprint, jump and fire (crouch,
prone, binoculars and the rest).

The fix of section 6 was made after that check. **The check of the fix** (fixed program `0ad97c3b...`; verdict: fit
to replace merged2 as the current client and the published state, with one risk recorded):
- Confirmed: merged2's program crashes after a drowning (2 of 2); the cause, for the 4 functions, by a scan of its own
  and by reading the generated code; the diffs reproduce the work copies and the 5 changed files hold exactly the 4
  changed functions; `x87delta` 5/5 FATAL before and 5/5 PASS after; the fixed program survives drowning, the kill
  in the sea, under water and on land, with status 0; no regression (section 6); on the idle machine a 2.0 % lower
  mean at 1280x800, inside the spread (section 4).
- Refuted: the death-crash report's sentence that the other assumed x87 effects were not seen to cause harm. They
  cause the same failure in four of five guest programs of the check, though no live instance was found in the 27
  modules (section 6).
- Could not check: that 0x3114ae40 runs at the countdown in merged2 (needs the diagnostic build); the translator's
  own effects for the 13 reading functions (needs a translation with its explanation option); whether the original
  shows a black picture at the splash or refuses F5 in the water (no Proton runs); the count of 112 (taken from the
  translator's log). The kill in the free fall was not repeated.

## 9. Clean rebuilds from the public tree

**The second clean-room build, of the fixed program, from the tree as published here** (second clean-room report).
An engineer followed [port/CLIENT.md](../../port/CLIENT.md) in a fresh work folder, with the repository's committed
files and the new files over them (801 files, hashed before the build and unchanged after it). Local copies stood in
for the downloads and the supplied files, each with its hash or commit checked; the downloads themselves were not
exercised (no network).
- Steps 0-8 ran as written, with no fix and no change to any file; step 9 (the desktop runner) as a dry run only.
  The two dependency scripts ran as written (status 0), and their new stops (a wrong DXVK or submodule commit, a
  failing SDL3 configure) were shown to work on scratch copies.
- The translation took 36 min 35 s with a peak of 12.58 GB on a shared machine; 80,458 functions, 6,685,119
  instructions, 0 discovery errors, 633 files. 694 files compiled, 0 failed.
- Identical to the work build: the toolkit tree, the 27 modules, the generated C, the bridge's wrappers, all 694
  objects, the SDL3 and DXVK libraries rebuilt from source, and the program: 124,251,200 bytes, SHA-256
  `0ad97c3b...`, bit for bit. The host sources differ exactly by the two changes made for publication (an unused
  older config left out, a count in a docstring corrected), which are thereby shown to leave the program unchanged.
- Self-test 92/92 and 419/419; byte check 948 = 913 + 35 + 0; every guest test as documented, `x87delta` 5/5.
- Nine game runs with fresh user folders and no seed, all with status 0, 0 FATAL lines and 0 DXVK error lines: the
  main menu, a level, the c02 path (ended by itself at 573.7 s), the main menu then QUIT, a level then the console's
  `quit`, the drowning runs d01 and d02 (the reload and the replayed intro; d02 ended by the console's `quit`), and
  the timedemo twice to its end. The pictures were looked at. The game's own first-start rating was class 2 (MedSpec)
  in 6 and class 3 (HighSpec) in 3 of the fresh folders.
- This was a rebuild with smoke runs, not a check of the fix.

**The first clean-room build, of merged2**, from the public tree as it was then (98 toolkit diffs, without 0091 and
0092). An engineer followed [port/CLIENT.md](../../port/CLIENT.md) in a fresh work folder, using only the repository's
committed files with the new files over them (clean-room report). Local copies stood in for the downloads and the
supplied files (the game, Wine's two DLLs, Microsoft's package, the SDL3 archive, the DXVK clone), each with its hash
or commit checked; the downloads themselves were not exercised (no network).
- Every step ran as written except the byte check, which used an undefined `$D3DX`; it passed after two `cabextract`
  lines, which CLIENT.md now has.
- The translation took 27 min 11 s with a peak of 12.58 GB on a shared machine; 80,458 functions, 6,685,119
  instructions, 0 discovery errors, 633 files. 694 files compiled, 0 failed.
- Identical to the work build: the toolkit tree, the host sources, the 27 modules, the generated C, the bridge's
  wrappers, all 694 objects, the SDL3 and DXVK libraries rebuilt from source, and the program: 124,250,880 bytes,
  SHA-256 `f8b7a62d...`, bit for bit. No folder path is compiled into it.
- Self-test 92/92 and 419/419; byte check 948 = 913 + 35 + 0; guest tests as documented.
- Game runs with fresh user folders and no seed (the game's first-time defaults, MedSpec): the main menu, a level,
  the c02 path (ended by itself with status 0 at 595.9 s), the main menu then QUIT (28.1 s) and a level then the
  console's `quit` (105.0 s), all with status 0, 0 FATAL lines and 0 DXVK error lines. The pictures were looked at.
- Not run: the desktop runner (dry run only).

## 10. Repeating the main runs

[port/CLIENT.md](../../port/CLIENT.md) has the steps from a clean machine to a built program, with the expected
results of the self-test, the byte check and the guest tests. The runs, from the staged client folder (step 8 there):

    # the main menu, 60 s, no sound
    bash scripts/run_game.sh menu 60 +s_SoundEnable 0 +r_Fullscreen 0 +r_Width 1280 +r_Height 800
    # the level from the command line, 300 s, sound captured to evidence/<stamp>-level/sdl-disk.raw
    AUDIO=disk bash scripts/run_game.sh level 300 +r_Fullscreen 0 +r_Width 1280 +r_Height 800 \
         +r_TexturesStreamPoolSize 512 +map island +hud_startPaused 0
    # the player's path from the main menu by scripted input (c02), about 600 s
    AUDIO=disk CRYCLI_INPUT=$PWD/inputs/c02-combined.txt SHOT_EVERY=5 bash scripts/run_game.sh c02 700 \
         +r_Fullscreen 0 +r_Width 1280 +r_Height 800 +r_TexturesStreamPoolSize 512 -DEVMODE

These three ran as written in both clean-room builds. The two below use the same runner with the arguments of the
work runs; they ran as written in the second clean-room build (the timedemo to its end, d02 to status 0 after the
reload):

    # the island GPU timedemo; the result is the LAST block of
    # evidence/<stamp>-bench/user/game/levels/island/benchmark_gpu.log
    SHOT_EVERY=100000 bash scripts/run_game.sh bench 900 +r_Fullscreen 0 +r_Width 1280 +r_Height 800 \
         +r_TexturesStreamPoolSize 512 -DEVMODE +map island +exec benchmark_gpu
    # a death in the water (O1): the intro is skipped, then no input, so the player drowns; the game counts down and
    # reloads its last save, then the script skips the replayed intro, looks, walks and quits by the console.
    # merged2's program stops with the FATAL here; the fixed program ends with status 0. inputs/d01-drown-reload.txt
    # is the same without the part after the reload; d03 and d04 use the console's kill in the air and in the sea.
    CRYCLI_INPUT=$PWD/inputs/d02-drown-reload-quit.txt SHOT_EVERY=5 bash scripts/run_game.sh d02 480 \
         +r_Fullscreen 0 +r_Width 1280 +r_Height 800 +r_TexturesStreamPoolSize 512 -DEVMODE +map island \
         +hud_startPaused 0

The work runs of the timedemo and of the deaths had a seeded `game.cfg` (windowed 1280x800, sys_spec 3, MotionBlur 4,
`r_VSync 1`), which is not in the repository; CLIENT.md says how to give the same values with `GAMECFG`. A timedemo
is a performance figure only on an idle machine with the conditions of section 4. Each run writes `exit.txt`
(`exit code 0` is the expected end) and its pictures to `evidence/<stamp>-TAG/shots/`.

![Free fall, Proton and native](../img/client/freefall-proton-and-native.jpg)

*The first free-fall moment of the level intro with "Land at the LZ. Activated": left, picture 43 of the original
under Proton (the game's window only; its DevMode overlay shows an FPS figure, which is not a measurement); right, the
native build, back buffer picture 013 of the independent check's START GAME run vs-start-2 (program `f8b7a62d...`).
Each half is scaled to 480x300. The two were taken at the same moment of the intro by time, not at the same frame.*
