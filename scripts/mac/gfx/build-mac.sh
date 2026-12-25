#!/bin/bash
# build-mac.sh: builds the Mac graphics probe (see README.md in this folder). UNTESTED: written on Linux; no part
# of it has run on a Mac. Every step that fails is recorded with its full log and the script goes on with what
# can still be built. Always exits 0; the last lines say what was built.
#
#   bash scripts/mac/gfx/build-mac.sh [options]
#
# With no option it builds only vkcaps for arm64 and x86_64, and vkcaps-lr-x86_64 (vkcaps in the game's process
# shape: lrhost.c) (needs Vulkan headers: see --vk-headers).
#   --sdl3                 build SDL3 3.4.22 as a universal (x86_64 + arm64) shared library
#   --dxvk                 build DXVK 3.1.1 for x86_64 with the probe's macOS patches (dxvk-patches/*.diff)
#   --dxvk2-ref REF        also build a second DXVK at the git tag or commit REF (needs --download-dxvk or a clone
#                          with history in --dxvk-src); the patches are applied where they apply, each recorded
#   --sdl3-src DIR         an extracted SDL3-3.4.22 source folder (instead of --download-sdl3)
#   --dxvk-src DIR         a DXVK checkout at v3.1.1 with its submodules (instead of --download-dxvk); it is copied
#                          into build/ first, the patches are applied to the copy
#   --vk-headers DIR       a folder holding vulkan/vulkan_core.h (default: the DXVK copy's include/vulkan/include,
#                          then /opt/homebrew/include, /usr/local/include)
#   --vk-lib PATH          a Vulkan library or driver for the x86_64 runs (copied to build/gfx/drivers/user-x86_64/)
#   --vk-lib-arm64 PATH    the same for the arm64 runs
# Downloads (nothing is fetched without one of these; addresses and sizes are in README.md):
#   --download-sdl3        SDL3 3.4.22 release archive
#   --download-dxvk        git clone of DXVK at v3.1.1 with submodules
#   --download-meson       meson 1.3.2 release archive (run from build/, never installed); else meson on PATH
#   --download-glslang     glslang 15.1.0 source, built into build/ (native tool); else glslangValidator on PATH
#   --download-vk-headers  Vulkan-Headers at the commit DXVK 3.1.1 uses (only needed without DXVK and Homebrew's)
#   --download-kosmickrisp the Sikarugir-App/mesa-kosmickrisp release 20261128_1, x86_64 and arm64 zips
#   --download-moltenvk    the MoltenVK v1.4.2 release (MoltenVK-macos.tar)
#   --all-downloads        all of the above
# Writes only under build/gfx/ of the clone. Never uses sudo, installs nothing, changes no setting. (macOS itself
# keeps Rosetta's translations of the x86_64 programs in a system folder; that is the system's, not this script's.)
# Bash 3.2 and BSD tools as on macOS.
LC_ALL=C
export LC_ALL
here=$(cd "$(dirname "$0")" 2>/dev/null && pwd -P)
ROOT=$(cd "$here/../../.." 2>/dev/null && pwd -P)
if [ -z "$ROOT" ] || [ ! -f "$here/vkcaps.c" ]; then echo "build-mac: run it as: bash scripts/mac/gfx/build-mac.sh" >&2; exit 0; fi
B=$ROOT/build/gfx
mkdir -p "$B/logs" "$B/downloads" "$B/bin" 2>/dev/null || { echo "build-mac: cannot create $B" >&2; exit 0; }
LOG=$B/logs/build-mac.log
CMDLOG=$B/logs/commands.txt
: > "$LOG"; : > "$CMDLOG"
. "$here/common.sh"

# ---- the listed downloads (README.md names each with its address and size; override for testing only)
URL_SDL3=${GFX_URL_SDL3:-https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz}
SHA_SDL3=60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
URL_DXVK=${GFX_URL_DXVK:-https://github.com/doitsujin/dxvk}
TAG_DXVK=v3.1.1
COMMIT_DXVK=b1a1c99ab52b687cf950d62c88bc2fa316b41663
URL_MESON=${GFX_URL_MESON:-https://github.com/mesonbuild/meson/releases/download/1.3.2/meson-1.3.2.tar.gz}
URL_GLSLANG=${GFX_URL_GLSLANG:-https://github.com/KhronosGroup/glslang/archive/refs/tags/15.1.0.tar.gz}
URL_VKH=${GFX_URL_VKH:-https://github.com/KhronosGroup/Vulkan-Headers/archive/8864cdc896bbc2a9b6eb36b3218fc9ef57908d77.tar.gz}
URL_KK_X86=${GFX_URL_KK_X86:-https://github.com/Sikarugir-App/mesa-kosmickrisp/releases/download/20261128_1/kosmickrisp-x86_64.zip}
URL_KK_ARM=${GFX_URL_KK_ARM:-https://github.com/Sikarugir-App/mesa-kosmickrisp/releases/download/20261128_1/kosmickrisp-arm64.zip}
URL_MVK=${GFX_URL_MVK:-https://github.com/KhronosGroup/MoltenVK/releases/download/v1.4.2/MoltenVK-macos.tar}

DO_SDL3=0; DO_DXVK=0; DXVK2_REF=""; SDL3_SRC=""; DXVK_SRC=""; VKH=""; VKLIB=""; VKLIB_ARM=""
DL_SDL3=0; DL_DXVK=0; DL_MESON=0; DL_GLSLANG=0; DL_VKH=0; DL_KK=0; DL_MVK=0
while [ $# -gt 0 ]; do
    case "$1" in
        --sdl3) DO_SDL3=1 ;;
        --dxvk) DO_DXVK=1 ;;
        --dxvk2-ref) DXVK2_REF=$2; shift ;;
        --sdl3-src) SDL3_SRC=$2; shift ;;
        --dxvk-src) DXVK_SRC=$2; shift ;;
        --vk-headers) VKH=$2; shift ;;
        --vk-lib) VKLIB=$2; shift ;;
        --vk-lib-arm64) VKLIB_ARM=$2; shift ;;
        --download-sdl3) DL_SDL3=1 ;;
        --download-dxvk) DL_DXVK=1 ;;
        --download-meson) DL_MESON=1 ;;
        --download-glslang) DL_GLSLANG=1 ;;
        --download-vk-headers) DL_VKH=1 ;;
        --download-kosmickrisp) DL_KK=1 ;;
        --download-moltenvk) DL_MVK=1 ;;
        --all-downloads) DL_SDL3=1; DL_DXVK=1; DL_MESON=1; DL_GLSLANG=1; DL_VKH=1; DL_KK=1; DL_MVK=1 ;;
        --help|-h) sed -n '2,32p' "$0"; exit 0 ;;
        *) say "build-mac: ignoring unknown argument $1 (see --help)" ;;
    esac
    shift
done

OS=$(uname -s)
say "build-mac: $(date -u +%Y-%m-%dT%H:%M:%SZ) $OS $(uname -m), clone at ., output in build/gfx/"
[ "$OS" = Darwin ] || say "build-mac: NOTE this is not macOS; the script is meant for the Mac (on Linux use build-linux.sh)"
if ! command -v clang > /dev/null 2>&1; then say "build-mac: no clang (Xcode Command Line Tools missing: xcode-select --install); nothing can be built"; exit 0; fi
STATUS=$B/logs/status.txt
: > "$STATUS"
st() { printf '%s=%s\n' "$1" "$2" >> "$STATUS"; say "  $1=$2"; }

# ---- downloads, only those switched on
[ $DL_SDL3 = 1 ] && download sdl3 "$URL_SDL3" "$B/downloads/SDL3-3.4.22.tar.gz" && {
    h=$(shasum -a 256 "$B/downloads/SDL3-3.4.22.tar.gz" | cut -c1-64)
    [ "$h" = "$SHA_SDL3" ] && st DL_SDL3_SHA256 match || { st DL_SDL3_SHA256 "MISMATCH $h"; mv "$B/downloads/SDL3-3.4.22.tar.gz" "$B/downloads/SDL3-3.4.22.tar.gz.bad"; }
}
if [ $DL_DXVK = 1 ]; then
    if [ -d "$B/src/dxvk-clone/.git" ]; then say "download dxvk: clone already present"
    else
        say "download dxvk: git clone --branch $TAG_DXVK --recurse-submodules $URL_DXVK"
        mkdir -p "$B/src"
        if [ -n "$DXVK2_REF" ]; then
            run_limited 1800 "$B/logs/dl-dxvk.txt" git clone --recurse-submodules "$URL_DXVK" "$B/src/dxvk-clone"
        else
            run_limited 1800 "$B/logs/dl-dxvk.txt" git clone --depth 1 --branch "$TAG_DXVK" --recurse-submodules --shallow-submodules "$URL_DXVK" "$B/src/dxvk-clone"
            rc=$?
            if [ $rc != 0 ]; then
                # a shallow submodule fetch can fail on a pinned submodule commit: the same repositories, in full
                st DL_DXVK_SHALLOW "$(rc_text $rc); trying a full clone of the same repositories"
                rm -rf "$B/src/dxvk-clone"
                run_limited 1800 "$B/logs/dl-dxvk-full.txt" git clone --branch "$TAG_DXVK" --recurse-submodules "$URL_DXVK" "$B/src/dxvk-clone"
            fi
        fi
        rc=$?; st DL_DXVK "$(rc_text $rc)"
        [ -d "$B/src/dxvk-clone/.git" ] && st DL_DXVK_SUBMODULES "$(git -C "$B/src/dxvk-clone" submodule status --recursive 2>/dev/null | awk '{print $2 "@" substr($1, 1, 12)}' | tr '\n' ' ')"
    fi
    [ -d "$B/src/dxvk-clone/.git" ] && [ -z "$DXVK_SRC" ] && DXVK_SRC=$B/src/dxvk-clone
fi
if [ $DL_MESON = 1 ] && download meson "$URL_MESON" "$B/downloads/meson-1.3.2.tar.gz"; then
    mkdir -p "$B/tools" && tar -xzf "$B/downloads/meson-1.3.2.tar.gz" -C "$B/tools" 2>> "$LOG" && st MESON_UNPACKED yes
fi
if [ $DL_GLSLANG = 1 ] && download glslang "$URL_GLSLANG" "$B/downloads/glslang-15.1.0.tar.gz"; then
    mkdir -p "$B/tools/src" && tar -xzf "$B/downloads/glslang-15.1.0.tar.gz" -C "$B/tools/src" 2>> "$LOG"
    gs=$(ls -d "$B"/tools/src/glslang-15.1.0 2>/dev/null | head -1)
    if [ -n "$gs" ]; then
        say "build glslang (native, for DXVK's own shaders; no SPIRV-Tools)"
        run_limited 1800 "$B/logs/glslang-configure.txt" cmake -S "$gs" -B "$B/tools/glslang-build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
            -DCMAKE_INSTALL_PREFIX="$B/tools/glslang" -DENABLE_OPT=OFF -DGLSLANG_TESTS=OFF -DBUILD_TESTING=OFF -DENABLE_GLSLANG_BINARIES=ON
        rc=$?
        [ $rc = 0 ] && { run_limited 3600 "$B/logs/glslang-build.txt" cmake --build "$B/tools/glslang-build" --target install; rc=$?; }
        st GLSLANG_BUILD "$(rc_text $rc)"
    fi
fi
if [ $DL_VKH = 1 ] && download vulkan-headers "$URL_VKH" "$B/downloads/vulkan-headers.tar.gz"; then
    mkdir -p "$B/src" && tar -xzf "$B/downloads/vulkan-headers.tar.gz" -C "$B/src" 2>> "$LOG"
fi
if [ $DL_KK = 1 ]; then
    for a in x86_64 arm64; do
        u=$URL_KK_X86; [ $a = arm64 ] && u=$URL_KK_ARM
        if download "kosmickrisp-$a" "$u" "$B/downloads/kosmickrisp-$a.zip"; then
            rm -rf "$B/drivers/kk-$a"; mkdir -p "$B/drivers/kk-$a"
            (cd "$B/drivers/kk-$a" && unzip -q -o "$B/downloads/kosmickrisp-$a.zip") 2>> "$LOG"
            st "KK_${a}_FILES" "$(cd "$B/drivers/kk-$a" && find . -type f | sed 's|^\./||' | tr '\n' ' ')"
        fi
    done
fi
if [ $DL_MVK = 1 ] && download moltenvk "$URL_MVK" "$B/downloads/MoltenVK-macos.tar"; then
    rm -rf "$B/drivers/moltenvk"; mkdir -p "$B/drivers/moltenvk"
    tar -xf "$B/downloads/MoltenVK-macos.tar" -C "$B/drivers/moltenvk" 2>> "$LOG"
    st MVK_DYLIBS "$(cd "$B/drivers/moltenvk" && find . -name '*.dylib' | sed 's|^\./||' | tr '\n' ' ')"
fi
for pair in "x86_64:$VKLIB" "arm64:$VKLIB_ARM"; do
    a=${pair%%:*}; f=${pair#*:}
    [ -z "$f" ] && continue
    if [ -f "$f" ]; then
        mkdir -p "$B/drivers/user-$a"
        # copy the library, and a json manifest beside it that names it (a Vulkan loader needs the manifest)
        cp -p "$f" "$B/drivers/user-$a/" 2>/dev/null
        for j in "$(dirname "$f")"/*.json; do
            [ -f "$j" ] && grep -q "$(basename "$f")" "$j" 2>/dev/null && cp -p "$j" "$B/drivers/user-$a/"
        done
        printf '%s\n' "$(basename "$f")" > "$B/drivers/user-$a/MAIN"
        st "USER_LIB_$a" "$(basename "$f"): $(lib_facts "$f")"
    else
        st "USER_LIB_$a" "not a file: $f"
    fi
done

# ---- Vulkan headers
if [ -z "$VKH" ]; then
    for d in "$DXVK_SRC/include/vulkan/include" "$B/src/dxvk-clone/include/vulkan/include" "$(ls -d "$B"/src/Vulkan-Headers-* 2>/dev/null | head -1)/include" \
             /opt/homebrew/include /usr/local/include; do
        [ -f "$d/vulkan/vulkan_core.h" ] && { VKH=$d; break; }
    done
fi
if [ -n "$VKH" ] && [ -f "$VKH/vulkan/vulkan_core.h" ]; then
    st VK_HEADERS "$(grep -m1 'define VK_HEADER_VERSION ' "$VKH/vulkan/vulkan_core.h" | awk '{print $3}') from $VKH"
else
    st VK_HEADERS "none found: give --vk-headers DIR, --dxvk-src, --download-dxvk or --download-vk-headers"
    VKH=""
fi

# ---- vkcaps, arm64 and x86_64, without SDL
if [ -n "$VKH" ]; then
    run_limited 120 "$B/logs/genvk.txt" python3 -I "$here/genvk.py" "$VKH" "$B/vkcaps_gen.h"; st GENVK "$(rc_text $?)"
    for a in arm64 x86_64; do
        run_limited 300 "$B/logs/build-vkcaps-$a.txt" clang -arch $a -std=gnu11 -O1 -g -Wall -o "$B/bin/vkcaps-$a" "$here/vkcaps.c" -I"$VKH" -I"$B"
        rc=$?; st "BUILD_VKCAPS_$a" "$(rc_text $rc)"
    done
fi

# ---- the game's process shape (x86_64 only): lrhost.c as a stub that owns the low 2 GB with the LR_LOW segment (the
# link flags of the second Mac test's stub), and the probe as a dylib it loads (<stub>.dylib, entry lr_main)
LRFLAGS="-Wl,-no_pie -Wl,-pagezero_size,0x10000 -Wl,-image_base,0x200000000 -Wl,-segaddr,LR_LOW,0x10000 -Wl,-segprot,LR_LOW,rw-,---"
lr_stub() { # lr_stub NAME: bin/NAME, the stub that loads bin/NAME.dylib
    run_limited 300 "$B/logs/build-lrhost-$1.txt" clang -arch x86_64 -O1 -g -Wall $LRFLAGS -o "$B/bin/$1" "$here/lrhost.c"
    st "BUILD_LRHOST_$1" "$(rc_text $?)"
}
if [ -n "$VKH" ]; then
    lr_stub vkcaps-lr-x86_64
    run_limited 300 "$B/logs/build-vkcaps-lr-x86_64.txt" clang -arch x86_64 -std=gnu11 -O1 -g -Wall -dynamiclib -DLR_DYLIB \
        -o "$B/bin/vkcaps-lr-x86_64.dylib" "$here/vkcaps.c" -I"$VKH" -I"$B"
    st BUILD_VKCAPS_LR_x86_64 "$(rc_text $?)"
fi

# ---- SDL3 (universal)
SDLP=$B/sdl3-install
if [ $DO_SDL3 = 1 ]; then
    if [ -z "$SDL3_SRC" ] && [ -f "$B/downloads/SDL3-3.4.22.tar.gz" ]; then
        mkdir -p "$B/src" && tar -xzf "$B/downloads/SDL3-3.4.22.tar.gz" -C "$B/src" 2>> "$LOG" && SDL3_SRC=$B/src/SDL3-3.4.22
    fi
    if [ -n "$SDL3_SRC" ] && [ -f "$SDL3_SRC/CMakeLists.txt" ]; then
        say "build SDL3 (x86_64 + arm64) from $(basename "$SDL3_SRC")"
        run_limited 1800 "$B/logs/sdl3-configure.txt" cmake -S "$SDL3_SRC" -B "$B/sdl3-build" -G Ninja -DCMAKE_BUILD_TYPE=Release \
            "-DCMAKE_OSX_ARCHITECTURES=x86_64;arm64" -DCMAKE_INSTALL_PREFIX="$SDLP" -DSDL_SHARED=ON -DSDL_STATIC=OFF \
            -DSDL_TESTS=OFF -DSDL_EXAMPLES=OFF -DSDL_INSTALL_TESTS=OFF
        rc=$?
        [ $rc = 0 ] && { run_limited 3600 "$B/logs/sdl3-build.txt" cmake --build "$B/sdl3-build" --target install; rc=$?; }
        st BUILD_SDL3 "$(rc_text $rc)"
        [ -f "$SDLP/lib/libSDL3.0.dylib" ] && st SDL3_LIB "$(lib_facts "$SDLP/lib/libSDL3.0.dylib")"
    else
        st BUILD_SDL3 "no source (give --sdl3-src or --download-sdl3)"
    fi
fi
if [ -f "$SDLP/lib/libSDL3.0.dylib" ]; then
    for a in arm64 x86_64; do
        run_limited 300 "$B/logs/build-vkcaps-sdl-$a.txt" clang -arch $a -std=gnu11 -O1 -g -Wall -DVKCAPS_SDL3 -DVKCAPS_SHIM \
            -o "$B/bin/vkcaps-sdl-$a" "$here/vkcaps.c" -I"$VKH" -I"$B" -I"$SDLP/include" -L"$SDLP/lib" -lSDL3 -Wl,-rpath,"$SDLP/lib"
        st "BUILD_VKCAPS_SDL_$a" "$(rc_text $?)"
    done
fi

# ---- meson and glslang for DXVK
MESON=()
mt=$(ls "$B"/tools/meson-1.3.2/meson.py 2>/dev/null | head -1)
if [ -n "$mt" ]; then MESON=(python3 "$mt"); elif command -v meson > /dev/null 2>&1; then MESON=(meson); fi
GLSLANG=""
if [ -x "$B/tools/glslang/bin/glslang" ]; then GLSLANG=$B/tools/glslang/bin/glslang
elif [ -x "$B/tools/glslang/bin/glslangValidator" ]; then GLSLANG=$B/tools/glslang/bin/glslangValidator
elif command -v glslangValidator > /dev/null 2>&1; then GLSLANG=$(command -v glslangValidator)
elif command -v glslang > /dev/null 2>&1; then GLSLANG=$(command -v glslang); fi

# build_dxvk NAME SRC REF: copy SRC into build/gfx/src/NAME, apply the patches, configure for x86_64, build, install
build_dxvk() {
    local name=$1 src=$2 ref=$3 w=$B/src/$1 p rc ok=0 bad=0
    say "build $name from $(basename "$src")${ref:+ at $ref}"
    rm -rf "$w"
    if [ -n "$ref" ]; then
        run_limited 600 "$B/logs/$name-checkout.txt" git -C "$src" worktree add --detach "$w" "$ref"
        rc=$?; [ $rc = 0 ] && run_limited 1800 "$B/logs/$name-submodules.txt" git -C "$w" submodule update --init --recursive
    else
        mkdir -p "$w" && (cd "$src" && tar -cf - --exclude .git .) | (cd "$w" && tar -xf -)
        rc=$?
    fi
    [ $rc = 0 ] && [ -f "$w/meson.build" ] || { st "${name}_SOURCE" "FAILED ($(rc_text $rc))"; return; }
    st "${name}_COMMIT" "$(git -C "$src" rev-parse HEAD 2>/dev/null) ${ref:+(ref $ref)}"
    for p in "$here"/dxvk-patches/*.diff; do
        if (cd "$w" && patch -p1 --dry-run < "$p") > "$B/logs/$name-patch-$(basename "$p" .diff).txt" 2>&1; then
            (cd "$w" && patch -p1 < "$p") >> "$B/logs/$name-patch-$(basename "$p" .diff).txt" 2>&1 && ok=$((ok + 1))
        else
            bad=$((bad + 1)); st "${name}_PATCH_NOT_APPLIED" "$(basename "$p")"
        fi
    done
    st "${name}_PATCHES" "$ok applied, $bad not"
    [ ${#MESON[@]} -gt 0 ] || { st "${name}_BUILD" "no meson (give --download-meson)"; return; }
    [ -n "$GLSLANG" ] || { st "${name}_BUILD" "no glslang (give --download-glslang)"; return; }
    [ -f "$SDLP/lib/pkgconfig/sdl3.pc" ] || { st "${name}_BUILD" "no x86_64 SDL3 (give --sdl3)"; return; }
    cat > "$B/$name-cross.txt" <<EOF
[binaries]
c = ['clang', '-arch', 'x86_64']
cpp = ['clang++', '-arch', 'x86_64']
objc = ['clang', '-arch', 'x86_64']
ar = 'ar'
strip = 'strip'
pkg-config = 'pkg-config'
glslang = '$GLSLANG'
glslangValidator = '$GLSLANG'

[properties]
pkg_config_libdir = ['$SDLP/lib/pkgconfig']
needs_exe_wrapper = false

[host_machine]
system = 'darwin'
cpu_family = 'x86_64'
cpu = 'x86_64'
endian = 'little'
EOF
    rm -rf "$B/$name-build"
    run_limited 1800 "$B/logs/$name-configure.txt" "${MESON[@]}" setup "$B/$name-build" "$w" --cross-file "$B/$name-cross.txt" \
        --buildtype release --prefix "$B/$name-install" -Denable_d3d9=true -Denable_d3d8=false -Denable_d3d10=false \
        -Denable_d3d11=false -Denable_dxgi=false -Dnative_sdl3=enabled -Dnative_sdl2=disabled -Dnative_glfw=disabled
    rc=$?
    st "${name}_CONFIGURE" "$(rc_text $rc)"
    [ $rc = 0 ] || return
    run_limited 7200 "$B/logs/$name-build.txt" "${MESON[@]}" install -C "$B/$name-build"
    rc=$?
    st "${name}_BUILD" "$(rc_text $rc)"
    p=$(ls "$B/$name-install"/lib/libdxvk_d3d9*.dylib 2>/dev/null | head -1)
    [ -n "$p" ] && st "${name}_LIB" "$(basename "$p"): $(lib_facts "$p")"
}

if [ $DO_DXVK = 1 ]; then
    if [ -n "$DXVK_SRC" ] && [ -f "$DXVK_SRC/meson.build" ]; then
        c=$(git -C "$DXVK_SRC" rev-parse HEAD 2>/dev/null)
        [ -n "$c" ] && [ "$c" != "$COMMIT_DXVK" ] && say "NOTE the DXVK source is at $c, not $COMMIT_DXVK (v3.1.1); the patches are written for v3.1.1"
        build_dxvk dxvk "$DXVK_SRC" ""
        [ -n "$DXVK2_REF" ] && build_dxvk dxvk2 "$DXVK_SRC" "$DXVK2_REF"
    else
        st dxvk_BUILD "no source (give --dxvk-src or --download-dxvk)"
    fi
fi

# ---- d3d9probe (x86_64) against each DXVK that was built
for name in dxvk dxvk2; do
    dl=$(ls "$B/$name-install"/lib/libdxvk_d3d9*.dylib 2>/dev/null | head -1)
    [ -n "$dl" ] || continue
    [ -f "$SDLP/lib/libSDL3.0.dylib" ] || { st "BUILD_D3D9PROBE_$name" "no SDL3"; continue; }
    run_limited 600 "$B/logs/build-d3d9probe-$name.txt" clang++ -arch x86_64 -std=c++17 -O1 -g -Wall \
        -o "$B/bin/d3d9probe-$name" "$here/d3d9probe.cpp" -I"$B/$name-install/include/dxvk" -I"$SDLP/include" \
        "$dl" -L"$SDLP/lib" -lSDL3 -Wl,-rpath,"$(dirname "$dl")" -Wl,-rpath,"$SDLP/lib"
    st "BUILD_D3D9PROBE_$name" "$(rc_text $?)"
    # the same probe in the game's process shape (see lrhost.c)
    lr_stub "d3d9probe-lr-$name"
    run_limited 600 "$B/logs/build-d3d9probe-lr-$name.txt" clang++ -arch x86_64 -std=c++17 -O1 -g -Wall -dynamiclib -DLR_DYLIB \
        -o "$B/bin/d3d9probe-lr-$name.dylib" "$here/d3d9probe.cpp" -I"$B/$name-install/include/dxvk" -I"$SDLP/include" \
        "$dl" -L"$SDLP/lib" -lSDL3 -Wl,-rpath,"$(dirname "$dl")" -Wl,-rpath,"$SDLP/lib"
    st "BUILD_D3D9PROBE_LR_$name" "$(rc_text $?)"
done

say ""
say "build-mac: built:"
for f in "$B"/bin/*; do [ -f "$f" ] && say "  bin/$(basename "$f"): $(lipo -archs "$f" 2>/dev/null)"; done
say "build-mac: drivers present: $(cd "$B" && find drivers -name '*.dylib' 2>/dev/null | tr '\n' ' ')"
say "build-mac: status in build/gfx/logs/status.txt, every log in build/gfx/logs/. Next: bash scripts/mac/gfx/run-mac.sh"
exit 0
