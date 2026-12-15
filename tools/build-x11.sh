#!/usr/bin/env bash
# Native Linux/X11 or static SH4A big-endian no-FPU build.
set -euo pipefail
if [ "$#" != 2 ] && [ "$#" != 4 ]; then
    echo "usage: $0 ENGINE_CHECKOUT OUT [SH_CROSS_PREFIX X11_PREFIX]" >&2
    exit 2
fi
top=$(cd "$(dirname "$0")/.." && pwd)
engine=$(realpath "$1")
out=$(realpath -m "$2")
test "$(git -C "$engine" rev-parse HEAD)" = 7dbcb772e3370951dda120de9ce38a749b5ca6eb
mkdir -p "$out"
prepare=()
cflags=(-std=gnu11 -D_GNU_SOURCE -Os -ffunction-sections -fdata-sections)
ldflags=(-Wl,--gc-sections)
ccbin=${CC:-cc}
if [ "$#" = 4 ]; then
    cross=$3
    xlib=$(realpath "$4")
    ccbin="${cross}gcc"
    prepare=(--sh4eb)
    cflags+=("-I$xlib/include")
    ldflags+=(-static "-L$xlib/lib")
    export PKG_CONFIG_LIBDIR="$xlib/lib/pkgconfig:$xlib/share/pkgconfig"
    export PKG_CONFIG_PATH=
    read -ra xlibs <<< "$(pkg-config --static --libs x11)"
else
    read -ra xlibs <<< "$(pkg-config --libs x11)"
    read -ra xcflags <<< "$(pkg-config --cflags x11)"
    cflags+=("${xcflags[@]}")
fi
python3 "$top/tools/prepare-x11.py" "$engine" "$out" "${prepare[@]}"
"${HOST_CC:-cc}" -O2 -D_GNU_SOURCE -I"$engine" "$out/port_stdlib.c" \
    "$engine/mquickjs_build.c" -lm -o "$out/rom-builder"
if [ "$#" = 4 ]; then
    python3 "$top/tools/make_stdlib.py" generate "$out/rom-builder" "$out/mqjs_stdlib.h" "$out/mquickjs_atom.h"
else
    # Native Linux build: the ROM builder emits little-endian data.
    # This host path is intentionally limited to little-endian targets.
    macros=$("$ccbin" -dM -E - </dev/null)
    grep -q '^#define __BYTE_ORDER__ __ORDER_LITTLE_ENDIAN__$' <<< "$macros"
    bits=$(awk '/^#define __SIZEOF_POINTER__ /{print $3*8}' <<< "$macros")
    case "$bits" in 32|64) ;; *) echo "Unsupported native pointer size" >&2; exit 1 ;; esac
    "$out/rom-builder" "-m$bits" >"$out/mqjs_stdlib.h"
    "$out/rom-builder" -a "-m$bits" >"$out/mquickjs_atom.h"
fi
"$ccbin" "${cflags[@]}" -I"$out" -I"$engine" -I"$top/src" \
    "$top/src/x11_main.c" "$out/mquickjs.c" \
    "$engine/dtoa.c" "$engine/libm.c" "$engine/cutils.c" \
    "${ldflags[@]}" "${xlibs[@]}" -lm -o "$out/mqjs"
if [ "$#" = 4 ]; then
    "${cross}strip" -s "$out/mqjs"
    "${cross}readelf" -h "$out/mqjs" | grep -q 'big endian'
    "${cross}readelf" -h "$out/mqjs" | grep -q 'sh4a-nofpu'
fi
