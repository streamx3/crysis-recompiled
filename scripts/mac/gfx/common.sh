# common.sh: helpers shared by build-mac.sh and run-mac.sh (sourced, not run). Bash 3.2 and BSD tools.
# Written on Linux; first run on macOS 27.3 on 2026-12-25.
#
# The caller sets ROOT (the clone), LOG (console log) and CMDLOG (every command with its exit code).

say() {
    printf '%s\n' "$*"
    [ -n "${LOG:-}" ] && printf '%s\n' "$*" >> "$LOG"
}

# run_limited SECONDS OUTFILE CMD...: CMD with stdout+stderr to OUTFILE, killed after SECONDS; returns CMD's exit
# code (128+signal when killed); every call is listed in CMDLOG. The same helper as scripts/mac/mac-test.sh.
run_limited() {
    local secs=$1 out=$2 pid wd rc t0=$SECONDS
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
    [ -n "${CMDLOG:-}" ] && printf 'rc=%s\tsecs=%s\t%s\n' "$rc" $((SECONDS - t0)) "$*" >> "$CMDLOG"
    return $rc
}

rc_text() {
    local rc=$1 s
    if [ "$rc" -gt 128 ] 2>/dev/null; then
        s=$((rc - 128))
        case $s in
            4) printf 'signal 4 (ILL)' ;;
            5) printf 'signal 5 (TRAP)' ;;
            6) printf 'signal 6 (ABRT)' ;;
            9) printf 'signal 9 (KILL: the watchdog, the kernel or code signing)' ;;
            10) printf 'signal 10 (BUS)' ;;
            11) printf 'signal 11 (SEGV)' ;;
            15) printf 'signal 15 (TERM: the watchdog)' ;;
            *) printf 'signal %s' "$s" ;;
        esac
    elif [ "$rc" = 126 ]; then
        printf '126 (could not execute: wrong CPU type or refused)'
    elif [ "$rc" = 127 ]; then
        printf '127 (command not found)'
    else
        printf '%s' "$rc"
    fi
}

# lib_facts FILE: one line about a library file: architectures, size, SHA-256, Vulkan entry points it exports,
# and the libraries it depends on (otool -L; a dependency missing from the zip explains a failed dlopen)
lib_facts() {
    local f=$1 archs size sha syms deps
    [ -f "$f" ] || { printf 'missing'; return; }
    archs=$(lipo -archs "$f" 2>/dev/null || file -b "$f" 2>/dev/null | cut -c1-80)
    size=$(wc -c < "$f" 2>/dev/null | tr -d ' ')
    sha=$(shasum -a 256 "$f" 2>/dev/null | cut -c1-64)
    syms=$(nm -gU "$f" 2>/dev/null | grep -o -E '_?(vkGetInstanceProcAddr|vk_icdGetInstanceProcAddr|vk_icdNegotiateLoaderICDInterfaceVersion)$' | sed 's/^_//' | sort -u | tr '\n' ' ')
    deps=$(otool -L "$f" 2>/dev/null | grep '^[[:space:]]' | awk '{print $1}' | sort -u | tr '\n' ' ')
    printf 'archs=%s size=%s sha256=%s exports=%s deps=%s' "${archs:-?}" "${size:-?}" "${sha:-?}" "${syms:-none-found}" "${deps:-?}"
}

# lib_has_arch FILE ARCH: true when the file holds code for ARCH (lipo -archs)
lib_has_arch() {
    lipo -archs "$1" 2>/dev/null | tr ' ' '\n' | grep -q -x "$2"
}

# download NAME URL DEST: fetch one listed file with curl (https only), record its size and SHA-256. The file is
# written as DEST.part and renamed only when curl succeeded, so a stopped download is never taken as present.
download() {
    local name=$1 url=$2 dest=$3 rc
    mkdir -p "$(dirname "$dest")"
    if [ -s "$dest" ]; then
        say "download $name: already present ($(wc -c < "$dest" | tr -d ' ') bytes), not fetched again"
        return 0
    fi
    say "download $name: $url"
    rm -f "$dest.part"
    run_limited 900 "$dest.log" curl -fL --proto '=https' --retry 2 -o "$dest.part" "$url"
    rc=$?
    if [ $rc != 0 ] || [ ! -s "$dest.part" ]; then
        say "download $name: FAILED ($(rc_text $rc)); see $(basename "$dest").log"
        rm -f "$dest.part"
        return 1
    fi
    mv -f "$dest.part" "$dest" || { say "download $name: FAILED (could not rename $(basename "$dest").part)"; return 1; }
    say "download $name: $(wc -c < "$dest" | tr -d ' ') bytes, sha256 $(shasum -a 256 "$dest" | cut -c1-64)"
    return 0
}

# ---- privacy scrub (the approach of scripts/mac/mac-test.sh): the clone's path, the home folder, the login, the
# full name and the host names are replaced by ".", "~", USER and HOST in every result file.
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
    local h
    add_priv p "$ROOT" .
    h=$(cd "$ROOT" 2>/dev/null && pwd -L)
    [ -n "$h" ] && [ "$h" != "$ROOT" ] && add_priv p "$h" .
    if [ -n "${HOME:-}" ] && [ "$HOME" != / ]; then
        add_priv p "$HOME" "~"
        h=$(cd "$HOME" 2>/dev/null && pwd -P)
        [ -n "$h" ] && [ "$h" != "$HOME" ] && add_priv p "$h" "~"
    fi
    if [ "$(uname -s)" = Darwin ]; then
        add_priv w "$(id -F 2>/dev/null)" USER
        add_priv w "$(scutil --get ComputerName 2>/dev/null)" HOST
        add_priv w "$(scutil --get LocalHostName 2>/dev/null)" HOST
        add_priv w "$(scutil --get HostName 2>/dev/null)" HOST
    else
        add_priv w "$(getent passwd "$(id -un 2>/dev/null)" 2>/dev/null | cut -d: -f5 | cut -d, -f1)" USER
    fi
    add_priv w "$(hostname 2>/dev/null)" HOST
    add_priv w "$(uname -n 2>/dev/null)" HOST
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
            h4 = "[0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f][0-9A-Fa-f]"
            uuid = h4 h4 "-" h4 "-" h4 "-" h4 "-" h4 h4 h4
            for (k = 1; k <= n; k++) { V[k] = ENVIRON["SCRUB_V" k]; R[k] = ENVIRON["SCRUB_R" k]; T[k] = ENVIRON["SCRUB_T" k] }
            for (a = 1; a <= n; a++) for (b = a + 1; b <= n; b++)
                if (length(V[b]) > length(V[a])) { t = V[a]; V[a] = V[b]; V[b] = t; t = R[a]; R[a] = R[b]; R[b] = t; t = T[a]; T[a] = T[b]; T[b] = t }
        }
        {
            line = $0
            # device identifiers that are unique to one machine
            if (line ~ /\.(deviceUUID|deviceLUID|driverUUID|pipelineCacheUUID|optimalTilingLayoutUUID|deviceNodeMask)=/) sub(/=.*/, "=(scrubbed)", line)
            # and any other text in the form of a UUID (MoltenVK prints its pipeline cache UUID)
            gsub(uuid, "(scrubbed UUID)", line)
            for (k = 1; k <= n; k++) {
                if (V[k] == "") continue
                if (T[k] == "p") line = rep_all(line, V[k], R[k]); else line = rep_word(line, V[k], R[k])
            }
            print line
        }' "$1" > "$1.scrub" 2>/dev/null && mv "$1.scrub" "$1"
}

verify_scrub() { # verify_scrub DIR: prints files under DIR where a private value is left
    local k t v
    k=1
    while [ $k -le "$PRIV_N" ]; do
        eval "t=\$SCRUB_T$k; v=\$SCRUB_V$k"
        if [ "$t" = p ]; then
            (cd "$1" && grep -r -l -F -- "$v" . 2>/dev/null)
        else
            (cd "$1" && grep -r -l -w -F -- "$v" . 2>/dev/null)
        fi
        k=$((k + 1))
    done | sed 's|^\./||' | sort -u
}
