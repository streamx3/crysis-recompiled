#!/bin/bash
# mac-test.sh: one-shot host test for the Mac port of the recompiled Crysis (see scripts/mac/README.md).
#
#   bash scripts/mac/mac-test.sh [--no-download] [--help]
#
# Builds small C probes for every architecture the host can run (macOS: arm64 and x86_64 under
# Rosetta 2; Linux: the native one), runs them, compares the results with references made on Linux
# x86-64, and writes results/mac-test/<UTC stamp>-<os>-<arch>/ (summary.md + raw/). Nothing is
# installed, nothing outside the clone is written, no step stops the others, and the results folder is
# scrubbed of the home path, login and host name before the script ends. Always exits 0.
#
# Written for bash 3.2 (macOS /bin/bash) and BSD tools as well as bash 5 and GNU tools.

MACTEST_VERSION=1
# one locale for every tool: "1.25" not "1,25", plain sort order, untranslated messages
LC_ALL=C
export LC_ALL
TOOLKIT_PIN=d25ba47b3aed5440857643c29218168aae4fb567
TOOLKIT_URL_DEFAULT=https://github.com/AntAir267/AntiStatic-Recomp-Toolkit

usage() {
    cat <<'EOF'
Usage: bash scripts/mac/mac-test.sh [--no-download] [--help]

Runs the host test (about 2-3 minutes) and writes results/mac-test/<stamp>-<os>-<arch>/.
  --no-download   skip step S5's fetch of the AntiStatic Recomp Toolkit (a few MB from GitHub)
  --help          this text

Environment (for testing): MACTEST_TOOLKIT_URL (another git URL for the toolkit),
MACTEST_TOOLKIT_DIR (an existing toolkit checkout; no fetch).
Needs only the Xcode Command Line Tools (clang, otool, git) on macOS, or cc and git on Linux.
EOF
}

NO_DOWNLOAD=0
BAD_ARGS=""
for a in "$@"; do
    case "$a" in
        --no-download) NO_DOWNLOAD=1 ;;
        --help | -h) usage; exit 0 ;;
        *) BAD_ARGS="$BAD_ARGS $a" ;;
    esac
done

# ---------------------------------------------------------------- where things go
ROOT=$(cd "$(dirname "$0")/../.." 2>/dev/null && pwd -P)
if [ -z "$ROOT" ] || [ ! -d "$ROOT/scripts/mac" ]; then
    echo "mac-test: cannot find the repository root from $0; run it as: bash scripts/mac/mac-test.sh" >&2
    exit 0
fi
MAC="$ROOT/scripts/mac"
PROBES="$MAC/probes"
REF="$MAC/reference"
BUILD="$ROOT/build/mac-test"
BIN="$BUILD/bin"

OS_NAME=$(uname -s 2>/dev/null)
case "$OS_NAME" in
    Darwin) OS=macos ;;
    Linux) OS=linux ;;
    *) OS=other ;;
esac
HW_ARCH=$(uname -m 2>/dev/null)
SHELL_TRANSLATED=0
if [ "$OS" = macos ]; then
    # the hardware's architecture even when this shell itself runs under Rosetta
    if [ "$(sysctl -n hw.optional.arm64 2>/dev/null)" = 1 ]; then HW_ARCH=arm64; fi
    if [ "$(sysctl -n sysctl.proc_translated 2>/dev/null)" = 1 ]; then SHELL_TRANSLATED=1; fi
fi
case "$HW_ARCH" in
    aarch64) HW_ARCH=arm64 ;;
    amd64) HW_ARCH=x86_64 ;;
esac
STAMP=$(date -u +%Y%m%d-%H%M%S)
RES="$ROOT/results/mac-test/$STAMP-$OS-$HW_ARCH"
RAW="$RES/raw"
SECS="$BUILD/sections-$STAMP"
mkdir -p "$RAW" "$BIN" "$SECS" 2>/dev/null
if [ ! -d "$RAW" ] || [ ! -d "$SECS" ]; then
    echo "mac-test: cannot create $RES or $BUILD (read-only clone?)" >&2
    exit 0
fi
LOG="$RAW/log.txt"
: > "$LOG"
CMDLOG="$RAW/commands.txt"
: > "$CMDLOG"
START_SECONDS=$SECONDS

# ---------------------------------------------------------------- helpers
say() {
    printf '%s\n' "$*"
    printf '%s\n' "$*" >> "$LOG"
}

oneline() { # oneline FILE: the first line, short, for KEY=VALUE values
    if [ -f "$1" ]; then head -n 1 "$1" 2>/dev/null | tr -d '\r' | cut -c1-200; fi
}

firstlines() { # firstlines FILE N: the first N lines joined with " | "
    if [ -f "$1" ]; then head -n "$2" "$1" 2>/dev/null | tr -d '\r' | cut -c1-200 | tr '\n' '|' | sed 's/|$//; s/|/ | /g'; fi
}

SEC=/dev/null
kv() { # kv KEY VALUE: a KEY=VALUE line in the current step's section
    local v
    v=$(printf '%s' "$2" | tr '\n\r' '  ')
    printf '%s=%s\n' "$1" "$v" >> "$SEC"
}
note() { # note TEXT: a plain-English sentence in the current section
    printf 'NOTE %s\n' "$*" >> "$SEC"
}
getkv() { # getkv KEY: the last value recorded for KEY in any section ("" if none)
    cat "$SECS"/*.kv 2>/dev/null | grep "^$1=" | tail -n 1 | cut -d= -f2-
}

# run_limited SECONDS OUTFILE CMD...: run CMD with stdout+stderr to OUTFILE, killed after SECONDS.
# Returns CMD's exit code (128+signal when killed). Logged to commands.txt.
run_limited() {
    local secs=$1 out=$2 pid wd rc
    shift 2
    "$@" > "$out" 2>&1 < /dev/null &
    pid=$!
    (
        i=0
        while [ $i -lt "$secs" ]; do
            sleep 1
            kill -0 "$pid" 2>/dev/null || exit 0
            i=$((i + 1))
        done
        kill -TERM "$pid" 2>/dev/null
        sleep 2
        kill -KILL "$pid" 2>/dev/null
    ) > /dev/null 2>&1 &
    wd=$!
    wait "$pid"
    rc=$?
    kill "$wd" 2>/dev/null
    wait "$wd" 2>/dev/null
    printf 'rc=%s\t%s\n' "$rc" "$*" >> "$CMDLOG"
    return $rc
}

rc_text() { # rc_text RC: "0", "1", "signal 11 (SEGV)", ...
    local rc=$1 s
    if [ "$rc" -gt 128 ] 2>/dev/null; then
        s=$((rc - 128))
        case $s in
            4) printf 'signal 4 (ILL)' ;;
            5) printf 'signal 5 (TRAP)' ;;
            6) printf 'signal 6 (ABRT)' ;;
            7) printf 'signal 7 (BUS on Linux)' ;;
            9) printf 'signal 9 (KILL: killed by the kernel, the watchdog or code signing)' ;;
            10) printf 'signal 10 (BUS on macOS)' ;;
            11) printf 'signal 11 (SEGV)' ;;
            14) printf 'signal 14 (ALRM: the probe hung for 60 s)' ;;
            15) printf 'signal 15 (TERM: the watchdog)' ;;
            *) printf 'signal %s' "$s" ;;
        esac
    elif [ "$rc" = 126 ]; then
        printf '126 (could not execute: refused by the kernel or wrong CPU type)'
    elif [ "$rc" = 127 ]; then
        printf '127 (command not found)'
    else
        printf '%s' "$rc"
    fi
}

# ---------------------------------------------------------------- the compiler
CC=""
HAVE_CC=0
HAVE_CLT=0
ARCHES=""
COMMON="-O1 -std=gnu11 -Wall -Wextra"
NATIVE_ARCH=$HW_ARCH

detect_compiler() {
    if [ "$OS" = macos ]; then
        # xcode-select -p can name a folder that was deleted since: then the /usr/bin shims still
        # open the install dialog, so the folder must exist too
        if xcode-select -p > /dev/null 2>&1 && [ -d "$(xcode-select -p 2>/dev/null)" ]; then
            HAVE_CLT=1
            if command -v clang > /dev/null 2>&1; then
                CC=clang
                HAVE_CC=1
            fi
        fi
        if [ "$HW_ARCH" = arm64 ]; then ARCHES="arm64 x86_64"; else ARCHES="x86_64"; fi
    else
        HAVE_CLT=1
        if command -v cc > /dev/null 2>&1; then
            CC=cc
            HAVE_CC=1
        elif command -v gcc > /dev/null 2>&1; then
            CC=gcc
            HAVE_CC=1
        elif command -v clang > /dev/null 2>&1; then
            CC=clang
            HAVE_CC=1
        fi
        ARCHES="$HW_ARCH"
    fi
}

# build NAME ARCH OUTBIN SRC [FLAGS...]: compile one probe; log in raw/build-NAME.txt; returns cc's rc
build() {
    local name=$1 arch=$2 out=$3 src=$4 rc
    shift 4
    rm -f "$out"
    if [ "$HAVE_CC" != 1 ]; then
        printf 'no compiler\n' > "$RAW/build-$name.txt"
        return 127
    fi
    if [ "$OS" = macos ]; then
        run_limited 120 "$RAW/build-$name.txt" "$CC" -arch "$arch" $COMMON -o "$out" "$src" "$@"
    else
        run_limited 120 "$RAW/build-$name.txt" "$CC" $COMMON -o "$out" "$src" "$@"
    fi
    rc=$?
    [ -f "$out" ] || { [ $rc = 0 ] && rc=1; }
    return $rc
}

can_run_arch() { # can_run_arch ARCH: false only when ARCH surely cannot run here (x86_64 without Rosetta)
    if [ "$1" = x86_64 ] && [ "$OS" = macos ] && [ "$HW_ARCH" = arm64 ]; then
        [ "$(getkv ROSETTA_INSTALLED)" = no ] && return 1
    fi
    return 0
}

arch_label() { # what the summary calls a run of ARCH on this host
    if [ "$1" = x86_64 ] && [ "$OS" = macos ] && [ "$HW_ARCH" = arm64 ]; then printf 'x86_64 under Rosetta 2'; else printf '%s native' "$1"; fi
}

# compare_ref REF NEW DIFFOUT SKIP_PREFIX: name-by-name comparison of "name: value" lines.
# Writes DIFFOUT ("DIFF name ref=... got=...") and prints the number of reference lines compared.
compare_ref() {
    awk -v skip="$4" '
        function key(s) { return substr(s, 1, index(s, ": ") - 1) }
        function val(s) { return substr(s, index(s, ": ") + 2) }
        FNR == NR {
            if ($0 ~ /^#/ || index($0, ": ") == 0) next
            k = key($0)
            if (skip != "" && index(k, skip) == 1) next
            if (!(k in ref)) order[++n] = k
            ref[k] = val($0)
            next
        }
        index($0, ": ") > 0 && $0 !~ /^RESULT / {
            k = key($0)
            if (skip != "" && index(k, skip) == 1) next
            if (!(k in got)) gorder[++m] = k
            got[k] = val($0)
        }
        END {
            for (i = 1; i <= n; i++) {
                k = order[i]
                if (!(k in got)) print "DIFF " k " ref=" ref[k] " got=<missing>"
                else if (got[k] != ref[k]) print "DIFF " k " ref=" ref[k] " got=" got[k]
            }
            # lines only the new output has (for example x87.trans.fptan_pushed_not_one)
            for (i = 1; i <= m; i++) {
                k = gorder[i]
                if (!(k in ref)) print "DIFF " k " ref=<missing> got=" got[k]
            }
            print n > "/dev/stderr"
        }' "$1" "$2" 2>&1 > "$3"
}

count_prefix() { # count_prefix DIFFFILE PREFIX...: number of DIFF lines whose name starts with any PREFIX
    local f=$1 n=0 p c
    shift
    for p in "$@"; do
        c=$(grep -c "^DIFF $p" "$f" 2>/dev/null)
        n=$((n + ${c:-0}))
    done
    printf '%s' "$n"
}

# ---------------------------------------------------------------- S0 system
step_S0() {
    local f v
    f="$RAW/s0-system.txt"
    : > "$f"
    kv MACTEST_VERSION "$MACTEST_VERSION"
    kv OS "$OS"
    kv HW_ARCH "$HW_ARCH"
    kv UNAME_M "$(uname -m 2>/dev/null)"
    kv UNAME_SR "$(uname -s -r 2>/dev/null)"
    [ -n "$BAD_ARGS" ] && kv IGNORED_ARGS "$BAD_ARGS"
    kv NO_DOWNLOAD "$NO_DOWNLOAD"
    if [ "$OS" = macos ]; then
        kv MACOS_VERSION "$(sw_vers -productVersion 2>/dev/null)"
        kv MACOS_BUILD "$(sw_vers -buildVersion 2>/dev/null)"
        kv CPU "$(sysctl -n machdep.cpu.brand_string 2>/dev/null)"
        v=$(sysctl -n hw.memsize 2>/dev/null)
        [ -n "$v" ] && kv MEM_GB "$((v / 1073741824))"
        kv CORES_PHYSICAL "$(sysctl -n hw.physicalcpu 2>/dev/null)"
        kv CORES_LOGICAL "$(sysctl -n hw.logicalcpu 2>/dev/null)"
        kv CORES_PERF "$(sysctl -n hw.perflevel0.physicalcpu 2>/dev/null)"
        kv CORES_EFFICIENCY "$(sysctl -n hw.perflevel1.physicalcpu 2>/dev/null)"
        kv PAGESIZE "$(sysctl -n hw.pagesize 2>/dev/null)"
        kv SHELL_TRANSLATED "$SHELL_TRANSLATED"
        kv HW_OPTIONAL_ARM64 "$(sysctl -n hw.optional.arm64 2>/dev/null)"
        kv CLT_INSTALLED "$HAVE_CLT"
        if [ "$HAVE_CLT" = 1 ]; then
            kv CLT_PATH "$(xcode-select -p 2>/dev/null)"
        fi
        # displays: only the resolution, chipset and Metal lines
        if command -v system_profiler > /dev/null 2>&1; then
            run_limited 40 "$BUILD/sp-displays.tmp" system_profiler SPDisplaysDataType
            grep -E 'Resolution|Chipset Model|Metal' "$BUILD/sp-displays.tmp" 2>/dev/null | sed 's/^ *//' > "$RAW/s0-displays.txt"
            rm -f "$BUILD/sp-displays.tmp"
            kv DISPLAY_LINES "$(tr '\n' ';' < "$RAW/s0-displays.txt" | sed 's/;$//')"
        fi
    else
        if [ -r /etc/os-release ]; then
            kv OS_PRETTY "$(grep '^PRETTY_NAME=' /etc/os-release | head -n 1 | cut -d= -f2- | tr -d '"')"
        fi
        kv CPU "$(grep -m 1 'model name' /proc/cpuinfo 2>/dev/null | cut -d: -f2- | sed 's/^ *//')"
        v=$(grep MemTotal /proc/meminfo 2>/dev/null | awk '{print $2}')
        [ -n "$v" ] && kv MEM_GB "$((v / 1048576))"
        kv CORES_LOGICAL "$(getconf _NPROCESSORS_ONLN 2>/dev/null)"
        kv PAGESIZE "$(getconf PAGESIZE 2>/dev/null)"
    fi
    kv GETCONF_PAGESIZE "$(getconf PAGESIZE 2>/dev/null)"
    kv HAVE_CC "$HAVE_CC"
    kv CC "$CC"
    kv ARCHES "$ARCHES"
    if [ "$HAVE_CC" = 1 ]; then
        run_limited 30 "$RAW/s0-cc-version.txt" "$CC" --version
        kv CC_VERSION "$(oneline "$RAW/s0-cc-version.txt")"
    fi

    # Rosetta 2: build a tiny x86_64 program and run it
    if [ "$OS" = macos ] && [ "$HW_ARCH" = arm64 ]; then
        if [ -f /Library/Apple/usr/share/rosetta/rosetta ]; then kv ROSETTA_FILE present; else kv ROSETTA_FILE absent; fi
        if [ "$HAVE_CC" = 1 ]; then
            printf '#include <stdio.h>\nint main(void) { printf("hello from x86_64\\n"); return 0; }\n' > "$BUILD/hello.c"
            if build hello-x86_64 x86_64 "$BIN/hello-x86_64" "$BUILD/hello.c"; then
                run_limited 60 "$RAW/s0-rosetta-run.txt" "$BIN/hello-x86_64"
                v=$?
                kv ROSETTA_RUN_RC "$(rc_text $v)"
                kv ROSETTA_RUN_OUTPUT "$(oneline "$RAW/s0-rosetta-run.txt")"
                if [ $v = 0 ] && grep -q 'hello from x86_64' "$RAW/s0-rosetta-run.txt"; then
                    kv ROSETTA_INSTALLED yes
                elif grep -qi 'bad cpu type' "$RAW/s0-rosetta-run.txt" || [ $v = 126 ] || [ $v = 86 ]; then
                    kv ROSETTA_INSTALLED no
                    note "Rosetta 2 is not installed: the x86_64 runs are left out. To install it (not done by this script): softwareupdate --install-rosetta --agree-to-license"
                else
                    kv ROSETTA_INSTALLED unknown
                fi
            else
                kv ROSETTA_INSTALLED unknown
                kv ROSETTA_BUILD_FAIL "$(firstlines "$RAW/build-hello-x86_64.txt" 3)"
            fi
        else
            kv ROSETTA_INSTALLED unknown
        fi
    else
        kv ROSETTA_INSTALLED n/a
    fi

    # tools for later planning: yes/no (+ version)
    tool_version() { # tool_version KEY CMD ARGS...: KEY=yes (first line) / no
        local key=$1 c=$2
        shift 2
        if command -v "$c" > /dev/null 2>&1; then
            run_limited 30 "$BUILD/tool.tmp" "$c" "$@"
            kv "$key" "yes $(grep -v '^ *$' "$BUILD/tool.tmp" | head -n 1 | cut -c1-120)"
        else
            kv "$key" no
        fi
    }
    # brew runs git when it starts: without the Command Line Tools that is the stub with its dialog
    if [ "$OS" = macos ] && [ "$HAVE_CLT" != 1 ]; then
        kv TOOL_BREW "not checked (no Command Line Tools)"
    else
        tool_version TOOL_BREW brew --version
    fi
    tool_version TOOL_CMAKE cmake --version
    tool_version TOOL_NINJA ninja --version
    tool_version TOOL_PKG_CONFIG pkg-config --version
    # without the Command Line Tools, /usr/bin/python3 and /usr/bin/git are stubs that open an
    # install dialog: only call them when xcode-select -p works
    v=$(command -v python3 2>/dev/null)
    if [ -n "$v" ] && { [ "$HAVE_CLT" = 1 ] || [ "$v" != /usr/bin/python3 ]; }; then
        tool_version TOOL_PYTHON3 python3 --version
    else
        kv TOOL_PYTHON3 "no (or only the Command Line Tools stub)"
    fi
    v=$(command -v git 2>/dev/null)
    if [ -n "$v" ] && { [ "$HAVE_CLT" = 1 ] || [ "$v" != /usr/bin/git ]; }; then
        tool_version TOOL_GIT git --version
    else
        kv TOOL_GIT "no (or only the Command Line Tools stub)"
    fi
    if command -v pkg-config > /dev/null 2>&1; then
        v=$(pkg-config --modversion sdl3 2>/dev/null)
        if [ -n "$v" ]; then kv LIB_SDL3 "yes $v"; else kv LIB_SDL3 no; fi
        v=$(pkg-config --modversion sdl2 2>/dev/null)
        if [ -n "$v" ]; then kv LIB_SDL2 "yes $v"; else kv LIB_SDL2 no; fi
    else
        kv LIB_SDL3 "unknown (no pkg-config)"
        kv LIB_SDL2 "unknown (no pkg-config)"
    fi
    if command -v vulkaninfo > /dev/null 2>&1; then
        run_limited 30 "$BUILD/tool.tmp" vulkaninfo --summary
        v=$(grep -m 1 -i 'Vulkan Instance Version' "$BUILD/tool.tmp" | sed 's/^ *//')
        kv TOOL_VULKANINFO "yes $v"
        grep -E -i 'deviceName|driverName|apiVersion|driverInfo' "$BUILD/tool.tmp" 2>/dev/null | sed 's/^ *//' | head -n 12 > "$RAW/s0-vulkan.txt"
    else
        kv TOOL_VULKANINFO no
    fi
    if [ "$OS" = macos ]; then
        if [ "$HAVE_CLT" = 1 ] && command -v brew > /dev/null 2>&1; then
            run_limited 30 "$BUILD/tool.tmp" brew --prefix
            v=$(head -n 1 "$BUILD/tool.tmp")
            if [ -n "$v" ] && [ -f "$v/lib/libMoltenVK.dylib" ]; then kv LIB_MOLTENVK "yes (brew)"; else kv LIB_MOLTENVK "no (not in brew's lib)"; fi
        else
            kv LIB_MOLTENVK "unknown (no brew)"
        fi
        if [ -d /Applications/CrossOver.app ]; then kv APP_CROSSOVER yes; else kv APP_CROSSOVER no; fi
        if [ -d /Applications/Whisky.app ]; then kv APP_WHISKY yes; else kv APP_WHISKY no; fi
    fi
    tool_version TOOL_WINE wine --version
    tool_version TOOL_WINE64 wine64 --version
    if command -v gameportingtoolkit > /dev/null 2>&1; then kv TOOL_GAMEPORTINGTOOLKIT yes; else kv TOOL_GAMEPORTINGTOOLKIT no; fi
    rm -f "$BUILD/tool.tmp"
    grep -v '^NOTE ' "$SEC" > "$f" 2>/dev/null
    note "The host, its compiler and the tools a later port could use."
}

# ---------------------------------------------------------------- S1 low memory
# lowmap_variant NAME ARCH [LINKFLAGS...]: build, inspect and run one variant; records LOWMAP_<NAME>_*
lowmap_variant() {
    local name=$1 arch=$2 key b rc res
    shift 2
    key=$(printf '%s' "$name" | tr 'a-z-' 'A-Z_')
    b="$BIN/lowmap-$name"
    build "lowmap-$name" "$arch" "$b" "$PROBES/lowmap.c" "$@"
    rc=$?
    if [ "$OS" = macos ]; then kv "LOWMAP_${key}_FLAGS" "-arch $arch $*"; else kv "LOWMAP_${key}_FLAGS" "native $*"; fi
    kv "LOWMAP_${key}_LINK" "$rc"
    if [ $rc != 0 ]; then
        kv "LOWMAP_${key}_LINK_MSG" "$(firstlines "$RAW/build-lowmap-$name.txt" 3)"
        kv "LOWMAP_${key}_RUN" "not-run (did not build)"
        return 1
    fi
    if [ "$OS" = macos ] && command -v otool > /dev/null 2>&1; then
        otool -l "$b" > "$BUILD/otool.tmp" 2>&1
        kv "LOWMAP_${key}_PAGEZERO" "$(awk '/segname __PAGEZERO/ { f = 1 } f && /vmsize/ { print $2; exit }' "$BUILD/otool.tmp")"
        kv "LOWMAP_${key}_TEXT_VMADDR" "$(awk '/segname __TEXT/ { f = 1 } f && /vmaddr/ { print $2; exit }' "$BUILD/otool.tmp")"
        rm -f "$BUILD/otool.tmp"
    fi
    if ! can_run_arch "$arch"; then
        kv "LOWMAP_${key}_RUN" "not-run (no Rosetta)"
        return 1
    fi
    run_limited 90 "$RAW/lowmap-$name.txt" "$b"
    rc=$?
    kv "LOWMAP_${key}_RUN" "$(rc_text $rc)"
    res=$(grep '^RESULT lowmap' "$RAW/lowmap-$name.txt" | tail -n 1)
    if [ -n "$res" ]; then
        kv "LOWMAP_${key}_RESULT" "$res"
    else
        kv "LOWMAP_${key}_RESULT" "none"
        kv "LOWMAP_${key}_OUTPUT" "$(firstlines "$RAW/lowmap-$name.txt" 3)"
    fi
    kv "LOWMAP_${key}_RESERVE_GAME" "$(sed -n 's/^reserve_game [^:]*: //p' "$RAW/lowmap-$name.txt" | head -n 1)"
    kv "LOWMAP_${key}_IMAGE" "$(grep '^code_near' "$RAW/lowmap-$name.txt" | head -n 1)"
    # the addresses the game's modules and Windows' shared page need
    kv "LOWMAP_${key}_NEED" "$(grep -c -E '^addr 0x(00400000|10000000|20000000|30000000|39000000|60000000|70000000|7ffe0000): HIT' "$RAW/lowmap-$name.txt")/8"
    [ $rc = 0 ] && [ -n "$res" ] && return 0
    return 1
}

lowmap_verdict() { # lowmap_verdict NAME...: yes / partial / no / not-run over the variants given
    local best=not-run n need res
    for n in "$@"; do
        res=$(getkv "LOWMAP_${n}_RESULT")
        need=$(getkv "LOWMAP_${n}_NEED")
        [ -z "$res" ] && continue
        [ "$res" = none ] && { [ "$best" = not-run ] && best=no; continue; }
        if [ "$need" = 8/8 ] && printf '%s' "$res" | grep -q 'reserve2g=ok'; then
            best=yes
        elif [ "$best" != yes ] && { [ "${need%%/*}" -gt 0 ] 2>/dev/null || printf '%s' "$res" | grep -q 'reserve2g=ok'; }; then
            best=partial
        elif [ "$best" = not-run ]; then
            best=no
        fi
    done
    printf '%s' "$best"
}

prot4k_of() { # prot4k_of NAME...: the prot4k= of the first variant that ran
    local n p
    for n in "$@"; do
        p=$(getkv "LOWMAP_${n}_RESULT" | sed -n 's/.*prot4k=\([a-z-]*\).*/\1/p')
        [ -n "$p" ] && { printf '%s' "$p"; return; }
    done
    printf 'not-run'
}

step_S1() {
    if [ "$HAVE_CC" != 1 ]; then
        kv LOWMEM_ARM64_NATIVE not-run
        kv LOWMEM_X86_64_ROSETTA not-run
        note "Skipped: no C compiler."
        return 0
    fi
    if [ "$OS" = macos ]; then
        # Variants: the default link (a 4 GB __PAGEZERO); a small __PAGEZERO; the same with the
        # program's own image kept at 4 GB ("high"); and "reserve": a zero-fill segment of the
        # program's own over 0x00010000..0x7FFFFFFF, mapped by the kernel at start (lowmap.c).
        if [ "$HW_ARCH" = arm64 ]; then
            lowmap_variant arm64-default arm64
            lowmap_variant arm64-pz4000 arm64 -Wl,-pagezero_size,0x4000 ||
                { lowmap_variant arm64-pz1000 arm64 -Wl,-pagezero_size,0x1000; lowmap_variant arm64-pz10000 arm64 -Wl,-pagezero_size,0x10000; }
            lowmap_variant arm64-pz4000-high arm64 -Wl,-pagezero_size,0x4000 -Wl,-image_base,0x100000000
            lowmap_variant arm64-pz4000-reserve arm64 -DLOWRES_STATIC -Wl,-pagezero_size,0x4000 -Wl,-image_base,0x100000000 -Wl,-segaddr,MACTEST_LOW,0x10000
        fi
        lowmap_variant x86_64-default x86_64
        lowmap_variant x86_64-pz1000 x86_64 -Wl,-pagezero_size,0x1000
        lowmap_variant x86_64-pz1000-high x86_64 -Wl,-pagezero_size,0x1000 -Wl,-image_base,0x100000000
        lowmap_variant x86_64-pz1000-reserve x86_64 -DLOWRES_STATIC -Wl,-pagezero_size,0x1000 -Wl,-image_base,0x100000000 -Wl,-segaddr,MACTEST_LOW,0x10000
        if [ "$HW_ARCH" = arm64 ]; then
            kv LOWMEM_ARM64_NATIVE "$(lowmap_verdict ARM64_DEFAULT ARM64_PZ4000 ARM64_PZ1000 ARM64_PZ10000 ARM64_PZ4000_HIGH)"
            kv LOWMEM_ARM64_RESERVED "$(lowmap_verdict ARM64_PZ4000_RESERVE)"
            kv LOWMEM_X86_64_ROSETTA "$(lowmap_verdict X86_64_DEFAULT X86_64_PZ1000 X86_64_PZ1000_HIGH)"
            kv LOWMEM_X86_64_ROSETTA_RESERVED "$(lowmap_verdict X86_64_PZ1000_RESERVE)"
            kv PROT4K_ARM64 "$(prot4k_of ARM64_PZ4000 ARM64_PZ1000 ARM64_PZ10000 ARM64_PZ4000_HIGH ARM64_PZ4000_RESERVE ARM64_DEFAULT)"
            kv PROT4K_X86_64_ROSETTA "$(prot4k_of X86_64_PZ1000 X86_64_PZ1000_HIGH X86_64_PZ1000_RESERVE X86_64_DEFAULT)"
        else
            kv LOWMEM_ARM64_NATIVE not-run
            kv LOWMEM_X86_64_ROSETTA not-run
            kv LOWMEM_NATIVE "$(lowmap_verdict X86_64_DEFAULT X86_64_PZ1000 X86_64_PZ1000_HIGH)"
            kv LOWMEM_NATIVE_RESERVED "$(lowmap_verdict X86_64_PZ1000_RESERVE)"
            kv PROT4K_NATIVE "$(prot4k_of X86_64_PZ1000 X86_64_PZ1000_HIGH X86_64_PZ1000_RESERVE X86_64_DEFAULT)"
        fi
    else
        lowmap_variant "$NATIVE_ARCH-native" "$NATIVE_ARCH"
        local k
        k=$(printf '%s' "$NATIVE_ARCH-native" | tr 'a-z-' 'A-Z_')
        kv LOWMEM_ARM64_NATIVE not-run
        kv LOWMEM_X86_64_ROSETTA not-run
        kv LOWMEM_NATIVE "$(lowmap_verdict "$k")"
        kv PROT4K_NATIVE "$(prot4k_of "$k")"
    fi
    note "Can the game's 32-bit addresses (0x00400000-0x7FFE0000) be mapped as they are: yes means all 8 needed addresses and the whole low 2 GB reservation worked."
    note "A partial verdict with RESERVE_GAME=ok means only the area below 0x00400000 was taken, for example by the probe's own image (IMAGE shows where it was put)."
    note "The _RESERVED verdicts are for the variant whose own zero-fill segment covers 0x00010000-0x7FFFFFFF from the start: yes means that range was usable in place and a piece could be released and mapped again."
}

# ---------------------------------------------------------------- S2 floating point
step_S2() {
    local arch rc ref diff n
    if [ "$HAVE_CC" != 1 ]; then note "Skipped: no C compiler."; kv FP_RUN not-run; return 0; fi
    for arch in $ARCHES; do
        if ! build "fp-$arch" "$arch" "$BIN/fp-$arch" "$PROBES/fp.c" -lm; then
            kv "FP_${arch}_BUILD" "fail: $(firstlines "$RAW/build-fp-$arch.txt" 3)"
            continue
        fi
        kv "FP_${arch}_BUILD" ok
        if ! can_run_arch "$arch"; then kv "FP_${arch}_RUN" "not-run (no Rosetta)"; continue; fi
        run_limited 90 "$RAW/fp-$arch.txt" "$BIN/fp-$arch"
        rc=$?
        kv "FP_${arch}_RUN" "$(rc_text $rc)"
        kv "FP_${arch}_LINES" "$(grep -c ': ' "$RAW/fp-$arch.txt")"
        kv "FP_${arch}_SIZEOF_LONG_DOUBLE" "$(sed -n 's/^info.sizeof_long_double: //p' "$RAW/fp-$arch.txt")"
    done
    ref="$REF/fp-x86_64.txt"
    if [ ! -f "$RAW/fp-x86_64.txt" ]; then
        kv FP_COMPARED "no (no x86_64 run)"
    elif [ ! -f "$ref" ]; then
        kv FP_COMPARED "no (no reference file)"
    else
        diff="$RAW/fp-x86_64-diff.txt"
        n=$(compare_ref "$ref" "$RAW/fp-x86_64.txt" "$diff" "")
        kv FP_COMPARED "yes, $(arch_label x86_64) against the Linux x86-64 reference"
        kv FP_LINES "$n"
        kv FP_DIFF "$(grep -c '^DIFF' "$diff")"
        kv FP_BASIC_DIFF "$(count_prefix "$diff" basic. x87.basic. info.)"
        kv FP_PC_DIFF "$(count_prefix "$diff" x87.pc.)"
        kv FP_RC_DIFF "$(count_prefix "$diff" x87.rc.)"
        kv FP_SW_DIFF "$(count_prefix "$diff" x87.sw.)"
        kv FP_TRANS_DIFF "$(count_prefix "$diff" x87.trans.)"
        grep -v '^DIFF x87.trans.' "$diff" | head -n 40 > "$BUILD/fpd.tmp"
        if [ -s "$BUILD/fpd.tmp" ]; then
            printf 'LIST FP differing lines (not transcendental; up to 40):\n' >> "$SEC"
            sed 's/^/LIST   /' "$BUILD/fpd.tmp" >> "$SEC"
        fi
        grep '^DIFF x87.trans.' "$diff" | head -n 40 > "$BUILD/fpd.tmp"
        if [ -s "$BUILD/fpd.tmp" ]; then
            printf 'LIST FP differing transcendental lines (last bits may differ between CPUs; up to 40):\n' >> "$SEC"
            sed 's/^/LIST   /' "$BUILD/fpd.tmp" >> "$SEC"
        fi
        rm -f "$BUILD/fpd.tmp"
    fi
    note "Bit patterns of long double and x87 results (precision control, rounding control, status flags, transcendentals) compared with real x86-64 hardware; 0 differences means the x87 arithmetic is exact."
}

# ---------------------------------------------------------------- S3 SSE
step_S3() {
    local rc ref diff n arch=x86_64
    if [ "$HAVE_CC" != 1 ]; then note "Skipped: no C compiler."; kv SSE_RUN not-run; return 0; fi
    case " $ARCHES " in *" x86_64 "*) ;; *) kv SSE_RUN "not-run (no x86_64 target)"; return 0 ;; esac
    if build sse-x86_64 x86_64 "$BIN/sse-x86_64" "$PROBES/sse.c" -msse4.2; then
        kv SSE_BUILD ok
        if can_run_arch x86_64; then
            run_limited 90 "$RAW/sse-x86_64.txt" "$BIN/sse-x86_64"
            rc=$?
            kv SSE_RUN "$(rc_text $rc)"
            kv SSE_CPU_VENDOR "$(sed -n 's/^info.cpuid.vendor: //p' "$RAW/sse-x86_64.txt")"
            kv SSE_CPU_BRAND "$(sed -n 's/^info.cpuid.brand: //p' "$RAW/sse-x86_64.txt")"
            for n in sse3 ssse3 sse41 sse42 popcnt avx avx2 fma f16c bmi2; do
                kv "CPUID_$(printf '%s' "$n" | tr 'a-z' 'A-Z')" "$(sed -n "s/^info.cpuid.$n: //p" "$RAW/sse-x86_64.txt")"
            done
        else
            kv SSE_RUN "not-run (no Rosetta)"
        fi
    else
        kv SSE_BUILD "fail: $(firstlines "$RAW/build-sse-x86_64.txt" 3)"
    fi
    ref="$REF/sse-x86_64.txt"
    if [ -f "$RAW/sse-x86_64.txt" ] && [ -f "$ref" ]; then
        diff="$RAW/sse-x86_64-diff.txt"
        n=$(compare_ref "$ref" "$RAW/sse-x86_64.txt" "$diff" info.)
        kv SSE_LINES "$n"
        kv SSE_DIFF "$(grep -c '^DIFF sse\.sse' "$diff")"
        kv SSE_MXCSR_DIFF "$(count_prefix "$diff" sse.mxcsr.)"
        kv SSE_APPROX_DIFF "$(count_prefix "$diff" sse.approx.)"
        if [ -s "$diff" ]; then
            printf 'LIST SSE differing lines (up to 40):\n' >> "$SEC"
            head -n 40 "$diff" | sed 's/^/LIST   /' >> "$SEC"
        fi
    else
        kv SSE_COMPARED "no (no run or no reference)"
    fi
    # AVX2 in a program of its own, only when cpuid says so
    if [ "$(getkv CPUID_AVX2)" = 1 ]; then
        if build avx2-x86_64 x86_64 "$BIN/avx2-x86_64" "$PROBES/avx2.c" -mavx2; then
            run_limited 60 "$RAW/avx2-x86_64.txt" "$BIN/avx2-x86_64"
            rc=$?
            kv AVX2_RUN "$(rc_text $rc)"
            kv AVX2_RESULT "$(grep '^RESULT' "$RAW/avx2-x86_64.txt" | tail -n 1)"
            if [ -f "$REF/avx2-x86_64.txt" ] && grep -q '^RESULT avx2 done' "$RAW/avx2-x86_64.txt"; then
                compare_ref "$REF/avx2-x86_64.txt" "$RAW/avx2-x86_64.txt" "$RAW/avx2-x86_64-diff.txt" "" > /dev/null
                kv AVX2_DIFF "$(grep -c '^DIFF' "$RAW/avx2-x86_64-diff.txt")"
            fi
        else
            kv AVX2_BUILD "fail: $(firstlines "$RAW/build-avx2-x86_64.txt" 3)"
        fi
    else
        kv AVX2_RUN "not-run (cpuid reports no AVX2)"
    fi
    # an x86 intrinsics header in a native arm64 build (expected to fail)
    if [ "$OS" = macos ] && [ "$HW_ARCH" = arm64 ]; then
        printf '#include <immintrin.h>\nint f(void) { __m128 a = _mm_set1_ps(1.0f); return _mm_cvtss_si32(a); }\nint main(void) { return f() - 1; }\n' > "$BUILD/immintrin-arm64.c"
        run_limited 60 "$RAW/immintrin-arm64.txt" "$CC" -arch arm64 -fsyntax-only "$BUILD/immintrin-arm64.c"
        rc=$?
        if [ $rc = 0 ]; then kv IMMINTRIN_ARM64 "ok (compiles)"; else kv IMMINTRIN_ARM64 "fail (expected): $(grep -m 1 'error' "$RAW/immintrin-arm64.txt" | sed 's/^[^ ]*: //' | cut -c1-160)"; fi
    fi
    note "SSE1-4.2 results and MXCSR behaviour compared with real x86-64 hardware (cpuid lines left out; rcp/rsqrt approximations counted apart)."
}

# ---------------------------------------------------------------- S4 speed
step_S4() {
    local arch rc l a x r lin
    if [ "$HAVE_CC" != 1 ]; then note "Skipped: no C compiler."; kv BENCH_RUN not-run; return 0; fi
    for arch in $ARCHES; do
        if ! build "bench-$arch" "$arch" "$BIN/bench-$arch" "$PROBES/bench.c" -O2 -lm; then
            kv "BENCH_${arch}_BUILD" "fail: $(firstlines "$RAW/build-bench-$arch.txt" 3)"
            continue
        fi
        if ! can_run_arch "$arch"; then kv "BENCH_${arch}_RUN" "not-run (no Rosetta)"; continue; fi
        run_limited 120 "$RAW/bench-$arch.txt" "$BIN/bench-$arch"
        rc=$?
        kv "BENCH_${arch}_RUN" "$(rc_text $rc)"
        for l in int double longdouble sqrt mem32 call atomic sse x87trans; do
            v=$(sed -n "s/^$l: \([0-9.]*\).*/\1/p" "$RAW/bench-$arch.txt" | head -n 1)
            [ -n "$v" ] && kv "BENCH_${arch}_$l" "$v"
        done
    done
    # the table: loop | native arm64 | x86_64 (Rosetta or native) | ratio | Linux x86-64 reference
    {
        printf 'TABLE | loop | arm64 native ns | %s ns | ratio x86_64/arm64 | Linux x86-64 reference ns |\n' "$(arch_label x86_64)"
        printf 'TABLE | --- | --- | --- | --- | --- |\n'
        for l in int double longdouble sqrt mem32 call atomic sse x87trans; do
            a=$(getkv "BENCH_arm64_$l")
            x=$(getkv "BENCH_x86_64_$l")
            lin=""
            [ -f "$REF/bench-linux-x86_64.txt" ] && lin=$(sed -n "s/^$l: \([0-9.]*\).*/\1/p" "$REF/bench-linux-x86_64.txt" | head -n 1)
            r=""
            if [ -n "$a" ] && [ -n "$x" ]; then r=$(awk -v a="$a" -v x="$x" 'BEGIN { if (a > 0) printf "%.2f", x / a }'); fi
            printf 'TABLE | %s | %s | %s | %s | %s |\n' "$l" "${a:--}" "${x:--}" "${r:--}" "${lin:--}"
        done
    } >> "$SEC"
    for l in int double longdouble mem32 call atomic; do
        a=$(getkv "BENCH_arm64_$l")
        x=$(getkv "BENCH_x86_64_$l")
        if [ -n "$a" ] && [ -n "$x" ]; then kv "BENCH_RATIO_$l" "$(awk -v a="$a" -v x="$x" 'BEGIN { if (a > 0) printf "%.2f", x / a }')"; fi
    done
    note "Nanoseconds per loop iteration (best of 3, lower is better); the ratio is how much slower the same loop is as x86_64 under Rosetta than as native arm64."
}

# ---------------------------------------------------------------- S5 toolkit portability
step_S5() {
    local url tk head arch f rel out rc nerr sdlflags ok fail skip extra d
    GIT_TERMINAL_PROMPT=0
    export GIT_TERMINAL_PROMPT
    if [ "$HAVE_CC" != 1 ]; then note "Skipped: no C compiler."; kv TOOLKIT_SYNTAX not-run; return 0; fi
    tk=""
    if [ -n "${MACTEST_TOOLKIT_DIR:-}" ]; then
        tk=$MACTEST_TOOLKIT_DIR
        kv TOOLKIT_SOURCE "MACTEST_TOOLKIT_DIR (an existing checkout)"
        if [ ! -d "$tk/runtime" ]; then kv TOOLKIT_SYNTAX "not-run (MACTEST_TOOLKIT_DIR has no runtime/)"; return 0; fi
        if git -C "$tk" rev-parse HEAD > "$BUILD/tkhead.tmp" 2>/dev/null; then kv TOOLKIT_COMMIT "$(oneline "$BUILD/tkhead.tmp")"; fi
    elif [ "$NO_DOWNLOAD" = 1 ]; then
        kv TOOLKIT_SYNTAX "not-run (--no-download)"
        note "Skipped: --no-download."
        return 0
    else
        if [ "$HAVE_CLT" != 1 ] || ! command -v git > /dev/null 2>&1; then
            kv TOOLKIT_SYNTAX "not-run (no git)"
            return 0
        fi
        url=${MACTEST_TOOLKIT_URL:-$TOOLKIT_URL_DEFAULT}
        tk="$BUILD/antistatic"
        case "$url" in
            file://*) kv TOOLKIT_SOURCE "a local repository (MACTEST_TOOLKIT_URL)" ;;
            *) kv TOOLKIT_SOURCE "$url" ;;
        esac
        say "S5: fetching the AntiStatic Recomp Toolkit (source only, nothing from it is run) at commit $TOOLKIT_PIN"
        case "$url" in
            file://*) say "    from a local repository (MACTEST_TOOLKIT_URL) into build/mac-test/antistatic" ;;
            *) say "    from $url into build/mac-test/antistatic" ;;
        esac
        mkdir -p "$tk"
        [ -d "$tk/.git" ] || git init -q "$tk" > "$RAW/s5-git-init.txt" 2>&1
        run_limited 300 "$RAW/s5-git-fetch.txt" git -C "$tk" fetch -q --depth 1 "$url" "$TOOLKIT_PIN"
        rc=$?
        kv TOOLKIT_FETCH "$(rc_text $rc)"
        if [ $rc != 0 ]; then
            kv TOOLKIT_FETCH_MSG "$(firstlines "$RAW/s5-git-fetch.txt" 3)"
            kv TOOLKIT_SYNTAX "not-run (fetch failed)"
            return 0
        fi
        run_limited 120 "$RAW/s5-git-checkout.txt" git -C "$tk" -c advice.detachedHead=false checkout -q -f FETCH_HEAD
        head=$(git -C "$tk" rev-parse HEAD 2>/dev/null)
        kv TOOLKIT_COMMIT "$head"
        if [ "$head" != "$TOOLKIT_PIN" ]; then
            kv TOOLKIT_SYNTAX "not-run (checked-out commit is not the pinned one)"
            return 0
        fi
    fi
    # the runtime core as the toolkit's own stub-game build compiles it (tests/stubgame/run.sh),
    # without the renderers (they need DXVK's and Vulkan's headers); win.c needs SDL3's headers
    sdlflags=""
    if command -v pkg-config > /dev/null 2>&1 && pkg-config --exists sdl3 2>/dev/null; then sdlflags=$(pkg-config --cflags sdl3 2>/dev/null); fi
    if [ -z "$sdlflags" ]; then
        for d in /opt/homebrew/include /usr/local/include /usr/include; do
            [ -f "$d/SDL3/SDL.h" ] && { sdlflags="-I$d"; break; }
        done
    fi
    kv TOOLKIT_SDL3_FLAGS "${sdlflags:-none (win.c skipped)}"
    : > "$RAW/s5-toolkit-files.txt"
    for arch in $ARCHES; do
        ok=0
        fail=0
        skip=0
        : > "$BUILD/s5-errors-$arch.tmp"
        for f in "$tk"/runtime/cpu/fpu.c "$tk"/runtime/win32/*.c "$tk"/runtime/rewrite/*.c "$tk"/runtime/music/mss32.c; do
            [ -f "$f" ] || continue
            rel=${f#"$tk"/}
            out="$BUILD/s5.tmp"
            if [ "${rel##*/}" = win.c ] && [ -z "$sdlflags" ]; then
                printf '%s %s skipped (no SDL3 headers)\n' "$arch" "$rel" >> "$RAW/s5-toolkit-files.txt"
                skip=$((skip + 1))
                continue
            fi
            extra=""
            [ "${rel##*/}" = win.c ] && extra=$sdlflags
            if [ "$OS" = macos ]; then
                run_limited 120 "$out" "$CC" -arch "$arch" -fsyntax-only -std=gnu11 -fno-strict-aliasing -frounding-math \
                    -Werror=implicit-function-declaration -DCPU_FAST_MEM -DPORT_MILES_NO_FFMPEG \
                    -I"$MAC/toolkit-port" -I"$tk/runtime/win32" -I"$tk/runtime/cpu" -I"$tk/runtime/rewrite" $extra "$f"
            else
                run_limited 120 "$out" "$CC" -fsyntax-only -std=gnu11 -fno-strict-aliasing -frounding-math \
                    -Werror=implicit-function-declaration -DCPU_FAST_MEM -DPORT_MILES_NO_FFMPEG \
                    -I"$MAC/toolkit-port" -I"$tk/runtime/win32" -I"$tk/runtime/cpu" -I"$tk/runtime/rewrite" $extra "$f"
            fi
            rc=$?
            nerr=$(grep -c -E '(error|Error):' "$out")
            if [ $rc = 0 ]; then
                ok=$((ok + 1))
                printf '%s %s ok\n' "$arch" "$rel" >> "$RAW/s5-toolkit-files.txt"
            else
                fail=$((fail + 1))
                printf '%s %s FAILED rc=%s errors=%s\n' "$arch" "$rel" "$rc" "$nerr" >> "$RAW/s5-toolkit-files.txt"
                grep -E '(error|Error)' "$out" | head -n 3 | sed 's/^/      /' >> "$RAW/s5-toolkit-files.txt"
                {
                    printf '==== %s %s (rc=%s, %s errors; first 40 lines)\n' "$arch" "$rel" "$rc" "$nerr"
                    head -n 40 "$out"
                } >> "$RAW/s5-toolkit-$arch.txt"
                grep -E '(error|Error):' "$out" >> "$BUILD/s5-errors-$arch.tmp"
            fi
        done
        kv "TOOLKIT_SYNTAX_${arch}" "ok=$ok failed=$fail skipped=$skip"
        # the most frequent error messages, without file names and line numbers
        sed -E 's/^.*:[0-9]+:([0-9]+:)? (fatal error|error|Error): /\2: /' "$BUILD/s5-errors-$arch.tmp" |
            sort | uniq -c | sort -rn | head -n 15 > "$RAW/s5-top-errors-$arch.txt"
        if [ -s "$RAW/s5-top-errors-$arch.txt" ]; then
            printf 'LIST Most frequent errors, %s (count, message):\n' "$arch" >> "$SEC"
            sed 's/^ */LIST   /' "$RAW/s5-top-errors-$arch.txt" >> "$SEC"
        fi
        rm -f "$BUILD/s5-errors-$arch.tmp" "$BUILD/s5.tmp"
    done
    note "Each runtime-core C file of the toolkit compiled with -fsyntax-only for each architecture (nothing linked or run): what a port to this host would have to change."
}

# ---------------------------------------------------------------- S6 finish
PRIV_N=0
add_priv() { # add_priv TYPE VALUE REPLACEMENT (TYPE p = anywhere, w = whole word)
    [ -z "$2" ] && return
    [ ${#2} -lt 2 ] && return
    case "$2" in / | /usr | /home | /Users | USER | HOST | root) return ;; esac
    PRIV_N=$((PRIV_N + 1))
    eval "SCRUB_T$PRIV_N=\$1; SCRUB_V$PRIV_N=\$2; SCRUB_R$PRIV_N=\$3"
    export "SCRUB_T$PRIV_N" "SCRUB_V$PRIV_N" "SCRUB_R$PRIV_N"
}

collect_private() {
    local login full h
    add_priv p "$ROOT" .
    # a local toolkit given for testing: its location is this machine's, not the repository's
    case "${MACTEST_TOOLKIT_URL:-}" in
        file://*)
            add_priv p "$MACTEST_TOOLKIT_URL" "<local-toolkit-url>"
            add_priv p "${MACTEST_TOOLKIT_URL#file://}" "<local-toolkit>"
            ;;
    esac
    [ -n "${MACTEST_TOOLKIT_DIR:-}" ] && add_priv p "$MACTEST_TOOLKIT_DIR" "<toolkit-dir>"
    # the repository's path as the user may have typed it (before symlinks were resolved)
    h=$(cd "$(dirname "$0")/../.." 2>/dev/null && pwd -L)
    [ "$h" != "$ROOT" ] && add_priv p "$h" .
    if [ -n "${HOME:-}" ] && [ "$HOME" != / ]; then
        add_priv p "$HOME" "~"
        h=$(cd "$HOME" 2>/dev/null && pwd -P)
        [ -n "$h" ] && [ "$h" != "$HOME" ] && add_priv p "$h" "~"
    fi
    if [ "$OS" = macos ]; then
        full=$(id -F 2>/dev/null)
        add_priv w "$full" USER
        add_priv w "$(scutil --get ComputerName 2>/dev/null)" HOST
        add_priv w "$(scutil --get LocalHostName 2>/dev/null)" HOST
        add_priv w "$(scutil --get HostName 2>/dev/null)" HOST
    else
        login=$(id -un 2>/dev/null)
        full=$(getent passwd "$login" 2>/dev/null | cut -d: -f5 | cut -d, -f1)
        add_priv w "$full" USER
    fi
    add_priv w "$(hostname 2>/dev/null)" HOST
    add_priv w "$(uname -n 2>/dev/null)" HOST
    add_priv w "$(hostname -f 2>/dev/null)" HOST
    add_priv w "$(hostname -s 2>/dev/null)" HOST
    add_priv w "$(hostname 2>/dev/null | cut -d. -f1)" HOST
    add_priv w "$(id -un 2>/dev/null)" USER
    add_priv w "${USER:-}" USER
    add_priv w "${LOGNAME:-}" USER
    export SCRUB_N=$PRIV_N
}

scrub_file() {
    awk '
        function rep_all(s, v, r,    out, i) {
            out = ""
            while ((i = index(s, v)) > 0) { out = out substr(s, 1, i - 1) r; s = substr(s, i + length(v)) }
            return out s
        }
        function rep_word(s, v, r,    out, i, pre, post) {
            out = ""
            while ((i = index(s, v)) > 0) {
                pre = (i > 1) ? substr(s, i - 1, 1) : substr(out, length(out), 1)
                post = substr(s, i + length(v), 1)
                if (pre !~ /[A-Za-z0-9_]/ && post !~ /[A-Za-z0-9_]/) out = out substr(s, 1, i - 1) r
                else out = out substr(s, 1, i - 1 + length(v))
                s = substr(s, i + length(v))
            }
            return out s
        }
        BEGIN {
            n = ENVIRON["SCRUB_N"] + 0
            # longest values first, so that a host name is replaced before a login inside it
            for (k = 1; k <= n; k++) { V[k] = ENVIRON["SCRUB_V" k]; R[k] = ENVIRON["SCRUB_R" k]; T[k] = ENVIRON["SCRUB_T" k] }
            for (a = 1; a <= n; a++) for (b = a + 1; b <= n; b++)
                if (length(V[b]) > length(V[a])) { t = V[a]; V[a] = V[b]; V[b] = t; t = R[a]; R[a] = R[b]; R[b] = t; t = T[a]; T[a] = T[b]; T[b] = t }
        }
        {
            line = $0
            for (k = 1; k <= n; k++) {
                if (V[k] == "") continue
                if (T[k] == "p") line = rep_all(line, V[k], R[k]); else line = rep_word(line, V[k], R[k])
            }
            print line
        }' "$1" > "$1.scrub" 2>/dev/null && mv "$1.scrub" "$1"
}

scrub_results() {
    local f
    collect_private
    for f in "$RES"/*.md "$RAW"/*.txt; do
        [ -f "$f" ] && scrub_file "$f"
    done
}

verify_scrub() { # prints the files (relative to the results folder) where a private value is left
    local k t v
    k=1
    while [ $k -le "$PRIV_N" ]; do
        eval "t=\$SCRUB_T$k; v=\$SCRUB_V$k"
        if [ "$t" = p ]; then
            (cd "$RES" && grep -r -l -F -- "$v" . 2>/dev/null)
        else
            (cd "$RES" && grep -r -l -w -F -- "$v" . 2>/dev/null)
        fi
        k=$((k + 1))
    done | sed 's|^\./||' | sort -u
}

write_summary() {
    local s out="$RES/summary.md" key
    {
        printf '# mac-test summary\n\n'
        printf 'Verdicts (KEY=VALUE, one per line):\n\n```text\n'
        for key in LOWMEM_ARM64_NATIVE LOWMEM_ARM64_RESERVED LOWMEM_X86_64_ROSETTA LOWMEM_X86_64_ROSETTA_RESERVED \
            LOWMEM_NATIVE LOWMEM_NATIVE_RESERVED PROT4K_ARM64 PROT4K_X86_64_ROSETTA PROT4K_NATIVE \
            FP_BASIC_DIFF FP_PC_DIFF FP_RC_DIFF FP_SW_DIFF FP_TRANS_DIFF FP_DIFF FP_LINES SSE_DIFF SSE_MXCSR_DIFF SSE_APPROX_DIFF AVX2_DIFF \
            ROSETTA_INSTALLED BENCH_RATIO_int BENCH_RATIO_double BENCH_RATIO_longdouble BENCH_RATIO_mem32 BENCH_RATIO_call \
            BENCH_RATIO_atomic TOOLKIT_SYNTAX_arm64 TOOLKIT_SYNTAX_x86_64 TOOLKIT_SYNTAX; do
            v=$(getkv "$key")
            # a verdict that was never measured is "not-run", never left out or read as 0
            case "$key" in
                LOWMEM_NATIVE | PROT4K_NATIVE) [ "$HW_ARCH" = arm64 ] && [ "$OS" = macos ] && [ -z "$v" ] && continue ;;
                LOWMEM_NATIVE_RESERVED) [ -z "$v" ] && continue ;;
                LOWMEM_ARM64_RESERVED | LOWMEM_X86_64_ROSETTA_RESERVED) [ "$OS" = macos ] && [ "$HW_ARCH" = arm64 ] || [ -n "$v" ] || continue ;;
                PROT4K_ARM64 | PROT4K_X86_64_ROSETTA | BENCH_RATIO_* | TOOLKIT_SYNTAX_arm64) [ "$OS" = macos ] || [ -n "$v" ] || continue ;;
                TOOLKIT_SYNTAX) [ -z "$v" ] && continue ;;
            esac
            printf '%s=%s\n' "$key" "${v:-not-run}"
        done
        printf 'OS=%s\nHW_ARCH=%s\nSTAMP=%s\nMACTEST_VERSION=%s\nRUN_SECONDS=%s\n' "$OS" "$HW_ARCH" "$STAMP" "$MACTEST_VERSION" "$((SECONDS - START_SECONDS))"
        printf '```\n'
        for s in S0 S1 S2 S3 S4 S5; do
            [ -f "$SECS/$s.kv" ] || continue
            printf '\n## %s\n\n' "$(head -n 1 "$SECS/$s.title" 2>/dev/null)"
            grep '^NOTE ' "$SECS/$s.kv" | sed 's/^NOTE //'
            printf '\n```text\n'
            grep -v -E '^(NOTE|LIST|TABLE) ' "$SECS/$s.kv"
            printf '```\n'
            if grep -q '^TABLE ' "$SECS/$s.kv"; then
                printf '\n'
                sed -n 's/^TABLE //p' "$SECS/$s.kv"
            fi
            if grep -q '^LIST ' "$SECS/$s.kv"; then
                printf '\n```text\n'
                sed -n 's/^LIST //p' "$SECS/$s.kv"
                printf '```\n'
            fi
        done
        printf '\nRaw outputs: raw/ (log.txt is the console log, commands.txt every command with its exit code).\n'
    } > "$out"
}

gk() { # gk KEY: getkv, or "not-run" when the key was never recorded
    local v
    v=$(getkv "$1")
    printf '%s' "${v:-not-run}"
}

human_summary() {
    local v
    say ""
    say "==== mac-test finished in $((SECONDS - START_SECONDS)) s ($OS $HW_ARCH)"
    if [ "$HAVE_CC" != 1 ]; then
        if [ "$OS" = macos ]; then
            say "No C compiler: the Xcode Command Line Tools are missing. Install them with:  xcode-select --install"
            say "then run this script again. (The system part was still recorded.)"
        else
            say "No C compiler (cc) found: only the system part was recorded."
        fi
    fi
    v=$(cat "$SECS"/*.kv 2>/dev/null | grep -c -E '_BUILD=fail|^LOWMAP_[A-Z0-9_]*(DEFAULT|NATIVE)_LINK=[1-9]')
    [ "$v" -gt 0 ] 2>/dev/null && say "$v probe builds FAILED (see raw/build-*.txt); the results below are incomplete."
    if [ "$(getkv ROSETTA_INSTALLED)" = no ]; then
        say "Rosetta 2 is NOT installed: the x86_64 runs were left out. You may install it with:"
        say "    softwareupdate --install-rosetta --agree-to-license"
        say "and run this script again."
    fi
    if [ "$OS" = macos ] && [ "$HW_ARCH" = arm64 ]; then
        say "Low 32-bit memory, native arm64:      $(gk LOWMEM_ARM64_NATIVE), with a reserved segment: $(gk LOWMEM_ARM64_RESERVED)  (4 KiB protection: $(gk PROT4K_ARM64))"
        say "Low 32-bit memory, x86_64 on Rosetta: $(gk LOWMEM_X86_64_ROSETTA), with a reserved segment: $(gk LOWMEM_X86_64_ROSETTA_RESERVED)  (4 KiB protection: $(gk PROT4K_X86_64_ROSETTA))"
    else
        say "Low 32-bit memory, native: $(gk LOWMEM_NATIVE)  (4 KiB protection: $(gk PROT4K_NATIVE))"
    fi
    v=$(getkv FP_DIFF)
    if [ -n "$v" ]; then
        say "x87/long double vs x86-64 reference: $v of $(getkv FP_LINES) lines differ (basic $(getkv FP_BASIC_DIFF), precision $(getkv FP_PC_DIFF), rounding $(getkv FP_RC_DIFF), flags $(getkv FP_SW_DIFF), transcendental $(getkv FP_TRANS_DIFF))"
    else
        say "x87/long double: not compared ($(gk FP_COMPARED))"
    fi
    v=$(getkv SSE_DIFF)
    [ -n "$v" ] && say "SSE vs reference: $v differ (MXCSR $(getkv SSE_MXCSR_DIFF), approximations $(getkv SSE_APPROX_DIFF)); AVX2: $(gk AVX2_RUN)"
    v=$(getkv BENCH_RATIO_mem32)
    [ -n "$v" ] && say "Speed, x86_64 under Rosetta / native arm64: int $(getkv BENCH_RATIO_int), mem32 $v, long double $(getkv BENCH_RATIO_longdouble), call $(getkv BENCH_RATIO_call)"
    [ -z "$v" ] && [ -n "$(getkv "BENCH_${NATIVE_ARCH}_mem32")" ] && say "Speed (ns/iteration): int $(getkv "BENCH_${NATIVE_ARCH}_int"), mem32 $(getkv "BENCH_${NATIVE_ARCH}_mem32"), x87trans $(getkv "BENCH_${NATIVE_ARCH}_x87trans")"
    for a in $ARCHES; do
        v=$(getkv "TOOLKIT_SYNTAX_$a")
        [ -n "$v" ] && say "Toolkit runtime syntax check, $a: $v"
    done
    v=$(getkv TOOLKIT_SYNTAX)
    [ -n "$v" ] && say "Toolkit runtime syntax check: $v"
    say ""
    say "Results: results/mac-test/${RES##*/}/ (summary.md and raw/)"
    say "To send them back, from the repository folder:"
    say "    git add results/mac-test ; git commit -m \"Mac test results\" ; git push"
}

# ---------------------------------------------------------------- main
run_step() { # run_step ID TITLE FUNCTION: in a subshell, so that nothing in it can stop the rest
    local id=$1 title=$2 fn=$3 rc t0
    printf '%s %s\n' "$id" "$title" > "$SECS/$id.title"
    : > "$SECS/$id.kv"
    say "== $id $title"
    t0=$SECONDS
    (
        SEC="$SECS/$id.kv"
        $fn
    ) 2>> "$LOG"
    rc=$?
    SEC="$SECS/$id.kv"
    [ $rc != 0 ] && kv STEP_EXIT "$rc"
    kv STEP_SECONDS "$((SECONDS - t0))"
    SEC=/dev/null
}

say "mac-test $MACTEST_VERSION: $OS $HW_ARCH, results in results/mac-test/${RES##*/}/"
[ -n "$BAD_ARGS" ] && say "(ignoring unknown arguments:$BAD_ARGS; see --help)"
detect_compiler
if [ "$HAVE_CC" != 1 ]; then
    if [ "$OS" = macos ]; then
        say "No C compiler: the Xcode Command Line Tools are not installed (xcode-select -p failed)."
        say "Install them with:  xcode-select --install   and run this script again."
    else
        say "No C compiler (cc, gcc or clang) on PATH."
    fi
fi
run_step S0 "system" step_S0
run_step S1 "low memory (lowmap.c)" step_S1
run_step S2 "floating point (fp.c)" step_S2
run_step S3 "SSE (sse.c, avx2.c)" step_S3
run_step S4 "speed (bench.c)" step_S4
run_step S5 "toolkit portability (syntax only)" step_S5
say "== S6 finish: summary and privacy scrub"
write_summary
scrub_results
LEFT=$(verify_scrub)
if [ -n "$LEFT" ]; then
    say "WARNING: private values (home path, login or host name) are still in these result files; please check them before committing:"
    for f in $LEFT; do say "    $f"; done
    printf '\nWARNING: the scrub check found private values left in: %s\n' "$(printf '%s' "$LEFT" | tr '\n' ' ')" >> "$RES/summary.md"
else
    printf '\nPrivacy scrub: done and checked (repository path, home path, login and host name replaced by ".", "~", USER, HOST).\n' >> "$RES/summary.md"
fi
human_summary
scrub_file "$LOG"
exit 0
