/*
 * XMTL-XPyFi 6 - Wi-Fi 6 for Windows XP  -  xmtlax.sys
 * Target: Intel Wi-Fi 6E AX210 (PCI\VEN_8086&DEV_2725), Windows XP x86, NDIS 5.1
 *
 * Probe build, phases 1-3:
 *   Phase 1  Find the card, read PCI config + chip ID registers.
 *   Phase 2  Power up (APM init), grab NIC access, read MAC address.
 *   Phase 3  Firmware boot (ARMED RUNS ONLY):
 *            load iwlwifi-ty-a0-gf-a0-86.ucode, place its sections in DMA
 *            memory, build the gen3 context info + RX/TX rings, kick the
 *            self-load, poll for the ALIVE interrupt bit, hand the card
 *            RX buffers, read back the ALIVE notification, then stop the
 *            card's DMA, reset it and free everything.
 *
 * Interrupts stay masked the whole time (CSR_INT_MASK = 0); everything is
 * polled, so the card can never raise an IRQ we don't handle.
 *
 * Every build bows out of MiniportInitialize on purpose (Code 10).
 * Results:  HKLM\SYSTEM\CurrentControlSet\Services\xmtlax\Parameters
 *
 * Boot sequence follows Linux iwlwifi (v6.8) pcie/trans.c, trans-gen2.c,
 * ctxt-info-gen3.c and rx.c; see THIRD_PARTY.md.
 */

#define NDIS_MINIPORT_DRIVER 1
#define NDIS51_MINIPORT      1
#include <ndis.h>
#include "iwl_ax210.h"

#define XMTL_PROBE_MAGIC  0x584D544C   /* "XMTL" */
#define XMTL_PHASE        8
#define XMTL_FW_NAME      L"iwlwifi-ty-a0-gf-a0-86.ucode"
#define XMTL_PNVM_NAME    L"iwlwifi-ty-a0-gf-a0.pnvm"
#define XMTL_PARAMS_PATH  L"\\Registry\\Machine\\System\\CurrentControlSet\\Services\\xmtlax\\Parameters"

#define XMTL_MAP_LEN      0x4000       /* whole AX210 BAR0 */
#define XMTL_RXQ_SIZE     512          /* ring entries (power of 2) */
#define XMTL_RX_BUFS      128          /* RBs actually posted after ALIVE */
#define XMTL_RB_SIZE      4096
#define XMTL_CMDQ_SIZE    128          /* max(IWL_CMD_QUEUE_SIZE, min_txq_size) */
#define XMTL_MAX_SECS     160
#define XMTL_MAX_DMA      512
#define XMTL_CMD_SLOTS    8            /* command buffers, reused round-robin */
#define XMTL_CMD_BUF      4096
#define XMTL_RXLOG_MAX    48
#define XMTL_PKT_COPY     1024
#define XMTL_MAX_NETS     48
#define XMTL_IE_MAX       512          /* fixed fields + IEs kept per BSS */
#define XMTL_POLL_MS      20
#define XMTL_RESCAN_MS    60000
#define XMTL_MGMTQ_SIZE   128          /* max(IWL_MGMT_QUEUE_SIZE, min_txq_size) */
#define XMTL_BC_ENTRIES   1024         /* TFD_QUEUE_BC_SIZE_GEN3_AX210 */
#define XMTL_TX_SLOTS     64
#define XMTL_TX_SLOT_SIZE 2048
#define XMTL_MTU          1500
#define XMTL_BA_SESSIONS  2
#define XMTL_DATAQ_SIZE   256
#define XMTL_DATA_SLOTS   64
#define XMTL_BA_WIN       64
#define XMTL_INT_MASK     (CSR_INT_BIT_FH_RX | CSR_INT_BIT_SW_RX | CSR_INT_BIT_SW_ERR | CSR_INT_BIT_HW_ERR)
#define XMTL_RXETH_SLOTS  32
#define XMTL_RXETH_SIZE   1536

typedef struct _XMTL_DMA {
    PVOID                 Va;
    NDIS_PHYSICAL_ADDRESS Pa;
    ULONG                 Len;
} XMTL_DMA;

typedef struct _XMTL_SEC {
    ULONG  Offset;
    PUCHAR Data;
    ULONG  Len;
} XMTL_SEC;

typedef struct _XMTL_PROBE {
    /* phase 1 */
    ULONG VenDev, ClassRev, Subsys;
    ULONG Bar0Low, Bar0High, Bar0Length;
    ULONG MemResources, IrqResources;
    ULONG HwIfConfig, Int, GpCntrl, HwRev, RfId;
    ULONG Status;
    /* phase 2 */
    ULONG P2Status, GpAfterInit, GpAfterAccess, InitPollUs;
    ULONG MacStrap0, MacStrap1, MacOtp0, MacOtp1, MacSource;
    UCHAR Mac[6];
    /* phase 3 */
    ULONG P3Armed, P3Status, P3Stage;
    ULONG FwFileLen, FwSecRt, FwLmac, FwUmac, FwPaging, FwImlLen;
    ULONG DmaBlocks, DmaBytes;
    ULONG PciCmdBefore, PciCmdAfter;
    ULONG RfKillOff;
    ULONG ImlDone, ImlLoops, LtrLastMsg, ImlResp;
    ULONG IntAfterBoot, MsixHwCauses, MsixFhCauses;
    ULONG AliveMs, BootStage, IpcStatus;
    ULONG SbCpu1, SbCpu2, GpAfterBoot;
    ULONG ClosedRb, RxMs, PktLen, PktCmd, PktGroup;
    ULONG AliveStatus, LmacMajor, LmacMinor, UmacMajor, UmacMinor;
    ULONG MasterStopped, RxStopped;
    UCHAR AlivePkt[160];
    /* phase 4 */
    ULONG SkuId[3];
    ULONG FwCapa1;
    ULONG P4Status, P4Step;
    ULONG PnvmFileLen, PnvmLoaded, PnvmErr, PnvmChunks, PnvmBytes, PnvmVersion;
    ULONG PnvmNtfStatus, PnvmMs;
    ULONG SbModifyCfg;
    ULONG CmdsSent, PktsSeen, InitCompleteSeen, FwErrInt;
    ULONG LastCmdMs;
    ULONG NvmRspLen, NvmFlags, NvmVersion, NvmBoardType, NvmHwAddrs;
    ULONG SkuFlags, TxChains, RxChains, LarEnabled, NChannels;
    UCHAR NvmChannels[440];
    UCHAR RxLog[XMTL_RXLOG_MAX * 8];
    /* phase 5 */
    ULONG P5Status, P5Step, P5Channels, P5ScanStatus, P5ScanMs, P5LastIter;
    ULONG P5Mpdus, P5Beacons, P5BadCrc, P5Nets, P5IterNotifs;
    ULONG P5MccStatus, P5Mcc, P5MccChannels, P5MccSource;
    /* phase 6 */
    ULONG P6Status, P6ScansStarted, P6ScansDone, P6Polls, P6ScanRequests, P6Halts;
    /* phase 7 */
    ULONG P7Status, P7Step, P7Attempts, P7Channel, P7Signal, P7Rsn;
    ULONG P7QueueId, P7QueueWp, P7SessionStatus;
    ULONG P7AuthTxStatus, P7AuthStatus, P7AssocTxStatus, P7AssocStatus, P7Aid;
    ULONG P7DeauthReason, P7EapolSeen, P7TxResps, P7CleanupOk, P7AuthMode, P7EncStatus;
    ULONG P7FromAp, P7ToUs, P7LastFc;
    ULONG P7MediaUp, P7PostAssoc, P7KeysAdded, P7KeysOk, P7KeyErr, P7LastKeyIdx;
    ULONG P7EapolRx, P7EapolTx, P7DataRx, P7DataTx, P7RxDrop, P7TxDrop, P7RxDecryptFail;
    ULONG P7Disconnects, P7DiscReason, P7HsTimeouts, P7NoMatch, P7Connects;
    ULONG P7SsidSets, P7SsidRepeats, P7KeysIgnored;
    ULONG P8Ht, P8ApHtCap, P8ApMcs, P8HtProt, P8PostAssoc, P8TlcRate, P8TlcNotifs;
    ULONG P8MissedBcnNotifs, P8MissedBcnMax, P8AddbaDeclined, P8LinkSpeed;
    ULONG P8DiscLog[8];                 /* 4 x { code, seconds connected } */
    ULONG P8IntState, P8Isr, P8IntDpc, P8IntVector, P8IntLevel;
    ULONG P8AddbaReqs, P8BaAccepted, P8BaActive, P8BaStored, P8BaDropped, P8BaFlushes, P8FrameRel, P8BaErr;
    ULONG P8TxRate, P8TxMgmtRate, P8TxRetries, P8TxFailed, P8DataQ, P8DataQid, P8TxBlocked, P8DataTxQ;
    ULONG P8Power, P8ScanAborts, P8VisibleAtConnect;
    UCHAR P8WantSsid[33];
    UCHAR P7EapolTxFrame[128];
    UCHAR P7Bssid[6];
    UCHAR P7Ssid[33];
    UCHAR P7Eapol[128];
} XMTL_PROBE;

typedef struct _XMTL_NET {
    UCHAR  Bssid[6];
    UCHAR  SsidLen;
    UCHAR  Ssid[32];
    UCHAR  Channel;
    CHAR   Dbm;
    UCHAR  Sec;      /* 0 open, 1 WEP, 2 WPA, 3 WPA2/3 */
    UCHAR  Gen;      /* 0 legacy, 4 n, 5 ac, 6 ax */
    USHORT Seen;
    USHORT Cap;
    USHORT BeaconInt;
    UCHAR  Rates[16];
    UCHAR  NRates;
    UCHAR  Stale;    /* completed scans since last seen */
    ULONG  SeenMs;   /* when last heard */
    USHORT IeLen;    /* fixed 12 bytes + IEs, as in WLAN_BSSID_EX.IEs */
    UCHAR  Ies[XMTL_IE_MAX];
} XMTL_NET;

/* Visible BSS entries: seen in one of the last 3 scans. */
#define XMTL_NET_VISIBLE(n) ((n)->Stale < 3 && (n)->IeLen >= 12)

typedef struct _XMTL_CTX {
    NDIS_HANDLE  Mp;
    PUCHAR       Regs;
    XMTL_PROBE  *P;
    XMTL_DMA     Dma[XMTL_MAX_DMA];
    ULONG        DmaCount;
    XMTL_SEC     Sec[XMTL_MAX_SECS];
    ULONG        SecCount;
    PUCHAR       Iml;
    ULONG        ImlLen;
    ULONG        Capa[4];
    /* rings (phase 3+) */
    IWL_PRPH_SCRATCH       *Ps;
    IWL_PRPH_INFO          *Pi;
    IWL_CONTEXT_INFO_GEN3  *Ci;
    IWL_RX_TRANSFER_DESC   *FreeBd;
    IWL_RX_COMPLETION_DESC *UsedBd;
    volatile USHORT        *RbStts;
    IWL_TFH_TFD            *Tfd;
    PUCHAR                  Rb[XMTL_RX_BUFS];
    NDIS_PHYSICAL_ADDRESS   RbPa[XMTL_RX_BUFS];
    PUCHAR                  CmdBuf[XMTL_CMD_SLOTS];
    NDIS_PHYSICAL_ADDRESS   CmdPa[XMTL_CMD_SLOTS];
    ULONG                   RxRead, RxWrite, RxWriteActual;
    ULONG                   TxWp;
    UCHAR                   Pkt[XMTL_PKT_COPY];   /* last matched packet */
    ULONG                   PktLen;
    BOOLEAN                 Scanning;
    XMTL_NET                Net[XMTL_MAX_NETS];
    /* phase 6 runtime */
    BOOLEAN                 Running, FwDead, ScanRequested, SaveWanted, SaveInFlight;
    ULONG                   ScanStart, LastScanEnd;
    NDIS_SPIN_LOCK          Lock;
    NDIS_MINIPORT_TIMER     Timer;
    NDIS_WORK_ITEM          SaveWi;
    NDIS_PHYSICAL_ADDRESS   BarAddr;
    ULONG                   PacketFilter, Lookahead;
    ULONG                   InfraMode, AuthMode, EncStatus;
    NDIS_802_11_SSID        DesiredSsid;
    /* phase 7 connect */
    BOOLEAN                 ConnectPending, ConnectBusy, ConnInFlight;
    ULONG                   LastConnectMs;
    NDIS_WORK_ITEM          ConnWi;
    IWL_TFH_TFD            *MgmtTfd;
    PUSHORT                 MgmtBc;
    NDIS_PHYSICAL_ADDRESS   MgmtTfdPa, MgmtBcPa;
    PUCHAR                  TxBuf[XMTL_TX_SLOTS];
    NDIS_PHYSICAL_ADDRESS   TxBufPa[XMTL_TX_SLOTS];
    ULONG                   MgmtQid, MgmtWp;
    USHORT                  TxSeq;
    UCHAR                   Tgt[6];
    BOOLEAN                 AuthRx, AssocRx, SessionUp, SessionActive;
    ULONG                   LastTxStatus;
    BOOLEAN                 TxRespRx;
    /* phase 7b: connected state */
    PUCHAR                  TxBlk;
    NDIS_PHYSICAL_ADDRESS   TxBlkPa;
    ULONG                   TxOut;
    BOOLEAN                 Assoc, MediaUp, PtkSet, MacAssoc;
    BOOLEAN                 IndicateConnect, IndicateDisconnect;
    BOOLEAN                 DisconnectReq, DisconnectDeauth;
    ULONG                   AssocMs, LastSaveMs;
    USHORT                  Aid, AidRaw, ReqCap, RespCap;
    UCHAR                   ReqIes[256], RespIes[256];
    ULONG                   ReqIeLen, RespIeLen;
    NDIS_802_11_SSID        ConnSsid;
    IWL_LINK_CONFIG_CMD     LinkCmd;
    struct { ULONG Index; ULONGLONG Rsc; UCHAR Key[16]; } KeyQ[4];
    ULONG                   KeyQCount, KeyIds;
    /* received frames waiting to be indicated (filled under Lock) */
    NDIS_HANDLE             RxPktPool, RxBufPool;
    PNDIS_PACKET            RxPkt[XMTL_RXETH_SLOTS];
    PNDIS_BUFFER            RxNb[XMTL_RXETH_SLOTS];
    ULONG                   RxEthLen[XMTL_RXETH_SLOTS];
    ULONG                   RxEthHead, RxEthTail;
    BOOLEAN                 RxPoolsOk;
    /* phase 8a: HT / WMM state of the current connection */
    BOOLEAN                 HtOn, WmmOn, HtMimo, HtSmpsDyn, CtsProt;
    USHORT                  ApHtCap;
    UCHAR                   ApMcs[2], HtProtMode;
    UCHAR                   WmmAc[4][4];        /* raw WMM AC records, WMM ACI order */
    USHORT                  LegacyBits;
    /* phase 8b: RX block-ack sessions + interrupts */
    struct {
        BOOLEAN Active, Valid;
        UCHAR   Tid, Baid;
        USHORT  Head, Size, Stored;
        ULONG   StoreMs;
        USHORT  Len[XMTL_BA_WIN];
    } Ba[XMTL_BA_SESSIONS];
    struct { UCHAR Token, Tid; USHORT Params, Timeout, Ssn; BOOLEAN Del; } BaReq[4];
    ULONG                   BaReqCount;
    NDIS_MINIPORT_INTERRUPT Intr;
    BOOLEAN                 IntRegistered, IntEnabled, IndBusy;
    /* phase 8c: QoS data TX queue (TID 0), rate-controlled */
    IWL_TFH_TFD            *DataTfd;
    USHORT                 *DataBc;
    PUCHAR                  DataBlk;
    NDIS_PHYSICAL_ADDRESS   DataTfdPa, DataBcPa, DataBlkPa;
    ULONG                   DataQid, DataWp, DataOut;
    USHORT                  DataSeq;
    BOOLEAN                 DataQReady, TxBlocked, QosTxAllowed;
    ULONG                   IntVector, IntLevel, IntMode, IntShared;
} XMTL_CTX;

static UCHAR g_Reorder[XMTL_BA_SESSIONS][XMTL_BA_WIN][XMTL_RXETH_SIZE];
static UCHAR g_EthTmp[XMTL_RXETH_SIZE];

static UCHAR g_RxEth[XMTL_RXETH_SLOTS][XMTL_RXETH_SIZE];
static VOID XmtlTxMgmtLocked(XMTL_CTX *c, const UCHAR *hdr24, const UCHAR *body, ULONG blen, USHORT txFlags);
static VOID XmtlLogDisc(XMTL_CTX *c, ULONG reason);
static VOID XmtlBaReleaseBaid(XMTL_CTX *c, UCHAR baid, USHORT nssn);

static NDIS_HANDLE g_WrapperHandle = NULL;
static XMTL_CTX    g_Ctx;    /* big; keep off the kernel stack */
static XMTL_PROBE  g_Probe;

/* ----------------------------------------------------------------- */
/* Register helpers                                                  */
/* ----------------------------------------------------------------- */

#define RD(o)      (*(volatile ULONG *)(c->Regs + (o)))
#define WR(o, v)   (*(volatile ULONG *)(c->Regs + (o)) = (v))
#define SETB(o, m) WR(o, RD(o) | (m))
#define CLRB(o, m) WR(o, RD(o) & ~(m))

/* microsecond poll; returns waited us or ~0 */
static ULONG XmtlPoll(XMTL_CTX *c, ULONG off, ULONG mask, ULONG want, ULONG timeoutUs)
{
    ULONG t = 0;
    for (;;) {
        if ((RD(off) & mask) == want)
            return t;
        if (t >= timeoutUs)
            return 0xFFFFFFFF;
        NdisStallExecution(10);
        t += 10;
    }
}

static VOID XmtlWrite64(XMTL_CTX *c, ULONG off, NDIS_PHYSICAL_ADDRESS pa)
{
    WR(off, pa.LowPart);
    WR(off + 4, (ULONG)pa.HighPart);
}

static ULONGLONG XmtlPa64(NDIS_PHYSICAL_ADDRESS pa)
{
    return ((ULONGLONG)(ULONG)pa.HighPart << 32) | pa.LowPart;
}

static BOOLEAN XmtlGrabNic(XMTL_CTX *c)
{
    SETB(CSR_GP_CNTRL, CSR_GP_CNTRL_REG_FLAG_MAC_ACCESS_REQ);
    return XmtlPoll(c, CSR_GP_CNTRL,
                    CSR_GP_CNTRL_REG_FLAG_MAC_CLOCK_READY | CSR_GP_CNTRL_REG_FLAG_GOING_TO_SLEEP,
                    CSR_GP_CNTRL_REG_FLAG_MAC_CLOCK_READY, 15000) != 0xFFFFFFFF;
}

static VOID XmtlReleaseNic(XMTL_CTX *c)
{
    CLRB(CSR_GP_CNTRL, CSR_GP_CNTRL_REG_FLAG_MAC_ACCESS_REQ);
}

static VOID XmtlWriteUmacPrph(XMTL_CTX *c, ULONG addr, ULONG val)
{
    addr += IWL_AX210_UMAC_PRPH_OFFSET;
    if (XmtlGrabNic(c)) {
        WR(HBUS_TARG_PRPH_WADDR, (addr & 0x00FFFFFF) | (3u << 24));
        WR(HBUS_TARG_PRPH_WDAT, val);
        XmtlReleaseNic(c);
    }
}

static ULONG XmtlReadUmacPrph(XMTL_CTX *c, ULONG addr)
{
    ULONG v = 0xA5A5A5A5 & ~RXF_DMA_IDLE;   /* no fake "idle" if access fails */
    addr += IWL_AX210_UMAC_PRPH_OFFSET;
    if (XmtlGrabNic(c)) {
        WR(HBUS_TARG_PRPH_RADDR, (addr & 0x00FFFFFF) | (3u << 24));
        v = RD(HBUS_TARG_PRPH_RDAT);
        XmtlReleaseNic(c);
    }
    return v;
}

/* ----------------------------------------------------------------- */
/* Registry                                                          */
/* ----------------------------------------------------------------- */

static VOID XmtlWriteUlong(PCWSTR Name, ULONG Value)
{
    RtlWriteRegistryValue(RTL_REGISTRY_SERVICES, L"xmtlax\\Parameters",
                          Name, REG_DWORD, &Value, sizeof(Value));
}

/* Force Parameters key to disk, so stage markers survive a BSOD. */
static VOID XmtlFlush(VOID)
{
    UNICODE_STRING    path;
    OBJECT_ATTRIBUTES oa;
    HANDLE            h;

    RtlInitUnicodeString(&path, XMTL_PARAMS_PATH);
    InitializeObjectAttributes(&oa, &path, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
    if (NT_SUCCESS(ZwOpenKey(&h, KEY_ALL_ACCESS, &oa))) {
        ZwFlushKey(h);
        ZwClose(h);
    }
}

static ULONG XmtlReadUlong(PCWSTR Name, ULONG Default)
{
    UNICODE_STRING    path, val;
    OBJECT_ATTRIBUTES oa;
    HANDLE            h;
    UCHAR             buf[sizeof(KEY_VALUE_PARTIAL_INFORMATION) + 8];
    PKEY_VALUE_PARTIAL_INFORMATION kv = (PKEY_VALUE_PARTIAL_INFORMATION)buf;
    ULONG             got, result = Default;

    RtlInitUnicodeString(&path, XMTL_PARAMS_PATH);
    RtlInitUnicodeString(&val, Name);
    InitializeObjectAttributes(&oa, &path, OBJ_CASE_INSENSITIVE | OBJ_KERNEL_HANDLE, NULL, NULL);
    if (NT_SUCCESS(ZwOpenKey(&h, KEY_READ, &oa))) {
        if (NT_SUCCESS(ZwQueryValueKey(h, &val, KeyValuePartialInformation,
                                       kv, sizeof(buf), &got)) &&
            kv->Type == REG_DWORD && kv->DataLength == 4) {
            result = *(ULONG *)kv->Data;
        }
        ZwClose(h);
    }
    return result;
}

static VOID XmtlStage(XMTL_PROBE *p, ULONG stage)
{
    p->P3Stage = stage;
    XmtlWriteUlong(L"P3Stage", stage);
    XmtlFlush();
    DbgPrint("XMTLAX: P3 stage %u\n", stage);
}

static VOID XmtlSaveProbe(const XMTL_PROBE *p)
{
    RtlCreateRegistryKey(RTL_REGISTRY_SERVICES, L"xmtlax\\Parameters");

    XmtlWriteUlong(L"ProbeMagic",     XMTL_PROBE_MAGIC);
    XmtlWriteUlong(L"ProbePhase",     XMTL_PHASE);
    XmtlWriteUlong(L"ProbeStatus",    p->Status);
    XmtlWriteUlong(L"PciVenDev",      p->VenDev);
    XmtlWriteUlong(L"PciClassRev",    p->ClassRev);
    XmtlWriteUlong(L"PciSubsys",      p->Subsys);
    XmtlWriteUlong(L"Bar0Low",        p->Bar0Low);
    XmtlWriteUlong(L"Bar0High",       p->Bar0High);
    XmtlWriteUlong(L"Bar0Length",     p->Bar0Length);
    XmtlWriteUlong(L"MemResources",   p->MemResources);
    XmtlWriteUlong(L"IrqResources",   p->IrqResources);
    XmtlWriteUlong(L"CsrHwIfConfig",  p->HwIfConfig);
    XmtlWriteUlong(L"CsrInt",         p->Int);
    XmtlWriteUlong(L"CsrGpCntrl",     p->GpCntrl);
    XmtlWriteUlong(L"CsrHwRev",       p->HwRev);
    XmtlWriteUlong(L"CsrRfId",        p->RfId);

    XmtlWriteUlong(L"P2Status",       p->P2Status);
    XmtlWriteUlong(L"P2GpAfterInit",  p->GpAfterInit);
    XmtlWriteUlong(L"P2GpAfterAccess",p->GpAfterAccess);
    XmtlWriteUlong(L"P2InitPollUs",   p->InitPollUs);
    XmtlWriteUlong(L"MacStrap0",      p->MacStrap0);
    XmtlWriteUlong(L"MacStrap1",      p->MacStrap1);
    XmtlWriteUlong(L"MacOtp0",        p->MacOtp0);
    XmtlWriteUlong(L"MacOtp1",        p->MacOtp1);
    XmtlWriteUlong(L"MacSource",      p->MacSource);
    RtlWriteRegistryValue(RTL_REGISTRY_SERVICES, L"xmtlax\\Parameters",
                          L"MacAddress", REG_BINARY, (PVOID)p->Mac, 6);

    XmtlWriteUlong(L"P3Armed",        p->P3Armed);
    XmtlWriteUlong(L"P3Status",       p->P3Status);
    XmtlWriteUlong(L"P3Stage",        p->P3Stage);
    if (p->P3Armed) {
        XmtlWriteUlong(L"P3FwFileLen",    p->FwFileLen);
        XmtlWriteUlong(L"P3FwSecRt",      p->FwSecRt);
        XmtlWriteUlong(L"P3FwLmac",       p->FwLmac);
        XmtlWriteUlong(L"P3FwUmac",       p->FwUmac);
        XmtlWriteUlong(L"P3FwPaging",     p->FwPaging);
        XmtlWriteUlong(L"P3FwImlLen",     p->FwImlLen);
        XmtlWriteUlong(L"P3DmaBlocks",    p->DmaBlocks);
        XmtlWriteUlong(L"P3DmaBytes",     p->DmaBytes);
        XmtlWriteUlong(L"P3PciCmdBefore", p->PciCmdBefore);
        XmtlWriteUlong(L"P3PciCmdAfter",  p->PciCmdAfter);
        XmtlWriteUlong(L"P3RfKillOff",    p->RfKillOff);
        XmtlWriteUlong(L"P3ImlDone",      p->ImlDone);
        XmtlWriteUlong(L"P3ImlLoops",     p->ImlLoops);
        XmtlWriteUlong(L"P3LtrLastMsg",   p->LtrLastMsg);
        XmtlWriteUlong(L"P3ImlResp",      p->ImlResp);
        XmtlWriteUlong(L"P3IntAfterBoot", p->IntAfterBoot);
        XmtlWriteUlong(L"P3MsixHwCauses", p->MsixHwCauses);
        XmtlWriteUlong(L"P3MsixFhCauses", p->MsixFhCauses);
        XmtlWriteUlong(L"P3AliveMs",      p->AliveMs);
        XmtlWriteUlong(L"P3BootStage",    p->BootStage);
        XmtlWriteUlong(L"P3IpcStatus",    p->IpcStatus);
        XmtlWriteUlong(L"P3SbCpu1",       p->SbCpu1);
        XmtlWriteUlong(L"P3SbCpu2",       p->SbCpu2);
        XmtlWriteUlong(L"P3GpAfterBoot",  p->GpAfterBoot);
        XmtlWriteUlong(L"P3ClosedRb",     p->ClosedRb);
        XmtlWriteUlong(L"P3RxMs",         p->RxMs);
        XmtlWriteUlong(L"P3PktLen",       p->PktLen);
        XmtlWriteUlong(L"P3PktCmd",       p->PktCmd);
        XmtlWriteUlong(L"P3PktGroup",     p->PktGroup);
        XmtlWriteUlong(L"P3AliveStatus",  p->AliveStatus);
        XmtlWriteUlong(L"P3LmacMajor",    p->LmacMajor);
        XmtlWriteUlong(L"P3LmacMinor",    p->LmacMinor);
        XmtlWriteUlong(L"P3UmacMajor",    p->UmacMajor);
        XmtlWriteUlong(L"P3UmacMinor",    p->UmacMinor);
        XmtlWriteUlong(L"P3MasterStopped",p->MasterStopped);
        XmtlWriteUlong(L"P3RxStopped",    p->RxStopped);
        RtlWriteRegistryValue(RTL_REGISTRY_SERVICES, L"xmtlax\\Parameters",
                              L"P3AlivePacket", REG_BINARY, (PVOID)p->AlivePkt,
                              sizeof(p->AlivePkt));
        XmtlWriteUlong(L"P4Status",       p->P4Status);
        XmtlWriteUlong(L"P4Step",         p->P4Step);
        XmtlWriteUlong(L"P4SkuId0",       p->SkuId[0]);
        XmtlWriteUlong(L"P4SkuId1",       p->SkuId[1]);
        XmtlWriteUlong(L"P4SkuId2",       p->SkuId[2]);
        XmtlWriteUlong(L"P4FwCapa1",      p->FwCapa1);
        XmtlWriteUlong(L"P4SbModifyCfg",  p->SbModifyCfg);
        XmtlWriteUlong(L"P4PnvmFileLen",  p->PnvmFileLen);
        XmtlWriteUlong(L"P4PnvmLoaded",   p->PnvmLoaded);
        XmtlWriteUlong(L"P4PnvmErr",      p->PnvmErr);
        XmtlWriteUlong(L"P4PnvmChunks",   p->PnvmChunks);
        XmtlWriteUlong(L"P4PnvmBytes",    p->PnvmBytes);
        XmtlWriteUlong(L"P4PnvmVersion",  p->PnvmVersion);
        XmtlWriteUlong(L"P4PnvmNtfStatus",p->PnvmNtfStatus);
        XmtlWriteUlong(L"P4PnvmMs",       p->PnvmMs);
        XmtlWriteUlong(L"P4CmdsSent",     p->CmdsSent);
        XmtlWriteUlong(L"P4PktsSeen",     p->PktsSeen);
        XmtlWriteUlong(L"P4InitComplete", p->InitCompleteSeen);
        XmtlWriteUlong(L"P4FwErrInt",     p->FwErrInt);
        XmtlWriteUlong(L"P4LastCmdMs",    p->LastCmdMs);
        XmtlWriteUlong(L"P4NvmRspLen",    p->NvmRspLen);
        XmtlWriteUlong(L"P4NvmFlags",     p->NvmFlags);
        XmtlWriteUlong(L"P4NvmVersion",   p->NvmVersion);
        XmtlWriteUlong(L"P4NvmBoardType", p->NvmBoardType);
        XmtlWriteUlong(L"P4NvmHwAddrs",   p->NvmHwAddrs);
        XmtlWriteUlong(L"P4SkuFlags",     p->SkuFlags);
        XmtlWriteUlong(L"P4TxChains",     p->TxChains);
        XmtlWriteUlong(L"P4RxChains",     p->RxChains);
        XmtlWriteUlong(L"P4LarEnabled",   p->LarEnabled);
        XmtlWriteUlong(L"P4NChannels",    p->NChannels);
        RtlWriteRegistryValue(RTL_REGISTRY_SERVICES, L"xmtlax\\Parameters",
                              L"P4NvmChannels", REG_BINARY, (PVOID)p->NvmChannels,
                              sizeof(p->NvmChannels));
        XmtlWriteUlong(L"P5Status",     p->P5Status);
        XmtlWriteUlong(L"P5Step",       p->P5Step);
        XmtlWriteUlong(L"P5Channels",   p->P5Channels);
        XmtlWriteUlong(L"P5ScanStatus", p->P5ScanStatus);
        XmtlWriteUlong(L"P5ScanMs",     p->P5ScanMs);
        XmtlWriteUlong(L"P5LastIter",   p->P5LastIter);
        XmtlWriteUlong(L"P5Mpdus",      p->P5Mpdus);
        XmtlWriteUlong(L"P5Beacons",    p->P5Beacons);
        XmtlWriteUlong(L"P5BadCrc",     p->P5BadCrc);
        XmtlWriteUlong(L"P5IterNotifs", p->P5IterNotifs);
        XmtlWriteUlong(L"P5Networks",   p->P5Nets);
        XmtlWriteUlong(L"P5MccStatus",  p->P5MccStatus);
        XmtlWriteUlong(L"P5Mcc",        p->P5Mcc);
        XmtlWriteUlong(L"P5MccChannels",p->P5MccChannels);
        XmtlWriteUlong(L"P5MccSource",  p->P5MccSource);
        XmtlWriteUlong(L"P6Status",       p->P6Status);
        XmtlWriteUlong(L"P6ScansStarted", p->P6ScansStarted);
        XmtlWriteUlong(L"P6ScansDone",    p->P6ScansDone);
        XmtlWriteUlong(L"P6ScanRequests", p->P6ScanRequests);
        XmtlWriteUlong(L"P6Polls",        p->P6Polls);
        XmtlWriteUlong(L"P6Halts",        p->P6Halts);
        XmtlWriteUlong(L"P7Status",        p->P7Status);
        XmtlWriteUlong(L"P7Step",          p->P7Step);
        XmtlWriteUlong(L"P7Attempts",      p->P7Attempts);
        XmtlWriteUlong(L"P7Channel",       p->P7Channel);
        XmtlWriteUlong(L"P7Signal",        p->P7Signal);
        XmtlWriteUlong(L"P7Rsn",           p->P7Rsn);
        XmtlWriteUlong(L"P7QueueId",       p->P7QueueId);
        XmtlWriteUlong(L"P7QueueWp",       p->P7QueueWp);
        XmtlWriteUlong(L"P7SessionStatus", p->P7SessionStatus);
        XmtlWriteUlong(L"P7AuthTxStatus",  p->P7AuthTxStatus);
        XmtlWriteUlong(L"P7AuthStatus",    p->P7AuthStatus);
        XmtlWriteUlong(L"P7AssocTxStatus", p->P7AssocTxStatus);
        XmtlWriteUlong(L"P7AssocStatus",   p->P7AssocStatus);
        XmtlWriteUlong(L"P7Aid",           p->P7Aid);
        XmtlWriteUlong(L"P7DeauthReason",  p->P7DeauthReason);
        XmtlWriteUlong(L"P7EapolSeen",     p->P7EapolSeen);
        XmtlWriteUlong(L"P7TxResps",       p->P7TxResps);
        XmtlWriteUlong(L"P7CleanupOk",     p->P7CleanupOk);
        XmtlWriteUlong(L"P7AuthMode",      p->P7AuthMode);
        XmtlWriteUlong(L"P7EncStatus",     p->P7EncStatus);
        XmtlWriteUlong(L"P7FromAp",        p->P7FromAp);
        XmtlWriteUlong(L"P7ToUs",          p->P7ToUs);
        XmtlWriteUlong(L"P7LastFc",        p->P7LastFc);
        XmtlWriteUlong(L"P7MediaUp",       p->P7MediaUp);
        XmtlWriteUlong(L"P7PostAssoc",     p->P7PostAssoc);
        XmtlWriteUlong(L"P7KeysAdded",     p->P7KeysAdded);
        XmtlWriteUlong(L"P7KeysOk",        p->P7KeysOk);
        XmtlWriteUlong(L"P7KeyErr",        p->P7KeyErr);
        XmtlWriteUlong(L"P7LastKeyIdx",    p->P7LastKeyIdx);
        XmtlWriteUlong(L"P7EapolRx",       p->P7EapolRx);
        XmtlWriteUlong(L"P7EapolTx",       p->P7EapolTx);
        XmtlWriteUlong(L"P7DataRx",        p->P7DataRx);
        XmtlWriteUlong(L"P7DataTx",        p->P7DataTx);
        XmtlWriteUlong(L"P7RxDrop",        p->P7RxDrop);
        XmtlWriteUlong(L"P7TxDrop",        p->P7TxDrop);
        XmtlWriteUlong(L"P7RxDecryptFail", p->P7RxDecryptFail);
        XmtlWriteUlong(L"P7Disconnects",   p->P7Disconnects);
        XmtlWriteUlong(L"P7DiscReason",    p->P7DiscReason);
        XmtlWriteUlong(L"P7HsTimeouts",    p->P7HsTimeouts);
        XmtlWriteUlong(L"P7NoMatch",       p->P7NoMatch);
        XmtlWriteUlong(L"P7Connects",      p->P7Connects);
        XmtlWriteUlong(L"P7SsidSets",      p->P7SsidSets);
        XmtlWriteUlong(L"P7SsidRepeats",   p->P7SsidRepeats);
        XmtlWriteUlong(L"P7KeysIgnored",   p->P7KeysIgnored);
        XmtlWriteUlong(L"P8Ht",            p->P8Ht);
        XmtlWriteUlong(L"P8ApHtCap",       p->P8ApHtCap);
        XmtlWriteUlong(L"P8ApMcs",         p->P8ApMcs);
        XmtlWriteUlong(L"P8HtProt",        p->P8HtProt);
        XmtlWriteUlong(L"P8PostAssoc",     p->P8PostAssoc);
        XmtlWriteUlong(L"P8TlcRate",       p->P8TlcRate);
        XmtlWriteUlong(L"P8TlcNotifs",     p->P8TlcNotifs);
        XmtlWriteUlong(L"P8MissedBcnNotifs", p->P8MissedBcnNotifs);
        XmtlWriteUlong(L"P8MissedBcnMax",  p->P8MissedBcnMax);
        XmtlWriteUlong(L"P8AddbaDeclined", p->P8AddbaDeclined);
        XmtlWriteUlong(L"P8LinkSpeed",     p->P8LinkSpeed);
        XmtlWriteUlong(L"P8IntState",      p->P8IntState);
        XmtlWriteUlong(L"P8Isr",           p->P8Isr);
        XmtlWriteUlong(L"P8IntDpc",        p->P8IntDpc);
        XmtlWriteUlong(L"P8IntVector",     p->P8IntVector);
        XmtlWriteUlong(L"P8IntLevel",      p->P8IntLevel);
        XmtlWriteUlong(L"P8AddbaReqs",     p->P8AddbaReqs);
        XmtlWriteUlong(L"P8BaAccepted",    p->P8BaAccepted);
        XmtlWriteUlong(L"P8BaActive",      p->P8BaActive);
        XmtlWriteUlong(L"P8BaStored",      p->P8BaStored);
        XmtlWriteUlong(L"P8BaDropped",     p->P8BaDropped);
        XmtlWriteUlong(L"P8BaFlushes",     p->P8BaFlushes);
        XmtlWriteUlong(L"P8FrameRel",      p->P8FrameRel);
        XmtlWriteUlong(L"P8BaErr",         p->P8BaErr);
        XmtlWriteUlong(L"P8TxRate",        p->P8TxRate);
        XmtlWriteUlong(L"P8TxMgmtRate",    p->P8TxMgmtRate);
        XmtlWriteUlong(L"P8TxRetries",     p->P8TxRetries);
        XmtlWriteUlong(L"P8TxFailed",      p->P8TxFailed);
        XmtlWriteUlong(L"P8DataQ",         p->P8DataQ);
        XmtlWriteUlong(L"P8DataQid",       p->P8DataQid);
        XmtlWriteUlong(L"P8TxBlocked",     p->P8TxBlocked);
        XmtlWriteUlong(L"P8DataTxQ",       p->P8DataTxQ);
        XmtlWriteUlong(L"P8Power",         p->P8Power);
        XmtlWriteUlong(L"P8ScanAborts",    p->P8ScanAborts);
        XmtlWriteUlong(L"P8VisibleAtConnect", p->P8VisibleAtConnect);
        {
            WCHAR ws[33];
            ULONG k;
            for (k = 0; k < 32 && p->P8WantSsid[k]; k++)
                ws[k] = (p->P8WantSsid[k] >= 0x20 && p->P8WantSsid[k] < 0x7F) ? (WCHAR)p->P8WantSsid[k] : L'?';
            ws[k] = 0;
            RtlWriteRegistryValue(RTL_REGISTRY_SERVICES, L"xmtlax\\Parameters",
                                  L"P8WantSsid", REG_SZ, ws, (k + 1) * sizeof(WCHAR));
        }
        RtlWriteRegistryValue(RTL_REGISTRY_SERVICES, L"xmtlax\\Parameters",
                              L"P8DiscLog", REG_BINARY, (PVOID)p->P8DiscLog, sizeof(p->P8DiscLog));
        RtlWriteRegistryValue(RTL_REGISTRY_SERVICES, L"xmtlax\\Parameters",
                              L"P7EapolTxFrame", REG_BINARY, (PVOID)p->P7EapolTxFrame, sizeof(p->P7EapolTxFrame));
        RtlWriteRegistryValue(RTL_REGISTRY_SERVICES, L"xmtlax\\Parameters",
                              L"P7Bssid", REG_BINARY, (PVOID)p->P7Bssid, 6);
        if (p->P7Ssid[0]) {
            WCHAR ws[33]; ULONG k;
            for (k = 0; k < 32 && p->P7Ssid[k]; k++)
                ws[k] = (p->P7Ssid[k] >= 0x20 && p->P7Ssid[k] < 0x7F) ? (WCHAR)p->P7Ssid[k] : L'?';
            ws[k] = 0;
            RtlWriteRegistryValue(RTL_REGISTRY_SERVICES, L"xmtlax\\Parameters",
                                  L"P7Ssid", REG_SZ, ws, (k + 1) * sizeof(WCHAR));
        }
        RtlWriteRegistryValue(RTL_REGISTRY_SERVICES, L"xmtlax\\Parameters",
                              L"P7EapolFrame", REG_BINARY, (PVOID)p->P7Eapol, sizeof(p->P7Eapol));
        RtlWriteRegistryValue(RTL_REGISTRY_SERVICES, L"xmtlax\\Parameters",
                              L"P4RxLog", REG_BINARY, (PVOID)p->RxLog,
                              p->PktsSeen < XMTL_RXLOG_MAX ? (p->PktsSeen ? p->PktsSeen * 8 : 8)
                                                            : sizeof(p->RxLog));
    }
    XmtlFlush();

    DbgPrint("XMTLAX: P1 %u P2 %u MAC %02X:%02X:%02X:%02X:%02X:%02X\n",
             p->Status, p->P2Status, p->Mac[0], p->Mac[1], p->Mac[2],
             p->Mac[3], p->Mac[4], p->Mac[5]);
    DbgPrint("XMTLAX: P3 armed %u status %u stage %u alive %ums status %04X\n",
             p->P3Armed, p->P3Status, p->P3Stage, p->AliveMs, p->AliveStatus);
}

/* ----------------------------------------------------------------- */
/* Phase 2: power-up + MAC address                                   */
/* ----------------------------------------------------------------- */

static VOID XmtlFlipMac(ULONG a0, ULONG a1, PUCHAR out)
{
    PUCHAR b1 = (PUCHAR)&a1, b0 = (PUCHAR)&a0;
    out[0] = b1[1]; out[1] = b1[0];
    out[2] = b0[3]; out[3] = b0[2]; out[4] = b0[1]; out[5] = b0[0];
}

static BOOLEAN XmtlMacValid(const UCHAR *m)
{
    ULONG i, ones = 0, zeros = 0;
    for (i = 0; i < 6; i++) {
        if (m[i] == 0xFF) ones++;
        if (m[i] == 0x00) zeros++;
    }
    if (ones == 6 || zeros == 6) return FALSE;
    if (m[0] & 0x01) return FALSE;
    return TRUE;
}

/* Linux iwl_pcie_gen2_apm_init + iwl_finish_nic_init */
static BOOLEAN XmtlApmInit(XMTL_CTX *c, ULONG *pollUs)
{
    ULONG t;
    SETB(CSR_GIO_CHICKEN_BITS, CSR_GIO_CHICKEN_BITS_REG_BIT_L1A_NO_L0S_RX);
    SETB(CSR_DBG_HPET_MEM_REG, CSR_DBG_HPET_MEM_REG_VAL);
    SETB(CSR_HW_IF_CONFIG_REG, CSR_HW_IF_CONFIG_REG_BIT_HAP_WAKE_L1A);
    SETB(CSR_GIO_REG, CSR_GIO_REG_VAL_L0S_DISABLED);       /* apm_config */
    SETB(CSR_GP_CNTRL, CSR_GP_CNTRL_REG_FLAG_INIT_DONE);
    t = XmtlPoll(c, CSR_GP_CNTRL, CSR_GP_CNTRL_REG_FLAG_MAC_CLOCK_READY,
                 CSR_GP_CNTRL_REG_FLAG_MAC_CLOCK_READY, 25000);
    if (pollUs) *pollUs = t;
    return t != 0xFFFFFFFF;
}

static VOID XmtlSwReset(XMTL_CTX *c)
{
    SETB(CSR_RESET, CSR_RESET_REG_FLAG_SW_RESET);
    NdisMSleep(6000);
}

static VOID XmtlPhase2(XMTL_CTX *c)
{
    XMTL_PROBE *p = c->P;

    if (!XmtlApmInit(c, &p->InitPollUs)) {
        p->GpAfterInit = RD(CSR_GP_CNTRL);
        p->P2Status = 1;
        goto reset;
    }
    p->GpAfterInit = RD(CSR_GP_CNTRL);

    if (!XmtlGrabNic(c)) {
        p->GpAfterAccess = RD(CSR_GP_CNTRL);
        p->P2Status = 2;
        goto release;
    }
    p->GpAfterAccess = RD(CSR_GP_CNTRL);

    p->MacStrap0 = RD(CSR_MAC_ADDR0_STRAP);
    p->MacStrap1 = RD(CSR_MAC_ADDR1_STRAP);
    p->MacOtp0   = RD(CSR_MAC_ADDR0_OTP);
    p->MacOtp1   = RD(CSR_MAC_ADDR1_OTP);

    XmtlFlipMac(p->MacStrap0, p->MacStrap1, p->Mac);
    if (XmtlMacValid(p->Mac)) {
        p->MacSource = 1;
    } else {
        XmtlFlipMac(p->MacOtp0, p->MacOtp1, p->Mac);
        if (XmtlMacValid(p->Mac)) {
            p->MacSource = 2;
        } else {
            p->MacSource = 0;
            p->P2Status = 3;
        }
    }

release:
    XmtlReleaseNic(c);
reset:
    CLRB(CSR_GP_CNTRL, CSR_GP_CNTRL_REG_FLAG_INIT_DONE);
    XmtlSwReset(c);
}

/* ----------------------------------------------------------------- */
/* Phase 3: DMA helpers                                              */
/* ----------------------------------------------------------------- */

static PVOID XmtlDmaAlloc(XMTL_CTX *c, ULONG len, NDIS_PHYSICAL_ADDRESS *pa)
{
    XMTL_DMA *d;
    PVOID va = NULL;
    NDIS_PHYSICAL_ADDRESS phys;

    if (c->DmaCount >= XMTL_MAX_DMA || len == 0)
        return NULL;

    NdisMAllocateSharedMemory(c->Mp, len, FALSE, &va, &phys);
    if (va == NULL)
        return NULL;

    /* XP x86 non-PAE: device addresses must stay below 4 GB */
    if (phys.HighPart != 0 || (ULONGLONG)phys.LowPart + len > 0x100000000ULL) {
        NdisMFreeSharedMemory(c->Mp, len, FALSE, va, phys);
        return NULL;
    }

    NdisZeroMemory(va, len);
    d = &c->Dma[c->DmaCount++];
    d->Va = va; d->Pa = phys; d->Len = len;
    c->P->DmaBlocks = c->DmaCount;
    c->P->DmaBytes += len;
    if (pa) *pa = phys;
    return va;
}

static VOID XmtlDmaFreeAll(XMTL_CTX *c)
{
    while (c->DmaCount) {
        XMTL_DMA *d = &c->Dma[--c->DmaCount];
        NdisMFreeSharedMemory(c->Mp, d->Len, FALSE, d->Va, d->Pa);
    }
}

/* ----------------------------------------------------------------- */
/* Phase 3: firmware file                                            */
/* ----------------------------------------------------------------- */

static ULONG XmtlParseFw(XMTL_CTX *c, PUCHAR fw, ULONG len)
{
    ULONG off = IWL_TLV_HEADER_SIZE;

    if (len < IWL_TLV_HEADER_SIZE ||
        *(ULONG *)(fw + 0) != 0 ||
        *(ULONG *)(fw + 4) != IWL_TLV_UCODE_MAGIC)
        return 1;

    while (off + 8 <= len) {
        ULONG type = *(ULONG *)(fw + off);
        ULONG tlen = *(ULONG *)(fw + off + 4);
        PUCHAR data = fw + off + 8;

        if (tlen > len - off - 8)
            return 2;

        if (type == IWL_UCODE_TLV_SEC_RT) {
            if (tlen < 4 || c->SecCount >= XMTL_MAX_SECS)
                return 3;
            c->Sec[c->SecCount].Offset = *(ULONG *)data;
            c->Sec[c->SecCount].Data   = data + 4;
            c->Sec[c->SecCount].Len    = tlen - 4;
            c->SecCount++;
        } else if (type == IWL_UCODE_TLV_IML) {
            c->Iml    = data;
            c->ImlLen = tlen;
        } else if (type == IWL_UCODE_TLV_ENABLED_CAPABILITIES && tlen >= 8) {
            ULONG idx = *(ULONG *)data;
            if (idx < 4)
                c->Capa[idx] = *(ULONG *)(data + 4);
        }
        off += 8 + ((tlen + 3) & ~3u);
    }

    if (c->SecCount == 0 || c->Iml == NULL || c->ImlLen == 0)
        return 4;
    return 0;
}

static ULONG XmtlNumSections(XMTL_CTX *c, ULONG start)
{
    ULONG n = 0;
    while (start < c->SecCount &&
           c->Sec[start].Offset != CPU1_CPU2_SEPARATOR_SECTION &&
           c->Sec[start].Offset != PAGING_SEPARATOR_SECTION) {
        start++; n++;
    }
    return n;
}

/* Linux iwl_pcie_init_fw_sec */
static BOOLEAN XmtlInitFwSec(XMTL_CTX *c, IWL_PRPH_SCRATCH *ps)
{
    ULONG lmac, umac, paging, i, idx = 0;
    NDIS_PHYSICAL_ADDRESS pa;
    PVOID va;

    lmac   = XmtlNumSections(c, 0);
    umac   = XmtlNumSections(c, lmac + 1);
    paging = XmtlNumSections(c, lmac + umac + 2);
    c->P->FwLmac = lmac; c->P->FwUmac = umac; c->P->FwPaging = paging;

    if (lmac > IWL_MAX_DRAM_ENTRY || umac > IWL_MAX_DRAM_ENTRY ||
        paging > IWL_MAX_DRAM_ENTRY)
        return FALSE;

    for (i = 0; i < lmac; i++, idx++) {
        va = XmtlDmaAlloc(c, c->Sec[idx].Len, &pa);
        if (!va) return FALSE;
        NdisMoveMemory(va, c->Sec[idx].Data, c->Sec[idx].Len);
        ps->lmac_img[i] = XmtlPa64(pa);
    }
    for (i = 0; i < umac; i++, idx++) {
        XMTL_SEC *s = &c->Sec[idx + 1];          /* skip lmac separator */
        va = XmtlDmaAlloc(c, s->Len, &pa);
        if (!va) return FALSE;
        NdisMoveMemory(va, s->Data, s->Len);
        ps->umac_img[i] = XmtlPa64(pa);
    }
    for (i = 0; i < paging; i++) {
        XMTL_SEC *s = &c->Sec[idx + i + 2];      /* skip both separators */
        va = XmtlDmaAlloc(c, s->Len, &pa);
        if (!va) return FALSE;
        NdisMoveMemory(va, s->Data, s->Len);
        ps->virtual_img[i] = XmtlPa64(pa);
    }
    return TRUE;
}

/* Linux iwl_pcie_set_hw_ready / iwl_pcie_prepare_card_hw (shortened) */
static BOOLEAN XmtlPrepareCardHw(XMTL_CTX *c)
{
    ULONG iter, t;

    for (iter = 0; iter < 4; iter++) {
        if (iter > 0) {
            SETB(CSR_DBG_LINK_PWR_MGMT_REG, CSR_RESET_LINK_PWR_MGMT_DISABLED);
            SETB(CSR_HW_IF_CONFIG_REG, CSR_HW_IF_CONFIG_REG_PREPARE);
        }
        for (t = 0; t < 150000; t += 1000) {
            SETB(CSR_HW_IF_CONFIG_REG, CSR_HW_IF_CONFIG_REG_BIT_NIC_READY);
            if (XmtlPoll(c, CSR_HW_IF_CONFIG_REG,
                         CSR_HW_IF_CONFIG_REG_BIT_NIC_READY,
                         CSR_HW_IF_CONFIG_REG_BIT_NIC_READY, 50) != 0xFFFFFFFF) {
                SETB(CSR_MBOX_SET_REG, CSR_MBOX_SET_REG_OS_ALIVE);
                return TRUE;
            }
            if (iter == 0) break;   /* first try is the quick one */
            NdisMSleep(1000);
        }
    }
    return FALSE;
}

static VOID XmtlDisableInts(XMTL_CTX *c)
{
    WR(CSR_INT_MASK, 0);
    WR(CSR_INT, 0xFFFFFFFF);
    WR(CSR_FH_INT_STATUS, 0xFFFFFFFF);
}

/* Linux _iwl_trans_pcie_gen2_stop_device order: ints off, stop master,
 * SW reset, clear INIT_DONE, retake ownership. DMA freed only after. */
static VOID XmtlStopDevice(XMTL_CTX *c)
{
    ULONG t;

    XmtlDisableInts(c);

    /* Linux iwl_pcie_rx_stop (AX210): stop RX DMA, wait for idle (1 ms) */
    XmtlWriteUmacPrph(c, RFH_RXF_DMA_CFG_GEN3, 0);
    for (t = 0; t < 1000; t += 10) {
        if (XmtlReadUmacPrph(c, RFH_GEN_STATUS_GEN3) & RXF_DMA_IDLE) {
            c->P->RxStopped = 1;
            break;
        }
        NdisStallExecution(10);
    }

    SETB(CSR_RESET, CSR_RESET_REG_FLAG_STOP_MASTER);
    c->P->MasterStopped =
        XmtlPoll(c, CSR_RESET, CSR_RESET_REG_FLAG_MASTER_DISABLED,
                 CSR_RESET_REG_FLAG_MASTER_DISABLED, 100) != 0xFFFFFFFF;
    XmtlSwReset(c);
    CLRB(CSR_GP_CNTRL, CSR_GP_CNTRL_REG_FLAG_INIT_DONE);
    XmtlPrepareCardHw(c);
    XmtlDisableInts(c);
}

/* ----------------------------------------------------------------- */
/* Phase 4: RX processing                                            */
/* ----------------------------------------------------------------- */

#define XMTL_FW_ERR_BITS (CSR_INT_BIT_SW_ERR | CSR_INT_BIT_HW_ERR)

/* Walk all closed RBs; log every packet; copy the first one that matches
 * (group, cmd, seq) into c->Pkt. seq == 0xFFFF means "any notification
 * with that group/cmd". Buffers go straight back to the device. */
/* legacy (0) and long (1) groups are the same command space */
#define GRP_EQ(a, b) ((a) == (b) || ((a) <= 1 && (b) <= 1))

static VOID XmtlHandleMpdu(XMTL_CTX *c, PUCHAR pkt, ULONG len);
static VOID XmtlHandleScanNotif(XMTL_CTX *c, IWL_RX_PACKET_HDR *h, ULONG len);

static BOOLEAN XmtlRxProcess(XMTL_CTX *c, ULONG group, ULONG cmd, ULONG seq)
{
    XMTL_PROBE *p = c->P;
    BOOLEAN found = FALSE;
    ULONG r = (*c->RbStts & 0x0FFF) & (XMTL_RXQ_SIZE - 1);

    while (c->RxRead != r) {
        ULONG rbid = c->UsedBd[c->RxRead].rbid;

        if (rbid >= 1 && rbid <= XMTL_RX_BUFS) {
            PUCHAR buf = c->Rb[rbid - 1];
            ULONG off = 0;

            /* AX210 puts one packet per RB, but walk like Linux does */
            while (off + 8 < XMTL_RB_SIZE) {
                IWL_RX_PACKET_HDR *h = (IWL_RX_PACKET_HDR *)(buf + off);
                ULONG len;

                if (h->len_n_flags == FH_RSCSR_FRAME_INVALID)
                    break;
                len = (h->len_n_flags & FH_RSCSR_FRAME_SIZE_MSK) + 4;
                if (len < sizeof(*h) || off + len > XMTL_RB_SIZE)
                    break;

                if (p->PktsSeen < XMTL_RXLOG_MAX &&
                    !(h->cmd == REPLY_RX_MPDU_CMD && GRP_EQ(h->group_id, 0))) {
                    PUCHAR e = &p->RxLog[p->PktsSeen * 8];
                    e[0] = h->group_id;
                    e[1] = h->cmd;
                    *(USHORT *)(e + 2) = h->sequence;
                    *(USHORT *)(e + 4) = (USHORT)len;
                    *(USHORT *)(e + 6) = (len >= 12) ? *(USHORT *)(h + 1) : 0;
                }
                if (!(h->cmd == REPLY_RX_MPDU_CMD && GRP_EQ(h->group_id, 0)))
                    p->PktsSeen++;

                if (h->group_id == LEGACY_GROUP && h->cmd == INIT_COMPLETE_NOTIF)
                    p->InitCompleteSeen = 1;

                if (GRP_EQ(h->group_id, LEGACY_GROUP) && h->cmd == TX_CMD &&
                    len >= sizeof(*h) + IWL_TX_RESP_STATUS_OFFSET + 2) {
                    PUCHAR tr = (PUCHAR)(h + 1);
                    USHORT st = *(USHORT *)(tr + IWL_TX_RESP_STATUS_OFFSET);
                    ULONG qid = *(USHORT *)(tr + 36);              /* tx_queue (Linux, new TX API) */
                    p->P7TxResps++;
                    p->P8TxRetries += tr[3];                       /* failure_frame */
                    if ((st & TX_STATUS_MSK) != TX_STATUS_SUCCESS) p->P8TxFailed++;
                    if (c->DataQReady && qid == c->DataQid) {
                        p->P8TxRate = *(ULONG *)(tr + 4);          /* initial_rate */
                        if (c->DataOut) c->DataOut--;
                    } else {
                        p->P8TxMgmtRate = *(ULONG *)(tr + 4);
                        c->LastTxStatus = st;
                        c->TxRespRx = TRUE;
                        if (c->TxOut) c->TxOut--;
                    }
                } else if (h->group_id == MAC_CONF_GROUP && h->cmd == SESSION_PROTECTION_NOTIF &&
                           len >= sizeof(*h) + 8) {
                    /* { mac_link_id, status, start, conf_id } */
                    ULONG stt = *(ULONG *)((PUCHAR)(h + 1) + 4);
                    ULONG start = (len >= sizeof(*h) + 12) ? *(ULONG *)((PUCHAR)(h + 1) + 8) : 1;
                    p->P7SessionStatus = stt | (start << 8);
                    c->SessionUp     = TRUE;
                    c->SessionActive = (stt == 1 && start == 1);
                }

                if (h->group_id == DATA_PATH_GROUP && h->cmd == TLC_MNG_UPDATE_NOTIF &&
                    len >= sizeof(*h) + 12) {
                    p->P8TlcNotifs++;
                    p->P8TlcRate = *(ULONG *)((PUCHAR)(h + 1) + 8);
                } else if (GRP_EQ(h->group_id, LEGACY_GROUP) && h->cmd == FRAME_RELEASE &&
                           len >= sizeof(*h) + 4) {
                    PUCHAR fr = (PUCHAR)(h + 1);
                    XmtlBaReleaseBaid(c, fr[0], (USHORT)((fr[2] | (fr[3] << 8)) & 0x0FFF));
                } else if (GRP_EQ(h->group_id, LEGACY_GROUP) && h->cmd == BAR_FRAME_RELEASE &&
                           len >= sizeof(*h) + 8) {
                    ULONG bi = *(ULONG *)((PUCHAR)(h + 1) + 4);
                    XmtlBaReleaseBaid(c, (UCHAR)((bi >> 24) & 0x3F), (USHORT)(bi & 0x0FFF));
                } else if (GRP_EQ(h->group_id, LEGACY_GROUP) && h->cmd == MISSED_BEACONS_NOTIFICATION &&
                           len >= sizeof(*h) + 12) {
                    ULONG consec = *(ULONG *)((PUCHAR)(h + 1) + 8);
                    p->P8MissedBcnNotifs++;
                    if (consec > p->P8MissedBcnMax) p->P8MissedBcnMax = consec;
                }

                if ((c->Scanning || c->Running) && GRP_EQ(h->group_id, LEGACY_GROUP)) {
                    if (h->cmd == REPLY_RX_MPDU_CMD)
                        XmtlHandleMpdu(c, (PUCHAR)h, len);
                    else
                        XmtlHandleScanNotif(c, h, len);
                }

                if (!found && GRP_EQ(h->group_id, group) && h->cmd == cmd &&
                    (seq == 0xFFFF || h->sequence == seq)) {
                    c->PktLen = (len < XMTL_PKT_COPY) ? len : XMTL_PKT_COPY;
                    NdisMoveMemory(c->Pkt, h, c->PktLen);
                    found = TRUE;
                }

                off += (len + 0x3F) & ~0x3Fu;   /* FH_RSCSR_FRAME_ALIGN */
            }

            /* give the buffer straight back (restock) */
            c->FreeBd[c->RxWrite].addr = XmtlPa64(c->RbPa[rbid - 1]);
            c->FreeBd[c->RxWrite].rbid = (USHORT)rbid;
            c->RxWrite = (c->RxWrite + 1) & (XMTL_RXQ_SIZE - 1);
        }
        c->RxRead = (c->RxRead + 1) & (XMTL_RXQ_SIZE - 1);
    }

    if (c->RxWriteActual != (c->RxWrite & ~7u)) {
        c->RxWriteActual = c->RxWrite & ~7u;
        WR(RFH_Q0_FRBDCB_WIDX_TRG, c->RxWriteActual);
    }
    return found;
}

/* Poll RX until a match, a firmware error, or timeout. */
static ULONG XmtlNowMs(VOID)
{
    ULONG t;
    NdisGetSystemUpTime(&t);
    return t;
}

static BOOLEAN XmtlRxWait(XMTL_CTX *c, ULONG group, ULONG cmd, ULONG seq, ULONG timeoutMs)
{
    ULONG start = XmtlNowMs(), ms;
    for (;;) {
        ULONG v;
        ms = XmtlNowMs() - start;
        if (XmtlRxProcess(c, group, cmd, seq)) {
            c->P->LastCmdMs = ms;
            return TRUE;
        }
        v = RD(CSR_INT);
        if (v == 0xFFFFFFFF || (v & XMTL_FW_ERR_BITS)) {
            c->P->FwErrInt = v;
            return FALSE;
        }
        if (ms >= timeoutMs)
            return FALSE;
        NdisMSleep(2000);
    }
}

/* ----------------------------------------------------------------- */
/* Phase 4: host commands (Linux iwl_pcie_gen2_enqueue_hcmd)         */
/* ----------------------------------------------------------------- */

static ULONG XmtlSendCmd(XMTL_CTX *c, UCHAR group, UCHAR cmd,
                         const VOID *payload, USHORT len)
{
    ULONG idx  = c->TxWp & (XMTL_CMDQ_SIZE - 1);
    ULONG slot = c->TxWp & (XMTL_CMD_SLOTS - 1);
    PUCHAR buf = c->CmdBuf[slot];
    IWL_CMD_HEADER_WIDE *hdr = (IWL_CMD_HEADER_WIDE *)(buf + 64);
    IWL_TFH_TFD *tfd = &c->Tfd[idx];
    ULONG total = sizeof(*hdr) + len;
    ULONG tb0 = (total < IWL_FIRST_TB_SIZE) ? total : IWL_FIRST_TB_SIZE;
    ULONG seq = QUEUE_TO_SEQ(0) | INDEX_TO_SEQ(c->TxWp);

    if (total > XMTL_CMD_BUF - 64)
        return 0xFFFFFFFF;

    /* Linux iwl_trans_send_cmd: with wide headers, legacy (group 0)
     * commands are always sent as IWL_ALWAYS_LONG_GROUP (1). The firmware
     * asserts on group 0. */
    if (group == LEGACY_GROUP)
        group = LONG_GROUP;

    NdisZeroMemory(buf, 64 + total);
    hdr->cmd      = cmd;
    hdr->group_id = group;
    hdr->sequence = (USHORT)seq;
    hdr->length   = len;
    hdr->reserved = 0;
    hdr->version  = 0;
    if (len)
        NdisMoveMemory(hdr + 1, payload, len);

    /* tb0 = copy of the first 20 bytes in its own area (first_tb_bufs) */
    NdisMoveMemory(buf, hdr, tb0);

    NdisZeroMemory(tfd, sizeof(*tfd));
    tfd->tbs[0].addr   = XmtlPa64(c->CmdPa[slot]);
    tfd->tbs[0].tb_len = (USHORT)tb0;
    tfd->num_tbs = 1;
    if (total > tb0) {
        tfd->tbs[1].addr   = XmtlPa64(c->CmdPa[slot]) + 64 + tb0;
        tfd->tbs[1].tb_len = (USHORT)(total - tb0);
        tfd->num_tbs = 2;
    }

    c->TxWp++;
    WR(HBUS_TARG_WRPTR, (c->TxWp & 0xFFFF) | (0 << 16));
    c->P->CmdsSent++;
    return seq;
}

/* send + wait for the matching response */
static BOOLEAN XmtlCmdSync(XMTL_CTX *c, UCHAR group, UCHAR cmd,
                           const VOID *payload, USHORT len, ULONG timeoutMs)
{
    ULONG seq = XmtlSendCmd(c, group, cmd, payload, len);
    if (seq == 0xFFFFFFFF)
        return FALSE;
    return XmtlRxWait(c, group, cmd, seq, timeoutMs);
}

/* ----------------------------------------------------------------- */
/* Phase 4: PNVM (Linux fw/pnvm.c + ctxt-info-gen3 load_pnvm)        */
/* ----------------------------------------------------------------- */

static ULONG XmtlLoadPnvm(XMTL_CTX *c)
{
    XMTL_PROBE *p = c->P;
    NDIS_STATUS st;
    NDIS_HANDLE fh = NULL;
    UINT flen = 0;
    PUCHAR d = NULL;
    NDIS_STRING name;
    NDIS_PHYSICAL_ADDRESS highest, pa, descPa;
    ULONG off = 0, ret = 0;
    PUCHAR chunk[IPC_DRAM_MAP_ENTRY_NUM_MAX];
    ULONG chunkLen[IPC_DRAM_MAP_ENTRY_NUM_MAX];
    ULONG n = 0, i;
    BOOLEAN inSku = FALSE, hwMatch = FALSE, done = FALSE;
    ULONG wantMac = CSR_HW_REV_TYPE(p->HwRev);
    ULONG wantRf  = CSR_HW_RFID_TYPE(p->RfId);

    NdisInitUnicodeString(&name, XMTL_PNVM_NAME);
    highest.QuadPart = -1;
    NdisOpenFile(&st, &fh, &flen, &name, highest);
    if (st != NDIS_STATUS_SUCCESS) return 1;
    p->PnvmFileLen = flen;
    NdisMapFile(&st, (PVOID *)&d, fh);
    if (st != NDIS_STATUS_SUCCESS || !d) { NdisCloseFile(fh); return 2; }

    /* find the section for our SKU, then the HW-type match inside it */
    while (!done && off + 8 <= flen) {
        ULONG type = *(ULONG *)(d + off);
        ULONG tlen = *(ULONG *)(d + off + 4);
        PUCHAR data = d + off + 8;
        if (tlen > flen - off - 8) { ret = 3; break; }

        if (type == IWL_UCODE_TLV_PNVM_SKU) {
            if (inSku && hwMatch && n) { done = TRUE; break; }
            inSku = (tlen >= 12 &&
                     *(ULONG *)(data + 0) == p->SkuId[0] &&
                     *(ULONG *)(data + 4) == p->SkuId[1] &&
                     *(ULONG *)(data + 8) == p->SkuId[2]);
            hwMatch = FALSE; n = 0;
        } else if (inSku) {
            if (type == IWL_UCODE_TLV_PNVM_VERSION && tlen >= 4) {
                p->PnvmVersion = *(ULONG *)data;
            } else if (type == IWL_UCODE_TLV_HW_TYPE && tlen >= 4 && !hwMatch) {
                if (*(USHORT *)data == wantMac && *(USHORT *)(data + 2) == wantRf)
                    hwMatch = TRUE;
            } else if (type == IWL_UCODE_TLV_SEC_RT && tlen >= 4) {
                if (*(ULONG *)data != 0xDDDDEEEE && n < IPC_DRAM_MAP_ENTRY_NUM_MAX) {
                    chunk[n] = data + 4;
                    chunkLen[n] = tlen - 4;
                    n++;
                }
            }
        }
        off += 8 + ((tlen + 3) & ~3u);
    }
    if (!ret && !(inSku && hwMatch && n)) ret = 4;    /* no matching section */

    if (!ret) {
        p->PnvmChunks = n;
        if (c->Capa[IWL_UCODE_TLV_CAPA_FRAGMENTED_PNVM_IMG / 32] &
            (1u << (IWL_UCODE_TLV_CAPA_FRAGMENTED_PNVM_IMG % 32))) {
            /* fragmented: descriptor array + one DMA block per chunk */
            ULONGLONG *desc = XmtlDmaAlloc(c, IPC_DRAM_MAP_ENTRY_NUM_MAX * 8, &descPa);
            if (!desc) ret = 5;
            for (i = 0; !ret && i < n; i++) {
                PVOID va = XmtlDmaAlloc(c, chunkLen[i], &pa);
                if (!va) { ret = 5; break; }
                NdisMoveMemory(va, chunk[i], chunkLen[i]);
                desc[i] = XmtlPa64(pa);
                p->PnvmBytes += chunkLen[i];
            }
            if (!ret) {
                c->Ps->pnvm_base_addr = XmtlPa64(descPa);
                c->Ps->pnvm_size      = p->PnvmBytes;
            }
        } else {
            /* continuous: exactly two payloads back to back */
            if (n != 2) ret = 6;
            else {
                PUCHAR va = XmtlDmaAlloc(c, chunkLen[0] + chunkLen[1], &pa);
                if (!va) ret = 5;
                else {
                    NdisMoveMemory(va, chunk[0], chunkLen[0]);
                    NdisMoveMemory(va + chunkLen[0], chunk[1], chunkLen[1]);
                    p->PnvmBytes = chunkLen[0] + chunkLen[1];
                    c->Ps->pnvm_base_addr = XmtlPa64(pa);
                    c->Ps->pnvm_size      = p->PnvmBytes;
                }
            }
        }
    }

    NdisUnmapFile(fh);
    NdisCloseFile(fh);
    return ret;
}

/* ----------------------------------------------------------------- */
/* Phase 4: post-ALIVE init (Linux iwl_run_unified_mvm_ucode)        */
/* ----------------------------------------------------------------- */

static VOID XmtlPhase4(XMTL_CTX *c)
{
    XMTL_PROBE *p = c->P;
    ULONG zero = 0, flags = IWL_INIT_NVM_BIT, ms;

    /* RX ring state after phase 3 consumed the ALIVE packet */
    c->RxRead = 1;
    c->FreeBd[c->RxWrite].addr = XmtlPa64(c->RbPa[c->UsedBd[0].rbid - 1]);
    c->FreeBd[c->RxWrite].rbid = c->UsedBd[0].rbid;
    c->RxWrite = (c->RxWrite + 1) & (XMTL_RXQ_SIZE - 1);
    p->PktsSeen = 1;
    p->RxLog[0] = 0; p->RxLog[1] = UCODE_ALIVE_NTFY;

    p->SbModifyCfg = XmtlReadUmacPrph(c, SB_MODIFY_CFG_FLAG);

    /* ---- 1: PNVM ---- */
    p->P4Step = 1;
    XmtlWriteUlong(L"P4Step", 1); XmtlFlush();
    if (p->SkuId[0] || p->SkuId[1] || p->SkuId[2]) {
        p->PnvmErr = XmtlLoadPnvm(c);
        p->PnvmLoaded = (p->PnvmErr == 0);
        /* doorbell, then wait for PNVM_INIT_COMPLETE (Linux waits 250 ms) */
        XmtlWriteUmacPrph(c, UREG_DOORBELL_TO_ISR6, UREG_DOORBELL_TO_ISR6_PNVM);
        if (!XmtlRxWait(c, REGULATORY_AND_NVM_GROUP, PNVM_INIT_COMPLETE_NTFY, 0xFFFF, 1000)) {
            p->P4Status = p->FwErrInt ? 66 : 61;
            return;
        }
        p->PnvmMs = p->LastCmdMs;
        p->PnvmNtfStatus = *(ULONG *)(c->Pkt + sizeof(IWL_RX_PACKET_HDR));
    }

    /* ---- 2: INIT_EXTENDED_CFG (we'll do NVM access) ---- */
    p->P4Step = 2;
    XmtlWriteUlong(L"P4Step", 2); XmtlFlush();
    if (!XmtlCmdSync(c, SYSTEM_GROUP, INIT_EXTENDED_CFG_CMD, &flags, 4, 500)) {
        p->P4Status = p->FwErrInt ? 66 : 62;
        return;
    }

    /* ---- 3: NVM_ACCESS_COMPLETE ---- */
    p->P4Step = 3;
    if (!XmtlCmdSync(c, REGULATORY_AND_NVM_GROUP, NVM_ACCESS_COMPLETE, &zero, 4, 500)) {
        p->P4Status = p->FwErrInt ? 66 : 63;
        return;
    }

    /* (PHY_CONFIGURATION is skipped for unified firmware, same as Linux) */

    /* ---- 4: wait for INIT_COMPLETE (max 2 s) ---- */
    p->P4Step = 4;
    XmtlWriteUlong(L"P4Step", 4); XmtlFlush();
    for (ms = XmtlNowMs(); !p->InitCompleteSeen && XmtlNowMs() - ms < 2000; ) {
        ULONG v;
        XmtlRxProcess(c, 0xFF, 0xFF, 0);
        v = RD(CSR_INT);
        if (v == 0xFFFFFFFF || (v & XMTL_FW_ERR_BITS)) { p->FwErrInt = v; break; }
        if (!p->InitCompleteSeen) NdisMSleep(2000);
    }
    if (!p->InitCompleteSeen) {
        p->P4Status = p->FwErrInt ? 66 : 64;
        return;
    }

    /* ---- 5: NVM_GET_INFO ---- */
    p->P4Step = 5;
    if (!XmtlCmdSync(c, REGULATORY_AND_NVM_GROUP, NVM_GET_INFO, &zero, 4, 500)) {
        p->P4Status = p->FwErrInt ? 66 : 65;
        return;
    }
    p->NvmRspLen = c->PktLen - sizeof(IWL_RX_PACKET_HDR);
    {
        IWL_NVM_GET_INFO_RSP *n = (IWL_NVM_GET_INFO_RSP *)(c->Pkt + sizeof(IWL_RX_PACKET_HDR));
        PUCHAR raw = (PUCHAR)n;
        p->NvmFlags     = n->gen_flags;
        p->NvmVersion   = n->nvm_version;
        p->NvmBoardType = n->board_type;
        p->NvmHwAddrs   = n->n_hw_addrs;
        p->SkuFlags     = n->mac_sku_flags;
        p->TxChains     = n->tx_chains;
        p->RxChains     = n->rx_chains;
        p->LarEnabled   = n->lar_enabled;
        if (p->NvmRspLen >= sizeof(IWL_NVM_GET_INFO_RSP)) {
            p->NChannels = n->n_channels;                       /* v4 */
            NdisMoveMemory(p->NvmChannels, n->channel_profile, sizeof(p->NvmChannels));
        } else if (p->NvmRspLen >= 24 + 4 + 102) {
            p->NChannels = 51;                                  /* v3 */
            NdisMoveMemory(p->NvmChannels, raw + 24, 102);
        }
    }
    p->P4Status = 0;
    p->P4Step = 6;
}

/* ----------------------------------------------------------------- */
/* Phase 5: scan results                                             */
/* ----------------------------------------------------------------- */

static const UCHAR g_NvmChan[51] = {
    1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14,
    36, 40, 44, 48, 52, 56, 60, 64, 68, 72, 76, 80, 84, 88, 92,
    96, 100, 104, 108, 112, 116, 120, 124, 128, 132, 136, 140, 144,
    149, 153, 157, 161, 165, 169, 173, 177, 181
};

static VOID XmtlHandleScanNotif(XMTL_CTX *c, IWL_RX_PACKET_HDR *h, ULONG len)
{
    XMTL_PROBE *p = c->P;
    if (h->cmd == SCAN_ITERATION_COMPLETE_UMAC) {
        p->P5IterNotifs++;
    } else if (h->cmd == SCAN_COMPLETE_UMAC && len >= sizeof(*h) + sizeof(IWL_UMAC_SCAN_COMPLETE)) {
        IWL_UMAC_SCAN_COMPLETE *sc = (IWL_UMAC_SCAN_COMPLETE *)(h + 1);
        p->P5ScanStatus = 0x100 | sc->status;     /* 0x100 = "got it" marker */
        p->P5LastIter   = sc->last_iter;
        if (c->Running && c->Scanning) {
            ULONG i;
            if (sc->status == 1) {                   /* completed (not aborted): age the unseen ones */
                for (i = 0; i < p->P5Nets; i++)
                    if ((LONG)(c->Net[i].SeenMs - c->ScanStart) < 0 && c->Net[i].Stale < 255)
                        c->Net[i].Stale++;
            }
            c->Scanning    = FALSE;
            c->LastScanEnd = XmtlNowMs();
            p->P6ScansDone++;
            p->P5ScanMs    = c->LastScanEnd - c->ScanStart;
            c->SaveWanted  = TRUE;               /* timer schedules a registry save */
        }
    }
}

/* Parse one beacon / probe response out of an RX MPDU packet. */
/* Copy one Ethernet frame into the indicate ring. Under c->Lock. */
static VOID XmtlRxEnqueue(XMTL_CTX *c, const UCHAR *buf, ULONG len)
{
    ULONG k;
    if (c->RxEthHead - c->RxEthTail >= XMTL_RXETH_SLOTS) { c->P->P7RxDrop++; return; }
    k = c->RxEthHead & (XMTL_RXETH_SLOTS - 1);
    NdisMoveMemory(g_RxEth[k], buf, len);
    c->RxEthLen[k] = len;
    c->RxEthHead++;
}

#define XMTL_SN_LESS(a, b) ((((a) - (b)) & 0x0FFF) > 0x800)
#define XMTL_SN_INC(a)     (((a) + 1) & 0x0FFF)

/* Linux iwl_mvm_release_frames: hand over everything before nssn, in order. */
static VOID XmtlBaRelease(XMTL_CTX *c, ULONG s, USHORT nssn)
{
    USHORT sn = c->Ba[s].Head;
    ULONG guard = 0;
    while (XMTL_SN_LESS(sn, nssn) && guard++ < 0x800) {
        ULONG idx = sn % c->Ba[s].Size;
        if (c->Ba[s].Len[idx]) {
            XmtlRxEnqueue(c, g_Reorder[s][idx], c->Ba[s].Len[idx]);
            c->Ba[s].Len[idx] = 0;
            if (c->Ba[s].Stored) c->Ba[s].Stored--;
        }
        sn = XMTL_SN_INC(sn);
    }
    c->Ba[s].Head = nssn;
    c->Ba[s].StoreMs = XmtlNowMs();
}

/* Hole never filled: release whatever is stored, in order (Linux reorder timer). */
static VOID XmtlBaFlush(XMTL_CTX *c, ULONG s)
{
    USHORT sn = c->Ba[s].Head, last = c->Ba[s].Head;
    ULONG i;
    BOOLEAN any = FALSE;
    for (i = 0; i < c->Ba[s].Size; i++) {
        ULONG idx = sn % c->Ba[s].Size;
        if (c->Ba[s].Len[idx]) {
            XmtlRxEnqueue(c, g_Reorder[s][idx], c->Ba[s].Len[idx]);
            c->Ba[s].Len[idx] = 0;
            last = sn; any = TRUE;
        }
        sn = XMTL_SN_INC(sn);
    }
    if (any) c->Ba[s].Head = XMTL_SN_INC(last);
    c->Ba[s].Stored = 0;
    c->P->P8BaFlushes++;
}

/* Linux iwl_mvm_reorder, for one Ethernet frame. Under c->Lock. */
static VOID XmtlRxReorder(XMTL_CTX *c, IWL_RX_MPDU_DESC *d, ULONG tid, const UCHAR *buf, ULONG len)
{
    ULONG reorder = d->reorder_data, s, idx;
    UCHAR baid = (UCHAR)((reorder >> IWL_RX_REORDER_BAID_SHIFT) & 0x7F);
    USHORT nssn = (USHORT)(reorder & IWL_RX_REORDER_NSSN_MASK);
    USHORT sn   = (USHORT)((reorder >> IWL_RX_REORDER_SN_SHIFT) & 0x0FFF);

    if (baid == IWL_RX_REORDER_BAID_INVALID) { XmtlRxEnqueue(c, buf, len); return; }
    for (s = 0; s < XMTL_BA_SESSIONS; s++)
        if (c->Ba[s].Active && c->Ba[s].Baid == baid && c->Ba[s].Tid == tid) break;
    if (s == XMTL_BA_SESSIONS) { XmtlRxEnqueue(c, buf, len); return; }

    if (!c->Ba[s].Valid) {
        if (reorder & IWL_RX_REORDER_OLD_SN) { XmtlRxEnqueue(c, buf, len); return; }
        c->Ba[s].Valid = TRUE;
    }
    if ((d->status & IWL_RX_MPDU_STATUS_DUPLICATE) || (reorder & IWL_RX_REORDER_OLD_SN)) {
        c->P->P8BaDropped++;
        return;
    }
    if (!c->Ba[s].Stored && XMTL_SN_LESS(sn, nssn)) {
        c->Ba[s].Head = nssn;
        XmtlRxEnqueue(c, buf, len);
        return;
    }
    if (!c->Ba[s].Stored && sn == c->Ba[s].Head) {
        c->Ba[s].Head = XMTL_SN_INC(c->Ba[s].Head);
        XmtlRxEnqueue(c, buf, len);
        return;
    }
    idx = sn % c->Ba[s].Size;
    if (c->Ba[s].Len[idx]) { c->P->P8BaDropped++; return; }    /* duplicate */
    NdisMoveMemory(g_Reorder[s][idx], buf, len);
    c->Ba[s].Len[idx] = (USHORT)len;
    if (!c->Ba[s].Stored) c->Ba[s].StoreMs = XmtlNowMs();
    c->Ba[s].Stored++;
    c->P->P8BaStored++;
    XmtlBaRelease(c, s, nssn);
}

/* Firmware frame release (after BAR or its own timeout). */
static VOID XmtlBaReleaseBaid(XMTL_CTX *c, UCHAR baid, USHORT nssn)
{
    ULONG s;
    for (s = 0; s < XMTL_BA_SESSIONS; s++)
        if (c->Ba[s].Active && c->Ba[s].Baid == baid) {
            XmtlBaRelease(c, s, nssn);
            c->P->P8FrameRel++;
        }
}

/* 802.11 data (FromDS) -> 802.3 frame in the next free indicate slot.
 * Called under c->Lock. */
static VOID XmtlRxData(XMTL_CTX *c, IWL_RX_MPDU_DESC *d, PUCHAR f, ULONG flen, ULONG fc)
{
    XMTL_PROBE *p = c->P;
    ULONG hl = 24, hl0, k, plen, type;
    PUCHAR pl, out;
    BOOLEAN toUs = TRUE, fromTgt = TRUE, mcast;

    if ((fc & 0x0300) != 0x0200 || (fc & 0x0040))     /* FromDS only; skip null data */
        return;
    for (k = 0; k < 6; k++) {
        if (f[4 + k]  != p->Mac[k]) toUs = FALSE;
        if (f[10 + k] != c->Tgt[k]) fromTgt = FALSE;
    }
    mcast = (f[4] & 1) != 0;
    if (!fromTgt || (!toUs && !mcast)) return;
    if (mcast) {                                       /* our own broadcast echoed back */
        BOOLEAN own = TRUE;
        for (k = 0; k < 6; k++) if (f[16 + k] != p->Mac[k]) own = FALSE;
        if (own) return;
    }
    hl0 = hl;                                          /* QoS control sits right after addr3/seq */
    if (fc & 0x0080) hl += 2;                          /* QoS control */
    if (d->mac_flags2 & IWL_RX_MPDU_MFLG2_PAD) hl += 2;
    if (flen < hl + 8) { p->P7RxDrop++; return; }
    pl = f + hl; plen = flen - hl;

    if (fc & 0x4000) {                                 /* protected: hw decrypted, CCMP hdr left in */
        ULONG st = d->status;
        if ((st & IWL_RX_MPDU_STATUS_SEC_MASK) != IWL_RX_MPDU_STATUS_SEC_CCM ||
            !(st & IWL_RX_MPDU_STATUS_MIC_OK) || plen < 16) {
            p->P7RxDecryptFail++;
            return;
        }
        pl += 8; plen -= 8;
    }
    /* LLC/SNAP (RFC 1042 or bridge tunnel) */
    if (pl[0] != 0xAA || pl[1] != 0xAA || pl[2] != 0x03 || pl[3] != 0 || pl[4] != 0 ||
        (pl[5] != 0 && pl[5] != 0xF8)) { p->P7RxDrop++; return; }
    type = (pl[6] << 8) | pl[7];
    if (!(fc & 0x4000) && type != 0x888E) { p->P7RxDrop++; return; }   /* only EAPOL in the clear */
    pl += 8; plen -= 8;
    if (plen > XMTL_MTU) { p->P7RxDrop++; return; }

    out = g_EthTmp;
    NdisMoveMemory(out, f + 4, 6);                     /* DA = addr1 */
    NdisMoveMemory(out + 6, f + 16, 6);                /* SA = addr3 */
    out[12] = (UCHAR)(type >> 8); out[13] = (UCHAR)type;
    NdisMoveMemory(out + 14, pl, plen);
    p->P7DataRx++;
    if (type == 0x888E) p->P7EapolRx++;

    if ((fc & 0x0080) && !mcast)                       /* QoS unicast: maybe in a BA session */
        XmtlRxReorder(c, d, f[hl0] & 0x0F, out, 14 + plen);
    else
        XmtlRxEnqueue(c, out, 14 + plen);
}

static VOID XmtlHandleMpdu(XMTL_CTX *c, PUCHAR pkt, ULONG len)
{
    XMTL_PROBE *p = c->P;
    IWL_RX_MPDU_DESC *d = (IWL_RX_MPDU_DESC *)(pkt + sizeof(IWL_RX_PACKET_HDR));
    PUCHAR f, ie, end;
    ULONG flen, fc, i, hdrLen = 24;
    UCHAR ssidLen = 0, ch = 0, sec, gen = 0, e;
    PUCHAR ssid = NULL;
    BOOLEAN rsn = FALSE, wpa = FALSE;
    XMTL_NET *n = NULL;
    CHAR dbm;

    p->P5Mpdus++;
    if (len < sizeof(IWL_RX_PACKET_HDR) + sizeof(*d))
        return;
    flen = d->mpdu_len;
    if (flen + sizeof(IWL_RX_PACKET_HDR) + sizeof(*d) > len || flen < 24)
        return;
    if ((d->status & (IWL_RX_MPDU_STATUS_CRC_OK | IWL_RX_MPDU_STATUS_OVERRUN_OK)) !=
        (IWL_RX_MPDU_STATUS_CRC_OK | IWL_RX_MPDU_STATUS_OVERRUN_OK)) {
        p->P5BadCrc++;
        return;
    }

    f  = (PUCHAR)(d + 1);
    fc = f[0] | (f[1] << 8);

    /* phase 7: frames from the AP we're connecting to, addressed to us */
    if ((c->ConnectBusy || c->Assoc) && flen >= 24) {
        BOOLEAN toUs = TRUE, fromTgt = TRUE;
        ULONG k, type = (fc >> 2) & 3, sub = (fc >> 4) & 0xF;
        for (k = 0; k < 6; k++) {
            if (f[4 + k]  != p->Mac[k]) toUs = FALSE;
            if (f[10 + k] != c->Tgt[k]) fromTgt = FALSE;
        }
        if (fromTgt) p->P7FromAp++;
        if (toUs && fromTgt) {
            PUCHAR body = f + 24;
            p->P7ToUs++;
            p->P7LastFc = fc;
            ULONG blen = flen - 24;
            if (type == 0 && sub == 11 && blen >= 6) {            /* authentication */
                p->P7AuthStatus = body[4] | (body[5] << 8);
                c->AuthRx = TRUE;
            } else if (type == 0 && (sub == 1 || sub == 3) && blen >= 6) {   /* (re)assoc resp */
                p->P7AssocStatus = body[2] | (body[3] << 8);
                p->P7Aid = (body[4] | (body[5] << 8)) & 0x3FFF;
                c->RespCap = (USHORT)(body[0] | (body[1] << 8));
                c->AidRaw  = (USHORT)(body[4] | (body[5] << 8));
                c->RespIeLen = blen - 6 > sizeof(c->RespIes) ? sizeof(c->RespIes) : blen - 6;
                NdisMoveMemory(c->RespIes, body + 6, c->RespIeLen);
                c->AssocRx = TRUE;
            } else if (type == 0 && sub == 13 && blen >= 9 && body[0] == 3 && body[1] == 0 && c->Assoc) {
                /* ADDBA request: the worker sets up the firmware session and answers */
                p->P8AddbaReqs++;
                if (c->BaReqCount < 4) {
                    c->BaReq[c->BaReqCount].Token   = body[2];
                    c->BaReq[c->BaReqCount].Params  = (USHORT)(body[3] | (body[4] << 8));
                    c->BaReq[c->BaReqCount].Timeout = (USHORT)(body[5] | (body[6] << 8));
                    c->BaReq[c->BaReqCount].Ssn     = (USHORT)((body[7] | (body[8] << 8)) >> 4);
                    c->BaReq[c->BaReqCount].Tid     = (UCHAR)((c->BaReq[c->BaReqCount].Params >> 2) & 0x0F);
                    c->BaReq[c->BaReqCount].Del     = FALSE;
                    c->BaReqCount++;
                }
            } else if (type == 0 && sub == 13 && blen >= 6 && body[0] == 3 && body[1] == 2 && c->Assoc) {
                /* DELBA from the router: drop that session */
                USHORT prm = (USHORT)(body[2] | (body[3] << 8));
                if ((prm & 0x0800) && c->BaReqCount < 4) {       /* sent by the originator (the AP) */
                    c->BaReq[c->BaReqCount].Tid = (UCHAR)(prm >> 12);
                    c->BaReq[c->BaReqCount].Del = TRUE;
                    c->BaReqCount++;
                }
            } else if (type == 0 && (sub == 12 || sub == 10) && blen >= 2) {  /* deauth/disassoc */
                p->P7DeauthReason = 0x10000 | sub << 24 | body[0] | (body[1] << 8);
                if (c->Assoc && !c->DisconnectReq) {
                    c->DisconnectReq    = TRUE;      /* router kicked us */
                    c->DisconnectDeauth = FALSE;
                    p->P7DiscReason     = 1;
                }
            } else if (type == 2) {                                 /* data: EAPOL? */
                ULONG hl = (sub & 0x8) ? 26 : 24;                  /* QoS data */
                if (flen >= hl + 8 && f[hl] == 0xAA && f[hl + 1] == 0xAA && f[hl + 2] == 0x03 &&
                    f[hl + 6] == 0x88 && f[hl + 7] == 0x8E) {
                    if (!p->P7EapolSeen)
                        NdisMoveMemory(p->P7Eapol, f, flen < sizeof(p->P7Eapol) ? flen : sizeof(p->P7Eapol));
                    p->P7EapolSeen++;
                }
            }
        }
    }

    /* phase 7b: data from the AP while associated -> Ethernet frame for NDIS */
    if (c->Assoc && ((fc >> 2) & 3) == 2) {
        XmtlRxData(c, d, f, flen, fc);
        return;
    }

    /* management, subtype beacon (8) or probe response (5) */
    if ((fc & 0x000C) != 0 || (((fc >> 4) & 0xF) != 8 && ((fc >> 4) & 0xF) != 5) || flen < 24 + 12)
        return;
    p->P5Beacons++;

    if (d->mac_flags2 & IWL_RX_MPDU_MFLG2_PAD)
        hdrLen += 2;
    if (flen < hdrLen + 12)
        return;

    /* signal: lower energy number = stronger */
    e = d->energy_a;
    if (!e || (d->energy_b && d->energy_b < e)) e = d->energy_b;
    dbm = e ? (CHAR)(-(LONG)e) : 0;

    /* IEs after timestamp(8) + interval(2) + capability(2) */
    sec = (f[hdrLen + 10] & 0x10) ? 1 : 0;     /* privacy bit = at least WEP */
    ie  = f + hdrLen + 12;
    end = f + flen;
    while (ie + 2 <= end && ie + 2 + ie[1] <= end) {
        UCHAR id = ie[0], l = ie[1];
        PUCHAR v = ie + 2;
        if (id == 0 && l <= 32) { ssid = v; ssidLen = l; }
        else if (id == 3 && l >= 1) ch = v[0];
        else if (id == 61 && l >= 1 && !ch) ch = v[0];
        else if (id == 48) rsn = TRUE;
        else if (id == 221 && l >= 4 && v[0] == 0x00 && v[1] == 0x50 && v[2] == 0xF2 && v[3] == 1) wpa = TRUE;
        else if (id == 45 && gen < 4) gen = 4;
        else if (id == 191 && gen < 5) gen = 5;
        else if (id == 255 && l >= 1 && v[0] == 35) gen = 6;
        ie += 2 + l;
    }
    if (rsn) sec = 3; else if (wpa) sec = 2;
    if (!ch) ch = d->channel;

    /* find or add by BSSID (addr3) */
    for (i = 0; i < p->P5Nets; i++) {
        ULONG k;
        for (k = 0; k < 6 && c->Net[i].Bssid[k] == f[16 + k]; k++) ;
        if (k == 6) { n = &c->Net[i]; break; }
    }
    if (!n) {
        if (p->P5Nets < XMTL_MAX_NETS) {
            n = &c->Net[p->P5Nets++];
        } else {
            /* full: reuse the stalest entry */
            ULONG worst = 0;
            for (i = 1; i < XMTL_MAX_NETS; i++)
                if (c->Net[i].Stale > c->Net[worst].Stale) worst = i;
            if (c->Net[worst].Stale == 0) return;
            n = &c->Net[worst];
        }
        NdisZeroMemory(n, sizeof(*n));
        NdisMoveMemory(n->Bssid, f + 16, 6);
    }
    n->SsidLen = ssidLen;
    if (ssid && ssidLen) NdisMoveMemory(n->Ssid, ssid, ssidLen);
    n->Channel = ch;
    if (dbm) n->Dbm = dbm;
    n->Sec = sec;
    n->Gen = gen;
    n->Seen++;
    n->Stale = 0;
    n->SeenMs = XmtlNowMs();
    n->Cap       = f[hdrLen + 10] | (f[hdrLen + 11] << 8);
    n->BeaconInt = f[hdrLen + 8]  | (f[hdrLen + 9]  << 8);

    /* supported rates (IE 1) + extended rates (IE 50) */
    n->NRates = 0;
    ie = f + hdrLen + 12;
    while (ie + 2 <= end && ie + 2 + ie[1] <= end) {
        if (ie[0] == 1 || ie[0] == 50) {
            ULONG k;
            for (k = 0; k < ie[1] && n->NRates < 16; k++)
                n->Rates[n->NRates++] = ie[2 + k];
        }
        ie += 2 + ie[1];
    }

    /* raw fixed fields + IEs for WLAN_BSSID_EX */
    n->IeLen = (USHORT)((flen - hdrLen) < XMTL_IE_MAX ? (flen - hdrLen) : XMTL_IE_MAX);
    NdisMoveMemory(n->Ies, f + hdrLen, n->IeLen);
}

/* tiny formatters (no CRT in a driver) */
static ULONG XmtlPutStr(PWCHAR o, ULONG at, ULONG max, const char *s)
{
    while (*s && at + 1 < max) o[at++] = (WCHAR)*s++;
    return at;
}
static ULONG XmtlPutDec(PWCHAR o, ULONG at, ULONG max, LONG v)
{
    char b[12]; int n = 0; ULONG u;
    if (v < 0 && at + 1 < max) { o[at++] = L'-'; u = (ULONG)(-v); } else u = (ULONG)v;
    do { b[n++] = (char)('0' + u % 10); u /= 10; } while (u && n < 11);
    while (n && at + 1 < max) o[at++] = (WCHAR)b[--n];
    return at;
}
static ULONG XmtlPutHex2(PWCHAR o, ULONG at, ULONG max, UCHAR v)
{
    static const char hx[] = "0123456789ABCDEF";
    if (at + 2 < max) { o[at++] = (WCHAR)hx[v >> 4]; o[at++] = (WCHAR)hx[v & 15]; }
    return at;
}

static VOID XmtlSaveNets(const XMTL_PROBE *p, const XMTL_NET *nets)
{
    static const char *secName[] = { "Open", "WEP", "WPA", "WPA2/3" };
    WCHAR name[16], line[128];
    ULONG i, j, at;

    for (i = 0; i < XMTL_MAX_NETS; i++) {
        at = XmtlPutStr(name, 0, 16, "ScanNet");
        name[at++] = (WCHAR)('0' + i / 10); name[at++] = (WCHAR)('0' + i % 10); name[at] = 0;
        RtlDeleteRegistryValue(RTL_REGISTRY_SERVICES, L"xmtlax\\Parameters", name);
        if (i >= p->P5Nets) continue;

        {
            const XMTL_NET *n = &nets[i];
            BOOLEAN hidden = TRUE;
            at = 0;
            for (j = 0; j < n->SsidLen; j++) if (n->Ssid[j]) hidden = FALSE;
            if (hidden) at = XmtlPutStr(line, at, 128, "<hidden>");
            else for (j = 0; j < n->SsidLen && at + 1 < 128; j++)
                line[at++] = (n->Ssid[j] >= 0x20 && n->Ssid[j] < 0x7F) ? (WCHAR)n->Ssid[j] : L'?';
            at = XmtlPutStr(line, at, 128, " | ");
            for (j = 0; j < 6; j++) {
                at = XmtlPutHex2(line, at, 128, n->Bssid[j]);
                if (j < 5) at = XmtlPutStr(line, at, 128, ":");
            }
            at = XmtlPutStr(line, at, 128, " | ch ");
            at = XmtlPutDec(line, at, 128, n->Channel);
            at = XmtlPutStr(line, at, 128, n->Channel > 14 ? " (5GHz) | " : " (2.4GHz) | ");
            at = XmtlPutDec(line, at, 128, n->Dbm);
            at = XmtlPutStr(line, at, 128, " dBm | ");
            at = XmtlPutStr(line, at, 128, secName[n->Sec & 3]);
            at = XmtlPutStr(line, at, 128, n->Gen == 6 ? " | Wi-Fi 6" : n->Gen == 5 ? " | Wi-Fi 5" :
                                           n->Gen == 4 ? " | Wi-Fi 4" : " | legacy");
            line[at] = 0;
            RtlWriteRegistryValue(RTL_REGISTRY_SERVICES, L"xmtlax\\Parameters", name,
                                  REG_SZ, line, (at + 1) * sizeof(WCHAR));
        }
    }
}

/* ----------------------------------------------------------------- */
/* Phase 5: first scan (Linux iwl_mvm_up subset + MLD MAC/link +     */
/* iwl_mvm_config_scan + iwl_mvm_scan_umac_v14_and_above)            */
/* ----------------------------------------------------------------- */

static IWL_SCAN_REQ_UMAC_V17 g_ScanReq;   /* 1940 bytes, keep off stack */

/* Phase 5 setup (runs once at bring-up): regulatory, antennas, MAC + link,
 * scan config. Linux iwl_mvm_up subset + MLD add_interface/add_link. */
static BOOLEAN XmtlSetup5(XMTL_CTX *c)
{
    XMTL_PROBE *p = c->P;
    ULONG ant = 3;
    IWL_MAC_CONFIG_CMD  mac;
    IWL_LINK_CONFIG_CMD link;
    IWL_SCAN_CONFIG     scfg;
    IWL_MCC_UPDATE_CMD  mcc;

    /* ---- 0: LAR regulatory domain (Linux: scanning before this can crash fw) ---- */
    p->P5Step = 0;
    XmtlWriteUlong(L"P5Step", 0); XmtlFlush();
    NdisZeroMemory(&mcc, sizeof(mcc));
    mcc.mcc       = ('Z' << 8) | 'Z';
    mcc.source_id = MCC_SOURCE_GET_CURRENT;
    if (!XmtlCmdSync(c, LEGACY_GROUP, MCC_UPDATE_CMD, &mcc, sizeof(mcc), 1000)) {
        p->P5Status = p->FwErrInt ? 77 : 70; return FALSE;
    }
    if (c->PktLen >= sizeof(IWL_RX_PACKET_HDR) + sizeof(IWL_MCC_UPDATE_RESP)) {
        /* response v4: status, mcc, cap, time, geo_info, source_id, rsvd[3], n_channels */
        PUCHAR mr = c->Pkt + sizeof(IWL_RX_PACKET_HDR);
        p->P5MccStatus   = *(ULONG *)(mr + 0);
        p->P5Mcc         = *(USHORT *)(mr + 4);   /* two ASCII letters, high byte first */
        p->P5MccSource   = mr[12];
        p->P5MccChannels = *(ULONG *)(mr + 16);
    }

    /* ---- 1: TX antennas ---- */
    p->P5Step = 1;
    XmtlWriteUlong(L"P5Step", 1); XmtlFlush();
    if (!XmtlCmdSync(c, LEGACY_GROUP, TX_ANT_CONFIGURATION_CMD, &ant, 4, 500)) {
        p->P5Status = p->FwErrInt ? 77 : 71; return FALSE;
    }

    /* ---- 2: MAC context (station, not associated) ---- */
    p->P5Step = 2;
    NdisZeroMemory(&mac, sizeof(mac));
    mac.id_and_color = 0;
    mac.action       = FW_CTXT_ACTION_ADD;
    mac.mac_type     = FW_MAC_TYPE_BSS_STA;
    NdisMoveMemory(mac.local_mld_addr, p->Mac, 6);
    mac.filter_flags = MAC_CFG_FILTER_ACCEPT_GRP | MAC_CFG_FILTER_ACCEPT_BEACON;
    if (!XmtlCmdSync(c, MAC_CONF_GROUP, MAC_CONFIG_CMD, &mac, sizeof(mac), 500)) {
        p->P5Status = p->FwErrInt ? 77 : 72; return FALSE;
    }

    /* ---- 3: link 0 (no PHY, inactive) ---- */
    p->P5Step = 3;
    NdisZeroMemory(&link, sizeof(link));
    link.action  = FW_CTXT_ACTION_ADD;
    link.link_id = 0;
    link.mac_id  = 0;
    link.phy_id  = FW_CTXT_INVALID;
    NdisMoveMemory(link.local_link_addr, p->Mac, 6);
    link.spec_link_id = 0;
    if (!XmtlCmdSync(c, MAC_CONF_GROUP, LINK_CONFIG_CMD, &link, sizeof(link), 500)) {
        p->P5Status = p->FwErrInt ? 77 : 73; return FALSE;
    }

    /* ---- 4: scan config (v5) ---- */
    p->P5Step = 4;
    NdisZeroMemory(&scfg, sizeof(scfg));
    scfg.tx_chains = p->TxChains ? p->TxChains : 3;
    scfg.rx_chains = p->RxChains ? p->RxChains : 3;
    if (!XmtlCmdSync(c, LONG_GROUP, SCAN_CFG_CMD, &scfg, sizeof(scfg), 500)) {
        p->P5Status = p->FwErrInt ? 77 : 74; return FALSE;
    }

    p->P5Step = 5;
    p->P5Status = 0;
    return TRUE;
}

/* Build the v17 passive scan request (2.4 + 5 GHz channels valid in NVM). */
static ULONG XmtlBuildScan(XMTL_CTX *c)
{
    XMTL_PROBE *p = c->P;
    IWL_SCAN_REQ_UMAC_V17 *r = &g_ScanReq;
    ULONG *prof = (ULONG *)p->NvmChannels;
    ULONG i, n = 0;

    NdisZeroMemory(r, sizeof(*r));
    r->uid          = 0;
    r->ooc_priority = IWL_SCAN_PRIORITY_EXT_6;
    r->gp_flags     = IWL_UMAC_SCAN_GEN_FLAGS_V2_FORCE_PASSIVE |
                      IWL_UMAC_SCAN_GEN_FLAGS_V2_PASS_ALL |
                      IWL_UMAC_SCAN_GEN_FLAGS_V2_NTFY_ITER_COMPLETE |
                      IWL_UMAC_SCAN_GEN_FLAGS_V2_ADAPTIVE_DWELL;
    r->scan_start_mac_or_link_id = 0;            /* fw link id 0 */
    r->active_dwell[0] = r->active_dwell[1] = IWL_SCAN_DWELL_ACTIVE;
    r->passive_dwell[0] = r->passive_dwell[1] = IWL_SCAN_DWELL_PASSIVE;
    r->adwell_default_social_chn = IWL_SCAN_ADWELL_DEFAULT_N_APS_SOCIAL;
    r->adwell_default_2g = IWL_SCAN_ADWELL_DEFAULT_LB_N_APS;
    r->adwell_default_5g = IWL_SCAN_ADWELL_DEFAULT_HB_N_APS;
    r->adwell_max_budget = IWL_SCAN_ADWELL_MAX_BUDGET_FULL_SCAN;
    r->scan_priority     = IWL_SCAN_PRIORITY_EXT_6;
    r->ch_flags = IWL_SCAN_CHANNEL_FLAG_ENABLE_CHAN_ORDER;
    r->n_aps_override[0] = IWL_SCAN_ADWELL_N_APS_GO_FRIENDLY;
    r->n_aps_override[1] = IWL_SCAN_ADWELL_N_APS_SOCIAL_CHS;
    for (i = 0; i < 51 && n < SCAN_MAX_NUM_CHANS_V3; i++) {
        ULONG band = (i < 14) ? PHY_BAND_24 : PHY_BAND_5;
        if (!(prof[i] & NVM_CHANNEL_VALID))
            continue;
        r->channel_config[n].flags         = band << IWL_CHAN_CFG_FLAGS_BAND_POS;
        r->channel_config[n].channel_num   = g_NvmChan[i];
        r->channel_config[n].iter_count    = 1;
        r->channel_config[n].iter_interval = 0;
        n++;
    }
    r->ch_count = (UCHAR)n;
    r->schedule[0].interval   = 0;
    r->schedule[0].iter_count = 1;
    p->P5Channels = n;
    return n;
}

/* Start a scan without waiting (caller holds c->Lock or is single-threaded).
 * Results arrive through the RX poll; SCAN_COMPLETE clears Scanning. */
static BOOLEAN XmtlStartScanAsync(XMTL_CTX *c)
{
    if (c->Scanning || c->FwDead)
        return FALSE;
    if (XmtlBuildScan(c) == 0)
        return FALSE;
    c->P->P5ScanStatus = 0;
    c->Scanning  = TRUE;
    c->ScanStart = XmtlNowMs();
    if (XmtlSendCmd(c, LONG_GROUP, SCAN_REQ_UMAC, &g_ScanReq, sizeof(g_ScanReq)) == 0xFFFFFFFF) {
        c->Scanning = FALSE;
        return FALSE;
    }
    c->P->P6ScansStarted++;
    return TRUE;
}

/* ----------------------------------------------------------------- */
/* Phase 3: boot                                                     */
/* ----------------------------------------------------------------- */

/* Full bring-up: phases 3, 4 and the phase 5 setup. On success the
 * firmware is left running with all DMA in place and TRUE is returned.
 * On failure the card is stopped, DMA freed, and FALSE returned. */
static BOOLEAN XmtlBringUp(XMTL_CTX *c)
{
    XMTL_PROBE *p = c->P;
    NDIS_STATUS st;
    NDIS_HANDLE fh = NULL;
    UINT fwLen = 0;
    PUCHAR fw = NULL;
    NDIS_STRING fwName;
    NDIS_PHYSICAL_ADDRESS highest;
    NDIS_PHYSICAL_ADDRESS paScratch, paInfo, paCtxt, paIml, paFree, paUsed, paStts, paTfd;
    PVOID imlVa;
    ULONG i, ms, v, cmd, started = 0;

    /* ---- 10: firmware file ---- */
    XmtlStage(p, 10);
    NdisInitUnicodeString(&fwName, XMTL_FW_NAME);
    highest.QuadPart = -1;
    NdisOpenFile(&st, &fh, &fwLen, &fwName, highest);
    if (st != NDIS_STATUS_SUCCESS) { p->P3Status = 10; return FALSE; }
    p->FwFileLen = fwLen;
    NdisMapFile(&st, (PVOID *)&fw, fh);
    if (st != NDIS_STATUS_SUCCESS || fw == NULL) {
        NdisCloseFile(fh);
        p->P3Status = 10;
        return FALSE;
    }

    v = XmtlParseFw(c, fw, fwLen);
    p->FwSecRt = c->SecCount;
    p->FwImlLen = c->ImlLen;
    p->FwCapa1 = c->Capa[1];
    if (v) { p->P3Status = 11; goto out_file; }

    /* ---- 20: DMA setup ---- */
    XmtlStage(p, 20);
    NdisReadPciSlotInformation(c->Mp, 0, 0x04, &p->PciCmdBefore, 4);
    st = NdisMInitializeScatterGatherDma(c->Mp, FALSE, 0x10000);
    if (st != NDIS_STATUS_SUCCESS) { p->P3Status = 12; goto out_file; }

    c->Ps     = XmtlDmaAlloc(c, sizeof(IWL_PRPH_SCRATCH), &paScratch);
    c->Pi     = XmtlDmaAlloc(c, PAGE_SIZE, &paInfo);
    c->Ci     = XmtlDmaAlloc(c, sizeof(IWL_CONTEXT_INFO_GEN3), &paCtxt);
    c->FreeBd = XmtlDmaAlloc(c, sizeof(IWL_RX_TRANSFER_DESC) * XMTL_RXQ_SIZE, &paFree);
    c->UsedBd = XmtlDmaAlloc(c, sizeof(IWL_RX_COMPLETION_DESC) * XMTL_RXQ_SIZE, &paUsed);
    c->RbStts = XmtlDmaAlloc(c, 64, &paStts);
    c->Tfd    = XmtlDmaAlloc(c, sizeof(IWL_TFH_TFD) * XMTL_CMDQ_SIZE, &paTfd);
    imlVa     = XmtlDmaAlloc(c, c->ImlLen, &paIml);
    if (!c->Ps || !c->Pi || !c->Ci || !c->FreeBd || !c->UsedBd || !c->RbStts ||
        !c->Tfd || !imlVa) {
        p->P3Status = 13; goto out_free;
    }
    for (i = 0; i < XMTL_RX_BUFS; i++) {
        c->Rb[i] = XmtlDmaAlloc(c, XMTL_RB_SIZE, &c->RbPa[i]);
        if (!c->Rb[i]) { p->P3Status = 13; goto out_free; }
    }
    for (i = 0; i < XMTL_CMD_SLOTS; i++) {
        c->CmdBuf[i] = XmtlDmaAlloc(c, XMTL_CMD_BUF, &c->CmdPa[i]);
        if (!c->CmdBuf[i]) { p->P3Status = 13; goto out_free; }
    }
    NdisMoveMemory(imlVa, c->Iml, c->ImlLen);

    if (!XmtlInitFwSec(c, c->Ps)) { p->P3Status = 14; goto out_free; }

    NdisUnmapFile(fh);
    NdisCloseFile(fh);
    fh = NULL;

    if (!(p->PciCmdBefore & 0x4)) {
        USHORT cmdw = (USHORT)(p->PciCmdBefore | 0x4);
        NdisWritePciSlotInformation(c->Mp, 0, 0x04, &cmdw, 2);
    }
    NdisReadPciSlotInformation(c->Mp, 0, 0x04, &p->PciCmdAfter, 4);

    /* ---- 30: start_hw ---- */
    XmtlStage(p, 30);
    started = 1;
    if (!XmtlPrepareCardHw(c)) { p->P3Status = 20; goto out_stop; }
    XmtlSwReset(c);
    if (!XmtlPrepareCardHw(c)) { p->P3Status = 20; goto out_stop; }
    if (!XmtlApmInit(c, NULL)) { p->P3Status = 21; goto out_stop; }
    p->RfKillOff = (RD(CSR_GP_CNTRL) & CSR_GP_CNTRL_REG_FLAG_HW_RF_KILL_SW) ? 1 : 0;

    /* ---- 40: start_fw ---- */
    XmtlStage(p, 40);
    if (!XmtlPrepareCardHw(c)) { p->P3Status = 20; goto out_stop; }
    XmtlDisableInts(c);
    WR(CSR_UCODE_DRV_GP1_CLR, CSR_UCODE_SW_BIT_RFKILL);
    WR(CSR_UCODE_DRV_GP1_CLR, CSR_UCODE_DRV_GP1_BIT_CMD_BLOCKED);
    WR(CSR_INT, 0xFFFFFFFF);

    if (!XmtlApmInit(c, NULL)) { p->P3Status = 21; goto out_stop; }
    *(volatile UCHAR *)(c->Regs + CSR_INT_COALESCING) = IWL_HOST_INT_TIMEOUT_DEF;
    SETB(CSR_MAC_SHADOW_REG_CTRL, 0x800FFFFF);

    c->Ps->ver_version   = 0;
    c->Ps->ver_mac_id    = (USHORT)RD(CSR_HW_REV);
    c->Ps->ver_size      = (USHORT)(sizeof(IWL_PRPH_SCRATCH) / 4);
    c->Ps->control_flags = IWL_PRPH_SCRATCH_RB_SIZE_4K |
                           IWL_PRPH_SCRATCH_MTR_MODE |
                           (IWL_PRPH_MTR_FORMAT_256B & IWL_PRPH_SCRATCH_MTR_FORMAT);
    c->Ps->free_rbd_addr = XmtlPa64(paFree);

    c->Ci->prph_info_base_addr       = XmtlPa64(paInfo);
    c->Ci->prph_scratch_base_addr    = XmtlPa64(paScratch);
    c->Ci->prph_scratch_size         = sizeof(IWL_PRPH_SCRATCH);
    c->Ci->cr_head_idx_arr_base_addr = XmtlPa64(paStts);
    c->Ci->tr_tail_idx_arr_base_addr = XmtlPa64(paInfo) + PAGE_SIZE / 2;
    c->Ci->cr_tail_idx_arr_base_addr = XmtlPa64(paInfo) + 3 * PAGE_SIZE / 4;
    c->Ci->mtr_base_addr             = XmtlPa64(paTfd);
    c->Ci->mcr_base_addr             = XmtlPa64(paUsed);
    c->Ci->mtr_size                  = 7 - 3;   /* TFD_QUEUE_CB_SIZE(128) */
    c->Ci->mcr_size                  = 9;       /* RX_QUEUE_CB_SIZE(512)  */

    /* ---- 50: kick firmware self-load ---- */
    XmtlStage(p, 50);
    XmtlWrite64(c, CSR_CTXT_INFO_ADDR, paCtxt);
    XmtlWrite64(c, CSR_IML_DATA_ADDR, paIml);
    WR(CSR_IML_SIZE_ADDR, c->ImlLen);
    SETB(CSR_CTXT_INFO_BOOT_CTRL, CSR_AUTO_FUNC_BOOT_ENA);

    WR(CSR_MSIX_HW_INT_CAUSES_AD, MSIX_HW_INT_CAUSES_REG_IML);
    XmtlWriteUmacPrph(c, UREG_CPU_INIT_RUN, 1);

    /* spin_for_iml, but stop as soon as ALIVE shows up (max ~100 ms) */
    p->LtrLastMsg = RD(CSR_LTR_LAST_MSG);
    for (i = 0; i < 10000; i++) {
        if (RD(CSR_MSIX_HW_INT_CAUSES_AD) & MSIX_HW_INT_CAUSES_REG_IML) {
            p->ImlDone = 1;
            break;
        }
        if (RD(CSR_INT) & CSR_INT_BIT_ALIVE)
            break;
        p->LtrLastMsg = RD(CSR_LTR_LAST_MSG);
        NdisStallExecution(10);
    }
    p->ImlLoops = i;

    /* ---- 60: wait for ALIVE (max 2 s) ---- */
    XmtlStage(p, 60);
    for (ms = 0; ms < 2000; ms += 5) {
        v = RD(CSR_INT);
        if (v & (CSR_INT_BIT_ALIVE | CSR_INT_BIT_SW_ERR | CSR_INT_BIT_HW_ERR))
            break;
        if (RD(CSR_MSIX_HW_INT_CAUSES_AD) &
            (MSIX_HW_INT_CAUSES_REG_ALIVE | MSIX_HW_INT_CAUSES_REG_SW_ERR |
             MSIX_HW_INT_CAUSES_REG_HW_ERR))
            break;
        NdisMSleep(5000);
    }
    p->AliveMs      = ms;
    p->IntAfterBoot = RD(CSR_INT);
    p->MsixHwCauses = RD(CSR_MSIX_HW_INT_CAUSES_AD);
    p->MsixFhCauses = RD(CSR_MSIX_FH_INT_CAUSES_AD);
    p->ImlResp      = RD(CSR_IML_RESP_ADDR);
    p->GpAfterBoot  = RD(CSR_GP_CNTRL);
    p->BootStage    = c->Pi->boot_stage_mirror;
    p->IpcStatus    = c->Pi->ipc_status_mirror;
    p->SbCpu1       = XmtlReadUmacPrph(c, UMAG_SB_CPU_1_STATUS);
    p->SbCpu2       = XmtlReadUmacPrph(c, UMAG_SB_CPU_2_STATUS);

    if ((p->IntAfterBoot | p->MsixHwCauses) & CSR_INT_BIT_HW_ERR) { p->P3Status = 42; goto out_stop; }
    if ((p->IntAfterBoot | p->MsixHwCauses) & CSR_INT_BIT_SW_ERR) { p->P3Status = 41; goto out_stop; }
    if (!((p->IntAfterBoot & CSR_INT_BIT_ALIVE) ||
          (p->MsixHwCauses & MSIX_HW_INT_CAUSES_REG_ALIVE))) {
        p->P3Status = 40; goto out_stop;
    }

    /* ---- 70: ALIVE! restock RX so the notification can come in ---- */
    XmtlStage(p, 70);
    WR(CSR_INT, p->IntAfterBoot);
    for (i = 0; i < XMTL_RX_BUFS; i++) {
        c->FreeBd[i].addr = XmtlPa64(c->RbPa[i]);
        c->FreeBd[i].rbid = (USHORT)(i + 1);
    }
    c->RxWrite = XMTL_RX_BUFS & (XMTL_RXQ_SIZE - 1);
    c->RxWriteActual = XMTL_RX_BUFS & ~7u;
    WR(RFH_Q0_FRBDCB_WIDX_TRG, c->RxWriteActual);

    for (ms = 0; ms < 1000; ms += 5) {
        if ((*c->RbStts & 0x0FFF) != 0)
            break;
        NdisMSleep(5000);
    }
    p->RxMs     = ms;
    p->ClosedRb = *c->RbStts;
    if ((p->ClosedRb & 0x0FFF) == 0) { p->P3Status = 50; goto out_stop; }

    v = c->UsedBd[0].rbid;
    if (v == 0 || v > XMTL_RX_BUFS) { p->P3Status = 53; goto out_stop; }
    NdisMoveMemory(p->AlivePkt, c->Rb[v - 1], sizeof(p->AlivePkt));
    {
        IWL_RX_PACKET_HDR *h = (IWL_RX_PACKET_HDR *)c->Rb[v - 1];
        IWL_ALIVE_NTF *a = (IWL_ALIVE_NTF *)(h + 1);
        ULONG payload;
        p->PktLen   = h->len_n_flags & 0x3FFF;
        cmd         = h->cmd;
        p->PktCmd   = cmd;
        p->PktGroup = h->group_id;
        if (cmd != UCODE_ALIVE_NTFY) { p->P3Status = 51; goto out_stop; }
        p->AliveStatus = a->status;
        p->LmacMajor   = a->lmac[0].ucode_major;
        p->LmacMinor   = a->lmac[0].ucode_minor;
        p->UmacMajor   = a->umac_major;
        p->UmacMinor   = a->umac_minor;
        payload = p->PktLen - 4;
        if (payload >= sizeof(IWL_ALIVE_NTF) + 12) {          /* v5+: sku_id */
            ULONG *sku = (ULONG *)((PUCHAR)a + sizeof(IWL_ALIVE_NTF));
            p->SkuId[0] = sku[0]; p->SkuId[1] = sku[1]; p->SkuId[2] = sku[2];
        }
        p->P3Status    = (a->status == IWL_ALIVE_STATUS_OK) ? 0 : 52;
    }
    XmtlStage(p, 80);

    /* ---- phase 4: talk to the firmware; phase 5 setup ---- */
    if (p->P3Status == 0) {
        XmtlStage(p, 85);
        XmtlPhase4(c);
        if (p->P4Status == 0) {
            XmtlStage(p, 87);
            if (XmtlSetup5(c)) {
                XmtlStage(p, 95);          /* up and running */
                return TRUE;
            }
        }
    }

out_stop:
    if (started)
        XmtlStopDevice(c);
out_free:
    XmtlDmaFreeAll(c);
out_file:
    if (fh) {
        NdisUnmapFile(fh);
        NdisCloseFile(fh);
    }
    XmtlStage(p, 90);
    return FALSE;
}

/* ----------------------------------------------------------------- */
/* Phase 6: runtime engine                                           */
/* ----------------------------------------------------------------- */

static XMTL_PROBE g_ProbeSnap;
static VOID NTAPI XmtlConnectWorkItem(PNDIS_WORK_ITEM Wi, PVOID Context);
static BOOLEAN XmtlMacAssoc(XMTL_CTX *c, BOOLEAN assoc, USHORT aid);
static BOOLEAN XmtlSsidEq(const NDIS_802_11_SSID *a, const NDIS_802_11_SSID *b);
static VOID XmtlPostAssocRates(XMTL_CTX *c);
static VOID XmtlDataQueueAdd(XMTL_CTX *c);
static XMTL_NET   g_NetSnap[XMTL_MAX_NETS];

/* PASSIVE_LEVEL: copy state under the lock, then write it to the registry
 * so collect_probe.cmd works while the adapter is running. */
static VOID NTAPI XmtlSaveWorkItem(PNDIS_WORK_ITEM Wi, PVOID Context)
{
    XMTL_CTX *c = (XMTL_CTX *)Context;
    UNREFERENCED_PARAMETER(Wi);

    NdisAcquireSpinLock(&c->Lock);
    NdisMoveMemory(&g_ProbeSnap, c->P, sizeof(g_ProbeSnap));
    NdisMoveMemory(g_NetSnap, c->Net, sizeof(g_NetSnap));
    NdisReleaseSpinLock(&c->Lock);

    XmtlSaveProbe(&g_ProbeSnap);
    XmtlSaveNets(&g_ProbeSnap, g_NetSnap);

    NdisAcquireSpinLock(&c->Lock);
    c->SaveInFlight = FALSE;
    NdisReleaseSpinLock(&c->Lock);
}

/* Periodic poll (DISPATCH_LEVEL). Interrupts stay masked; this replaces
 * the ISR/DPC for now. */
/* Media status + received frames to NDIS, without holding our lock.
 * Called from the poll timer and the interrupt DPC. DISPATCH_LEVEL. */
static VOID XmtlIndicatePending(XMTL_CTX *c)
{
    ULONG tail, head, i;
    BOOLEAN indConn, indDisc, resume;

    NdisDprAcquireSpinLock(&c->Lock);
    if (c->IndBusy) { NdisDprReleaseSpinLock(&c->Lock); return; }
    c->IndBusy = TRUE;
    indConn = c->IndicateConnect;
    indDisc = c->IndicateDisconnect;
    c->IndicateConnect = c->IndicateDisconnect = FALSE;
    if (indDisc) { if (c->MediaUp) c->MediaUp = FALSE; else indDisc = FALSE; }
    if (indConn) { c->MediaUp = TRUE; c->P->P7MediaUp++; c->SaveWanted = TRUE; }
    if (!c->MediaUp || !c->Running || !c->RxPoolsOk)
        c->RxEthTail = c->RxEthHead;                 /* nobody to give them to */
    tail = c->RxEthTail;
    head = c->RxEthHead;
    NdisDprReleaseSpinLock(&c->Lock);

    if (indDisc) {
        NdisMIndicateStatus(c->Mp, NDIS_STATUS_MEDIA_DISCONNECT, NULL, 0);
        NdisMIndicateStatusComplete(c->Mp);
    }
    if (indConn) {
        NdisMIndicateStatus(c->Mp, NDIS_STATUS_MEDIA_CONNECT, NULL, 0);
        NdisMIndicateStatusComplete(c->Mp);
    }
    for (i = tail; i != head; i++) {
        ULONG k = i & (XMTL_RXETH_SLOTS - 1);
        PNDIS_PACKET pk = c->RxPkt[k];
        NdisAdjustBufferLength(c->RxNb[k], c->RxEthLen[k]);
        NdisRecalculatePacketCounts(pk);
        NDIS_SET_PACKET_HEADER_SIZE(pk, 14);
        NDIS_SET_PACKET_STATUS(pk, NDIS_STATUS_RESOURCES);   /* protocols copy now; slot reusable */
        NdisMIndicateReceivePacket(c->Mp, &pk, 1);
    }
    NdisDprAcquireSpinLock(&c->Lock);
    if (tail != head) c->RxEthTail = head;
    c->IndBusy = FALSE;
    resume = c->TxBlocked && (c->DataOut < XMTL_DATA_SLOTS / 2 || !c->DataQReady);
    if (resume) c->TxBlocked = FALSE;
    NdisDprReleaseSpinLock(&c->Lock);
    if (resume)
        NdisMSendResourcesAvailable(c->Mp);            /* NDIS re-sends what we bounced */
}

/* ---- interrupts (legacy INTx; XP has no MSI) ---- */
static VOID NTAPI XmtlIsr(PBOOLEAN Recognized, PBOOLEAN QueueDpc, NDIS_HANDLE Ctx)
{
    XMTL_CTX *c = (XMTL_CTX *)Ctx;
    ULONG v;
    *Recognized = FALSE;
    *QueueDpc = FALSE;
    if (!c->IntEnabled || !c->Regs) return;
    v = RD(CSR_INT);
    if (v == 0xFFFFFFFF || !(v & XMTL_INT_MASK)) return;   /* shared line: not ours */
    WR(CSR_INT_MASK, 0);                                 /* drop the line; DPC re-enables */
    c->P->P8Isr++;
    *Recognized = TRUE;
    *QueueDpc = TRUE;
}

static VOID NTAPI XmtlHandleInterrupt(NDIS_HANDLE Ctx)
{
    XMTL_CTX *c = (XMTL_CTX *)Ctx;
    ULONG v, fh;

    v = RD(CSR_INT);
    if (v != 0xFFFFFFFF) WR(CSR_INT, v);                 /* ack */
    fh = RD(CSR_FH_INT_STATUS);
    if (fh != 0xFFFFFFFF && fh) WR(CSR_FH_INT_STATUS, fh);

    NdisDprAcquireSpinLock(&c->Lock);
    c->P->P8IntDpc++;
    if (v == 0xFFFFFFFF || (v & XMTL_FW_ERR_BITS)) {
        if (!c->FwDead) {
            c->FwDead      = TRUE;
            c->Scanning    = FALSE;
            c->P->FwErrInt = v;
            c->P->P6Status = 96;
            c->SaveWanted  = TRUE;
            if (c->Assoc) { c->Assoc = FALSE; c->IndicateDisconnect = TRUE; XmtlLogDisc(c, 6); }
        }
    } else if (c->Running && !c->ConnectBusy) {
        XmtlRxProcess(c, 0xFF, 0xFF, 0);
    }
    NdisDprReleaseSpinLock(&c->Lock);

    XmtlIndicatePending(c);
    if (c->IntEnabled && !c->FwDead)
        WR(CSR_INT_MASK, XMTL_INT_MASK);
}

static VOID NTAPI XmtlTimer(PVOID S1, PVOID Context, PVOID S2, PVOID S3)
{
    XMTL_CTX *c = (XMTL_CTX *)Context;
    ULONG v, now;
    UNREFERENCED_PARAMETER(S1); UNREFERENCED_PARAMETER(S2); UNREFERENCED_PARAMETER(S3);

    NdisDprAcquireSpinLock(&c->Lock);
    now = XmtlNowMs();
    if (c->Running && !c->FwDead && !c->ConnectBusy) {
        c->P->P6Polls++;
        XmtlRxProcess(c, 0xFF, 0xFF, 0);

        v = RD(CSR_INT);
        if (v == 0xFFFFFFFF || (v & XMTL_FW_ERR_BITS)) {
            c->FwDead      = TRUE;
            c->Scanning    = FALSE;
            c->P->FwErrInt = v;
            c->P->P6Status = 96;
            c->SaveWanted  = TRUE;
            if (c->Assoc) { c->Assoc = FALSE; c->IndicateDisconnect = TRUE; XmtlLogDisc(c, 6); }
        } else {
            if (v && !c->IntEnabled)
                WR(CSR_INT, v);            /* polling mode: ack RX/TX status bits */
            if (c->Scanning && now - c->ScanStart > 20000)
                c->Scanning = FALSE;       /* lost SCAN_COMPLETE; allow a new one */
            if (c->Assoc) {
                c->ScanRequested = FALSE;  /* no off-channel scans while connected */
            } else if (!c->Scanning &&
                (c->ScanRequested || now - c->LastScanEnd > XMTL_RESCAN_MS)) {
                c->ScanRequested = FALSE;
                XmtlStartScanAsync(c);
            }
        }
    }

    /* WPA2 handshake never finished: drop the link so WZC can retry */
    if (c->Assoc && !c->PtkSet && c->P->P7Rsn && !c->DisconnectReq &&
        now - c->AssocMs > 30000) {
        c->DisconnectReq    = TRUE;
        c->DisconnectDeauth = TRUE;
        c->P->P7DiscReason  = 3;
        c->P->P7HsTimeouts++;
    }

    /* connect / disconnect / key install run in one PASSIVE work item */
    if (c->Running && !c->FwDead && !c->ConnInFlight &&
        (c->DisconnectReq || c->KeyQCount || c->BaReqCount ||
         (c->ConnectPending && now - c->LastConnectMs > 5000))) {
        c->ConnInFlight = TRUE;
        NdisInitializeWorkItem(&c->ConnWi, XmtlConnectWorkItem, c);
        NdisScheduleWorkItem(&c->ConnWi);
    }

    if (c->Assoc && now - c->LastSaveMs > 5000) {   /* keep counters fresh in the registry */
        c->LastSaveMs = now;
        c->SaveWanted = TRUE;
    }
    /* one registry save at a time; the work item clears SaveInFlight */
    if (c->Running && c->SaveWanted && !c->SaveInFlight) {
        c->SaveWanted   = FALSE;
        c->SaveInFlight = TRUE;
        NdisInitializeWorkItem(&c->SaveWi, XmtlSaveWorkItem, c);
        NdisScheduleWorkItem(&c->SaveWi);
    }

    /* reorder holes that never got filled (Linux uses ~100 ms) */
    {
        ULONG bs;
        for (bs = 0; bs < XMTL_BA_SESSIONS; bs++)
            if (c->Ba[bs].Active && c->Ba[bs].Stored && now - c->Ba[bs].StoreMs > 100)
                XmtlBaFlush(c, bs);
    }
    NdisDprReleaseSpinLock(&c->Lock);
    XmtlIndicatePending(c);
}

/* Stop for system shutdown: may run at high IRQL, so no sleeps or locks. */
static VOID XmtlStopDeviceAtomic(XMTL_CTX *c)
{
    ULONG t;
    WR(CSR_INT_MASK, 0);
    WR(CSR_INT, 0xFFFFFFFF);
    SETB(CSR_RESET, CSR_RESET_REG_FLAG_STOP_MASTER);
    for (t = 0; t < 100 && !(RD(CSR_RESET) & CSR_RESET_REG_FLAG_MASTER_DISABLED); t += 10)
        NdisStallExecution(10);
    SETB(CSR_RESET, CSR_RESET_REG_FLAG_SW_RESET);
    NdisStallExecution(50);
    CLRB(CSR_GP_CNTRL, CSR_GP_CNTRL_REG_FLAG_INIT_DONE);
}

/* ----------------------------------------------------------------- */
/* Phase 7a: association (Linux MLD station connect path)            */
/* ----------------------------------------------------------------- */

/* Command + wait, safe while the adapter is running (takes c->Lock
 * around ring access; sleeps outside it). PASSIVE_LEVEL only. */
static BOOLEAN XmtlCmdSyncL(XMTL_CTX *c, UCHAR group, UCHAR cmd,
                            const VOID *payload, USHORT len, ULONG timeoutMs)
{
    ULONG seq, start, v;
    BOOLEAN found;

    NdisAcquireSpinLock(&c->Lock);
    seq = XmtlSendCmd(c, group, cmd, payload, len);
    NdisReleaseSpinLock(&c->Lock);
    if (seq == 0xFFFFFFFF)
        return FALSE;

    start = XmtlNowMs();
    for (;;) {
        NdisAcquireSpinLock(&c->Lock);
        found = XmtlRxProcess(c, group, cmd, seq);
        v = RD(CSR_INT);
        NdisReleaseSpinLock(&c->Lock);
        if (found)
            return TRUE;
        if (c->FwDead)
            return FALSE;
        if (v == 0xFFFFFFFF || (v & XMTL_FW_ERR_BITS)) {
            c->P->FwErrInt = v;
            c->FwDead = TRUE;
            return FALSE;
        }
        if (XmtlNowMs() - start >= timeoutMs)
            return FALSE;
        NdisMSleep(2000);
    }
}

/* Poll RX until *flag becomes TRUE (or timeout / fw error). */
static BOOLEAN XmtlWaitFlagL(XMTL_CTX *c, volatile BOOLEAN *flag, ULONG timeoutMs)
{
    ULONG start = XmtlNowMs(), v;
    for (;;) {
        NdisAcquireSpinLock(&c->Lock);
        XmtlRxProcess(c, 0xFF, 0xFF, 0);
        v = RD(CSR_INT);
        NdisReleaseSpinLock(&c->Lock);
        if (*flag)
            return TRUE;
        if (c->FwDead)
            return FALSE;
        if (v == 0xFFFFFFFF || (v & XMTL_FW_ERR_BITS)) {
            c->P->FwErrInt = v;
            c->FwDead = TRUE;
            return FALSE;
        }
        if (XmtlNowMs() - start >= timeoutMs)
            return FALSE;
        NdisMSleep(2000);
    }
}

/* Queue one management frame on the mgmt TX queue (Linux iwl_txq_gen2_tx:
 * TB0 = first 20 bytes, TB1 = rest of TX cmd + 802.11 header, TB2 = body).
 * Caller holds c->Lock. */
static VOID XmtlTxMgmtLocked(XMTL_CTX *c, const UCHAR *hdr24, const UCHAR *body, ULONG blen,
                             USHORT txFlags)
{
    ULONG idx  = c->MgmtWp & (XMTL_MGMTQ_SIZE - 1);
    ULONG slot = c->MgmtWp & (XMTL_TX_SLOTS - 1);
    PUCHAR buf = c->TxBuf[slot];
    PUCHAR dev = buf + 64;                          /* iwl_device_tx_cmd */
    IWL_TX_CMD_GEN3 *tx = (IWL_TX_CMD_GEN3 *)(dev + 4);
    ULONGLONG pa = XmtlPa64(c->TxBufPa[slot]);
    IWL_TFH_TFD *tfd = &c->MgmtTfd[idx];
    ULONG flen = 24 + blen;
    ULONG devLen = 4 + sizeof(IWL_TX_CMD_GEN3) + 24;

    NdisZeroMemory(buf, 64 + devLen);
    dev[0] = TX_CMD;
    dev[1] = 0;
    *(USHORT *)(dev + 2) = (USHORT)(QUEUE_TO_SEQ(c->MgmtQid) | INDEX_TO_SEQ(idx));
    tx->len            = (USHORT)flen;
    tx->flags          = txFlags;
    tx->offload_assist = (24 / 2) << TX_CMD_OFFLD_MH_SIZE;
    tx->rate_n_flags   = 0;                         /* firmware picks the rate */
    NdisMoveMemory(dev + 4 + sizeof(IWL_TX_CMD_GEN3), hdr24, 24);
    if (blen)
        NdisMoveMemory(dev + devLen, body, blen);
    NdisMoveMemory(buf, dev, IWL_FIRST_TB_SIZE);   /* first_tb copy */

    NdisZeroMemory(tfd, sizeof(*tfd));
    tfd->tbs[0].addr   = pa;
    tfd->tbs[0].tb_len = IWL_FIRST_TB_SIZE;
    tfd->tbs[1].addr   = pa + 64 + IWL_FIRST_TB_SIZE;
    tfd->tbs[1].tb_len = (USHORT)(devLen - IWL_FIRST_TB_SIZE);
    tfd->num_tbs = 2;
    if (blen) {
        tfd->tbs[2].addr   = pa + 64 + devLen;
        tfd->tbs[2].tb_len = (USHORT)blen;
        tfd->num_tbs = 3;
    }
    /* gen3 byte count: bytes | (64-byte chunks - 1) << 14; <= 3 TBs fit in one chunk */
    c->MgmtBc[idx] = (USHORT)(flen & 0x3FFF);

    c->TxOut++;
    c->MgmtWp++;
    WR(HBUS_TARG_WRPTR, (c->MgmtWp & 0xFFFF) | (c->MgmtQid << 16));   /* wraps at 65536 on AX210 */
}

/* QoS data on the TID 0 queue (Linux iwl_txq_gen2_build_tx): TB0 = first
 * 20 bytes, TB1 = rest of TX cmd + 802.11 header padded to 4, TB2 = body.
 * Caller holds c->Lock and has checked DataOut. */
static VOID XmtlTxDataLocked(XMTL_CTX *c, const UCHAR *hdr, ULONG hlen,
                             const UCHAR *body, ULONG blen, USHORT txFlags)
{
    ULONG idx  = c->DataWp & (XMTL_DATAQ_SIZE - 1);
    ULONG slot = c->DataWp & (XMTL_DATA_SLOTS - 1);
    PUCHAR buf = c->DataBlk + slot * XMTL_TX_SLOT_SIZE;
    PUCHAR dev = buf + 64;
    IWL_TX_CMD_GEN3 *tx = (IWL_TX_CMD_GEN3 *)(dev + 4);
    ULONGLONG pa = XmtlPa64(c->DataBlkPa) + slot * XMTL_TX_SLOT_SIZE;
    IWL_TFH_TFD *tfd = &c->DataTfd[idx];
    ULONG devLen = 4 + sizeof(IWL_TX_CMD_GEN3) + hlen;
    ULONG tb1 = (devLen - IWL_FIRST_TB_SIZE + 3) & ~3u;
    ULONG bodyOff = IWL_FIRST_TB_SIZE + tb1;

    NdisZeroMemory(buf, 64 + bodyOff);
    dev[0] = TX_CMD;
    dev[1] = 0;
    *(USHORT *)(dev + 2) = (USHORT)(QUEUE_TO_SEQ(c->DataQid) | INDEX_TO_SEQ(idx));
    tx->len            = (USHORT)(hlen + blen);
    tx->flags          = txFlags;
    tx->offload_assist = (USHORT)(((hlen / 2) << TX_CMD_OFFLD_MH_SIZE) | ((hlen & 3) ? (1 << 13) : 0));
    tx->rate_n_flags   = 0;                         /* rate control (TLC) picks */
    NdisMoveMemory(dev + 4 + sizeof(IWL_TX_CMD_GEN3), hdr, hlen);
    NdisMoveMemory(dev + bodyOff, body, blen);
    NdisMoveMemory(buf, dev, IWL_FIRST_TB_SIZE);

    NdisZeroMemory(tfd, sizeof(*tfd));
    tfd->tbs[0].addr   = pa;
    tfd->tbs[0].tb_len = IWL_FIRST_TB_SIZE;
    tfd->tbs[1].addr   = pa + 64 + IWL_FIRST_TB_SIZE;
    tfd->tbs[1].tb_len = (USHORT)tb1;
    tfd->tbs[2].addr   = pa + 64 + bodyOff;
    tfd->tbs[2].tb_len = (USHORT)blen;
    tfd->num_tbs = 3;
    c->DataBc[idx] = (USHORT)((hlen + blen) & 0x3FFF);

    c->DataOut++;
    c->DataWp++;
    WR(HBUS_TARG_WRPTR, (c->DataWp & 0xFFFF) | (c->DataQid << 16));   /* wraps at 65536 on AX210 */
}

static VOID XmtlMgmtHdr(XMTL_CTX *c, PUCHAR h, UCHAR subtype)
{
    NdisZeroMemory(h, 24);
    h[0] = (UCHAR)(subtype << 4);                   /* type 0 = management */
    NdisMoveMemory(h + 4,  c->Tgt, 6);              /* addr1 = AP */
    NdisMoveMemory(h + 10, c->P->Mac, 6);           /* addr2 = us */
    NdisMoveMemory(h + 16, c->Tgt, 6);              /* addr3 = BSSID */
    c->TxSeq = (USHORT)((c->TxSeq + 1) & 0x0FFF);
    *(USHORT *)(h + 22) = (USHORT)(c->TxSeq << 4);
}

/* Send a mgmt frame and wait for its TX response. Returns the TX status. */
static ULONG XmtlSendMgmtL(XMTL_CTX *c, UCHAR subtype, const UCHAR *body, ULONG blen)
{
    UCHAR h[24];
    XmtlMgmtHdr(c, h, subtype);
    NdisAcquireSpinLock(&c->Lock);
    c->TxRespRx = FALSE;
    XmtlTxMgmtLocked(c, h, body, blen, IWL_TX_FLAGS_ENCRYPT_DIS | IWL_TX_FLAGS_HIGH_PRI);
    NdisReleaseSpinLock(&c->Lock);
    if (!XmtlWaitFlagL(c, &c->TxRespRx, 500))
        return 0xFFFF;
    return c->LastTxStatus;
}

static UCHAR g_AssocBody[256];

/* Find an IE in a cached BSS. For vendor IEs (221) pass the 4-byte OUI+type. */
static const UCHAR *XmtlFindIe(const XMTL_NET *n, UCHAR id, ULONG ouiType, UCHAR *lenOut)
{
    ULONG at = 12;
    while (at + 2 <= n->IeLen) {
        UCHAR eid = n->Ies[at], el = n->Ies[at + 1];
        const UCHAR *d = &n->Ies[at + 2];
        if (at + 2 + el > n->IeLen) break;
        if (eid == id) {
            if (id != 221 ||
                (el >= 4 && (((ULONG)d[0] << 24) | ((ULONG)d[1] << 16) | ((ULONG)d[2] << 8) | d[3]) == ouiType)) {
                *lenOut = el;
                return d;
            }
        }
        at += 2 + el;
    }
    return NULL;
}

/* Work out what the AP supports: HT, WMM, protection, legacy rates. */
static VOID XmtlParseApCaps(XMTL_CTX *c, const XMTL_NET *n)
{
    static const UCHAR rv[12] = { 2, 4, 11, 22, 12, 18, 24, 36, 48, 72, 96, 108 };
    const UCHAR *ht, *op, *wmm, *erp;
    UCHAR hl = 0, ol = 0, wl = 0, el = 0;
    ULONG i, k;

    c->HtOn = c->WmmOn = c->HtMimo = c->HtSmpsDyn = c->CtsProt = FALSE;
    c->ApHtCap = 0; c->ApMcs[0] = c->ApMcs[1] = 0; c->HtProtMode = 0;

    c->LegacyBits = 0;
    for (i = 0; i < n->NRates; i++)
        for (k = 0; k < 12; k++)
            if ((n->Rates[i] & 0x7F) == rv[k]) c->LegacyBits |= (USHORT)(1 << k);
    if (n->Channel > 14) c->LegacyBits &= ~0x000F;     /* no CCK on 5 GHz */
    if (!c->LegacyBits) c->LegacyBits = (n->Channel > 14) ? 0x0FF0 : 0x0FFF;

    wmm = XmtlFindIe(n, 221, 0x0050F202, &wl);
    if (wmm && wl >= 24 && wmm[4] == 1) {               /* WMM parameter element */
        c->WmmOn = TRUE;
        for (i = 0; i < 4; i++) {
            const UCHAR *r = wmm + 8 + i * 4;
            ULONG aci = (r[0] >> 5) & 3;
            NdisMoveMemory(c->WmmAc[aci], r, 4);
        }
    } else if (wmm && wl >= 7) {
        c->WmmOn = TRUE;                                /* info element only: defaults */
        NdisZeroMemory(c->WmmAc, sizeof(c->WmmAc));
    }
    ht = XmtlFindIe(n, 45, 0, &hl);
    if (ht && hl >= 26 && c->WmmOn) {
        c->HtOn    = TRUE;
        c->ApHtCap = (USHORT)(ht[0] | (ht[1] << 8));
        c->ApMcs[0] = ht[3];
        c->ApMcs[1] = ht[4];
        if (((c->ApHtCap >> 2) & 3) == 1) c->HtSmpsDyn = TRUE;
        c->HtMimo = c->ApMcs[1] != 0 && ((c->ApHtCap >> 2) & 3) != 0;
    }
    op = XmtlFindIe(n, 61, 0, &ol);
    if (op && ol >= 22) c->HtProtMode = op[2] & 3;
    erp = XmtlFindIe(n, 42, 0, &el);
    if (erp && el >= 1 && (erp[0] & 0x02)) c->CtsProt = TRUE;

    c->P->P8Ht = (c->HtOn ? 1 : 0) | (c->WmmOn ? 2 : 0) | (c->HtMimo ? 4 : 0) |
                 ((c->HtOn && (c->ApHtCap & 0x20)) ? 8 : 0) |
                 ((c->HtOn && (c->ApHtCap & 0x01)) ? 0x10 : 0) | (c->CtsProt ? 0x20 : 0);
    c->P->P8ApHtCap = c->ApHtCap;
    c->P->P8ApMcs   = c->ApMcs[0] | (c->ApMcs[1] << 8);
    c->P->P8HtProt  = c->HtProtMode;
}

static ULONG XmtlBuildAssocReq(XMTL_CTX *c, const XMTL_NET *n, BOOLEAN rsn)
{
    static const UCHAR rates24[] = { 0x82, 0x84, 0x8B, 0x96, 0x0C, 0x12, 0x18, 0x24 };
    static const UCHAR ext24[]   = { 0x30, 0x48, 0x60, 0x6C };
    static const UCHAR rates5[]  = { 0x8C, 0x12, 0x98, 0x24, 0xB0, 0x48, 0x60, 0x6C };
    /* RSN: v1, group CCMP, 1 pairwise CCMP, 1 AKM PSK, caps 0 */
    static const UCHAR rsnIe[] = {
        0x30, 0x14, 0x01, 0x00,
        0x00, 0x0F, 0xAC, 0x04,
        0x01, 0x00, 0x00, 0x0F, 0xAC, 0x04,
        0x01, 0x00, 0x00, 0x0F, 0xAC, 0x02,
        0x00, 0x00 };
    PUCHAR b = g_AssocBody;
    ULONG at = 0;
    USHORT cap = 0x0001;                            /* ESS */

    if (n->Cap & 0x0010) cap |= 0x0010;             /* privacy */
    if (n->Cap & 0x0020) cap |= 0x0020;             /* short preamble */
    if (n->Channel <= 14 && (n->Cap & 0x0400)) cap |= 0x0400;  /* short slot */
    b[at++] = (UCHAR)cap; b[at++] = (UCHAR)(cap >> 8);
    b[at++] = 10; b[at++] = 0;                      /* listen interval */
    b[at++] = 0; b[at++] = n->SsidLen;
    NdisMoveMemory(b + at, n->Ssid, n->SsidLen); at += n->SsidLen;
    if (n->Channel <= 14) {
        b[at++] = 1; b[at++] = sizeof(rates24);
        NdisMoveMemory(b + at, rates24, sizeof(rates24)); at += sizeof(rates24);
        b[at++] = 50; b[at++] = sizeof(ext24);
        NdisMoveMemory(b + at, ext24, sizeof(ext24)); at += sizeof(ext24);
    } else {
        b[at++] = 1; b[at++] = sizeof(rates5);
        NdisMoveMemory(b + at, rates5, sizeof(rates5)); at += sizeof(rates5);
    }
    if (rsn) {
        NdisMoveMemory(b + at, rsnIe, sizeof(rsnIe)); at += sizeof(rsnIe);
    }
    if (c->HtOn) {                                  /* HT capabilities: 2x2, 20 MHz */
        static const UCHAR htIe[28] = {
            45, 26,
            0xAD, 0x01,                             /* LDPC, SMPS off, SGI20, TX STBC, RX STBC 1 */
            0x1B,                                   /* A-MPDU 64K, density 8 us */
            0xFF, 0xFF, 0, 0, 0, 0, 0, 0, 0, 0,     /* RX MCS 0-15 */
            0, 0, 0x01, 0, 0, 0,                    /* TX MCS set defined */
            0, 0,                                   /* HT extended caps */
            0, 0, 0, 0,                             /* TX beamforming */
            0 };                                    /* ASEL */
        NdisMoveMemory(b + at, htIe, sizeof(htIe)); at += sizeof(htIe);
    }
    if (c->WmmOn) {                                 /* WMM information element */
        static const UCHAR wmmIe[9] = { 221, 7, 0x00, 0x50, 0xF2, 0x02, 0x00, 0x01, 0x00 };
        NdisMoveMemory(b + at, wmmIe, sizeof(wmmIe)); at += sizeof(wmmIe);
    }
    return at;
}

static BOOLEAN XmtlMacAssoc(XMTL_CTX *c, BOOLEAN assoc, USHORT aid)
{
    IWL_MAC_CONFIG_CMD mac;
    NdisZeroMemory(&mac, sizeof(mac));
    mac.id_and_color = 0;
    mac.action       = FW_CTXT_ACTION_MODIFY;
    mac.mac_type     = FW_MAC_TYPE_BSS_STA;
    NdisMoveMemory(mac.local_mld_addr, c->P->Mac, 6);
    mac.filter_flags = MAC_CFG_FILTER_ACCEPT_GRP | MAC_CFG_FILTER_ACCEPT_BEACON;
    mac.is_assoc     = assoc ? 1 : 0;
    mac.assoc_id     = aid;
    return XmtlCmdSyncL(c, MAC_CONF_GROUP, MAC_CONFIG_CMD, &mac, sizeof(mac), 500);
}

/* After association (Linux bss_info_changed + rs_fw_rate_init):
 * EDCA/HT protection on the link, then the rate-control (TLC) config. */
static VOID XmtlPostAssocRates(XMTL_CTX *c)
{
    XMTL_PROBE *p = c->P;
    IWL_LINK_CONFIG_CMD link;
    IWL_TLC_CONFIG_CMD tlc;
    ULONG i;

    p->P8PostAssoc = 0;
    NdisMoveMemory(&link, &c->LinkCmd, sizeof(link));
    link.action = FW_CTXT_ACTION_MODIFY;
    link.modify_mask = LINK_CONTEXT_MODIFY_QOS_PARAMS | LINK_CONTEXT_MODIFY_PROTECT_FLAGS;
    link.protection_flags = 0;
    if (c->CtsProt) link.protection_flags |= LINK_PROT_FLG_TGG_PROTECT;
    if (c->HtOn && (c->HtProtMode == 1 || c->HtProtMode == 3))
        link.protection_flags |= LINK_PROT_FLG_HT_PROT;
    link.qos_flags = 0;
    if (c->WmmOn) {
        link.qos_flags |= MAC_QOS_FLG_UPDATE_EDCA;
        for (i = 0; i < 4; i++) {                      /* WMM ACI 0 BE, 1 BK, 2 VI, 3 VO */
            static const UCHAR aciToUcode[4] = { 1, 0, 2, 3 };
            const UCHAR *r = c->WmmAc[i];
            IWL_AC_QOS *ac = &link.ac[aciToUcode[i]];
            if (!r[0] && !r[1]) continue;              /* no parameters: keep defaults */
            ac->aifsn     = r[0] & 0x0F;
            ac->cw_min    = (USHORT)((1 << (r[1] & 0x0F)) - 1);
            ac->cw_max    = (USHORT)((1 << (r[1] >> 4)) - 1);
            ac->edca_txop = (USHORT)((r[2] | (r[3] << 8)) * 32);
        }
    }
    if (c->HtOn) link.qos_flags |= MAC_QOS_FLG_TGN;
    if (XmtlCmdSyncL(c, MAC_CONF_GROUP, LINK_CONFIG_CMD, &link, sizeof(link), 500)) {
        p->P8PostAssoc |= 1;
        link.modify_mask = 0;
        NdisMoveMemory(&c->LinkCmd, &link, sizeof(link));
    }
    if (c->FwDead) return;

    NdisZeroMemory(&tlc, sizeof(tlc));
    tlc.sta_id       = 0;
    tlc.max_ch_width = 0;                              /* 20 MHz */
    tlc.chains       = (UCHAR)(p->TxChains & 3 ? p->TxChains & 3 : 1);
    tlc.non_ht_rates = c->LegacyBits;
    tlc.mode         = IWL_TLC_MNG_MODE_NON_HT;
    if (c->HtOn) {
        tlc.mode = IWL_TLC_MNG_MODE_HT;
        tlc.ht_rates[0][0] = c->ApMcs[0];
        tlc.ht_rates[1][0] = c->HtMimo ? c->ApMcs[1] : 0;
        if (c->ApHtCap & 0x0020) tlc.sgi_ch_width_supp = 1;            /* SGI 20 */
        if (c->ApHtCap & 0x0001) tlc.flags |= IWL_TLC_MNG_CFG_FLAGS_LDPC;
        if ((c->ApHtCap & 0x0300) && tlc.chains == 3) tlc.flags |= IWL_TLC_MNG_CFG_FLAGS_STBC;
    }
    if (XmtlCmdSyncL(c, DATA_PATH_GROUP, TLC_MNG_CONFIG_CMD, &tlc, sizeof(tlc), 500))
        p->P8PostAssoc |= 2;
    if (c->HtOn && (p->P8PostAssoc & 2))
        p->P8PostAssoc |= 4;                           /* HT rates live */

    /* what XP shows as "Speed" (100 bps units) */
    if (c->HtOn)
        p->P8LinkSpeed = c->HtMimo ? ((c->ApHtCap & 0x20) ? 1444000 : 1300000)
                                   : ((c->ApHtCap & 0x20) ?  722000 :  650000);
    else
        p->P8LinkSpeed = 540000;
}

/* TID 0 QoS data queue (Linux allocates per TID on first use). Not fatal. */
static VOID XmtlDataQueueAdd(XMTL_CTX *c)
{
    IWL_SCD_QUEUE_CFG_CMD q;
    c->P->P8DataQ = 0;
    NdisAcquireSpinLock(&c->Lock);
    c->DataQReady = FALSE;
    NdisReleaseSpinLock(&c->Lock);
    if (!c->WmmOn || !c->DataTfd) { c->P->P8DataQ = c->DataTfd ? 2 : 3; return; }
    NdisZeroMemory(c->DataTfd, sizeof(IWL_TFH_TFD) * XMTL_DATAQ_SIZE);
    NdisZeroMemory(c->DataBc, XMTL_BC_ENTRIES * sizeof(USHORT));
    NdisZeroMemory(&q, sizeof(q));
    q.operation = IWL_SCD_QUEUE_ADD;
    q.sta_mask  = 1;
    q.tid       = 0;
    q.cb_size   = 8 - 3;                              /* TFD_QUEUE_CB_SIZE(256) */
    q.bc_dram_addr   = XmtlPa64(c->DataBcPa);
    q.tfdq_dram_addr = XmtlPa64(c->DataTfdPa);
    if (!XmtlCmdSyncL(c, DATA_PATH_GROUP, SCD_QUEUE_CONFIG_CMD, &q, sizeof(q), 500)) {
        c->P->P8DataQ = 0x100;
        return;
    }
    {
        IWL_TX_QUEUE_CFG_RSP *r = (IWL_TX_QUEUE_CFG_RSP *)(c->Pkt + sizeof(IWL_RX_PACKET_HDR));
        NdisAcquireSpinLock(&c->Lock);
        c->DataQid = r->queue_number;
        c->DataWp  = r->write_pointer;
        c->DataOut = 0;
        c->DataSeq = 0;
        c->TxBlocked = FALSE;
        c->DataQReady = TRUE;
        NdisReleaseSpinLock(&c->Lock);
        c->P->P8DataQ = 1;
        c->P->P8DataQid = r->queue_number;
    }
}

/* Undo everything the connect attempt set up, newest first. */
static VOID XmtlConnectCleanup(XMTL_CTX *c, ULONG upTo)
{
    ULONG ok = 0, sta0 = 0;
    IWL_SESSION_PROT_CMD sp;
    IWL_SCD_QUEUE_CFG_CMD q;
    IWL_LINK_CONFIG_CMD link;
    IWL_PHY_CONTEXT_CMD phy;

    if (c->FwDead) { c->P->P7CleanupOk = 0xDEAD; return; }

    if (upTo >= 6 && c->SessionActive) {                /* session protection (if still running) */
        NdisZeroMemory(&sp, sizeof(sp));
        sp.id_and_color = 0; sp.action = FW_CTXT_ACTION_REMOVE; sp.conf_id = SESSION_PROTECT_CONF_ASSOC;
        if (XmtlCmdSyncL(c, MAC_CONF_GROUP, SESSION_PROTECTION_CMD, &sp, sizeof(sp), 500)) ok |= 0x20;
    }
    if (upTo >= 5 && !c->FwDead) {                     /* mgmt TX queue */
        NdisZeroMemory(&q, sizeof(q));
        q.operation = IWL_SCD_QUEUE_REMOVE; q.sta_mask = 1; q.tid = IWL_MGMT_TID;
        /* remove layout is { sta_mask, tid(le32) } right after operation */
        *(ULONG *)((PUCHAR)&q + 8) = IWL_MGMT_TID;
        if (XmtlCmdSyncL(c, DATA_PATH_GROUP, SCD_QUEUE_CONFIG_CMD, &q, sizeof(q), 500)) ok |= 0x10;
    }
    if (upTo >= 4 && !c->FwDead) {                      /* AP station */
        if (XmtlCmdSyncL(c, MAC_CONF_GROUP, STA_REMOVE_CMD, &sta0, 4, 500)) ok |= 0x08;
    }
    if (c->MacAssoc && !c->FwDead) {                    /* MAC back to "not associated" */
        XmtlMacAssoc(c, FALSE, 0);
        c->MacAssoc = FALSE;
    }
    if (upTo >= 3 && !c->FwDead) {                     /* deactivate link (full cmd, like Linux) */
        NdisMoveMemory(&link, &c->LinkCmd, sizeof(link));
        link.action = FW_CTXT_ACTION_MODIFY;
        link.active = 0; link.modify_mask = LINK_CONTEXT_MODIFY_ACTIVE;
        if (XmtlCmdSyncL(c, MAC_CONF_GROUP, LINK_CONFIG_CMD, &link, sizeof(link), 500)) ok |= 0x04;
    }
    if (upTo >= 2 && !c->FwDead) {                     /* Linux non-MLD: remove + re-add the link */
        NdisZeroMemory(&link, sizeof(link));
        link.action = FW_CTXT_ACTION_REMOVE; link.link_id = 0; link.mac_id = 0;
        link.phy_id = FW_CTXT_INVALID;
        NdisMoveMemory(link.local_link_addr, c->P->Mac, 6);
        if (XmtlCmdSyncL(c, MAC_CONF_GROUP, LINK_CONFIG_CMD, &link, sizeof(link), 500)) {
            link.action = FW_CTXT_ACTION_ADD;
            if (XmtlCmdSyncL(c, MAC_CONF_GROUP, LINK_CONFIG_CMD, &link, sizeof(link), 500)) ok |= 0x02;
        }
    }
    if (upTo >= 1 && !c->FwDead) {                     /* PHY context */
        NdisZeroMemory(&phy, sizeof(phy));
        phy.id_and_color = 0; phy.action = FW_CTXT_ACTION_REMOVE;
        if (XmtlCmdSyncL(c, LEGACY_GROUP, PHY_CONTEXT_CMD, &phy, sizeof(phy), 500)) ok |= 0x01;
    }
    c->P->P7CleanupOk = ok | (c->FwDead ? 0xDE00 : 0);
}

static VOID XmtlConnect(XMTL_CTX *c)
{
    XMTL_PROBE *p = c->P;
    XMTL_NET tgt;
    ULONG i, best = 0xFFFFFFFF, step = 0, blen;
    BOOLEAN rsn;
    IWL_PHY_CONTEXT_CMD phy;
    IWL_RLC_CONFIG_CMD rlc;
    IWL_LINK_CONFIG_CMD link;
    IWL_STA_CFG_CMD sta;
    IWL_SCD_QUEUE_CFG_CMD q;
    IWL_SESSION_PROT_CMD sp;
    UCHAR auth[6] = { 0, 0, 1, 0, 0, 0 };           /* open system, seq 1 */

    /* ---- pick target first: WZC sets random SSIDs to idle the card ---- */
    NdisAcquireSpinLock(&c->Lock);
    for (i = 0; i < p->P5Nets; i++) {
        XMTL_NET *n = &c->Net[i];
        if (!XMTL_NET_VISIBLE(n) || n->SsidLen != c->DesiredSsid.SsidLength || !n->SsidLen)
            continue;
        {
            ULONG k;
            for (k = 0; k < n->SsidLen && n->Ssid[k] == c->DesiredSsid.Ssid[k]; k++) ;
            if (k != n->SsidLen) continue;
        }
        if (best == 0xFFFFFFFF || n->Dbm > c->Net[best].Dbm)
            best = i;
    }
    if (best != 0xFFFFFFFF)
        NdisMoveMemory(&tgt, &c->Net[best], sizeof(tgt));
    {
        ULONG v = 0, k, ln = c->DesiredSsid.SsidLength > 32 ? 32 : c->DesiredSsid.SsidLength;
        for (k = 0; k < p->P5Nets; k++) if (XMTL_NET_VISIBLE(&c->Net[k])) v++;
        p->P8VisibleAtConnect = v;
        NdisZeroMemory(p->P8WantSsid, sizeof(p->P8WantSsid));
        NdisMoveMemory(p->P8WantSsid, c->DesiredSsid.Ssid, ln);
    }
    NdisReleaseSpinLock(&c->Lock);
    if (best == 0xFFFFFFFF) { p->P7NoMatch++; return; }   /* SSID not in scan list */

    p->P7Attempts++;
    p->P7Status = 1; p->P7Step = 0;
    {   /* device power: stay awake (Linux power_scheme=CAM) */
        USHORT dp[2] = { 0, 0 };
        p->P8Power = 0;
        if (XmtlCmdSyncL(c, LEGACY_GROUP, POWER_TABLE_CMD, dp, sizeof(dp), 500)) p->P8Power |= 1;
    }
    p->P7AuthTxStatus = p->P7AuthStatus = p->P7AssocTxStatus = p->P7AssocStatus = 0xFFFF;
    p->P7Aid = 0; p->P7DeauthReason = 0; p->P7EapolSeen = 0; p->P7SessionStatus = 0;
    p->P7CleanupOk = 0; p->P7FromAp = p->P7ToUs = p->P7LastFc = 0;

    NdisMoveMemory(c->Tgt, tgt.Bssid, 6);
    NdisMoveMemory(p->P7Bssid, tgt.Bssid, 6);
    NdisZeroMemory(p->P7Ssid, sizeof(p->P7Ssid));
    NdisMoveMemory(p->P7Ssid, tgt.Ssid, tgt.SsidLen);
    p->P7Channel = tgt.Channel;
    p->P7Signal  = (ULONG)(LONG)tgt.Dbm;
    XmtlParseApCaps(c, &tgt);
    rsn = (c->AuthMode == Ndis802_11AuthModeWPA2PSK || c->AuthMode == Ndis802_11AuthModeWPA2);
    p->P7Rsn = rsn;
    p->P7AuthMode  = c->AuthMode;
    p->P7EncStatus = c->EncStatus;

    /* ---- 1: PHY context on the AP's channel (20 MHz) + RLC ---- */
    step = 0; p->P7Step = 1;
    NdisZeroMemory(&phy, sizeof(phy));
    phy.id_and_color = 0;
    phy.action   = FW_CTXT_ACTION_ADD;
    phy.channel  = tgt.Channel;
    phy.band     = (tgt.Channel > 14) ? PHY_BAND_5 : PHY_BAND_24;
    phy.width    = PHY_VHT_CHANNEL_MODE20;
    phy.ctrl_pos = PHY_VHT_CTRL_POS_1_BELOW;
    phy.lmac_id  = 0;
    if (!XmtlCmdSyncL(c, LEGACY_GROUP, PHY_CONTEXT_CMD, &phy, sizeof(phy), 500)) { p->P7Status = 11; goto out; }
    step = 1;
    NdisZeroMemory(&rlc, sizeof(rlc));
    rlc.phy_id = 0;
    rlc.rx_chain_info = (3 << 1) | (2 << 10) | (2 << 12);   /* valid A+B, 2 idle, 2 active */
    if (!XmtlCmdSyncL(c, DATA_PATH_GROUP, RLC_CONFIG_CMD, &rlc, sizeof(rlc), 500)) { p->P7Status = 12; goto out; }

    /* ---- 2/3: bind link to the PHY, then activate ---- */
    p->P7Step = 2;
    NdisZeroMemory(&link, sizeof(link));
    link.action  = FW_CTXT_ACTION_MODIFY;
    link.link_id = 0; link.mac_id = 0; link.phy_id = 0;
    NdisMoveMemory(link.local_link_addr, p->Mac, 6);
    link.cck_rates  = (tgt.Channel > 14) ? 0 : 0x0F;
    link.ofdm_rates = 0x15;                          /* 6/12/24 */
    link.short_slot = (tgt.Channel > 14) ? 1 : ((tgt.Cap & 0x0400) ? 1 : 0);
    link.cck_short_preamble = (tgt.Cap & 0x0020) ? 1 : 0;
    /* default EDCA (BK, BE, VI, VO), fifos BK=0 BE=1 VI=2 VO=3 */
    /* gen2 TX FIFOs: 0 = commands, 1 BK, 2 BE, 3 VI, 4 VO (Linux iwl_mvm_ac_to_gen2_tx_fifo) */
    link.ac[0].cw_min = 15; link.ac[0].cw_max = 1023; link.ac[0].aifsn = 7; link.ac[0].fifos_mask = 1 << 1;
    link.ac[1].cw_min = 15; link.ac[1].cw_max = 1023; link.ac[1].aifsn = 3; link.ac[1].fifos_mask = 1 << 2;
    link.ac[2].cw_min = 7;  link.ac[2].cw_max = 15;   link.ac[2].aifsn = 2; link.ac[2].fifos_mask = 1 << 3; link.ac[2].edca_txop = 94 * 32;
    link.ac[3].cw_min = 3;  link.ac[3].cw_max = 7;    link.ac[3].aifsn = 2; link.ac[3].fifos_mask = 1 << 4; link.ac[3].edca_txop = 47 * 32;
    link.bi = tgt.BeaconInt ? tgt.BeaconInt : 100;
    link.dtim_interval = link.bi;
    link.modify_mask = 0;
    link.active = 0;
    if (!XmtlCmdSyncL(c, MAC_CONF_GROUP, LINK_CONFIG_CMD, &link, sizeof(link), 500)) { p->P7Status = 13; goto out; }
    step = 2;
    p->P7Step = 3;
    link.modify_mask = LINK_CONTEXT_MODIFY_ACTIVE | LINK_CONTEXT_MODIFY_RATES_INFO;
    link.active = 1;
    if (!XmtlCmdSyncL(c, MAC_CONF_GROUP, LINK_CONFIG_CMD, &link, sizeof(link), 500)) { p->P7Status = 14; goto out; }
    NdisMoveMemory(&c->LinkCmd, &link, sizeof(link));
    step = 3;

    /* ---- 4: station for the AP ---- */
    p->P7Step = 4;
    NdisZeroMemory(&sta, sizeof(sta));
    sta.sta_id = 0; sta.link_id = 0;
    NdisMoveMemory(sta.peer_mld_address, tgt.Bssid, 6);
    NdisMoveMemory(sta.peer_link_address, tgt.Bssid, 6);
    sta.station_type = STATION_TYPE_PEER;
    sta.mfp = 0;                                     /* we don't negotiate PMF */
    if (!XmtlCmdSyncL(c, MAC_CONF_GROUP, STA_CONFIG_CMD, &sta, sizeof(sta), 500)) { p->P7Status = 15; goto out; }
    step = 4;

    /* ---- 5: management TX queue (TID 15) ---- */
    p->P7Step = 5;
    NdisZeroMemory(c->MgmtTfd, sizeof(IWL_TFH_TFD) * XMTL_MGMTQ_SIZE);
    NdisZeroMemory(c->MgmtBc, XMTL_BC_ENTRIES * sizeof(USHORT));
    NdisZeroMemory(&q, sizeof(q));
    q.operation = IWL_SCD_QUEUE_ADD;
    q.sta_mask  = 1;
    q.tid       = IWL_MGMT_TID;
    q.flags     = 0;
    q.cb_size   = 7 - 3;                             /* TFD_QUEUE_CB_SIZE(128) */
    q.bc_dram_addr   = XmtlPa64(c->MgmtBcPa);
    q.tfdq_dram_addr = XmtlPa64(c->MgmtTfdPa);
    if (!XmtlCmdSyncL(c, DATA_PATH_GROUP, SCD_QUEUE_CONFIG_CMD, &q, sizeof(q), 500)) { p->P7Status = 16; goto out; }
    step = 5;
    {
        IWL_TX_QUEUE_CFG_RSP *r = (IWL_TX_QUEUE_CFG_RSP *)(c->Pkt + sizeof(IWL_RX_PACKET_HDR));
        c->MgmtQid = r->queue_number;
        c->MgmtWp  = r->write_pointer;
        p->P7QueueId = r->queue_number;
        p->P7QueueWp = r->write_pointer;
    }

    /* ---- 6: session protection (stay on channel ~1 s) ---- */
    p->P7Step = 6;
    NdisZeroMemory(&sp, sizeof(sp));
    sp.id_and_color = 0;                             /* fw link id (cmd v2) */
    sp.action       = FW_CTXT_ACTION_ADD;
    sp.conf_id      = SESSION_PROTECT_CONF_ASSOC;
    sp.duration_tu  = 1000 * 1000 / 1024;
    c->SessionUp = c->SessionActive = FALSE;
    if (!XmtlCmdSyncL(c, MAC_CONF_GROUP, SESSION_PROTECTION_CMD, &sp, sizeof(sp), 500)) { p->P7Status = 17; goto out; }
    step = 6;
    XmtlWaitFlagL(c, &c->SessionUp, 300);            /* Linux waits ~100 TU, not fatal */

    /* ---- 7: authentication (open system), up to 3 tries ---- */
    p->P7Step = 7;
    for (i = 0; i < 3 && !c->AuthRx; i++) {
        p->P7AuthTxStatus = XmtlSendMgmtL(c, 11, auth, sizeof(auth));
        if (c->FwDead) break;
        XmtlWaitFlagL(c, &c->AuthRx, 300);
    }
    if (c->FwDead)       { p->P7Status = 77; goto out; }
    if (!c->AuthRx)      { p->P7Status = 20; goto out; }
    if (p->P7AuthStatus) { p->P7Status = 21; goto out; }

    /* ---- 8: association request, up to 2 tries ---- */
    p->P7Step = 8;
    blen = XmtlBuildAssocReq(c, &tgt, rsn);
    for (i = 0; i < 2 && !c->AssocRx; i++) {
        p->P7AssocTxStatus = XmtlSendMgmtL(c, 0, g_AssocBody, blen);
        if (c->FwDead) break;
        XmtlWaitFlagL(c, &c->AssocRx, 500);
    }
    if (c->FwDead)        { p->P7Status = 77; goto out; }
    if (!c->AssocRx)      { p->P7Status = 22; goto out; }
    if (p->P7AssocStatus) { p->P7Status = 23; goto out; }

    /* ---- 9: associated! stay connected; WZC runs the WPA2 handshake ---- */
    p->P7Step = 9;
    p->P7Status = 0;
    p->P7PostAssoc = 0;
    sta.assoc_id = p->P7Aid;                          /* Linux re-sends the station with the AID */
    if (c->HtOn) {
        sta.mimo = c->HtMimo ? 1 : 0;
        sta.mimo_protection = (c->HtMimo && c->HtSmpsDyn) ? 1 : 0;
    }
    if (XmtlCmdSyncL(c, MAC_CONF_GROUP, STA_CONFIG_CMD, &sta, sizeof(sta), 500)) p->P7PostAssoc |= 1;
    if (XmtlMacAssoc(c, TRUE, (USHORT)p->P7Aid)) { p->P7PostAssoc |= 2; c->MacAssoc = TRUE; }
    if (c->FwDead) { p->P7Status = 77; goto out; }
    {   /* MAC power: no power save, keep-alive 25 s (Linux iwl_mvm_power_build_cmd) */
        UCHAR mp[40];                                  /* sizeof(struct iwl_mac_power_cmd) */
        NdisZeroMemory(mp, sizeof(mp));
        *(USHORT *)(mp + 6) = 25;                      /* keep_alive_seconds; id_and_color 0, flags 0 */
        if (XmtlCmdSyncL(c, LEGACY_GROUP, MAC_PM_POWER_TABLE, mp, sizeof(mp), 500)) p->P8Power |= 2;
    }
    XmtlPostAssocRates(c);
    if (c->FwDead) { p->P7Status = 77; goto out; }
    if (c->QosTxAllowed) XmtlDataQueueAdd(c);
    else p->P8DataQ = 4;                              /* off (registry QosTx = 1 turns it on) */
    if (c->FwDead) { p->P7Status = 77; goto out; }

    NdisAcquireSpinLock(&c->Lock);
    c->ReqCap   = (USHORT)(g_AssocBody[0] | (g_AssocBody[1] << 8));
    c->ReqIeLen = blen > 4 ? blen - 4 : 0;
    if (c->ReqIeLen > sizeof(c->ReqIes)) c->ReqIeLen = sizeof(c->ReqIes);
    NdisMoveMemory(c->ReqIes, g_AssocBody + 4, c->ReqIeLen);
    c->Aid      = (USHORT)p->P7Aid;
    NdisZeroMemory(&c->ConnSsid, sizeof(c->ConnSsid));
    c->ConnSsid.SsidLength = tgt.SsidLen;
    NdisMoveMemory(c->ConnSsid.Ssid, tgt.Ssid, tgt.SsidLen);
    c->PtkSet   = FALSE;
    c->KeyIds   = 0;
    c->KeyQCount = 0;
    c->TxOut    = 0;
    c->RxEthTail = c->RxEthHead;
    NdisZeroMemory(c->Ba, sizeof(c->Ba));
    c->BaReqCount = 0;
    c->AssocMs  = XmtlNowMs();
    c->Assoc    = TRUE;
    c->IndicateConnect = TRUE;                        /* the timer tells NDIS / WZC */
    p->P7Connects++;
    NdisReleaseSpinLock(&c->Lock);
    return;

out:
    if (c->FwDead && p->P7Status != 77) p->P7Status = 77;
    XmtlConnectCleanup(c, step);
}

static VOID XmtlInstallKey(XMTL_CTX *c, ULONG index, ULONGLONG rsc, const UCHAR *key)
{
    IWL_SEC_KEY_CMD k;
    BOOLEAN pairwise = (index & 0x40000000) != 0;
    ULONG id = pairwise ? 0 : (index & 0xFF);
    ULONG flags = IWL_SEC_KEY_FLAG_CIPHER_CCMP | (pairwise ? 0 : IWL_SEC_KEY_FLAG_MCAST_KEY);

    if (id > 3) { c->P->P7KeyErr = 0x100 | id; return; }
    if (c->KeyIds & (1 << id)) {                      /* rekey: drop the old one first */
        NdisZeroMemory(&k, sizeof(k));
        k.action = FW_CTXT_ACTION_REMOVE; k.sta_mask = 1; k.key_id = id; k.key_flags = flags;
        XmtlCmdSyncL(c, DATA_PATH_GROUP, SEC_KEY_CMD, &k, sizeof(k), 500);
        c->KeyIds &= ~(1 << id);
    }
    NdisZeroMemory(&k, sizeof(k));
    k.action    = FW_CTXT_ACTION_ADD;
    k.sta_mask  = 1;                                  /* fw station 0 = the AP */
    k.key_id    = id;
    k.key_flags = flags;
    NdisMoveMemory(k.key, key, 16);
    k.rx_seq    = rsc;
    if (XmtlCmdSyncL(c, DATA_PATH_GROUP, SEC_KEY_CMD, &k, sizeof(k), 500)) {
        c->KeyIds |= 1 << id;
        c->P->P7KeysOk++;
        if (pairwise) {
            NdisAcquireSpinLock(&c->Lock);
            c->PtkSet = TRUE;                         /* data from now on is encrypted */
            NdisReleaseSpinLock(&c->Lock);
        }
    } else {
        c->P->P7KeyErr = 0x200 | id;
    }
}

/* Remember the last 4 drops: code = reason | deauth reason << 8 | frame type << 24. */
static VOID XmtlLogDisc(XMTL_CTX *c, ULONG reason)
{
    XMTL_PROBE *p = c->P;
    ULONG d = p->P7DeauthReason;
    ULONG code = (reason & 0xFF) | ((d & 0xFFFF) << 8) | (((d >> 24) & 0xFF) << 24);
    NdisMoveMemory(&p->P8DiscLog[0], &p->P8DiscLog[2], 6 * sizeof(ULONG));
    p->P8DiscLog[6] = code;
    p->P8DiscLog[7] = (XmtlNowMs() - c->AssocMs) / 1000;
}

static BOOLEAN XmtlBaidRemove(XMTL_CTX *c, ULONG tid)
{
    IWL_RX_BAID_CFG_CMD b;
    NdisZeroMemory(&b, sizeof(b));
    b.action = IWL_RX_BAID_ACTION_REMOVE;
    b.sta_id_mask = 1;
    *(ULONG *)((PUCHAR)&b + 8) = tid;                  /* remove: { sta_id_mask, tid (le32) } */
    return XmtlCmdSyncL(c, DATA_PATH_GROUP, RX_BAID_ALLOCATION_CONFIG_CMD, &b, sizeof(b), 500);
}

/* Answer one ADDBA request: firmware session first, then the response frame. */
static VOID XmtlBaSetup(XMTL_CTX *c, UCHAR token, UCHAR tid, USHORT params, USHORT timeout, USHORT ssn)
{
    XMTL_PROBE *p = c->P;
    IWL_RX_BAID_CFG_CMD b;
    UCHAR rb[9];
    ULONG s, free = XMTL_BA_SESSIONS, win = (params >> 6) & 0x3FF, baid = 0xFF;
    USHORT status = 37;                                /* declined unless all goes well */

    if (!win || win > XMTL_BA_WIN) win = XMTL_BA_WIN;
    for (s = 0; s < XMTL_BA_SESSIONS; s++) {
        if (c->Ba[s].Active && c->Ba[s].Tid == tid) {  /* re-negotiation: drop the old one */
            XmtlBaidRemove(c, tid);
            NdisAcquireSpinLock(&c->Lock);
            c->Ba[s].Active = FALSE;
            NdisReleaseSpinLock(&c->Lock);
        }
        if (!c->Ba[s].Active && free == XMTL_BA_SESSIONS) free = s;
    }
    if (free < XMTL_BA_SESSIONS && !c->FwDead) {
        NdisZeroMemory(&b, sizeof(b));
        b.action = IWL_RX_BAID_ACTION_ADD;
        b.sta_id_mask = 1;
        b.tid = tid;
        b.ssn = ssn;
        b.win_size = (USHORT)win;
        if (XmtlCmdSyncL(c, DATA_PATH_GROUP, RX_BAID_ALLOCATION_CONFIG_CMD, &b, sizeof(b), 500) &&
            c->PktLen >= sizeof(IWL_RX_PACKET_HDR) + 4) {
            baid = *(ULONG *)(c->Pkt + sizeof(IWL_RX_PACKET_HDR));
            if (baid < 32) {
                NdisAcquireSpinLock(&c->Lock);
                NdisZeroMemory(&c->Ba[free], sizeof(c->Ba[free]));
                c->Ba[free].Tid  = tid;
                c->Ba[free].Baid = (UCHAR)baid;
                c->Ba[free].Head = ssn;
                c->Ba[free].Size = (USHORT)win;
                c->Ba[free].Active = TRUE;
                NdisReleaseSpinLock(&c->Lock);
                status = 0;
                p->P8BaAccepted++;
                {
                    ULONG n = 0, q;
                    for (q = 0; q < XMTL_BA_SESSIONS; q++) if (c->Ba[q].Active) n++;
                    p->P8BaActive = n;
                }
            } else {
                p->P8BaErr = 0x100 | (baid & 0xFF);
            }
        } else {
            p->P8BaErr = 0x200 | tid;
        }
    }
    rb[0] = 3; rb[1] = 1; rb[2] = token;              /* block ack, ADDBA response */
    rb[3] = (UCHAR)status; rb[4] = 0;
    params = (USHORT)((params & 0x0002) | (tid << 2) | (win << 6));   /* no A-MSDU in A-MPDU */
    rb[5] = (UCHAR)params; rb[6] = (UCHAR)(params >> 8);
    rb[7] = (UCHAR)timeout; rb[8] = (UCHAR)(timeout >> 8);
    XmtlSendMgmtL(c, 13, rb, sizeof(rb));
    if (status) p->P8AddbaDeclined++;
}

static VOID XmtlBaTeardownAll(XMTL_CTX *c)
{
    ULONG s;
    for (s = 0; s < XMTL_BA_SESSIONS; s++) {
        if (!c->Ba[s].Active) continue;
        if (!c->FwDead) XmtlBaidRemove(c, c->Ba[s].Tid);
        NdisAcquireSpinLock(&c->Lock);
        c->Ba[s].Active = FALSE;
        NdisReleaseSpinLock(&c->Lock);
    }
}

static VOID XmtlDisconnect(XMTL_CTX *c, BOOLEAN sendDeauth)
{
    UCHAR deauth[2] = { 3, 0 };
    IWL_SEC_KEY_CMD k;
    ULONG id;

    NdisAcquireSpinLock(&c->Lock);
    if (!c->Assoc) { NdisReleaseSpinLock(&c->Lock); return; }
    c->Assoc  = FALSE;                                /* stops TX and RX indications */
    c->PtkSet = FALSE;
    c->RxEthTail = c->RxEthHead;
    c->IndicateConnect    = FALSE;
    c->IndicateDisconnect = TRUE;
    c->P->P7Disconnects++;
    XmtlLogDisc(c, c->P->P7DiscReason);
    NdisReleaseSpinLock(&c->Lock);

    if (sendDeauth && !c->FwDead)
        XmtlSendMgmtL(c, 12, deauth, sizeof(deauth));
    XmtlBaTeardownAll(c);
    if (c->DataQReady) {
        IWL_SCD_QUEUE_CFG_CMD q;
        ULONG w;
        NdisAcquireSpinLock(&c->Lock);
        c->DataQReady = FALSE;                         /* no new data frames */
        NdisReleaseSpinLock(&c->Lock);
        for (w = 0; w < 20 && c->DataOut && !c->FwDead; w++) {   /* let in-flight frames finish */
            NdisAcquireSpinLock(&c->Lock);
            XmtlRxProcess(c, 0xFF, 0xFF, 0);
            NdisReleaseSpinLock(&c->Lock);
            NdisMSleep(10000);
        }
        if (!c->FwDead) {
            NdisZeroMemory(&q, sizeof(q));
            q.operation = IWL_SCD_QUEUE_REMOVE;
            q.sta_mask = 1;
            *(ULONG *)((PUCHAR)&q + 8) = 0;            /* tid 0 */
            XmtlCmdSyncL(c, DATA_PATH_GROUP, SCD_QUEUE_CONFIG_CMD, &q, sizeof(q), 500);
        }
        c->DataOut = 0;
    }
    for (id = 0; id < 4 && !c->FwDead; id++) {
        if (!(c->KeyIds & (1 << id))) continue;
        NdisZeroMemory(&k, sizeof(k));
        k.action = FW_CTXT_ACTION_REMOVE; k.sta_mask = 1; k.key_id = id;
        k.key_flags = IWL_SEC_KEY_FLAG_CIPHER_CCMP | (id ? IWL_SEC_KEY_FLAG_MCAST_KEY : 0);
        XmtlCmdSyncL(c, DATA_PATH_GROUP, SEC_KEY_CMD, &k, sizeof(k), 500);
    }
    c->KeyIds = 0;
    XmtlConnectCleanup(c, 6);
}

/* PASSIVE_LEVEL connect attempt; the poll timer stays out of the RX ring
 * while ConnectBusy is set. */
static VOID NTAPI XmtlConnectWorkItem(PNDIS_WORK_ITEM Wi, PVOID Context)
{
    static struct { ULONG Index; ULONGLONG Rsc; UCHAR Key[16]; } keys[4];
    static struct { UCHAR Token, Tid; USHORT Params, Timeout, Ssn; BOOLEAN Del; } bareq[4];
    ULONG nba;
    XMTL_CTX *c = (XMTL_CTX *)Context;
    ULONG start, nkeys, i;
    BOOLEAN disc, deauth, conn;
    UNREFERENCED_PARAMETER(Wi);

    NdisAcquireSpinLock(&c->Lock);
    if (!c->Running || c->FwDead || !c->MgmtTfd) {
        c->ConnInFlight = FALSE;
        NdisReleaseSpinLock(&c->Lock);
        return;
    }
    c->ConnectBusy = TRUE;
    disc   = c->DisconnectReq;
    deauth = c->DisconnectDeauth;
    c->DisconnectReq = FALSE;
    conn = c->ConnectPending && XmtlNowMs() - c->LastConnectMs > 5000;
    if (conn) c->ConnectPending = FALSE;
    nkeys = c->KeyQCount;
    NdisMoveMemory(keys, c->KeyQ, sizeof(keys));
    c->KeyQCount = 0;
    nba = c->BaReqCount;
    NdisMoveMemory(bareq, c->BaReq, sizeof(bareq));
    c->BaReqCount = 0;
    NdisReleaseSpinLock(&c->Lock);

    if (conn && c->Assoc && !disc && XmtlSsidEq(&c->DesiredSsid, &c->ConnSsid))
        conn = FALSE;                                 /* already connected to it */
    if (disc || (conn && c->Assoc)) {
        if (!disc) c->P->P7DiscReason = 5;
        XmtlDisconnect(c, disc ? deauth : TRUE);
    }

    for (i = 0; i < nkeys && c->Assoc && !c->FwDead; i++)
        XmtlInstallKey(c, keys[i].Index, keys[i].Rsc, keys[i].Key);

    for (i = 0; i < nba && c->Assoc && !c->FwDead; i++) {
        if (bareq[i].Del) {
            ULONG s;
            for (s = 0; s < XMTL_BA_SESSIONS; s++)
                if (c->Ba[s].Active && c->Ba[s].Tid == bareq[i].Tid) {
                    XmtlBaidRemove(c, bareq[i].Tid);
                    NdisAcquireSpinLock(&c->Lock);
                    if (c->Ba[s].Stored) XmtlBaFlush(c, s);
                    c->Ba[s].Active = FALSE;
                    NdisReleaseSpinLock(&c->Lock);
                }
        } else {
            XmtlBaSetup(c, bareq[i].Token, bareq[i].Tid, bareq[i].Params, bareq[i].Timeout, bareq[i].Ssn);
        }
    }

    if (conn && !c->FwDead) {
        c->AuthRx = c->AssocRx = FALSE;
        /* let a running scan finish first (max 8 s), as in 0.8.1 */
        start = XmtlNowMs();
        for (;;) {
            BOOLEAN scanning;
            NdisAcquireSpinLock(&c->Lock);
            XmtlRxProcess(c, 0xFF, 0xFF, 0);
            scanning = c->Scanning;
            NdisReleaseSpinLock(&c->Lock);
            if (!scanning || XmtlNowMs() - start > 8000) break;
            NdisMSleep(20000);
        }
        XmtlConnect(c);
        c->LastConnectMs = XmtlNowMs();
    }

    NdisAcquireSpinLock(&c->Lock);
    c->ConnectBusy   = FALSE;
    c->ConnInFlight  = FALSE;
    if (c->FwDead) {
        c->P->P6Status = 96;
        if (c->Assoc) { c->Assoc = FALSE; c->IndicateDisconnect = TRUE; }
    }
    NdisMoveMemory(&g_ProbeSnap, c->P, sizeof(g_ProbeSnap));
    NdisReleaseSpinLock(&c->Lock);
    XmtlSaveProbe(&g_ProbeSnap);
}

/* ----------------------------------------------------------------- */
/* Phase 6: OIDs (NDIS 5.1 + 802.11 for Wireless Zero Configuration) */
/* ----------------------------------------------------------------- */

static const NDIS_OID g_SupportedOids[] = {
    OID_GEN_SUPPORTED_LIST, OID_GEN_HARDWARE_STATUS, OID_GEN_MEDIA_SUPPORTED,
    OID_GEN_MEDIA_IN_USE, OID_GEN_PHYSICAL_MEDIUM, OID_GEN_MAXIMUM_LOOKAHEAD,
    OID_GEN_MAXIMUM_FRAME_SIZE, OID_GEN_LINK_SPEED, OID_GEN_TRANSMIT_BUFFER_SPACE,
    OID_GEN_RECEIVE_BUFFER_SPACE, OID_GEN_TRANSMIT_BLOCK_SIZE, OID_GEN_RECEIVE_BLOCK_SIZE,
    OID_GEN_VENDOR_ID, OID_GEN_VENDOR_DESCRIPTION, OID_GEN_VENDOR_DRIVER_VERSION,
    OID_GEN_CURRENT_PACKET_FILTER, OID_GEN_CURRENT_LOOKAHEAD, OID_GEN_DRIVER_VERSION,
    OID_GEN_MAXIMUM_TOTAL_SIZE, OID_GEN_MAC_OPTIONS, OID_GEN_MEDIA_CONNECT_STATUS,
    OID_GEN_MAXIMUM_SEND_PACKETS, OID_GEN_XMIT_OK, OID_GEN_RCV_OK, OID_GEN_XMIT_ERROR,
    OID_GEN_RCV_ERROR, OID_GEN_RCV_NO_BUFFER,
    OID_802_3_PERMANENT_ADDRESS, OID_802_3_CURRENT_ADDRESS, OID_802_3_MULTICAST_LIST,
    OID_802_3_MAXIMUM_LIST_SIZE, OID_802_3_RCV_ERROR_ALIGNMENT,
    OID_802_3_XMIT_ONE_COLLISION, OID_802_3_XMIT_MORE_COLLISIONS,
    OID_802_11_BSSID, OID_802_11_SSID, OID_802_11_NETWORK_TYPES_SUPPORTED,
    OID_802_11_NETWORK_TYPE_IN_USE, OID_802_11_RSSI, OID_802_11_INFRASTRUCTURE_MODE,
    OID_802_11_SUPPORTED_RATES, OID_802_11_CONFIGURATION, OID_802_11_BSSID_LIST_SCAN,
    OID_802_11_BSSID_LIST, OID_802_11_AUTHENTICATION_MODE, OID_802_11_ENCRYPTION_STATUS,
    OID_802_11_ADD_WEP, OID_802_11_REMOVE_WEP, OID_802_11_ADD_KEY, OID_802_11_REMOVE_KEY,
    OID_802_11_DISASSOCIATE, OID_802_11_RELOAD_DEFAULTS, OID_802_11_POWER_MODE,
    OID_802_11_PRIVACY_FILTER, OID_802_11_ASSOCIATION_INFORMATION, OID_802_11_TEST,
    OID_802_11_CAPABILITY, OID_802_11_PMKID
};

static const UCHAR g_VendorDesc[] = "XMTL-XPyFi 6 (Intel Wi-Fi 6E AX210)";


static ULONG XmtlChanToKHz(UCHAR ch)
{
    if (ch == 14) return 2484000;
    if (ch >= 1 && ch <= 13) return (2407 + 5 * ch) * 1000;
    return (5000 + 5 * (ULONG)ch) * 1000;
}


static ULONG XmtlBssEntryLen(const XMTL_NET *n)
{
    return (FIELD_OFFSET(NDIS_WLAN_BSSID_EX, IEs) + n->IeLen + 3) & ~3u;
}

static NDIS_STATUS XmtlQueryBssList(XMTL_CTX *c, PVOID Buf, ULONG Len,
                                    PULONG Written, PULONG Needed)
{
    PNDIS_802_11_BSSID_LIST_EX list = (PNDIS_802_11_BSSID_LIST_EX)Buf;
    ULONG i, need = FIELD_OFFSET(NDIS_802_11_BSSID_LIST_EX, Bssid), count = 0;
    PUCHAR out;

    for (i = 0; i < c->P->P5Nets; i++)
        if (XMTL_NET_VISIBLE(&c->Net[i]))
            need += XmtlBssEntryLen(&c->Net[i]);
    if (need < sizeof(NDIS_802_11_BSSID_LIST_EX))
        need = sizeof(NDIS_802_11_BSSID_LIST_EX);
    if (Len < need) {
        *Needed = need;
        *Written = 0;
        return NDIS_STATUS_INVALID_LENGTH;
    }

    NdisZeroMemory(Buf, need);
    out = (PUCHAR)list->Bssid;
    for (i = 0; i < c->P->P5Nets; i++) {
        const XMTL_NET *n = &c->Net[i];
        PNDIS_WLAN_BSSID_EX b = (PNDIS_WLAN_BSSID_EX)out;
        ULONG k;
        if (!XMTL_NET_VISIBLE(n))
            continue;
        b->Length = XmtlBssEntryLen(n);
        NdisMoveMemory(b->MacAddress, n->Bssid, 6);
        b->Ssid.SsidLength = n->SsidLen;
        NdisMoveMemory(b->Ssid.Ssid, n->Ssid, n->SsidLen);
        b->Privacy = (n->Cap & 0x0010) ? 1 : 0;
        b->Rssi = n->Dbm;
        b->NetworkTypeInUse = (n->Channel > 14) ? Ndis802_11OFDM5 : Ndis802_11OFDM24;
        b->Configuration.Length = sizeof(NDIS_802_11_CONFIGURATION);
        b->Configuration.BeaconPeriod = n->BeaconInt;
        b->Configuration.DSConfig = XmtlChanToKHz(n->Channel);
        b->Configuration.FHConfig.Length = sizeof(NDIS_802_11_CONFIGURATION_FH);
        b->InfrastructureMode = (n->Cap & 0x0001) ? Ndis802_11Infrastructure : Ndis802_11IBSS;
        for (k = 0; k < n->NRates && k < sizeof(b->SupportedRates); k++)
            b->SupportedRates[k] = n->Rates[k];
        b->IELength = n->IeLen;
        NdisMoveMemory(b->IEs, n->Ies, n->IeLen);
        out += b->Length;
        count++;
    }
    list->NumberOfItems = count;
    *Written = need;
    return NDIS_STATUS_SUCCESS;
}

/* WZC probes WPA2 support through this (needs the XP WPA2 update / SP3). */
static NDIS_STATUS XmtlQueryCapability(PVOID Buf, ULONG Len, PULONG Written, PULONG Needed)
{
    static const ULONG pairs[][2] = {
        { Ndis802_11AuthModeOpen,    Ndis802_11EncryptionDisabled },
        { Ndis802_11AuthModeOpen,    Ndis802_11Encryption1Enabled },
        { Ndis802_11AuthModeShared,  Ndis802_11Encryption1Enabled },
        { Ndis802_11AuthModeWPA,     Ndis802_11Encryption2Enabled },
        { Ndis802_11AuthModeWPA,     Ndis802_11Encryption3Enabled },
        { Ndis802_11AuthModeWPAPSK,  Ndis802_11Encryption2Enabled },
        { Ndis802_11AuthModeWPAPSK,  Ndis802_11Encryption3Enabled },
        { Ndis802_11AuthModeWPA2,    Ndis802_11Encryption2Enabled },
        { Ndis802_11AuthModeWPA2,    Ndis802_11Encryption3Enabled },
        { Ndis802_11AuthModeWPA2PSK, Ndis802_11Encryption2Enabled },
        { Ndis802_11AuthModeWPA2PSK, Ndis802_11Encryption3Enabled },
    };
    ULONG n = sizeof(pairs) / sizeof(pairs[0]), i;
    ULONG need = FIELD_OFFSET(NDIS_802_11_CAPABILITY, AuthenticationEncryptionSupported) +
                 n * sizeof(NDIS_802_11_AUTHENTICATION_ENCRYPTION);
    PNDIS_802_11_CAPABILITY cap = (PNDIS_802_11_CAPABILITY)Buf;

    if (Len < need) { *Needed = need; *Written = 0; return NDIS_STATUS_INVALID_LENGTH; }
    NdisZeroMemory(Buf, need);
    cap->Length  = need;
    cap->Version = 2;
    cap->NoOfPMKIDs = 16;
    cap->NoOfAuthEncryptPairsSupported = n;
    for (i = 0; i < n; i++) {
        cap->AuthenticationEncryptionSupported[i].AuthModeSupported = (NDIS_802_11_AUTHENTICATION_MODE)pairs[i][0];
        cap->AuthenticationEncryptionSupported[i].EncryptStatusSupported = (NDIS_802_11_ENCRYPTION_STATUS)pairs[i][1];
    }
    *Written = need;
    return NDIS_STATUS_SUCCESS;
}

static BOOLEAN XmtlSsidEq(const NDIS_802_11_SSID *a, const NDIS_802_11_SSID *b)
{
    ULONG k;
    if (a->SsidLength != b->SsidLength || a->SsidLength > 32) return FALSE;
    for (k = 0; k < a->SsidLength; k++)
        if (a->Ssid[k] != b->Ssid[k]) return FALSE;
    return TRUE;
}

static UCHAR g_AiBuf[sizeof(NDIS_802_11_ASSOCIATION_INFORMATION) + 512];
static NDIS_802_11_SSID g_SsidZero;

static NDIS_STATUS NTAPI XmtlQueryInformation(NDIS_HANDLE Ctx, NDIS_OID Oid,
    PVOID Buf, ULONG Len, PULONG Written, PULONG Needed)
{
    XMTL_CTX *c = (XMTL_CTX *)Ctx;
    NDIS_STATUS st = NDIS_STATUS_SUCCESS;
    ULONG ul = 0;
    USHORT us;
    PVOID src = &ul;
    ULONG srcLen = sizeof(ul);
    UCHAR tmp[64];

    *Written = 0;
    *Needed  = 0;
    NdisAcquireSpinLock(&c->Lock);

    switch (Oid) {
    case OID_GEN_SUPPORTED_LIST:
        src = (PVOID)g_SupportedOids; srcLen = sizeof(g_SupportedOids); break;
    case OID_GEN_HARDWARE_STATUS:
        ul = c->FwDead ? NdisHardwareStatusNotReady : NdisHardwareStatusReady; break;
    case OID_GEN_MEDIA_SUPPORTED:
    case OID_GEN_MEDIA_IN_USE:
        ul = NdisMedium802_3; break;
    case OID_GEN_PHYSICAL_MEDIUM:
        ul = NdisPhysicalMediumWirelessLan; break;
    case OID_GEN_MAXIMUM_LOOKAHEAD:
    case OID_GEN_MAXIMUM_FRAME_SIZE:
        ul = XMTL_MTU; break;
    case OID_GEN_CURRENT_LOOKAHEAD:
        ul = c->Lookahead ? c->Lookahead : XMTL_MTU; break;
    case OID_GEN_MAXIMUM_TOTAL_SIZE:
    case OID_GEN_TRANSMIT_BLOCK_SIZE:
    case OID_GEN_RECEIVE_BLOCK_SIZE:
        ul = XMTL_MTU + 14; break;
    case OID_GEN_TRANSMIT_BUFFER_SPACE:
    case OID_GEN_RECEIVE_BUFFER_SPACE:
        ul = (XMTL_MTU + 14) * XMTL_RX_BUFS; break;
    case OID_GEN_LINK_SPEED:                        /* 100 bps units */
        ul = (c->Assoc && c->P->P8LinkSpeed) ? c->P->P8LinkSpeed : 540000; break;
    case OID_GEN_VENDOR_ID:
        NdisMoveMemory(tmp, c->P->Mac, 3); tmp[3] = 0;
        src = tmp; srcLen = 4; break;
    case OID_GEN_VENDOR_DESCRIPTION:
        src = (PVOID)g_VendorDesc; srcLen = sizeof(g_VendorDesc); break;
    case OID_GEN_VENDOR_DRIVER_VERSION:
        ul = 0x00000805; break;                     /* 0.8.5 */
    case OID_GEN_DRIVER_VERSION:
        us = 0x0501; src = &us; srcLen = sizeof(us); break;
    case OID_GEN_CURRENT_PACKET_FILTER:
        ul = c->PacketFilter; break;
    case OID_GEN_MAC_OPTIONS:
        ul = NDIS_MAC_OPTION_COPY_LOOKAHEAD_DATA | NDIS_MAC_OPTION_TRANSFERS_NOT_PEND |
             NDIS_MAC_OPTION_NO_LOOPBACK; break;
    case OID_GEN_MEDIA_CONNECT_STATUS:
        ul = c->MediaUp ? NdisMediaStateConnected : NdisMediaStateDisconnected; break;
    case OID_GEN_MAXIMUM_SEND_PACKETS:
        ul = 1; break;
    case OID_GEN_XMIT_OK:
        ul = c->P->P7DataTx; break;
    case OID_GEN_RCV_OK:
        ul = c->P->P7DataRx; break;
    case OID_GEN_XMIT_ERROR:
        ul = c->P->P7TxDrop; break;
    case OID_GEN_RCV_ERROR:
        ul = c->P->P7RxDecryptFail; break;
    case OID_GEN_RCV_NO_BUFFER:
    case OID_802_3_RCV_ERROR_ALIGNMENT: case OID_802_3_XMIT_ONE_COLLISION:
    case OID_802_3_XMIT_MORE_COLLISIONS:
        ul = 0; break;
    case OID_802_3_PERMANENT_ADDRESS:
    case OID_802_3_CURRENT_ADDRESS:
        src = c->P->Mac; srcLen = 6; break;
    case OID_802_3_MULTICAST_LIST:
        srcLen = 0; break;
    case OID_802_3_MAXIMUM_LIST_SIZE:
        ul = 32; break;

    /* ---- 802.11 ---- */
    case OID_802_11_BSSID:
        if (!c->Assoc) { st = NDIS_STATUS_ADAPTER_NOT_READY; break; }
        src = c->Tgt; srcLen = 6; break;
    case OID_802_11_RSSI:
        if (!c->Assoc) { st = NDIS_STATUS_ADAPTER_NOT_READY; break; }
        ul = c->P->P7Signal; break;                 /* dBm, signed */
    case OID_802_11_SSID:
        if (c->Assoc) { src = &c->ConnSsid; srcLen = sizeof(NDIS_802_11_SSID); break; }
        NdisZeroMemory(&g_SsidZero, sizeof(g_SsidZero));
        src = &g_SsidZero; srcLen = sizeof(NDIS_802_11_SSID); break;   /* length 0 = none */
    case OID_802_11_NETWORK_TYPES_SUPPORTED: {
        PNDIS_802_11_NETWORK_TYPE_LIST nl = (PNDIS_802_11_NETWORK_TYPE_LIST)tmp;
        nl->NumberOfItems = 2;
        nl->NetworkType[0] = Ndis802_11OFDM24;
        nl->NetworkType[1] = Ndis802_11OFDM5;
        src = tmp; srcLen = FIELD_OFFSET(NDIS_802_11_NETWORK_TYPE_LIST, NetworkType) + 2 * sizeof(NDIS_802_11_NETWORK_TYPE);
        break;
    }
    case OID_802_11_NETWORK_TYPE_IN_USE:
        ul = Ndis802_11OFDM24; break;
    case OID_802_11_INFRASTRUCTURE_MODE:
        ul = c->InfraMode; break;
    case OID_802_11_SUPPORTED_RATES: {
        static const UCHAR rates[8] = { 0x02, 0x04, 0x0B, 0x16, 0x0C, 0x12, 0x18, 0x24 };
        src = (PVOID)rates; srcLen = sizeof(rates); break;
    }
    case OID_802_11_CONFIGURATION: {
        PNDIS_802_11_CONFIGURATION cf = (PNDIS_802_11_CONFIGURATION)tmp;
        NdisZeroMemory(tmp, sizeof(*cf));
        cf->Length = sizeof(*cf);
        cf->BeaconPeriod = 100;
        cf->DSConfig = 2412000;
        cf->FHConfig.Length = sizeof(NDIS_802_11_CONFIGURATION_FH);
        src = tmp; srcLen = sizeof(*cf); break;
    }
    case OID_802_11_BSSID_LIST:
        st = XmtlQueryBssList(c, Buf, Len, Written, Needed);
        NdisReleaseSpinLock(&c->Lock);
        return st;
    case OID_802_11_AUTHENTICATION_MODE:
        ul = c->AuthMode; break;
    case OID_802_11_ENCRYPTION_STATUS:
        /* until the pairwise key is in, an enabled cipher reports "key absent" */
        if (c->PtkSet) { ul = c->EncStatus; break; }
        switch (c->EncStatus) {
        case Ndis802_11Encryption1Enabled: ul = Ndis802_11Encryption1KeyAbsent; break;
        case Ndis802_11Encryption2Enabled: ul = Ndis802_11Encryption2KeyAbsent; break;
        case Ndis802_11Encryption3Enabled: ul = Ndis802_11Encryption3KeyAbsent; break;
        default:                           ul = c->EncStatus; break;
        }
        break;
    case OID_802_11_POWER_MODE:
        ul = Ndis802_11PowerModeCAM; break;
    case OID_802_11_PRIVACY_FILTER:
        ul = Ndis802_11PrivFilterAcceptAll; break;
    case OID_802_11_ASSOCIATION_INFORMATION: {
        PNDIS_802_11_ASSOCIATION_INFORMATION ai = (PNDIS_802_11_ASSOCIATION_INFORMATION)g_AiBuf;
        NdisZeroMemory(g_AiBuf, sizeof(*ai));
        ai->Length = sizeof(*ai);
        srcLen = sizeof(*ai);
        if (c->Assoc) {
            ai->AvailableRequestFixedIEs = NDIS_802_11_AI_REQFI_CAPABILITIES |
                                           NDIS_802_11_AI_REQFI_LISTENINTERVAL;
            ai->RequestFixedIEs.Capabilities   = c->ReqCap;
            ai->RequestFixedIEs.ListenInterval = 10;
            ai->RequestIELength  = c->ReqIeLen;
            ai->OffsetRequestIEs = sizeof(*ai);
            NdisMoveMemory(g_AiBuf + sizeof(*ai), c->ReqIes, c->ReqIeLen);
            ai->AvailableResponseFixedIEs = NDIS_802_11_AI_RESFI_CAPABILITIES |
                                            NDIS_802_11_AI_RESFI_STATUSCODE |
                                            NDIS_802_11_AI_RESFI_ASSOCIATIONID;
            ai->ResponseFixedIEs.Capabilities  = c->RespCap;
            ai->ResponseFixedIEs.StatusCode    = 0;
            ai->ResponseFixedIEs.AssociationId = c->AidRaw;
            ai->ResponseIELength  = c->RespIeLen;
            ai->OffsetResponseIEs = sizeof(*ai) + c->ReqIeLen;
            NdisMoveMemory(g_AiBuf + sizeof(*ai) + c->ReqIeLen, c->RespIes, c->RespIeLen);
            srcLen = sizeof(*ai) + c->ReqIeLen + c->RespIeLen;
        }
        src = g_AiBuf; break;
    }
    case OID_802_11_CAPABILITY:
        st = XmtlQueryCapability(Buf, Len, Written, Needed);
        NdisReleaseSpinLock(&c->Lock);
        return st;
    case OID_802_11_PMKID: {
        PNDIS_802_11_PMKID pk = (PNDIS_802_11_PMKID)tmp;
        NdisZeroMemory(tmp, sizeof(tmp));
        pk->Length = FIELD_OFFSET(NDIS_802_11_PMKID, BSSIDInfo);
        pk->BSSIDInfoCount = 0;
        src = tmp; srcLen = pk->Length; break;
    }
    default:
        st = NDIS_STATUS_NOT_SUPPORTED;
        break;
    }

    if (st == NDIS_STATUS_SUCCESS) {
        if (Len < srcLen) {
            *Needed = srcLen;
            st = NDIS_STATUS_INVALID_LENGTH;
        } else {
            if (srcLen) NdisMoveMemory(Buf, src, srcLen);
            *Written = srcLen;
        }
    }
    NdisReleaseSpinLock(&c->Lock);
    return st;
}

static NDIS_STATUS NTAPI XmtlSetInformation(NDIS_HANDLE Ctx, NDIS_OID Oid,
    PVOID Buf, ULONG Len, PULONG Read, PULONG Needed)
{
    XMTL_CTX *c = (XMTL_CTX *)Ctx;
    NDIS_STATUS st = NDIS_STATUS_SUCCESS;
    ULONG need = 0;

    *Read = 0;
    *Needed = 0;
    NdisAcquireSpinLock(&c->Lock);

    switch (Oid) {
    case OID_GEN_CURRENT_PACKET_FILTER:
        need = 4; if (Len >= need) c->PacketFilter = *(ULONG *)Buf; break;
    case OID_GEN_CURRENT_LOOKAHEAD:
        need = 4; if (Len >= need) c->Lookahead = *(ULONG *)Buf; break;
    case OID_802_3_MULTICAST_LIST:
        if (Len % 6) st = NDIS_STATUS_INVALID_LENGTH;
        else if (Len / 6 > 32) st = NDIS_STATUS_MULTICAST_FULL;
        break;

    case OID_802_11_BSSID_LIST_SCAN:
        c->ScanRequested = TRUE;               /* the poll timer starts it */
        c->P->P6ScanRequests++;
        break;
    case OID_802_11_INFRASTRUCTURE_MODE:
        need = 4; if (Len >= need) c->InfraMode = *(ULONG *)Buf; break;
    case OID_802_11_AUTHENTICATION_MODE:
        need = 4; if (Len >= need) c->AuthMode = *(ULONG *)Buf; break;
    case OID_802_11_ENCRYPTION_STATUS:
        need = 4; if (Len >= need) c->EncStatus = *(ULONG *)Buf; break;
    case OID_802_11_SSID:
        /* connect request: remembered; associating comes in phase 7 */
        need = sizeof(NDIS_802_11_SSID);
        if (Len >= need) {
            PNDIS_802_11_SSID ns = (PNDIS_802_11_SSID)Buf;
            BOOLEAN same = (c->Assoc && XmtlSsidEq(ns, &c->ConnSsid)) ||
                           ((c->ConnInFlight || c->ConnectPending) && XmtlSsidEq(ns, &c->DesiredSsid));
            c->P->P7SsidSets++;
            if (same) { c->P->P7SsidRepeats++; break; }   /* already on it / connecting to it */
            NdisMoveMemory(&c->DesiredSsid, Buf, sizeof(NDIS_802_11_SSID));
            if (c->Assoc) {                        /* switching away: drop the current link */
                c->DisconnectReq = TRUE; c->DisconnectDeauth = TRUE; c->P->P7DiscReason = 4;
            }
            if (c->DesiredSsid.SsidLength > 0 && c->DesiredSsid.SsidLength <= 32)
                c->ConnectPending = TRUE;          /* the poll timer starts it */
        }
        break;
    case OID_802_11_DISASSOCIATE:
        c->ConnectPending = FALSE;
        if (c->Assoc) {
            c->DisconnectReq = TRUE; c->DisconnectDeauth = TRUE; c->P->P7DiscReason = 2;
        }
        break;
    case OID_802_11_ADD_KEY: {
        PNDIS_802_11_KEY k = (PNDIS_802_11_KEY)Buf;
        ULONG hdr = FIELD_OFFSET(NDIS_802_11_KEY, KeyMaterial);
        if (Len < hdr) { need = hdr; break; }
        c->P->P7KeysAdded++;
        c->P->P7LastKeyIdx = k->KeyIndex;
        if (k->KeyLength != 16 || Len < hdr + 16) {   /* CCMP only; WZC's idle key is ignored */
            c->P->P7KeyErr = 0x400 | k->KeyLength;
            c->P->P7KeysIgnored++;
            break;
        }
        if (!c->Assoc) { c->P->P7KeysIgnored++; break; }
        if (c->KeyQCount >= 4) { st = NDIS_STATUS_RESOURCES; break; }
        c->KeyQ[c->KeyQCount].Index = k->KeyIndex;
        c->KeyQ[c->KeyQCount].Rsc   = (k->KeyIndex & 0x20000000) ? k->KeyRSC : 0;
        NdisMoveMemory(c->KeyQ[c->KeyQCount].Key, k->KeyMaterial, 16);
        c->KeyQCount++;                            /* the poll timer installs it */
        break;
    }
    case OID_802_11_BSSID:
    case OID_802_11_NETWORK_TYPE_IN_USE:
    case OID_802_11_CONFIGURATION:
    case OID_802_11_ADD_WEP:
    case OID_802_11_REMOVE_WEP:
    case OID_802_11_REMOVE_KEY:
    case OID_802_11_POWER_MODE:
    case OID_802_11_PRIVACY_FILTER:
    case OID_802_11_PMKID:
    case OID_802_11_TEST:
        break;                                 /* accepted, no effect yet */
    case OID_802_11_RELOAD_DEFAULTS:
        c->AuthMode  = Ndis802_11AuthModeOpen;
        c->EncStatus = Ndis802_11EncryptionDisabled;
        break;
    default:
        st = NDIS_STATUS_NOT_SUPPORTED;
        break;
    }

    if (st == NDIS_STATUS_SUCCESS && need && Len < need) {
        *Needed = need;
        st = NDIS_STATUS_INVALID_LENGTH;
    } else if (st == NDIS_STATUS_SUCCESS) {
        *Read = Len;
    }
    NdisReleaseSpinLock(&c->Lock);
    return st;
}

/* ----------------------------------------------------------------- */
/* Miniport handlers                                                 */
/* ----------------------------------------------------------------- */

static NDIS_STATUS NTAPI XmtlInitialize(
    PNDIS_STATUS OpenErrorStatus,
    PUINT SelectedMediumIndex,
    PNDIS_MEDIUM MediumArray,
    UINT MediumArraySize,
    NDIS_HANDLE MiniportAdapterHandle,
    NDIS_HANDLE WrapperConfigurationContext)
{
    XMTL_CTX   *c = &g_Ctx;
    XMTL_PROBE *p = &g_Probe;
    UINT i;
    UCHAR resBuf[512];
    PNDIS_RESOURCE_LIST resList = (PNDIS_RESOURCE_LIST)resBuf;
    UINT resSize = sizeof(resBuf);
    NDIS_STATUS status;
    NDIS_PHYSICAL_ADDRESS barAddr;
    ULONG barLen = 0;
    BOOLEAN haveBar = FALSE;

    UNREFERENCED_PARAMETER(OpenErrorStatus);

    NdisZeroMemory(c, sizeof(*c));
    NdisZeroMemory(p, sizeof(*p));
    c->Mp = MiniportAdapterHandle;
    c->P  = p;

    for (i = 0; i < MediumArraySize; i++)
        if (MediumArray[i] == NdisMedium802_3)
            break;
    if (i == MediumArraySize) {
        p->Status = 1;
        XmtlSaveProbe(p);
        return NDIS_STATUS_UNSUPPORTED_MEDIA;
    }
    *SelectedMediumIndex = i;

    NdisReadPciSlotInformation(MiniportAdapterHandle, 0, 0x00, &p->VenDev,   4);
    NdisReadPciSlotInformation(MiniportAdapterHandle, 0, 0x08, &p->ClassRev, 4);
    NdisReadPciSlotInformation(MiniportAdapterHandle, 0, 0x2C, &p->Subsys,   4);

    /* Bus master attribute is needed for shared memory in phase 3. */
    NdisMSetAttributesEx(MiniportAdapterHandle, (NDIS_HANDLE)c, 0,
                         NDIS_ATTRIBUTE_BUS_MASTER, NdisInterfacePci);

    NdisZeroMemory(resBuf, sizeof(resBuf));
    NdisMQueryAdapterResources(&status, WrapperConfigurationContext,
                               resList, &resSize);
    if (status != NDIS_STATUS_SUCCESS) {
        p->Status = 2;
        XmtlSaveProbe(p);
        return NDIS_STATUS_ADAPTER_NOT_FOUND;
    }

    for (i = 0; i < resList->Count; i++) {
        PCM_PARTIAL_RESOURCE_DESCRIPTOR d = &resList->PartialDescriptors[i];
        if (d->Type == CmResourceTypeMemory) {
            p->MemResources++;
            if (!haveBar) {
                barAddr = d->u.Memory.Start;
                barLen  = d->u.Memory.Length;
                haveBar = TRUE;
            }
        } else if (d->Type == CmResourceTypeInterrupt) {
            p->IrqResources++;
            c->IntVector = d->u.Interrupt.Vector;
            c->IntLevel  = d->u.Interrupt.Level;
            c->IntMode   = (d->Flags & CM_RESOURCE_INTERRUPT_LATCHED) ? 1 : 0;
            c->IntShared = (d->ShareDisposition == CmResourceShareShared) ? 1 : 0;
        }
    }
    if (!haveBar) {
        p->Status = 3;
        XmtlSaveProbe(p);
        return NDIS_STATUS_ADAPTER_NOT_FOUND;
    }
    p->Bar0Low = barAddr.LowPart;
    p->Bar0High = (ULONG)barAddr.HighPart;
    p->Bar0Length = barLen;
    if (barLen < XMTL_MAP_LEN) {
        p->Status = 4;
        XmtlSaveProbe(p);
        return NDIS_STATUS_ADAPTER_NOT_FOUND;
    }

    status = NdisMMapIoSpace((PVOID *)&c->Regs, MiniportAdapterHandle,
                             barAddr, XMTL_MAP_LEN);
    if (status != NDIS_STATUS_SUCCESS || c->Regs == NULL) {
        p->Status = 5;
        XmtlSaveProbe(p);
        return NDIS_STATUS_RESOURCES;
    }

    /* interrupts masked from the very start */
    WR(CSR_INT_MASK, 0);

    /* phase 1 */
    p->HwIfConfig = RD(CSR_HW_IF_CONFIG_REG);
    p->Int        = RD(CSR_INT);
    p->GpCntrl    = RD(CSR_GP_CNTRL);
    p->HwRev      = RD(CSR_HW_REV);
    p->RfId       = RD(CSR_HW_RF_ID);
    p->Status     = (p->HwRev == 0xFFFFFFFF) ? 6 : 0;

    /* phase 2 */
    if (p->Status == 0)
        XmtlPhase2(c);
    else
        p->P2Status = 9;

    /* ---- crash guard: if the last bring-up never finished, don't retry ---- */
    if (XmtlReadUlong(L"BringUpPending", 0)) {
        p->P6Status = 90;
        p->P3Status = 99; p->P4Status = 98; p->P5Status = 98;
        goto fail_unmap;
    }
    if (p->Status != 0 || p->P2Status != 0) {
        p->P6Status = 91;
        goto fail_unmap;
    }

    /* ---- bring-up (phases 3-5), guard flushed to disk first ---- */
    p->P3Armed = 1;
    XmtlWriteUlong(L"BringUpPending", 1);
    XmtlFlush();
    XmtlStage(p, 1);
    if (!XmtlBringUp(c)) {
        XmtlWriteUlong(L"BringUpPending", 0);
        p->P6Status = 91;
        goto fail_unmap;
    }
    XmtlWriteUlong(L"BringUpPending", 0);

    /* ---- phase 7: memory for the management TX queue ---- */
    c->MgmtTfd = XmtlDmaAlloc(c, sizeof(IWL_TFH_TFD) * XMTL_MGMTQ_SIZE, &c->MgmtTfdPa);
    c->MgmtBc  = XmtlDmaAlloc(c, XMTL_BC_ENTRIES * sizeof(USHORT), &c->MgmtBcPa);
    c->TxBlk   = XmtlDmaAlloc(c, XMTL_TX_SLOTS * XMTL_TX_SLOT_SIZE, &c->TxBlkPa);
    c->DataTfd = XmtlDmaAlloc(c, sizeof(IWL_TFH_TFD) * XMTL_DATAQ_SIZE, &c->DataTfdPa);
    c->DataBc  = XmtlDmaAlloc(c, XMTL_BC_ENTRIES * sizeof(USHORT), &c->DataBcPa);
    c->DataBlk = XmtlDmaAlloc(c, XMTL_DATA_SLOTS * XMTL_TX_SLOT_SIZE, &c->DataBlkPa);
    if (!c->DataTfd || !c->DataBc || !c->DataBlk)
        c->DataTfd = NULL;                         /* data stays on the mgmt queue */
    if (c->TxBlk) {
        for (i = 0; i < XMTL_TX_SLOTS; i++) {
            c->TxBuf[i] = c->TxBlk + i * XMTL_TX_SLOT_SIZE;
            c->TxBufPa[i] = c->TxBlkPa;
            c->TxBufPa[i].LowPart += i * XMTL_TX_SLOT_SIZE;
        }
    }
    /* receive packets: one NDIS packet + buffer per indicate slot */
    {
        NDIS_STATUS ps;
        c->RxPoolsOk = FALSE;
        NdisAllocatePacketPool(&ps, &c->RxPktPool, XMTL_RXETH_SLOTS, PROTOCOL_RESERVED_SIZE_IN_PACKET);
        if (ps == NDIS_STATUS_SUCCESS) {
            NdisAllocateBufferPool(&ps, &c->RxBufPool, XMTL_RXETH_SLOTS);
            if (ps == NDIS_STATUS_SUCCESS) {
                for (i = 0; i < XMTL_RXETH_SLOTS; i++) {
                    NdisAllocatePacket(&ps, &c->RxPkt[i], c->RxPktPool);
                    if (ps != NDIS_STATUS_SUCCESS) break;
                    NdisAllocateBuffer(&ps, &c->RxNb[i], c->RxBufPool, g_RxEth[i], XMTL_RXETH_SIZE);
                    if (ps != NDIS_STATUS_SUCCESS) { NdisFreePacket(c->RxPkt[i]); c->RxPkt[i] = NULL; break; }
                    NdisChainBufferAtFront(c->RxPkt[i], c->RxNb[i]);
                }
                if (i == XMTL_RXETH_SLOTS) c->RxPoolsOk = TRUE;
            }
        }
    }
    if (!c->MgmtTfd || !c->MgmtBc || !c->TxBlk || !c->RxPoolsOk) {
        c->MgmtTfd = NULL;                         /* connect disabled, scanning still works */
        p->P7Status = c->RxPoolsOk ? 79 : 78;
    } else {
        p->P7Status = 98;                          /* ready, not tried yet */
    }

    c->QosTxAllowed = XmtlReadUlong(L"QosTx", 0) != 0;

    /* ---- phase 8b: interrupts (registry UseInterrupts = 0 keeps polling) ---- */
    p->P8IntVector = c->IntVector;
    p->P8IntLevel  = c->IntLevel;
    if (!p->IrqResources) {
        p->P8IntState = 4;                         /* no IRQ assigned */
    } else if (XmtlReadUlong(L"UseInterrupts", 1) == 0) {
        p->P8IntState = 3;
    } else {
        NDIS_STATUS is = NdisMRegisterInterrupt(&c->Intr, MiniportAdapterHandle,
                                                c->IntVector, c->IntLevel, TRUE,
                                                TRUE,
                                                c->IntMode ? NdisInterruptLatched : NdisInterruptLevelSensitive);
        if (is == NDIS_STATUS_SUCCESS) {
            c->IntRegistered = TRUE;
            WR(CSR_INT, 0xFFFFFFFF);
            WR(CSR_FH_INT_STATUS, 0xFFFFFFFF);
            c->IntEnabled = TRUE;
            WR(CSR_INT_MASK, XMTL_INT_MASK);
            p->P8IntState = 1;
        } else {
            p->P8IntState = 0x200 | (is & 0xFF);   /* polling fallback */
        }
    }

    /* ---- running: start the poll timer and the first scan ---- */
    c->BarAddr   = barAddr;
    c->InfraMode = Ndis802_11Infrastructure;
    c->AuthMode  = Ndis802_11AuthModeOpen;
    c->EncStatus = Ndis802_11EncryptionDisabled;
    c->Lookahead = XMTL_MTU;
    NdisAllocateSpinLock(&c->Lock);
    NdisMInitializeTimer(&c->Timer, MiniportAdapterHandle, XmtlTimer, c);
    c->LastScanEnd = XmtlNowMs();
    c->Running  = TRUE;
    p->P6Status = 0;
    XmtlSaveProbe(p);

    NdisAcquireSpinLock(&c->Lock);
    XmtlStartScanAsync(c);
    NdisReleaseSpinLock(&c->Lock);
    NdisMSetPeriodicTimer(&c->Timer, XMTL_POLL_MS);

    DbgPrint("XMTLAX: adapter running\n");
    return NDIS_STATUS_SUCCESS;

fail_unmap:
    WR(CSR_INT_MASK, 0);
    NdisMUnmapIoSpace(MiniportAdapterHandle, c->Regs, XMTL_MAP_LEN);
    c->Regs = NULL;
    XmtlSaveProbe(p);
    return NDIS_STATUS_ADAPTER_NOT_FOUND;
}

static VOID NTAPI XmtlHalt(NDIS_HANDLE Ctx)
{
    XMTL_CTX *c = (XMTL_CTX *)Ctx;
    BOOLEAN cancelled;
    ULONG i;

    NdisAcquireSpinLock(&c->Lock);
    c->Running = FALSE;
    NdisReleaseSpinLock(&c->Lock);

    NdisMCancelTimer(&c->Timer, &cancelled);
    NdisMSleep(100000);                       /* let any queued poll finish */
    for (i = 0; i < 1500; i++) {              /* and any save / connect (max 15 s) */
        BOOLEAN busy;
        NdisAcquireSpinLock(&c->Lock);
        busy = c->SaveInFlight || c->ConnInFlight;
        NdisReleaseSpinLock(&c->Lock);
        if (!busy) break;
        NdisMSleep(10000);
    }

    if (c->IntRegistered) {                   /* after the worker is idle, before the device stops */
        c->IntEnabled = FALSE;
        if (c->Regs) WR(CSR_INT_MASK, 0);
        NdisMDeregisterInterrupt(&c->Intr);
        c->IntRegistered = FALSE;
    }
    if (c->Regs) {
        XmtlStopDevice(c);                    /* DMA off + reset before freeing */
        XmtlDmaFreeAll(c);
        WR(CSR_INT_MASK, 0);
        NdisMUnmapIoSpace(c->Mp, c->Regs, XMTL_MAP_LEN);
        c->Regs = NULL;
    }

    for (i = 0; i < XMTL_RXETH_SLOTS; i++) {
        if (c->RxPkt[i]) { NdisFreePacket(c->RxPkt[i]); c->RxPkt[i] = NULL; }
        if (c->RxNb[i])  { NdisFreeBuffer(c->RxNb[i]);  c->RxNb[i]  = NULL; }
    }
    if (c->RxBufPool) { NdisFreeBufferPool(c->RxBufPool); c->RxBufPool = NULL; }
    if (c->RxPktPool) { NdisFreePacketPool(c->RxPktPool); c->RxPktPool = NULL; }
    c->RxPoolsOk = FALSE;

    c->P->P6Halts++;
    if (c->P->P6Status == 0)
        c->P->P6Status = 95;
    XmtlSaveProbe(c->P);
    XmtlSaveNets(c->P, c->Net);
    NdisFreeSpinLock(&c->Lock);
    DbgPrint("XMTLAX: halted\n");
}

static NDIS_STATUS NTAPI XmtlReset(PBOOLEAN AddressingReset, NDIS_HANDLE Ctx)
{
    UNREFERENCED_PARAMETER(Ctx);
    *AddressingReset = FALSE;
    return NDIS_STATUS_SUCCESS;
}

static UCHAR g_TxFlat[XMTL_MTU + 14];
static UCHAR g_TxBody[XMTL_MTU + 8];

/* Ethernet -> 802.11 data (ToDS) on the AP queue. Serialized miniport:
 * the packet is copied, so it completes right away. */
static NDIS_STATUS XmtlSendOne(XMTL_CTX *c, PNDIS_PACKET pkt)
{
    PNDIS_BUFFER nb;
    UINT total = 0, got = 0;
    UCHAR h[24];
    ULONG type, blen;
    USHORT fc, flags;
    BOOLEAN eapol;

    NdisQueryPacket(pkt, NULL, NULL, &nb, &total);
    if (total < 14 || total > sizeof(g_TxFlat))
        return NDIS_STATUS_FAILURE;

    NdisAcquireSpinLock(&c->Lock);
    if (!c->Assoc || c->FwDead || !c->MgmtTfd) {
        c->P->P7TxDrop++;
        NdisReleaseSpinLock(&c->Lock);
        return NDIS_STATUS_FAILURE;
    }
    if (c->DataQReady && c->PtkSet && c->DataOut >= XMTL_DATA_SLOTS - 1) {
        c->TxBlocked = TRUE;                           /* NDIS re-sends when we say so */
        c->P->P8TxBlocked++;
        NdisReleaseSpinLock(&c->Lock);
        return NDIS_STATUS_RESOURCES;
    }
    while (nb && got < total) {
        PVOID va = NULL; UINT l = 0;
        NdisQueryBufferSafe(nb, &va, &l, NormalPagePriority);
        if (!va) { c->P->P7TxDrop++; NdisReleaseSpinLock(&c->Lock); return NDIS_STATUS_FAILURE; }
        if (l > total - got) l = total - got;
        NdisMoveMemory(g_TxFlat + got, va, l);
        got += l;
        NdisGetNextBuffer(nb, &nb);
    }
    type = (g_TxFlat[12] << 8) | g_TxFlat[13];
    if (got != total || type < 0x0600) {
        c->P->P7TxDrop++; NdisReleaseSpinLock(&c->Lock); return NDIS_STATUS_FAILURE;
    }
    eapol = (type == 0x888E);
    if (!(c->DataQReady && c->PtkSet && !eapol) && c->TxOut >= XMTL_TX_SLOTS - 1) {
        c->P->P7TxDrop++; NdisReleaseSpinLock(&c->Lock); return NDIS_STATUS_FAILURE;
    }

    fc = 0x0108 | (c->PtkSet ? 0x4000 : 0);          /* data, ToDS, protected once keyed */
    NdisZeroMemory(h, sizeof(h));
    h[0] = (UCHAR)fc; h[1] = (UCHAR)(fc >> 8);
    NdisMoveMemory(h + 4,  c->Tgt, 6);                /* addr1 = BSSID */
    NdisMoveMemory(h + 10, c->P->Mac, 6);             /* addr2 = us */
    NdisMoveMemory(h + 16, g_TxFlat, 6);              /* addr3 = DA */
    c->TxSeq = (USHORT)((c->TxSeq + 1) & 0x0FFF);
    *(USHORT *)(h + 22) = (USHORT)(c->TxSeq << 4);

    g_TxBody[0] = 0xAA; g_TxBody[1] = 0xAA; g_TxBody[2] = 0x03;
    g_TxBody[3] = 0; g_TxBody[4] = 0; g_TxBody[5] = 0;
    g_TxBody[6] = g_TxFlat[12]; g_TxBody[7] = g_TxFlat[13];
    blen = 8 + total - 14;
    NdisMoveMemory(g_TxBody + 8, g_TxFlat + 14, total - 14);

    if (c->DataQReady && c->PtkSet && !eapol) {
        UCHAR qh[26];                                  /* QoS data, ToDS, protected, TID 0 */
        USHORT qfc = 0x4188;
        NdisMoveMemory(qh, h, 24);
        qh[0] = (UCHAR)qfc; qh[1] = (UCHAR)(qfc >> 8);
        c->DataSeq = (USHORT)((c->DataSeq + 1) & 0x0FFF);
        *(USHORT *)(qh + 22) = (USHORT)(c->DataSeq << 4);
        qh[24] = 0; qh[25] = 0;
        XmtlTxDataLocked(c, qh, 26, g_TxBody, blen, 0);
        c->P->P8DataTxQ++;
    } else {
        flags = c->PtkSet ? 0 : IWL_TX_FLAGS_ENCRYPT_DIS;
        if (!c->PtkSet || eapol) flags |= IWL_TX_FLAGS_HIGH_PRI;
        XmtlTxMgmtLocked(c, h, g_TxBody, blen, flags);
    }

    c->P->P7DataTx++;
    if (eapol) {
        if (!c->P->P7EapolTx) {
            ULONG n = 24 + blen;
            NdisMoveMemory(c->P->P7EapolTxFrame, h, 24);
            NdisMoveMemory(c->P->P7EapolTxFrame + 24, g_TxBody,
                           (n > sizeof(c->P->P7EapolTxFrame) ? sizeof(c->P->P7EapolTxFrame) : n) - 24);
        }
        c->P->P7EapolTx++;
    }
    NdisReleaseSpinLock(&c->Lock);
    return NDIS_STATUS_SUCCESS;
}

static VOID NTAPI XmtlSendPackets(NDIS_HANDLE Ctx, PPNDIS_PACKET Packets, UINT Count)
{
    XMTL_CTX *c = (XMTL_CTX *)Ctx;
    UINT i;
    for (i = 0; i < Count; i++)
        NDIS_SET_PACKET_STATUS(Packets[i], XmtlSendOne(c, Packets[i]));
}

static BOOLEAN NTAPI XmtlCheckForHang(NDIS_HANDLE Ctx) { UNREFERENCED_PARAMETER(Ctx); return FALSE; }
static VOID NTAPI XmtlShutdown(PVOID Ctx)
{
    XMTL_CTX *c = (XMTL_CTX *)Ctx;
    if (c && c->Regs && c->Running) {
        c->Running = FALSE;
        XmtlStopDeviceAtomic(c);
    }
}
static VOID NTAPI XmtlCancelSendPackets(NDIS_HANDLE Ctx, PVOID Id) { UNREFERENCED_PARAMETER(Ctx); UNREFERENCED_PARAMETER(Id); }
static VOID NTAPI XmtlPnPEvent(NDIS_HANDLE Ctx, NDIS_DEVICE_PNP_EVENT Ev, PVOID Info, ULONG Len)
{
    UNREFERENCED_PARAMETER(Ctx); UNREFERENCED_PARAMETER(Ev);
    UNREFERENCED_PARAMETER(Info); UNREFERENCED_PARAMETER(Len);
}
static VOID NTAPI XmtlUnload(PDRIVER_OBJECT DriverObject)
{
    UNREFERENCED_PARAMETER(DriverObject);
    DbgPrint("XMTLAX: unload\n");
}

/* ----------------------------------------------------------------- */
/* Entry                                                             */
/* ----------------------------------------------------------------- */

NTSTATUS NTAPI DriverEntry(PDRIVER_OBJECT DriverObject, PUNICODE_STRING RegistryPath)
{
    NDIS_MINIPORT_CHARACTERISTICS mc;
    NDIS_STATUS status;

    DbgPrint("XMTLAX: XMTL-XPyFi 6 - phase %u probe build (AX210)\n", XMTL_PHASE);

    NdisMInitializeWrapper(&g_WrapperHandle, DriverObject, RegistryPath, NULL);
    if (g_WrapperHandle == NULL)
        return STATUS_UNSUCCESSFUL;

    NdisZeroMemory(&mc, sizeof(mc));
    mc.MajorNdisVersion          = 5;
    mc.MinorNdisVersion          = 1;
    mc.InitializeHandler         = XmtlInitialize;
    mc.HaltHandler               = XmtlHalt;
    mc.QueryInformationHandler   = XmtlQueryInformation;
    mc.SetInformationHandler     = XmtlSetInformation;
    mc.ResetHandler              = XmtlReset;
    mc.SendPacketsHandler        = XmtlSendPackets;
    mc.ISRHandler                = XmtlIsr;
    mc.HandleInterruptHandler    = XmtlHandleInterrupt;
    mc.CheckForHangHandler       = XmtlCheckForHang;
    mc.AdapterShutdownHandler    = XmtlShutdown;
    mc.CancelSendPacketsHandler  = XmtlCancelSendPackets;
    mc.PnPEventNotifyHandler     = XmtlPnPEvent;

    status = NdisMRegisterMiniport(g_WrapperHandle, &mc, sizeof(mc));
    if (status != NDIS_STATUS_SUCCESS) {
        DbgPrint("XMTLAX: NdisMRegisterMiniport failed %08X\n", status);
        NdisTerminateWrapper(g_WrapperHandle, NULL);
        return status;
    }

    NdisMRegisterUnloadHandler(g_WrapperHandle, XmtlUnload);
    return STATUS_SUCCESS;
}
