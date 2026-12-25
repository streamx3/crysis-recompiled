#!/bin/bash
# run-mac.sh: runs the Mac graphics probe built by build-mac.sh and writes results/mac-gfx/<UTC stamp>-<os>-<arch>/
# (summary.md first, raw/ with every output). Written on Linux; first run on macOS 27.3 on 2026-12-25.
# Every failure is recorded as data and the next step runs. Always exits 0.
#
#   bash scripts/mac/gfx/run-mac.sh [--frames N] [--hidden] [--no-d3d9] [--help]
#
#   --frames N   frames for d3d9probe's present step (default 120)
#   --hidden     d3d9probe with a hidden window (default: a small window is shown for a few seconds; nothing
#                else on the screen is touched, no screen picture is taken)
#   --no-d3d9    only the Vulkan part (P1, P2)
#
# Steps:
#   G0 system and libraries: macOS version, Rosetta, GPU; for every Vulkan library found its architectures, size,
#      SHA-256, exported entry points and dependencies. The libraries in build/gfx/drivers/ (the listed downloads
#      and --vk-lib) are run in G1-G4 (LIB_n); Homebrew's and a Vulkan SDK's are only looked at, never loaded (LOOK_n)
#   G1 vkcaps, natively (arm64) and under Rosetta (x86_64), on each LIB of the matching architecture, plus one
#      deliberate wrong-architecture load per library, so a failure can be put on Rosetta or on the driver;
#      then vkcaps in the game's process shape (lrhost.c: the low 2 GB owned by the stub) on each x86_64 LIB
#   G2 the requirement check (check-needs.awk against dxvk-needs.txt) for each vkcaps output
#   G3 surfaces: vkcaps-sdl, a hidden SDL3 window and a Vulkan surface on it, x86_64 (main thread, then a second
#      thread) and arm64; with --shim when the library has no vkGetInstanceProcAddr of its own
#   G4 d3d9probe (x86_64, through the patched DXVK) on each x86_64 LIB; its answers compared with the Linux
#      reference (reference/linux-d3d9probe-*.txt); then d3d9probe in the game's process shape
#   G5 summary and privacy scrub (the approach of scripts/mac/mac-test.sh)
# Writes only under build/gfx/ and results/mac-gfx/ of the clone. Caches DXVK and Mesa write go to build/gfx/cache.
# (macOS itself writes Rosetta's translations, and a crash report if a program crashes, to its own folders.)
# For the frame times: the display awake and unlocked, the probe's window not covered (see the brief).
LC_ALL=C
export LC_ALL
here=$(cd "$(dirname "$0")" 2>/dev/null && pwd -P)
ROOT=$(cd "$here/../../.." 2>/dev/null && pwd -P)
if [ -z "$ROOT" ] || [ ! -f "$here/vkcaps.c" ]; then echo "run-mac: run it as: bash scripts/mac/gfx/run-mac.sh" >&2; exit 0; fi
FRAMES=120; HIDDEN=""; NO_D3D9=0
while [ $# -gt 0 ]; do
    case "$1" in
        --frames) FRAMES=$2; shift ;;
        --hidden) HIDDEN=--hidden ;;
        --no-d3d9) NO_D3D9=1 ;;
        --help|-h) sed -n '2,28p' "$0"; exit 0 ;;
        *) echo "run-mac: ignoring unknown argument $1" ;;
    esac
    shift
done
B=$ROOT/build/gfx
OS_NAME=$(uname -s)
case "$OS_NAME" in Darwin) OS=macos ;; Linux) OS=linux ;; *) OS=other ;; esac
HW=$(uname -m)
[ "$OS" = macos ] && [ "$(sysctl -n hw.optional.arm64 2>/dev/null)" = 1 ] && HW=arm64
STAMP=$(date -u +%Y%m%d-%H%M%S)
RES=$ROOT/results/mac-gfx/$STAMP-$OS-$HW
RAW=$RES/raw
mkdir -p "$RAW" "$B/cache" 2>/dev/null || { echo "run-mac: cannot create $RES" >&2; exit 0; }
LOG=$RAW/log.txt
CMDLOG=$RAW/commands.txt
: > "$LOG"; : > "$CMDLOG"
. "$here/common.sh"
SUM=$RAW/summary-lines.txt
: > "$SUM"
kv() { printf '%s=%s\n' "$1" "$(printf '%s' "$2" | tr '\n\r' '  ')" >> "$SUM"; say "  $1=$2"; }

# every cache stays in the clone
export DXVK_SHADER_CACHE_PATH=$B/cache/dxvk MESA_SHADER_CACHE_DIR=$B/cache/mesa XDG_CACHE_HOME=$B/cache/xdg
export DXVK_LOG_LEVEL=info DXVK_WSI_DRIVER=SDL3
mkdir -p "$DXVK_SHADER_CACHE_PATH" "$MESA_SHADER_CACHE_DIR" "$XDG_CACHE_HOME"

say "run-mac: $OS $HW, results in results/mac-gfx/${RES##*/}/"
[ "$OS" = macos ] || say "run-mac: NOTE not macOS; the script is meant for the Mac"

# ---------------------------------------------------------------- G0
say "== G0 system and libraries"
if [ "$OS" = macos ]; then
    kv MACOS_VERSION "$(sw_vers -productVersion 2>/dev/null)"
    kv MACOS_BUILD "$(sw_vers -buildVersion 2>/dev/null)"
    kv CPU "$(sysctl -n machdep.cpu.brand_string 2>/dev/null)"
    kv SHELL_TRANSLATED "$(sysctl -n sysctl.proc_translated 2>/dev/null)"
    if /usr/bin/arch -x86_64 /usr/bin/true > /dev/null 2>&1; then kv ROSETTA_INSTALLED yes; else kv ROSETTA_INSTALLED no; fi
    # the full display report names the displays (and may hold serial numbers): it stays in build/, and only the
    # resolution, chipset and Metal lines go to the results, as in scripts/mac/mac-test.sh
    run_limited 60 "$B/g0-displays-full.tmp" system_profiler SPDisplaysDataType
    grep -E 'Resolution|Chipset Model|Metal' "$B/g0-displays-full.tmp" 2>/dev/null | sed 's/^ *//' > "$RAW/g0-displays.txt"
    rm -f "$B/g0-displays-full.tmp"
    kv GPU "$(grep -E 'Chipset Model|Metal' "$RAW/g0-displays.txt" | tr '\n' ';')"
    kv DISPLAYS "$(grep 'Resolution' "$RAW/g0-displays.txt" | tr '\n' ';')"
fi
kv CLANG "$(clang --version 2>/dev/null | head -n 1)"
# libraries that are run: NAME|PATH (only those in build/gfx/drivers/: the listed downloads and --vk-lib)
LIBS=$RAW/g0-libraries.txt
: > "$LIBS"
addlib() { [ -f "$2" ] && printf '%s|%s\n' "$1" "$2" >> "$LIBS"; }
# libraries that are only looked at (lipo, nm, otool, shasum), never loaded: Homebrew's, a Vulkan SDK's
LOOK=$RAW/g0-look-only.txt
: > "$LOOK"
addlook() { [ -f "$2" ] && printf '%s|%s\n' "$1" "$2" >> "$LOOK"; }
for f in "$B"/drivers/kk-x86_64/*.dylib "$B"/drivers/kk-x86_64/*/*.dylib "$B"/drivers/kk-x86_64/*/*/*.dylib; do
    case "$f" in *kosmickrisp*|*vulkan*) addlib "kk-x86_64:$(basename "$f")" "$f" ;; esac
done
for f in "$B"/drivers/kk-arm64/*.dylib "$B"/drivers/kk-arm64/*/*.dylib "$B"/drivers/kk-arm64/*/*/*.dylib; do
    case "$f" in *kosmickrisp*|*vulkan*) addlib "kk-arm64:$(basename "$f")" "$f" ;; esac
done
f=$(find "$B/drivers/moltenvk" -path '*dylib/macOS/libMoltenVK.dylib' 2>/dev/null | head -n 1)
[ -z "$f" ] && f=$(find "$B/drivers/moltenvk" -name libMoltenVK.dylib 2>/dev/null | head -n 1)
[ -n "$f" ] && addlib "moltenvk-release" "$f"
for a in x86_64 arm64; do
    [ -f "$B/drivers/user-$a/MAIN" ] && addlib "user-$a" "$B/drivers/user-$a/$(cat "$B/drivers/user-$a/MAIN")"
done
addlook homebrew-moltenvk /opt/homebrew/lib/libMoltenVK.dylib
addlook homebrew-vulkan-loader /opt/homebrew/lib/libvulkan.1.dylib
addlook usr-local-vulkan-loader /usr/local/lib/libvulkan.1.dylib
for f in "$HOME"/VulkanSDK/*/macOS/lib/libvulkan.1.dylib "$HOME"/VulkanSDK/*/macOS/lib/libMoltenVK.dylib "$HOME"/VulkanSDK/*/macOS/lib/libvulkan_kosmickrisp.dylib; do
    addlook "vulkan-sdk:$(basename "$f")" "$f"
done
# a Vulkan loader finds its drivers through a manifest: when a .json sits beside the library, name it
# (VK_DRIVER_FILES, and the older VK_ICD_FILENAMES); a driver loaded directly ignores both
driver_env() {
    local j
    j=$(ls "$(dirname "$1")"/*.json 2>/dev/null | head -n 1)
    if [ -n "$j" ]; then export VK_DRIVER_FILES="$j" VK_ICD_FILENAMES="$j"; else unset VK_DRIVER_FILES VK_ICD_FILENAMES; fi
}
n=0
while IFS='|' read -r name path; do
    n=$((n + 1))
    kv "LIB_$n" "$name: $(lib_facts "$path")"
done < "$LIBS"
[ $n = 0 ] && kv LIBS "none found: run build-mac.sh with --download-kosmickrisp, --download-moltenvk or --vk-lib PATH"
n=0
while IFS='|' read -r name path; do
    n=$((n + 1))
    kv "LOOK_$n" "$name (look only, not loaded): $(lib_facts "$path")"
done < "$LOOK"
homebrew_sdl=/opt/homebrew/lib/libSDL3.0.dylib
[ -f "$homebrew_sdl" ] && kv HOMEBREW_SDL3 "$(lipo -archs "$homebrew_sdl" 2>/dev/null) (look only; the probe uses its own SDL3 build)"

# ---------------------------------------------------------------- G1 + G2
say "== G1 vkcaps and G2 requirement check"
i=0
while IFS='|' read -r name path; do
    i=$((i + 1))
    for a in arm64 x86_64; do
        bin=$B/bin/vkcaps-$a
        [ -f "$bin" ] || { kv "VKCAPS_${i}_$a" "not built"; continue; }
        tag=$i-$a
        driver_env "$path"
        if lib_has_arch "$path" "$a"; then
            run_limited 120 "$RAW/g1-vkcaps-$tag.txt" "$bin" --lib "$path" --needs "$here/dxvk-needs.txt" --ppm "$RAW/g1-vkcaps-$tag.ppm"
            rc=$?
            awk -v dev=0 -f "$here/check-needs.awk" "$here/dxvk-needs.txt" "$RAW/g1-vkcaps-$tag.txt" > "$RAW/g2-needs-$tag.txt" 2>&1
            g() { grep -m1 "^$1=" "$2" 2>/dev/null | cut -d= -f2-; }
            kv "VKCAPS_${i}_$a" "$name: exit $(rc_text $rc); rosetta $(g HOST.rosetta "$RAW/g1-vkcaps-$tag.txt"); entry $(g LIB.entry "$RAW/g1-vkcaps-$tag.txt"); instance $(g INST.create "$RAW/g1-vkcaps-$tag.txt"); devices $(g INST.devices "$RAW/g1-vkcaps-$tag.txt") (as DXVK makes the instance: $(g INST.devices_as_dxvk "$RAW/g1-vkcaps-$tag.txt")); device $(g DEV0.name "$RAW/g1-vkcaps-$tag.txt") Vulkan $(g DEV0.apiVersion "$RAW/g1-vkcaps-$tag.txt")"
            kv "NEEDS_${i}_$a" "accepted by DXVK 3.1.1 as is: $(g DXVK_DEVICE_ACCEPTED "$RAW/g2-needs-$tag.txt"); failed: $(g REQ_FAILED "$RAW/g2-needs-$tag.txt"); of them used by D3D9: $(g REQ_FAILED_USED_BY_D3D9 "$RAW/g2-needs-$tag.txt")"
            kv "DEVICE_${i}_$a" "DXVK set device: $(g DXVKSET_CREATE "$RAW/g2-needs-$tag.txt"); triangle: $(g TRIANGLE "$RAW/g2-needs-$tag.txt"); pipeline ms: $(g PIPELINE_MS "$RAW/g2-needs-$tag.txt")"
        else
            # the deliberate wrong-architecture load: records what dlopen says (expected: incompatible architecture)
            run_limited 60 "$RAW/g1-vkcaps-$tag-wrongarch.txt" "$bin" --lib "$path" --no-device
            kv "VKCAPS_${i}_$a" "$name has no $a code: $(grep -m1 '^LIB.dlopen=' "$RAW/g1-vkcaps-$tag-wrongarch.txt" | cut -d= -f2- | cut -c1-200)"
        fi
    done
done < "$LIBS"
# lr_summary FILE: what lrhost.c saw in the low range at each point (low_foreign=0 is the good answer)
lr_summary() {
    local w out=""
    out="reserve $(grep -m1 '^LR.reserve=' "$1" 2>/dev/null | cut -d= -f2- | cut -c1-60); load $(grep -m1 '^LR.load=' "$1" 2>/dev/null | cut -d= -f2- | cut -c1-120) in $(grep -m1 '^LR.load_ms=' "$1" 2>/dev/null | cut -d= -f2-) ms"
    for w in entry after_device after_frames end; do
        grep -q "^LR.$w.low_foreign=" "$1" 2>/dev/null || continue
        out="$out; $w: low_foreign=$(grep -m1 "^LR.$w.low_foreign=" "$1" | cut -d= -f2-) below4g=$(grep -m1 "^LR.$w.below4g=" "$1" | cut -d= -f2-) signals=$(grep -m1 "^LR.$w.signals=" "$1" | cut -d= -f2-)"
    done
    printf '%s' "$out"
}
bin=$B/bin/vkcaps-lr-x86_64
if [ -f "$bin" ] && [ -f "$bin.dylib" ]; then
    i=0
    while IFS='|' read -r name path; do
        i=$((i + 1))
        lib_has_arch "$path" x86_64 || continue
        driver_env "$path"
        run_limited 120 "$RAW/g1-vkcaps-lr-$i.txt" "$bin" --lib "$path" --needs "$here/dxvk-needs.txt" --ppm "$RAW/g1-vkcaps-lr-$i.ppm"
        rc=$?
        awk -v dev=0 -f "$here/check-needs.awk" "$here/dxvk-needs.txt" "$RAW/g1-vkcaps-lr-$i.txt" > "$RAW/g2-needs-lr-$i.txt" 2>&1
        g() { grep -m1 "^$1=" "$2" 2>/dev/null | cut -d= -f2-; }
        kv "VKCAPS_LR_$i" "$name in the game's process shape: exit $(rc_text $rc); instance $(g INST.create "$RAW/g1-vkcaps-lr-$i.txt"); device $(g DEV0.name "$RAW/g1-vkcaps-lr-$i.txt"); DXVK set device: $(g DXVKSET_CREATE "$RAW/g2-needs-lr-$i.txt"); triangle: $(g TRIANGLE "$RAW/g2-needs-lr-$i.txt")"
        kv "LR_VKCAPS_$i" "$(lr_summary "$RAW/g1-vkcaps-lr-$i.txt")"
        grep '^LR\..*\.foreign\.' "$RAW/g1-vkcaps-lr-$i.txt" | sed 's/^/    /' >> "$SUM"
    done < "$LIBS"
else
    kv VKCAPS_LR "not built (build-mac.sh builds it with the Vulkan headers)"
fi

# ---------------------------------------------------------------- G3
say "== G3 surfaces (SDL3 window, Vulkan surface)"
i=0
while IFS='|' read -r name path; do
    i=$((i + 1))
    for a in x86_64 arm64; do
        bin=$B/bin/vkcaps-sdl-$a
        [ -f "$bin" ] && lib_has_arch "$path" "$a" || continue
        driver_env "$path"
        for mode in main thread; do
            arg=--surface; [ $mode = thread ] && arg=--surface-thread
            run_limited 60 "$RAW/g3-surface-$i-$a-$mode.txt" "$bin" --lib "$path" --no-device $arg
            rc=$?
            kv "SURFACE_${i}_${a}_$mode" "$name: exit $(rc_text $rc); $(grep -E '^SURF\.(sdl_init|sdl_vulkan_load|create|DEV0\.present_modes)=' "$RAW/g3-surface-$i-$a-$mode.txt" | tr '\n' ';' | cut -c1-300)"
            if grep -q '^LIB.sym.vkGetInstanceProcAddr=no' "$RAW/g3-surface-$i-$a-$mode.txt" 2>/dev/null; then
                run_limited 60 "$RAW/g3-surface-$i-$a-$mode-shim.txt" "$bin" --lib "$path" --no-device $arg --shim
                rc=$?
                kv "SURFACE_${i}_${a}_${mode}_SHIM" "$name with the shim: exit $(rc_text $rc); $(grep -E '^SURF\.(sdl_init|sdl_vulkan_load|create|DEV0\.present_modes)=' "$RAW/g3-surface-$i-$a-$mode-shim.txt" | tr '\n' ';' | cut -c1-300)"
            fi
        done
    done
done < "$LIBS"

# ---------------------------------------------------------------- G4
if [ $NO_D3D9 = 0 ]; then
    say "== G4 d3d9probe through DXVK (x86_64)"
    for d in dxvk dxvk2; do
        bin=$B/bin/d3d9probe-$d
        [ -f "$bin" ] || { [ $d = dxvk ] && kv D3D9PROBE "not built (build-mac.sh --sdl3 --dxvk ...)"; continue; }
        i=0
        while IFS='|' read -r name path; do
            i=$((i + 1))
            lib_has_arch "$path" x86_64 || continue
            out=$RAW/g4-d3d9probe-$d-$i
            mkdir -p "$out"
            # the library's folder first in the search path, then DXVK's and SDL3's (dlopen by leaf name)
            # exported here and removed after: never through /usr/bin/env, which macOS protects and which would
            # drop the DYLD_ variable (INFERRED from how System Integrity Protection treats DYLD_ variables)
            driver_env "$path"
            export DYLD_LIBRARY_PATH="$(dirname "$path"):$B/$d-install/lib:$B/sdl3-install/lib"
            export DXVK_LOG_PATH="$out" DXVK_NATIVE_VULKAN_LIBRARY="$path"
            run_limited 600 "$out/stdout.txt" "$bin" --out "$out" --frames "$FRAMES" --vk-lib "$path" $HIDDEN
            rc=$?
            unset DYLD_LIBRARY_PATH DXVK_LOG_PATH DXVK_NATIVE_VULKAN_LIBRARY
            # pictures: PNG when sips can convert (smaller), else the PPM stays
            for p in "$out"/*.ppm; do
                [ -f "$p" ] || continue
                sips -s format png "$p" --out "${p%.ppm}.png" > /dev/null 2>&1 && rm -f "$p"
            done
            kv "D3D9_${d}_$i" "$name: exit $(rc_text $rc); $(grep -m1 '^RESULT' "$out/stdout.txt")"
            grep -E '^STEP' "$out/stdout.txt" | grep -v -E ' (PASS|INFO) ' | sed 's/^/    /' >> "$SUM"
            grep -E '^TIMING' "$out/stdout.txt" | sed 's/^/    /' >> "$SUM"
            grep -h 'first draw with a new shader pair' "$out/stdout.txt" | sed 's/^ */    /' >> "$SUM"
            # the adapter answers against the Linux reference (same DXVK, another driver)
            ref=$here/reference/linux-d3d9probe-wayland-shown.txt
            if [ -f "$ref" ]; then
                grep '^Q ' "$ref" | sort > "$out/q-linux.txt"
                grep '^Q ' "$out/stdout.txt" | sort > "$out/q-mac.txt"
                diff "$out/q-linux.txt" "$out/q-mac.txt" > "$out/q-diff.txt" 2>&1
                if [ -s "$out/q-mac.txt" ]; then
                    kv "D3D9_${d}_${i}_ANSWERS" "$(grep -c '^Q ' "$out/q-mac.txt") answers, $(grep -c '^>' "$out/q-diff.txt") differ from Linux (q-diff.txt)"
                else
                    rm -f "$out/q-linux.txt" "$out/q-mac.txt" "$out/q-diff.txt"
                    kv "D3D9_${d}_${i}_ANSWERS" "none: the probe stopped before the adapter questions"
                fi
            fi
            # the same in the game's process shape (lrhost.c); always with a hidden window, so no second window
            lbin=$B/bin/d3d9probe-lr-$d
            if [ -f "$lbin" ] && [ -f "$lbin.dylib" ]; then
                lout=$RAW/g4-d3d9probe-lr-$d-$i
                mkdir -p "$lout"
                driver_env "$path"
                export DYLD_LIBRARY_PATH="$(dirname "$path"):$B/$d-install/lib:$B/sdl3-install/lib"
                export DXVK_LOG_PATH="$lout" DXVK_NATIVE_VULKAN_LIBRARY="$path"
                run_limited 600 "$lout/stdout.txt" "$lbin" --out "$lout" --frames "$FRAMES" --vk-lib "$path" --hidden
                rc=$?
                unset DYLD_LIBRARY_PATH DXVK_LOG_PATH DXVK_NATIVE_VULKAN_LIBRARY
                rm -f "$lout"/*.ppm
                kv "D3D9_LR_${d}_$i" "$name in the game's process shape (hidden): exit $(rc_text $rc); $(grep -m1 '^RESULT' "$lout/stdout.txt")"
                kv "LR_D3D9_${d}_$i" "$(lr_summary "$lout/stdout.txt")"
                grep '^LR\..*\.foreign\.' "$lout/stdout.txt" | sed 's/^/    /' >> "$SUM"
            fi
        done < "$LIBS"
    done
fi

# ---------------------------------------------------------------- G5
say "== G5 summary and privacy scrub"
{
    printf '# Mac graphics probe: results\n\n'
    printf 'Run %s on %s %s. Probe sources: scripts/mac/gfx (README.md explains every line).\n' "$STAMP" "$OS" "$HW"
    printf 'Everything here was measured by the scripts; nothing is interpreted.\n\n```text\n'
    cat "$SUM"
    printf '```\n\nRaw outputs: raw/ (log.txt is the console log, commands.txt every command with its exit code).\n'
} > "$RES/summary.md"
cp "$B/logs/status.txt" "$RAW/build-status.txt" 2>/dev/null
collect_private
for f in "$RES"/*.md "$RAW"/*.txt "$RAW"/*/*.txt "$RAW"/*/*.log; do [ -f "$f" ] && scrub_file "$f"; done
# DXVK's logs end in .log, which the repository's .gitignore leaves out: renamed (after the scrub) so they are kept
for f in "$RAW"/*/*.log; do [ -f "$f" ] && mv -f "$f" "$f.txt"; done
LEFT=$(verify_scrub "$RES")
if [ -n "$LEFT" ]; then
    say "WARNING: private values are still in these result files; check them before committing:"
    for f in $LEFT; do say "    $f"; done
    printf '\nWARNING: the scrub check found private values left in: %s\n' "$(printf '%s' "$LEFT" | tr '\n' ' ')" >> "$RES/summary.md"
else
    printf '\nPrivacy scrub: done and checked (clone path, home path, login and host names replaced by ".", "~", USER, HOST; device UUIDs removed).\n' >> "$RES/summary.md"
fi
scrub_file "$LOG"
say ""
say "Results: results/mac-gfx/${RES##*/}/ (summary.md and raw/)"
say "Check them for private details (see the brief), commit results/mac-gfx, and ask the owner before any push."
exit 0
