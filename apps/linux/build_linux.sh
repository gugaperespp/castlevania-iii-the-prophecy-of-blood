#!/bin/zsh
# Monta o app do Linux (x86_64, AppImage) na máquina virtual "cv3linux" do Lima.
#   zsh linux/build_linux.sh  -> linux/build/Castlevania III - The Prophecy of Blood (Linux).zip
# A VM foi criada com: limactl start --name=cv3linux --vm-type=vz --rosetta template:default ; dentro dela: sudo apt-get install -y podman buildah xvfb
set -e
cd "${0:A:h}/.."
N="Castlevania III - The Prophecy of Blood"
export COPYFILE_DISABLE=1
T="$TMPDIR/prophecy_linux_build"; rm -rf "$T/saida"; mkdir -p "$T"
python3 mac/tools/mkbps.py >/dev/null
(cd windows && python3 tools/embed.py "$T/res_data.cpp" ../mac/Resources/hack.bps res/musica.json res/fundo.png res/logo.png res/PlayfairDisplaySC-Regular.ttf res/icon.bmp)
limactl shell --workdir=/ cv3linux bash -c 'rm -rf ~/w && mkdir -p ~/w'
tar --no-xattrs -cf - --exclude '._*' windows/src windows/res windows/vendor/imgui windows/vendor/miniz windows/vendor/stb windows/vendor/NESTOPIA_COPYING \
    linux/Dockerfile linux/monta.sh linux/vendor linux/res -C "$T" res_data.cpp | limactl shell --workdir=/ cv3linux bash -c 'tar xf - -C ~/w'
limactl shell --workdir=/ cv3linux bash -c 'cd ~/w/linux && podman build --platform=linux/amd64 -t cv3linux . && podman run --rm --platform=linux/amd64 -v ~/w:/w cv3linux bash /w/linux/monta.sh'
limactl shell --workdir=/ cv3linux bash -c 'tar cf - -C ~/w saida' | tar xf - -C "$T"
mkdir -p linux/build; OUT="$PWD/linux/build/$N (Linux).zip"; rm -f "$OUT"
(cd "$T/saida" && zip -qr -X "$OUT" "$N"); ls -la linux/build; unzip -Z "$OUT"
