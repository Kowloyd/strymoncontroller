#!/usr/bin/env bash
# package.sh <build folder> <label>: release archive, plus an installer on macOS and (with Inno Setup) Windows.
# Nothing is code-signed here; sign and notarise before distributing to others.
set -euo pipefail
cd "$(dirname "$0")/.."
build="${1:?build folder}"; label="${2:?label}"
version="$(sed -n 's/^project(StrymonDualControl VERSION \([0-9.]*\).*/\1/p' CMakeLists.txt)"
art="$build/StrymonDualControl_artefacts/Release"; name="StrymonDualControl-$version-$label"; stage="dist/stage/$name"
rm -rf dist/stage; mkdir -p "$stage"
for f in AU VST3 Standalone; do if [ -d "$art/$f" ]; then mkdir -p "$stage/$f"; cp -R "$art/$f/." "$stage/$f/"; fi; done
cp README.md docs/UPUTSTVO.md "$stage/"
case "$(uname -s)" in
  Darwin)
    (cd dist/stage && ditto -c -k --keepParent "$name" "../$name.zip")
    root=dist/stage/root; mkdir -p "$root/Library/Audio/Plug-Ins/Components" "$root/Library/Audio/Plug-Ins/VST3" "$root/Applications"
    cp -R "$art"/AU/*.component "$root/Library/Audio/Plug-Ins/Components/"
    cp -R "$art"/VST3/*.vst3 "$root/Library/Audio/Plug-Ins/VST3/"
    cp -R "$art"/Standalone/*.app "$root/Applications/"
    pkgbuild --root "$root" --identifier com.sdc-independent.dualcontrol.pkg --version "$version" --install-location / "dist/$name.pkg" ;;
  MINGW*|MSYS*|CYGWIN*)
    (cd dist/stage && 7z a -bso0 "../$name.zip" "$name")
    iscc="/c/Program Files (x86)/Inno Setup 6/ISCC.exe"
    if [ -x "$iscc" ]; then MSYS_NO_PATHCONV=1 "$iscc" "/DVersion=$version" "/DStage=$(cygpath -w "$PWD/$stage")" "/O$(cygpath -w "$PWD/dist")" "/F$name-setup" scripts/installer.iss; else echo "Inno Setup not found, zip only"; fi ;;
  *) tar -C dist/stage -czf "dist/$name.tar.gz" "$name" ;;
esac
rm -rf dist/stage; ls -l dist
