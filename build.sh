#!/bin/sh
# Cross-builds xmtlax.sys (XP x86, NDIS 5.1) with mingw-w64.
set -e
cd "$(dirname "$0")"
mkdir -p out
i686-w64-mingw32-gcc -O2 -Wall -Wno-unknown-pragmas -std=gnu99 \
  -D_X86_ -DNDIS_MINIPORT_DRIVER -DNDIS51_MINIPORT \
  -Iinclude -I/usr/i686-w64-mingw32/include/ddk \
  -ffreestanding -fno-stack-protector -fno-builtin -mno-stack-arg-probe \
  -nostdlib -nostartfiles -shared \
  -Wl,--subsystem,native -Wl,--entry,_DriverEntry@8 \
  -Wl,--image-base,0x10000 -Wl,--file-alignment,0x200 -Wl,--section-alignment,0x1000 \
  -Wl,--major-os-version,5 -Wl,--minor-os-version,1 \
  -Wl,--major-subsystem-version,5 -Wl,--minor-subsystem-version,1 \
  -Wl,--exclude-all-symbols \
  -o out/xmtlax.sys src/xmtlax.c -lndis -lntoskrnl -lhal -lgcc
python3 -I tools/fixpe.py out/xmtlax.sys
