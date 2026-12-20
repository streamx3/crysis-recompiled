#!/usr/bin/env bash
# batch_stops.sh TAG NINT NTERM [TMIN TMAX [SEED]]: map boots stopped by a signal at a random time: NINT by
# SIGINT and NTERM by SIGTERM, each at a time drawn uniformly from TMIN..TMAX seconds (default 1..40). The plan,
# with every boot's signal and time, is written to evidence/stops-TAG.plan (random seed SEED, default 20261220).
# 4 boots at a time, each with a fresh user folder, without a build step (NOBUILD=1); then
# scripts/stops_table.py TAG > evidence/stops-TAG.md. Environment: BIN (another binary, default bin/crysis-server).
# Started from the host, like run_server.sh (which starts the sandbox itself; same SBX rule).
set -u
. "$(dirname "$0")/common.sh"
TAG=$1; NI=$2; NT=$3; TMIN=${4:-1}; TMAX=${5:-40}; RSEED=${6:-20261220}; B=${BIN:-$S/bin/crysis-server}
cd "$S"
mkdir -p evidence
python3 - "$NI" "$NT" "$TMIN" "$TMAX" "$RSEED" > "evidence/stops-$TAG.plan" <<'PY'
import random, sys
ni, nt, tmin, tmax, seed = int(sys.argv[1]), int(sys.argv[2]), float(sys.argv[3]), float(sys.argv[4]), int(sys.argv[5])
r = random.Random(seed)
plan = [('INT', round(r.uniform(tmin, tmax), 2)) for _ in range(ni)] + [('TERM', round(r.uniform(tmin, tmax), 2)) for _ in range(nt)]
r.shuffle(plan)
for i, (s, t) in enumerate(plan, 1): print(i, s, t)
PY
n=$(wc -l < "evidence/stops-$TAG.plan")
for ((i = 1; i <= n; i += 4)); do
  for ((j = i; j < i + 4 && j <= n; j++)); do
    read -r k sig t < <(sed -n "${j}p" "evidence/stops-$TAG.plan")
    SEED= SIG=$sig NOBUILD=1 TAG=$TAG-$j BIN=$B bash scripts/run_server.sh "$t" map > /dev/null 2>&1 &
  done
  wait
done
python3 scripts/stops_table.py "$TAG" > "evidence/stops-$TAG.md"
tail -1 "evidence/stops-$TAG.md"
