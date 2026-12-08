# Third-party notices

## Linux iwlwifi (register map and boot sequence reference)

`src/iwl_ax210.h` and the hardware sequences in `src/xmtlax.c` (boot, init,
scan, connect, keys, TX/RX) are based on the Linux kernel iwlwifi driver (v6.8), which is dual-licensed GPL-2.0 OR
BSD-3-Clause. XMTLXY uses it under the BSD-3-Clause terms:

    Copyright(c) 2005-2014, 2018-2023 Intel Corporation
    Copyright(c) 2013-2015 Intel Mobile Communications GmbH
    Copyright(c) 2016-2017 Intel Deutschland GmbH
    All rights reserved.

    Redistribution and use in source and binary forms, with or without
    modification, are permitted provided that the following conditions
    are met:

     * Redistributions of source code must retain the above copyright
       notice, this list of conditions and the following disclaimer.
     * Redistributions in binary form must reproduce the above copyright
       notice, this list of conditions and the following disclaimer in
       the documentation and/or other materials provided with the
       distribution.
     * Neither the name Intel Corporation nor the names of its
       contributors may be used to endorse or promote products derived
       from this software without specific prior written permission.

    THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
    "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
    LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
    A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
    OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
    SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
    LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
    DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
    THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
    (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
    OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.

## Intel firmware

`firmware/iwlwifi-ty-a0-gf-a0-86.ucode` and `firmware/iwlwifi-ty-a0-gf-a0.pnvm`
are Intel's firmware files from linux-firmware, shipped unmodified. Their licence is in `firmware/LICENCE.iwlwifi_firmware`. It allows
redistribution in binary form without modification, with the licence included.
Note that its limited patent licence only covers use with an OSI-approved
open-source operating system.
They are not XMTLXY work and are not covered by the MIT License.

## NDIS headers

`include/ndis.h` comes from the mingw-w64 DDK headers, originally part of the
ReactOS DDK. Its header says:

    THIS SOFTWARE IS NOT COPYRIGHTED
    This source code is offered for use in the public domain. You may use,
    modify or distribute it freely.

XMTL-XPyFi makes three fixes to it: a duplicate `NDIS_REQUEST_TYPE` enum is
removed, a missing comma in `NdisMWanIndicateReceiveComplete` is added, and
`NDIS_PROC` gets the `NTAPI` calling convention (as in the ReactOS header).

---

XMTL-XPyFi is not affiliated with or endorsed by Intel, Microsoft or the
Wi-Fi Alliance.
