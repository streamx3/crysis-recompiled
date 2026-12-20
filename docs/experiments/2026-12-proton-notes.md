# Notes 2026-12-20: play test under Proton

Observations from a play test on the same day as the runtime bake-off, with the setup of the baseline report
([2026-12-baseline-and-lift.md](2026-12-baseline-and-lift.md): GOG build 6156, Proton Experimental, DXVK
v3.2.1, Intel Meteor Lake integrated graphics). They are recorded as observed, from the player's reports, the
game's files and the logs. The play-test observations were not repeated. One benchmark pair was run
afterwards and is in its own section below.

## DirectX 9 with Wine's d3dx9_34.dll

- The game compiled some shaders at run time. Proton ships Wine's own `d3dx9_34.dll`, which compiles HLSL
  with Wine's compiler, not Microsoft's.
- The game's run-time shader list (`ShaderList.txt` in the per-user shader cache, saved before it was set
  aside) held 15 entries: 7 `Water@WaterPS` variants, 3 `FixedPipelineEmu@FPPS`, 3 `FixedPipelineEmu@FPVS`,
  1 `Vegetation@Common_ZPassPS` and 1 `ParticlesNoMat@ParticleGS` (a geometry shader; DirectX 9 has none, so
  this entry must come from a DirectX 10 run).
- DXVK logged `CreateShaderModule: Invalid PS float constant index 49`.
- The player saw water and fog render wrong under DirectX 9.

## DirectX 10

- Under DirectX 10 the player saw no water faults, heard sound, and found the game more playable than under
  DirectX 9. (The baseline report had no DirectX 10 frame: those attempts were made while the screen was
  locked.) Two play sessions under DirectX 10 (about 4 and 16 minutes) left no error line from DXVK; the
  second loaded Microsoft's `d3dx10_34.dll`.

## Microsoft's D3DX DLLs

- `scripts/baseline/install-ms-d3dx.sh` puts Microsoft's D3DX DLLs of June 2007 (`d3dx9_34.dll`,
  `d3dx10_34.dll`, `d3dcompiler_34.dll`, taken from Microsoft's "DirectX End-User Runtimes (June 2010)"
  package, which you supply or let the script fetch from Microsoft) into the Proton prefix, keeps the
  replaced files, and moves the per-user shader cache aside so the shaders are compiled again.
  `--restore` puts Wine's versions back.
- Whether this fixes the DirectX 9 water and fog in play was not yet tested by the player. The benchmark
  below is a first check.

## Benchmark pair after the D3DX install

Island GPU timedemo, 64-bit, 1920x1200 windowed, same `game.cfg` for both runs (the engine's overlay shows
"HighSpec" in each), Microsoft's D3DX DLLs in the prefix, one run each, DirectX 9 first. Power state and
background load were not controlled.

| | DirectX 9 | DirectX 10 |
|---|---|---|
| Average FPS, runs 0-3 | 32.53 / 33.96 / 33.90 / 33.96 | 42.40 / 38.23 / 38.13 / 38.15 |
| Lowest FPS (as the engine logs it) | 23.98 | 31.24 |
| Highest FPS | 43.81 | 50.13 |
| Level load | 20.43 s | 18.33 s |
| D3DX DLL loaded | `d3dx9_34.dll`: native (Microsoft's) | `d3dx10_34.dll`: native (Microsoft's) |

- In runs 1-3 DirectX 10 averages about 12% higher than DirectX 9, and its lowest value is about 30% higher.
- The DirectX 9 run compiled `Water@WaterPS` again (new file in the per-user cache) and DXVK logged no
  `Invalid PS float constant` line; its warnings were one unhandled render state and one unknown interface
  query. In the two screenshots that show the sea, the water and the distance haze look normal. Screenshots
  cannot show flicker over time, so this does not replace a play test.
- The numbers are not comparable with the baseline report's (1280x800 there).

## Launcher and benchmark harness

- The game hangs on quit from the main menu (the baseline report saw the same after a timedemo).
- The player's DirectX 9 session had no sound. The likely cause, not proven, is the benchmark harness that
  ran before it: it silenced the game with `+s_MusicVolume 0 +s_SFXVolume 0 +s_DialogVolume 0` and by muting
  its stream in the system mixer. Those cvars are saved to the user's `game.cfg`, and the mixer remembers a
  mute per application, so either can leave the next normal run silent. The engine's sound start-up lines
  were the same in the silent and the audible session. `scripts/baseline/run-bench.sh` no
  longer passes those cvars and no longer mutes by default. With `MUTE=1` it mutes the game's mixer stream
  for the run and unmutes it at the end. It also saves `game.cfg` before the run and puts it back after.
- `scripts/baseline/run-crysis-proton.sh` has two new options: `--fps` (DXVK's frame counter, DirectX 9 and
  10) and `--wine-d3dx` (force Wine's D3DX DLLs even when Microsoft's are installed, for comparison). By
  default it now prefers Microsoft's D3DX DLLs when they are in the prefix.

## Open questions

- Do Microsoft's D3DX DLLs fix the DirectX 9 water and fog in play, not only in two screenshots?
- Was the benchmark harness really the cause of the silent DirectX 9 session?
- Why does the game hang on quit?
