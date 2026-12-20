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
