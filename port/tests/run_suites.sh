#!/usr/bin/env bash
# run_suites.sh: build and run the three host-side test suites against this port folder's toolkit/ and src/:
#   net    (tests/net: T1..T16, socket layer src/net)
#   winapi (tests/winapi: the Windows functions in src/winapi, with Wine's msvcr80.dll translated as a guest DLL)
#   exit   (tests/exit: 18 tests T1..T16: ExitProcess under load, abandoned locks, DLL_THREAD_DETACH, console
#          control events, a stopped completion-port waiter, a fatal error at ExitProcess, ExitThread on the main
#          thread, the watchdog; a 32-bit Windows guest built with i686-w64-mingw32-gcc, translated and linked as
#          the server is; EXIT_RUNS = how many T2 load runs, default 300; the other tests run tests/exit/run.sh's
#          routine plan)
# src/net and src/winapi are copied fresh into each suite first. The winapi suite needs Wine's msvcr80.dll:
# build/modules/msvcr80.dll (scripts/prepare_modules.sh) or DLL=<path>.
# Run inside the sandbox, from the staged port folder:  bash sbx.sh --rw "$PWD" -- bash tests/run_suites.sh
set -u
S=$(cd "$(dirname "$0")/.." && pwd)
rm -rf "$S/tests/net/src/net" "$S/tests/winapi/src/winapi"
cp -r "$S/src/net" "$S/tests/net/src/net"; cp -r "$S/src/winapi" "$S/tests/winapi/src/winapi"
export AS=$S/toolkit
export JOBS=${JOBS:-4}                # compile jobs of each build, runs at a time of the exit tests
export DLL=${DLL:-$S/build/modules/msvcr80.dll}
echo "== net"; (cd "$S/tests/net" && { bash build.sh > build.out 2>&1 || { echo build failed; tail build.out; }; }; bash run_tests.sh | tail -20)
echo "== winapi"; (cd "$S/tests/winapi" && { bash build.sh > build.out 2>&1 || { echo build failed; tail build.out; }; }; bash run_tests.sh | tail -8)
echo "== exit"; (cd "$S/tests/exit" && { bash build.sh > build.out 2>&1 || { echo build failed; tail build.out; }; }; bash run.sh "${EXIT_RUNS:-300}" | tail -22)
