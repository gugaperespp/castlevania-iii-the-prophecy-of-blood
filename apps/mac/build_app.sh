#!/bin/zsh
# Monta o app do Mac: zsh apps/mac/build_app.sh
# 1) refaz o patch BPS a partir da ROM atual (CV3_CV1_todas_as_fases.nes)
# 2) compila o app em Swift e junta o núcleo Nestopia (vendor/)
# Sai em apps/mac/build/ e num .zip pronto para mandar.
set -e
cd "${0:A:h}"
NAME="Castlevania III - The Prophecy of Blood"
# o SSD externo cria arquivos ._ que quebram a assinatura: monta no disco interno
STAGE="${TMPDIR:-/tmp}/prophecy_build"
APP="$STAGE/$NAME.app"
mkdir -p build "$STAGE"
VER=${VER:-1.0}

/usr/bin/python3 tools/mkbps.py
rm -rf "$APP"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources" "$APP/Contents/Frameworks"

# SDK 26.5: no 27 o @State virou macro e as Command Line Tools não trazem o plugin
# app universal: compila para Apple Silicon e Intel e junta com lipo
for ARCH in arm64 x86_64; do
  swiftc -O -sdk /Library/Developer/CommandLineTools/SDKs/MacOSX26.5.sdk -swift-version 5 -parse-as-library \
    -target $ARCH-apple-macos13 -import-objc-header Sources/Bridge.h Sources/*.swift -lz \
    -o "$STAGE/Prophecy-$ARCH" 2>&1 | grep -E "error:" || true
  [[ -x "$STAGE/Prophecy-$ARCH" ]] || { echo "ERRO: compilação $ARCH falhou"; exit 1; }
done
lipo -create "$STAGE/Prophecy-arm64" "$STAGE/Prophecy-x86_64" -output "$APP/Contents/MacOS/Prophecy"
rm -f "$STAGE/Prophecy-arm64" "$STAGE/Prophecy-x86_64"
[[ -x "$APP/Contents/MacOS/Prophecy" ]] || { echo "ERRO: compilação falhou"; exit 1; }

cp vendor/nestopia_libretro.dylib "$APP/Contents/Frameworks/"
cp Resources/hack.bps Resources/musica.json Resources/fundo.png Resources/logo.png Resources/AppIcon.icns "$APP/Contents/Resources/"
cp vendor/NESTOPIA_COPYING "$APP/Contents/Resources/Nestopia-LICENSE.txt"

cat > "$APP/Contents/Info.plist" <<EOF
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0"><dict>
  <key>CFBundleName</key><string>Castlevania III</string><key>CFBundleDisplayName</key><string>Castlevania III - The Prophecy of Blood</string>
  <key>CFBundleDisplayName</key><string>$NAME</string>
  <key>CFBundleIdentifier</key><string>br.gugasp.prophecyofblood</string>
  <key>CFBundleExecutable</key><string>Prophecy</string>
  <key>CFBundleIconFile</key><string>AppIcon</string>
  <key>CFBundlePackageType</key><string>APPL</string>
  <key>CFBundleShortVersionString</key><string>$VER</string>
  <key>CFBundleVersion</key><string>$VER</string>
  <key>LSMinimumSystemVersion</key><string>13.0</string>
  <key>LSApplicationCategoryType</key><string>public.app-category.action-games</string>
  <key>NSHighResolutionCapable</key><true/>
  <key>CFBundleDocumentTypes</key><array><dict>
    <key>CFBundleTypeName</key><string>NES ROM</string>
    <key>CFBundleTypeRole</key><string>Viewer</string>
    <key>LSHandlerRank</key><string>Alternate</string>
    <key>LSItemContentTypes</key><array><string>public.data</string><string>public.zip-archive</string></array>
  </dict></array>
  <key>GCSupportsControllerUserInteraction</key><true/>
  <key>NSHumanReadableCopyright</key><string>Hack 2026 GUGASP. Castlevania é marca da Konami. Emulação: Nestopia (GPLv2).</string>
</dict></plist>
EOF

codesign --force --sign - "$APP/Contents/Frameworks/nestopia_libretro.dylib"
codesign --force --sign - "$APP"
codesign --verify --deep --strict "$APP"
# a música do menu é gravada da ROM no Mac da pessoa: conferir que o roteiro (Resources/musica.json) ainda chega lá
"$APP/Contents/MacOS/Prophecy" --musica-gravar ../CV3_CV1_todas_as_fases.nes "$STAGE/menu_teste.wav" || { echo "ERRO: gravação da música do menu falhou"; exit 1; }
echo "musica do menu: $(( $(stat -f %z "$STAGE/menu_teste.wav") / 192000 )) s"
rm -f "build/$NAME.zip"
OUT="$PWD/build"; (cd "$STAGE" && ditto -c -k --norsrc --keepParent "$NAME.app" "$OUT/$NAME.zip")
echo "app:  $APP"
ls -la "build/$NAME.zip"
