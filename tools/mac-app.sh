#!/bin/bash
# A Mac app for your own use with your copy of the game in it:
#   tools/mac-app.sh GAME [OUT.app]
# GAME is the installed game (the folder with Exe/S4_Main.exe) or GOG's offline installer (.exe).
# The translated game is linked in, so the app runs at full speed and needs no compiler.
# Never pass this app on: it holds the game (tools/package.sh makes a package without it).
#
# From the environment, all optional:
#   APP_NAME    the name shown in the Dock (ReSettlered IV)
#   BUNDLE_ID   the app's identifier, which macOS keeps its permissions under
#   SDL_PREFIX  a static SDL3 (cmake -DSDL_STATIC=ON -DSDL_SHARED=OFF, then cmake --install),
#               for an app that also runs on older systems; else Homebrew's goes into the app
#   JOBS        how many files are compiled at once
set -euo pipefail

stop() { echo "$*" >&2; exit 1; }
full() { echo "$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"; }

[ $# -ge 1 ] || stop "usage: tools/mac-app.sh GAME_FOLDER_OR_SETUP.exe [OUT.app]"
[ "$(uname -sm)" = "Darwin arm64" ] || stop "This needs a Mac with Apple Silicon (M1 or newer)."
[ -e "$1" ] || stop "Not found: $1"
game=$(full "$1") app=$(full "${2:-ReSettlered4.app}")
case $app in *.app) ;; *) stop "The second name must end in .app: $app" ;; esac
cd "$(dirname "$0")/.."
case $PWD in *\ *) stop "make cannot work in a path with spaces: $PWD" ;; esac
xcode-select -p >/dev/null 2>&1 || stop "Apple's compiler is missing. Run: xcode-select --install"
command -v pkg-config >/dev/null || stop "pkg-config is missing. Run: brew install pkgconf sdl3"

build=build-mac
SDL_PREFIX=${SDL_PREFIX:-$PWD/third_party/SDL3-build-macos}
if [ -d "$SDL_PREFIX" ]; then
    export PKG_CONFIG_PATH=$SDL_PREFIX/lib/pkgconfig MACOSX_DEPLOYMENT_TARGET=13.0
    sdl=$(pkg-config --static --libs sdl3)
else
    pkg-config --exists sdl3 || stop "SDL3 is missing. Run: brew install pkgconf sdl3"
    export MACOSX_DEPLOYMENT_TARGET=$(sw_vers -productVersion | cut -d. -f1).0
    sdl=$(pkg-config --libs sdl3)
fi
mk() { make -j"${JOBS:-$(sysctl -n hw.ncpu)}" BUILD=$build SDL_LIBS="$sdl" "$@"; }
mkdir -p $build

if [ -f "$game" ]; then
    if [ ! -f $build/game/Exe/S4_Main.exe ]; then
        echo "Unpacking the installer"
        rm -rf $build/game $build/game.part
        cc -O2 -w $(pkg-config --cflags sdl3) -o $build/gog-unpack tools/gog-unpack.c runtime/inno.c \
            third_party/lzma/LzmaDec.c third_party/tinf/*.c $sdl
        $build/gog-unpack "$game" $build/game.part
        mv $build/game.part $build/game
    fi
    game=$PWD/$build/game
fi
[ -f "$game/Exe/S4_Main.exe" ] || stop "No Exe/S4_Main.exe in $game"

echo "Translating the game"
mk recomp >/dev/null
rm -rf $build/gen.new
mkdir -p $build/gen.new gen
$build/recomp/recomp "$game" $build/gen.new config | tail -1
rsync -rc --delete --exclude .stamp $build/gen.new/ gen/    # what did not change is not compiled again
rm -rf $build/gen.new
touch gen/.stamp

echo "Compiling, a few minutes the first time"
mk $build/resettlered4 >$build/build.log 2>&1 || { tail -20 $build/build.log >&2; stop "It did not compile, see $build/build.log"; }

rm -rf "$app"
mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"
bin=$app/Contents/MacOS/ReSettlered4
cp $build/resettlered4 "$bin"
dylib=$(otool -L "$bin" | awk '/libSDL3/ { print $1 }')
if [ -n "$dylib" ]; then
    mkdir "$app/Contents/Frameworks"
    cp -L "$dylib" "$app/Contents/Frameworks/libSDL3.dylib"
    chmod u+w "$app/Contents/Frameworks/libSDL3.dylib"
    install_name_tool -id @rpath/libSDL3.dylib "$app/Contents/Frameworks/libSDL3.dylib" 2>/dev/null
    install_name_tool -change "$dylib" @executable_path/../Frameworks/libSDL3.dylib "$bin" 2>/dev/null
    codesign --force --sign - "$app/Contents/Frameworks/libSDL3.dylib"
fi
cp assets/icon.icns "$app/Contents/Resources/ReSettlered4.icns"
cp -R "$game" "$app/Contents/Resources/Game"
version=$(sed -n 's/^## v\([0-9.]*\).*/\1/p' CHANGELOG.md | head -1)
sed -e 's/@VERSION@/local/' -e "s/@SHORT_VERSION@/$version/" -e "s/ReSettlered IV</${APP_NAME:-ReSettlered IV}</" \
    -e "s/io.github.djsaschajuranek.resettlered4-mac/${BUNDLE_ID:-io.github.djsaschajuranek.resettlered4-mac.local}/" \
    -e "s/>11.0</>$MACOSX_DEPLOYMENT_TARGET</" packaging/macos/Info.plist > "$app/Contents/Info.plist"
xattr -cr "$app"
codesign --force --sign - "$app" 2>/dev/null
codesign --verify --deep --strict "$app"
echo "Done: $app"
