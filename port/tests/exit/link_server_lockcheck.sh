#!/usr/bin/env bash
# link_server_lockcheck.sh: links bin/crysis-server-lockcheck = the server's own objects (build/obj, exactly
# the list scripts/build.py links: run that first) + tests/exit/src/lockcheck/lockcheck.c, a TEST-ONLY binary
# that checks at every ExitProcess that no stopped thread holds a host lock (one "LOCKCHECK:" log line per
# exit; see lockcheck.c). bin/crysis-server is not touched. Run inside the sandbox, from the staged port folder:
#   bash sbx.sh --rw "$PWD" -- bash tests/exit/link_server_lockcheck.sh
set -eu
S=$(cd "$(dirname "$0")/../.." && pwd)
T=$S/toolkit
gcc -std=gnu11 -O1 -w -I$S/src/port -I$T/runtime/win32 -I$T/runtime/cpu -I$S/build/gen -c $S/tests/exit/src/lockcheck/lockcheck.c -o $S/build/lockcheck.o
python3 - "$S" > $S/build/lockcheck.objs <<'PY'
import glob, os, sys
S = sys.argv[1]; T = S + '/toolkit'; OBJ = S + '/build/obj'
names = ['gen_' + os.path.basename(f)[:-2] for f in sorted(glob.glob(S + '/build/gen.new/*.c'))] + ['cpu_fpu']
names += ['rt_' + os.path.basename(f)[:-2] for f in sorted(glob.glob(T + '/runtime/win32/*.c')) if not f.endswith('/win.c')]
for d in ('winapi', 'net', 'port'):
    names += [d + '_' + os.path.basename(f)[:-2] for f in sorted(glob.glob(S + '/src/%s/*.c' % d))]
print('\n'.join('%s/%s.o' % (OBJ, n) for n in names))
PY
WRAP=""
for w in tls_thread_init tls_thread_end w_KERNEL32_EnterCriticalSection w_KERNEL32_TryEnterCriticalSection \
         w_KERNEL32_LeaveCriticalSection w_KERNEL32_CloseHandle w_KERNEL32_CancelIo w_KERNEL32_GetOverlappedResult \
         w_KERNEL32_DeviceIoControl pthread_mutex_lock pthread_mutex_unlock pthread_cond_wait pthread_cond_timedwait \
         net_process_exit; do WRAP="$WRAP -Wl,--wrap=$w"; done
gcc -rdynamic $WRAP -o $S/bin/crysis-server-lockcheck @$S/build/lockcheck.objs $S/build/lockcheck.o -pthread -lm -ldl -lz
ls -l $S/bin/crysis-server-lockcheck; sha256sum $S/bin/crysis-server-lockcheck
