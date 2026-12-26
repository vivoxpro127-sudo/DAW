#!/bin/bash
# Makes the folder needed to build the Windows program on Linux.
# Use: prepare.sh <JUCE 9.0.7 folder> <mingw-w64 source folder> <new folder>
# JUCE's own folder is not touched. JUCE officially supports only Microsoft's compiler, so a copy gets five small changes.
set -e
juce=$1; mingw=$2/mingw-w64-headers/include; out=$3; here=$(cd "$(dirname "$0")" && pwd)
mkdir -p "$out/headers"; cp -r "$juce" "$out/juce"; rm -rf "$out/juce/.git"
for f in d2d1 dwrite dcomp dxgi d3d11 d3d1 uiautomation cfgmgr32 dcommon d2dbasetypes d2derr; do cp "$mingw"/$f*.h "$out/headers/"; done
cd "$out/juce/modules"
sed -i 's|#error "MinGW is not supported.*|// allowed for this build|' juce_core/system/juce_TargetPlatform.h
sed -i 's|constexpr auto formats = DWRITE_GLYPH_IMAGE_FORMATS_TRUETYPE|const auto formats = (DWRITE_GLYPH_IMAGE_FORMATS) (DWRITE_GLYPH_IMAGE_FORMATS_TRUETYPE|; s/| DWRITE_GLYPH_IMAGE_FORMATS_PREMULTIPLIED_B8G8R8A8;/| DWRITE_GLYPH_IMAGE_FORMATS_PREMULTIPLIED_B8G8R8A8);/' juce_graphics/native/juce_Direct2DGraphicsContext_windows.cpp
sed -i 's/__uuidof (device)/__uuidof (IDXGIDevice)/; s/__uuidof (surface)/__uuidof (IDXGISurface)/' juce_graphics/native/juce_DirectX_windows.cpp juce_gui_basics/native/juce_Direct2DHwndContext_windows.cpp
# without a refresh signal (Wine, some remote sessions) JUCE's refresh loop would never stop: use a 16 ms timer instead
sed -i 's/if (output->WaitForVBlank() == S_OK)/if (output->WaitForVBlank() == S_OK || (sleep (16), true))/' juce_gui_basics/native/juce_VBlank_windows.cpp
x86_64-w64-mingw32-g++-posix -O2 -c "$here/gaps.cpp" -o "$out/gaps.o"
echo "Ready: $out"
