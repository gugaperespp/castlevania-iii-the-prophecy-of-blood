#!/bin/zsh
# Monta o app do Windows (compilação cruzada no Mac com mingw-w64) e uma cópia de teste para o Mac.
#   zsh build_win.sh          -> build/Castlevania III - The Prophecy of Blood (Windows).zip
#   zsh build_win.sh mac      -> só a cópia de teste do Mac em $TMPDIR/prophecy_win_test
set -e
cd "${0:A:h}"
HERE="$PWD"
MAC="$HERE/../mac"
STAGE="$TMPDIR/prophecy_win_build"     # fora do SSD (exFAT cria arquivos ._)
mkdir -p "$STAGE"

# patch do jogo atual (o mesmo do app do Mac)
python3 "$MAC/tools/mkbps.py" >/dev/null
python3 tools/embed.py "$STAGE/res_data.cpp" "$MAC/Resources/hack.bps" res/musica.json res/fundo.png res/logo.png \
    res/PlayfairDisplaySC-Regular.ttf res/icon.bmp

SRC=(src/main.cpp src/core.cpp src/rom.cpp src/input.cpp src/video.cpp src/music.cpp src/ui.cpp "$STAGE/res_data.cpp")
IMGUI=(vendor/imgui/imgui.cpp vendor/imgui/imgui_draw.cpp vendor/imgui/imgui_tables.cpp vendor/imgui/imgui_widgets.cpp
       vendor/imgui/imgui_impl_sdl3.cpp vendor/imgui/imgui_impl_opengl3.cpp)
FLAGS=(-std=c++17 -O2 -Isrc -Ivendor/imgui)

# objetos que quase nunca mudam (imgui, miniz) ficam guardados
build_objs() {  # $1 compilador, $2 pasta, $3.. flags extras
    local CXX=$1 OD=$2; shift 2
    mkdir -p "$OD"
    for f in $IMGUI; do
        local o="$OD/$(basename ${f%.cpp}).o"
        [[ -f "$o" && "$o" -nt "$f" ]] || $=CXX $FLAGS "$@" -c "$f" -o "$o"
    done
}

# ---------- Mac (teste) ----------
T="$TMPDIR/prophecy_win_test"
mkdir -p "$T"
SDLP=$(brew --prefix sdl3)
build_objs "clang++" "$STAGE/obj_mac" -I"$SDLP/include"
clang -O2 -c vendor/miniz/miniz.c -o "$STAGE/obj_mac/miniz.o"
clang++ $FLAGS -I"$SDLP/include" $SRC "$STAGE"/obj_mac/*.o -L"$SDLP/lib" -lSDL3 -framework OpenGL -o "$T/prophecy"
cp "$MAC/vendor/nestopia_libretro.dylib" "$T/"
echo "teste Mac: $T/prophecy"
[[ "$1" == "mac" ]] && exit 0

# ---------- Windows ----------
W="$STAGE/win/Castlevania III - The Prophecy of Blood"
rm -rf "$STAGE/win"; mkdir -p "$W"
SDLW="$HERE/vendor/sdl3/x86_64-w64-mingw32"
WCXX="x86_64-w64-mingw32-g++"
FLAGS+=(-DNDEBUG)
build_objs "$WCXX" "$STAGE/obj_win" -I"$SDLW/include"
x86_64-w64-mingw32-gcc -O2 -c vendor/miniz/miniz.c -o "$STAGE/obj_win/miniz.o"
x86_64-w64-mingw32-windres -i res/app.rc -o "$STAGE/app_res.o" --include-dir res
$WCXX $FLAGS -I"$SDLW/include" $SRC "$STAGE"/obj_win/*.o "$STAGE/app_res.o" -L"$SDLW/lib" \
    -static -static-libgcc -static-libstdc++ "$SDLW/lib/libSDL3.dll.a" -lopengl32 -mwindows -s \
    -o "$W/Castlevania III - The Prophecy of Blood.exe"
cp "$SDLW/bin/SDL3.dll" vendor/nestopia_libretro.dll "$W/"
mkdir -p "$W/licencas"
cp vendor/NESTOPIA_COPYING "$W/licencas/Nestopia (GPL-2.0).txt"
cp vendor/sdl3/LICENSE.txt "$W/licencas/SDL3 (zlib).txt" 2>/dev/null || true
cp vendor/imgui/LICENSE.txt "$W/licencas/Dear ImGui (MIT).txt"
cp res/OFL-playfair.txt "$W/licencas/Playfair Display (OFL).txt"
cp res/LEIA-ME.txt "$W/LEIA-ME.txt"
echo "DLLs usadas pelo .exe:"; x86_64-w64-mingw32-objdump -p "$W/Castlevania III - The Prophecy of Blood.exe" | grep "DLL Name" | grep -v api-ms | sed 's/^/  /'
OUT="$HERE/build"; mkdir -p "$OUT"
rm -f "$OUT/Castlevania III - The Prophecy of Blood (Windows).zip"
(cd "$STAGE/win" && zip -qr -X "$OUT/Castlevania III - The Prophecy of Blood (Windows).zip" "Castlevania III - The Prophecy of Blood")
ls -la "$OUT"
