#!/usr/bin/env bash
# selftest.sh: the toolkit's own self-test (tests/selftest/run.py) on the patched toolkit copy in toolkit/.
# It writes toolkit/build/selftest and builds and runs native test programs. Needs python3 with capstone and
# unicorn. Expected with the client series: 92 of 92 cases and 419 of 419 (merged client, 2026-12-21).
# Run inside the sandbox:  bash sbx.sh --rw "$PWD" -- bash scripts/selftest.sh
set -u
. "$(dirname "$0")/common.sh"
cd "$S/toolkit" && python3 tests/selftest/run.py
