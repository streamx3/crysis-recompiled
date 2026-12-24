#!/usr/bin/env bash
# run_tests.sh [rt] [cp] [cipow] [onexit] [ds] [x87delta] (default: all): build and run the client's guest tests against this
# folder's toolkit/. Run INSIDE the sandbox, from the staged client folder:
#   bash sbx.sh --rw "$PWD" -- env CRYSIS_WORK="$CRYSIS_WORK" CRYSIS_CRT="$CRYSIS_CRT" bash tests/run_tests.sh
# Each guest is a small 32-bit Windows program of ours (built with i686-w64-mingw32-gcc; no game file), translated by
# toolkit/translator/recomp.py and linked with the runtime into a native harness. Wine's msvcr80.dll ($CRYSIS_CRT)
# is the guest's C runtime where it needs one, as in the client. Results printed per test; details in each test's
# runs/ folder.
#   rt      the client-runtime tests T1..T10 (heap, critical sections, SuspendThread, priority, PulseEvent, Sleep(0),
#           ExitProcess with timer and bridge threads, memory above 2 GB, usage counter); EXIT_RUNS (default 20)
#           runs of T7 and T8. Work result (merged client, 2026-12-21): TOTAL 10 pass, 0 fail.
#   cp      code pages (MultiByteToWideChar, WideCharToMultiByte and friends against vectors from Python's codecs).
#           Work result: 248 of 248 checks.
#   cipow   Wine msvcr80's _CIpow called as CryNetwork calls it (frame and stack kept), 8 cases. Work result: 33 of 33
#           checks in each.
#   onexit  __dllonexit with Microsoft's growth rule (the build config's HOOKS entry), ONEXIT_RUNS (default 50) per
#           case. Work result: walk 44/40/20 and small-block 44 50 of 50 PASS, lifo 5 of 5; walk 32 (exactly full,
#           reported only) 50 of 50 FATAL.
#   ds      DirectSound formats and fold-down through SDL's disk audio driver (never a real device); DS_RUNS (default
#           3). Needs SDL3 (scripts/deps_sdl3.sh). Sensitive to machine load (a run beside a game run failed once in
#           the work: a 300 ms gap missing in the capture).
#   x87delta  the construct behind the crash after the player's death (diff 0091): a function using a float returned
#           by a call through a pointer, called directly by a function that keeps its x87 stack in C locals, then
#           Wine msvcr80's _CIpow in CryNetwork's frame shape; X87_RUNS (default 5) runs of 3 rounds each. Work result
#           (2026-12-22): 5 of 5 PASS (15 checks each) with 0091; 5 of 5 FATAL with the toolkit before it.
set -u
D=$(cd "$(dirname "$0")" && pwd)
S=$(cd "$D/.." && pwd)
if ! { [ "${USER:-}" = player ] && [ "${HOME:-}" = /tmp ]; }; then
  echo "run this inside the sandbox: bash sbx.sh --rw \"\$PWD\" -- env CRYSIS_WORK=... CRYSIS_CRT=... bash tests/run_tests.sh" >&2; exit 2
fi
want=${*:-rt cp cipow onexit ds x87delta}
has() { case " $want " in *" $1 "*) return 0;; esac; return 1; }
if has rt || has cp || has cipow || has onexit || has x87delta; then bash "$D/make_host_src.sh" || exit 1; fi
if has rt || has cp; then
  echo "== rt build"; bash "$D/rt/build.sh" > "$S/logs/tests-rt-build.log" 2>&1 || { tail -20 "$S/logs/tests-rt-build.log"; exit 1; }
  if has cp; then echo "== cp"; bash "$D/rt/one.sh" "$D/rt/build" cp 60 -- cp; fi
  if has rt; then echo "== rt"; bash "$D/rt/run.sh" "${EXIT_RUNS:-20}" | tail -14; fi
fi
if has cipow; then
  echo "== cipow build"; bash "$D/cipow/build.sh" > "$S/logs/tests-cipow-build.log" 2>&1 || { tail -20 "$S/logs/tests-cipow-build.log"; exit 1; }
  for c in "h0 0" "h1 1" "h2 2" "a-1 1" "a-1-p24 1 p24" "a-1-deep 1 deep" "a-1-p24-deep 1 p24 deep" "a-0-p24-deep 0 p24 deep"; do
    set -- $c; n=$1; shift; bash "$D/cipow/one.sh" "$D/cipow/build" "$n" -- "$@"
  done
fi
if has onexit; then
  echo "== onexit build (HOOK=1)"; OUT=$D/onexit/build-after HOOK=1 bash "$D/onexit/build.sh" > "$S/logs/tests-onexit-build.log" 2>&1 \
    || { tail -20 "$S/logs/tests-onexit-build.log"; exit 1; }
  bash "$D/onexit/run.sh" build-after "${ONEXIT_RUNS:-50}" tree
fi
if has ds; then
  echo "== ds build"; bash "$D/ds/build.sh" > "$S/logs/tests-ds-build.log" 2>&1 || { tail -20 "$S/logs/tests-ds-build.log"; exit 1; }
  bash "$D/ds/run.sh" "${DS_RUNS:-3}"
fi
if has x87delta; then
  echo "== x87delta build"; bash "$D/x87delta/build.sh" > "$S/logs/tests-x87delta-build.log" 2>&1 \
    || { tail -20 "$S/logs/tests-x87delta-build.log"; exit 1; }
  for i in $(seq 1 "${X87_RUNS:-5}"); do bash "$D/x87delta/one.sh" "$D/x87delta/build" "run-$i" -- 3; done
fi
