#!/bin/sh
# Builds out/XMTL-XPyFi-<version>.zip: driver, INF, scripts, firmware, docs.
set -e
cd "$(dirname "$0")"
./build.sh
VER=$(sed -n 's/^DriverVer *= *[^,]*,\([0-9.]*\).*/\1/p' driver/xmtlax.inf | tr -d '\r')
NAME="XMTL-XPyFi-$VER"
STAGE="out/$NAME"
rm -rf "$STAGE" "out/$NAME.zip"
mkdir -p "$STAGE"
cp out/xmtlax.sys firmware/*.ucode firmware/*.pnvm "$STAGE/"
for f in driver/xmtlax.inf driver/collect_probe.cmd driver/reset_crash_guard.cmd \
         firmware/LICENCE.iwlwifi_firmware LICENSE THIRD_PARTY.md docs/TESTING.md; do
    sed 's/\r$//; s/$/\r/' "$f" > "$STAGE/$(basename "$f")"
done
sed 's/\r$//; s/$/\r/' docs/INSTALL.md > "$STAGE/README.md"
(cd out && python3 -c "import shutil; shutil.make_archive('$NAME', 'zip', '.', '$NAME')")
echo "out/$NAME.zip"
