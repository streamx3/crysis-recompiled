#!/usr/bin/env bash
# batch.sh N SECS TAG [BIN]: N map boots of SECS seconds, 4 at a time, without a build step (NOBUILD=1), each
# with a fresh user folder (or a copy of $SEED/user when SEED is set); then summarize.sh TAG, written to
# evidence/batch-TAG.txt. Started from the host, like run_server.sh (same SBX rule).
set -u
. "$(dirname "$0")/common.sh"
N=$1; SECS=$2; TAG=$3; B=${4:-$S/bin/crysis-server}
cd "$S"
for ((i = 1; i <= N; i += 4)); do
  for ((j = i; j < i + 4 && j <= N; j++)); do
    NOBUILD=1 TAG=$TAG-$j BIN=$B bash scripts/run_server.sh "$SECS" map > /dev/null 2>&1 &
  done
  wait
done
bash scripts/summarize.sh "$TAG" > "evidence/batch-$TAG.txt"
tail -1 "evidence/batch-$TAG.txt"
