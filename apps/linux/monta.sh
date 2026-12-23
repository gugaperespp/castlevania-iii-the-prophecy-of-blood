#!/bin/bash
# roda dentro do contêiner (ver build_linux.sh): /w = fontes, saída em /w/saida
set -e
cd /w/windows
N="Castlevania III - The Prophecy of Blood"
A=/tmp/AppDir; mkdir -p $A/usr/bin $A/usr/lib /tmp/o /w/saida
F="-std=c++17 -O2 -DNDEBUG -Isrc -Ivendor/imgui -I/opt/sdl3/include"
for f in src/*.cpp /w/res_data.cpp vendor/imgui/imgui{,_draw,_tables,_widgets,_impl_sdl3,_impl_opengl3}.cpp; do
  echo "g++ $F -c $f -o /tmp/o/$(basename ${f%.cpp}).o"; done | xargs -P 8 -I{} sh -c "{}"
gcc -O2 -c vendor/miniz/miniz.c -o /tmp/o/miniz.o
g++ /tmp/o/*.o -o $A/usr/bin/prophecyofblood -L/opt/sdl3/lib -lSDL3 -ldl -lpthread -static-libgcc -static-libstdc++ -s -Wl,-rpath,'$ORIGIN/../lib'
cp -L /opt/sdl3/lib/libSDL3.so.0 $A/usr/lib/
cp /w/linux/vendor/nestopia_libretro.so $A/usr/bin/
cp /usr/share/fonts/truetype/dejavu/DejaVuSans.ttf $A/usr/bin/
ID=br.gugasp.prophecyofblood
cat > $A/$ID.desktop <<D
[Desktop Entry]
Type=Application
Name=$N
Exec=prophecyofblood %f
Icon=$ID
Categories=Game;
Terminal=false
D
cp /w/linux/res/icon.png $A/$ID.png; ln -s $ID.png $A/.DirIcon; ln -s usr/bin/prophecyofblood $A/AppRun
chmod -R u=rwX,go=rX $A; chmod 755 $A/usr/bin/prophecyofblood $A/usr/bin/*.so $A/usr/lib/*
mksquashfs $A /tmp/fs -root-owned -noappend -comp zstd -Xcompression-level 19 -no-progress -quiet
P="/w/saida/$N"; rm -rf "$P"; mkdir -p "$P/licencas"
cat /w/linux/vendor/appimage-runtime-x86_64 /tmp/fs > "$P/$N.AppImage"; chmod 755 "$P/$N.AppImage"
cp vendor/NESTOPIA_COPYING "$P/licencas/Nestopia (GPL-2.0).txt"; cp /opt/sdl3/LICENSE.txt "$P/licencas/SDL3 (zlib).txt"
cp vendor/imgui/LICENSE.txt "$P/licencas/Dear ImGui (MIT).txt"; cp res/OFL-playfair.txt "$P/licencas/Playfair Display (OFL).txt"
cp /usr/share/doc/fonts-dejavu-core/copyright "$P/licencas/DejaVu Sans.txt"; cp /w/linux/res/LEIA-ME.txt "$P/"
echo "glibc mais nova pedida:"; for b in $A/usr/bin/prophecyofblood $A/usr/bin/*.so $A/usr/lib/*; do echo "$(basename $b) $(objdump -T $b | grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1)"; objdump -p $b | grep NEEDED; done
