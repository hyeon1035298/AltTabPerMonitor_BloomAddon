#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-only
#
# Builds switcher-host.exe, which draws the switcher into pictures and checks its layout
# (switcher-host.cpp says how and with which options), and runs it with the arguments given
# (none: it is only built). No window is shown, no hook, no explorer. PILL_ROOT as for build.sh, OUT_DIR
# (default build/switcher-host), CXX as in PillTaskbar's tools/build-addon.sh.
set -euo pipefail

root="$(cd "$(dirname "$0")/.." && pwd)"
if [[ -z "${PILL_ROOT:-}" ]]; then
    for d in "$root/../PillTaskbar_BloomAddon" "$root/../PillTaskbar"; do
        if [[ -f "$d/common/bloom_look.h" ]]; then PILL_ROOT="$d"; break; fi
    done
fi
if [[ -z "${PILL_ROOT:-}" ]]; then
    echo "PillTaskbar_BloomAddon not found: set PILL_ROOT to a checkout of it" >&2
    exit 1
fi
cxx="${CXX:-/c/Program Files/Windhawk/Compiler/bin/clang++.exe}"
out="${OUT_DIR:-$root/build/switcher-host}"
mkdir -p "$out"

# The mod is compiled in, with the flags tools/build-addon.sh gives it.
flags=(-target x86_64-w64-mingw32 -O2 -ffp-exception-behavior=maytrap -std=c++23 -DUNICODE -D_UNICODE
       -DWINVER=0x0A00 -D_WIN32_WINNT=0x0A00 -D_WIN32_IE=0x0A00 -DNTDDI_VERSION=0x0A000008
       -D__USE_MINGW_ANSI_STDIO=0 -DPILL_RUNTIME_BUILD -DWH_MOD -DWH_MOD_ID='L"switcher-host"'
       -I"$PILL_ROOT/runtime/include" -I"$PILL_ROOT/common"
       -include "$PILL_ROOT/runtime/include/windhawk_api.h")
if [[ -n "${CPPWINRT_INCLUDE:-}" ]]; then flags+=(-isystem "$CPPWINRT_INCLUDE"); fi
libs=$(sed -n 's#^// @compilerOptions *##p' "$root/mod/bloom-alt-tab.wh.cpp")
# shellcheck disable=SC2086
"$cxx" "${flags[@]}" -ffunction-sections -fdata-sections -static -s -Wl,--gc-sections \
    "$root/tools/switcher-host.cpp" -o "$out/switcher-host.exe" $libs
echo "built $out/switcher-host.exe"
if [[ $# -gt 0 ]]; then "$out/switcher-host.exe" "$@"; fi
