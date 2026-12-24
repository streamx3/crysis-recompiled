# env.example.sh - environment for the scripts in this repository.
#
# Copy this file (for example to scripts/env.sh, which you should not commit), replace the
# placeholder values, then load it into your shell before running any script:
#   . scripts/env.sh
# Scripts that need one of these variables stop with an error message when it is unset.

# Your own Crysis installation (the folder that contains Bin32, Bin64 and Game).
# Treated as read-only: no script writes here.
export CRYSIS_GAME=/path/to/your/Crysis

# A writable work folder for game copies, logs, lifted output and other generated files.
# The Proton scripts expect a copy of the game at $CRYSIS_WORK/game (the engine writes
# Game.log into the game folder, so it should not run from your original install), and
# run-bench.sh writes its results to $CRYSIS_WORK/baseline/runs/<label>/.
export CRYSIS_WORK=/path/to/crysis-work

# PCRECOMP and CRYSIS_PROTON_BASE below are for the Proton and lift scripts only. The native
# client (port/CLIENT.md) does not use them; they may stay unset for it (scripts/bakeoff/sbx.sh
# passes PCRECOMP into the sandbox only when it is set).

# A checkout of pcrecomp (https://github.com/sp00nznet/pcrecomp). The experiment in
# docs/experiments/2026-12-baseline-and-lift.md used commit 5c61db4c98cded9c79acb5ff98dea9b907527f4b.
export PCRECOMP=/path/to/pcrecomp

# Folder holding the Proton setup used by scripts/baseline/. Expected layout:
#   $CRYSIS_PROTON_BASE/proton/ProtonExperimental      Proton (contains the 'proton' script)
#   $CRYSIS_PROTON_BASE/runtime/SteamLinuxRuntime_4    Steam Linux Runtime 4.0 (contains _v2-entry-point)
#   $CRYSIS_PROTON_BASE/prefix                         Wine prefix, created on first run (must be on a
#                                                      Linux file system such as ext4, not exFAT)
export CRYSIS_PROTON_BASE=/path/to/proton-setup

# The Python scripts need pefile and capstone (some also need lief or unicorn through pcrecomp).
# If you installed them into a private folder, add it here, for example:
# export PYTHONPATH=/path/to/pylib${PYTHONPATH:+:$PYTHONPATH}
export PYTHONDONTWRITEBYTECODE=1

# Native client (port/CLIENT.md). Uncomment and edit when you build the client. Keep every
# folder inside $CRYSIS_WORK: the sandbox (scripts/bakeoff/sbx.sh) hides /home and other drives.
# export CRYSIS_BAKE=$CRYSIS_WORK/bakeoff            # the only place the sandbox may write (default)
# export CRYSIS_CLIENT=$CRYSIS_BAKE/client           # the staged client folder (default)
# export CRYSIS_DEPS=$CRYSIS_BAKE/deps               # SDL3 and DXVK sources and installs (default)
# export TOOLKIT=$CRYSIS_WORK/tools/AntiStatic-Recomp-Toolkit   # checkout containing d25ba47
# export CRYSIS_CRT=$CRYSIS_WORK/crt-wine            # Wine's msvcr80.dll and msvcp80.dll
# export CRYSIS_DXREDIST=$CRYSIS_WORK/downloads/directx_Jun2010_redist.exe   # Microsoft's package
# export SBX_PYTHONPATH=$CRYSIS_WORK/pylib           # capstone, unicorn, pefile inside the sandbox (default)
