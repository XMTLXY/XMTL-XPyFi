/*
 * XMTL-XPyFi 6 - AX210 hardware definitions
 *
 * Register offsets, bit values and DMA structure layouts below are taken
 * from the Linux iwlwifi driver (v6.8), which is dual-licensed
 * GPL-2.0 OR BSD-3-Clause. They are used here under the BSD-3-Clause terms;
 * see THIRD_PARTY.md for the full notice.
 *
 *   Copyright(c) 2005-2014, 2018-2023 Intel Corporation
 *   Copyright(c) 2013-2015 Intel Mobile Communications GmbH
 *   Copyright(c) 2016-2017 Intel Deutschland GmbH
 */
#ifndef XMTL_IWL_AX210_H
#define XMTL_IWL_AX210_H

/* ---------- CSR (BAR0) ---------- */
#define CSR_HW_IF_CONFIG_REG        0x000
#define CSR_INT_COALESCING          0x004
#define CSR_INT                     0x008
#define CSR_INT_MASK                0x00C
#define CSR_FH_INT_STATUS           0x010
#define CSR_RESET                   0x020
#define CSR_GP_CNTRL                0x024
#define CSR_HW_REV                  0x028
#define CSR_GIO_REG                 0x03C
#define CSR_UCODE_DRV_GP1           0x054
#define CSR_UCODE_DRV_GP1_CLR       0x05C
#define CSR_MBOX_SET_REG            0x088
#define CSR_HW_RF_ID                0x09C
#define CSR_MAC_SHADOW_REG_CTRL     0x0A8
#define CSR_LTR_LAST_MSG            0x0DC
#define CSR_GIO_CHICKEN_BITS        0x100
#define CSR_DBG_HPET_MEM_REG        0x240
#define CSR_DBG_LINK_PWR_MGMT_REG   0x250
#define CSR_MAC_ADDR0_OTP           0x380
#define CSR_MAC_ADDR1_OTP           0x384
#define CSR_MAC_ADDR0_STRAP         0x388
#define CSR_MAC_ADDR1_STRAP         0x38C

/* gen3 context info boot */
#define CSR_CTXT_INFO_BOOT_CTRL     0x000
#define CSR_CTXT_INFO_ADDR          0x118
#define CSR_IML_DATA_ADDR           0x120
#define CSR_IML_SIZE_ADDR           0x128
#define CSR_IML_RESP_ADDR           0x12C
#define CSR_AUTO_FUNC_BOOT_ENA      0x00000002

/* MSI-X cause registers (status latches even without MSI-X) */
#define CSR_MSIX_FH_INT_CAUSES_AD   0x2800
#define CSR_MSIX_HW_INT_CAUSES_AD   0x2808
#define MSIX_HW_INT_CAUSES_REG_ALIVE   0x00000001
#define MSIX_HW_INT_CAUSES_REG_IML     0x00000002
#define MSIX_HW_INT_CAUSES_REG_SW_ERR  0x02000000
#define MSIX_HW_INT_CAUSES_REG_HW_ERR  0x20000000

/* HBUS target (peripheral access) */
#define HBUS_TARG_PRPH_WADDR        0x444
#define HBUS_TARG_PRPH_RADDR        0x448
#define HBUS_TARG_PRPH_WDAT         0x44C
#define HBUS_TARG_PRPH_RDAT         0x450

/* RX free BD write index (multi-queue RFH) */
#define RFH_Q0_FRBDCB_WIDX_TRG      0x1C80

/* bits */
#define CSR_HW_IF_CONFIG_REG_BIT_HAP_WAKE_L1A  0x00080000
#define CSR_HW_IF_CONFIG_REG_BIT_NIC_READY     0x00400000
#define CSR_HW_IF_CONFIG_REG_PREPARE           0x08000000
#define CSR_MBOX_SET_REG_OS_ALIVE              0x00000020
#define CSR_RESET_REG_FLAG_SW_RESET            0x00000080
#define CSR_RESET_REG_FLAG_MASTER_DISABLED     0x00000100
#define CSR_RESET_REG_FLAG_STOP_MASTER         0x00000200
#define CSR_RESET_LINK_PWR_MGMT_DISABLED       0x80000000
#define CSR_GP_CNTRL_REG_FLAG_MAC_CLOCK_READY  0x00000001
#define CSR_GP_CNTRL_REG_FLAG_INIT_DONE        0x00000004
#define CSR_GP_CNTRL_REG_FLAG_MAC_ACCESS_REQ   0x00000008
#define CSR_GP_CNTRL_REG_FLAG_GOING_TO_SLEEP   0x00000010
#define CSR_GP_CNTRL_REG_FLAG_HW_RF_KILL_SW    0x08000000
#define CSR_GIO_REG_VAL_L0S_DISABLED           0x00000002
#define CSR_GIO_CHICKEN_BITS_REG_BIT_L1A_NO_L0S_RX 0x00800000
#define CSR_DBG_HPET_MEM_REG_VAL               0xFFFF0000
#define CSR_UCODE_SW_BIT_RFKILL                0x00000002
#define CSR_UCODE_DRV_GP1_BIT_CMD_BLOCKED      0x00000004
#define IWL_HOST_INT_TIMEOUT_DEF               0x40

#define CSR_INT_BIT_FH_RX     0x80000000
#define CSR_INT_BIT_HW_ERR    0x20000000
#define CSR_INT_BIT_SW_ERR    0x02000000
#define CSR_INT_BIT_SW_RX        (1u << 3)
#define CSR_INT_BIT_FH_TX        (1u << 27)
#define CSR_INT_BIT_RX_PERIODIC  (1u << 28)
#define CSR_INT_BIT_ALIVE     0x00000001

/* ---------- peripheral (UMAC) registers ---------- */
#define IWL_AX210_UMAC_PRPH_OFFSET  0x300000
#define UREG_CPU_INIT_RUN           0xA05C44
#define UMAG_SB_CPU_1_STATUS        0xA038C0
#define UMAG_SB_CPU_2_STATUS        0xA038C4
#define RFH_RXF_DMA_CFG_GEN3        0xA07880
#define RFH_GEN_STATUS_GEN3         0xA07824
#define RXF_DMA_IDLE                0x80000000
#define UREG_DOORBELL_TO_ISR6       0xA05C04
#define UREG_DOORBELL_TO_ISR6_PNVM  0x00100000
#define SB_MODIFY_CFG_FLAG          0xA03088

/* TX command ring write pointer */
#define HBUS_TARG_WRPTR             0x460

/* RX frame */
#define FH_RSCSR_FRAME_SIZE_MSK     0x00003FFF
#define FH_RSCSR_FRAME_INVALID      0x55550000
#define SEQ_RX_FRAME                0x8000
#define QUEUE_TO_SEQ(q)             (((q) & 0x1F) << 8)
#define INDEX_TO_SEQ(i)             ((i) & 0xFF)
#define IWL_FIRST_TB_SIZE           20

/* command groups / ids */
#define LEGACY_GROUP                0x0
#define SYSTEM_GROUP                0x2
#define REGULATORY_AND_NVM_GROUP    0xC
#define INIT_COMPLETE_NOTIF         0x04
#define INIT_EXTENDED_CFG_CMD       0x03   /* SYSTEM_GROUP */
#define NVM_ACCESS_COMPLETE         0x00   /* REGULATORY_AND_NVM_GROUP */
#define NVM_GET_INFO                0x02   /* REGULATORY_AND_NVM_GROUP */
#define PNVM_INIT_COMPLETE_NTFY     0xFE   /* REGULATORY_AND_NVM_GROUP */
#define IWL_INIT_NVM_BIT            0x00000002   /* BIT(IWL_INIT_NVM) */
#define LONG_GROUP                  0x1
#define MAC_CONF_GROUP              0x3
#define TX_ANT_CONFIGURATION_CMD    0x98   /* LEGACY_GROUP */
#define MCC_UPDATE_CMD              0xC8   /* LEGACY_GROUP */
#define MCC_SOURCE_GET_CURRENT      0x10
#define MAC_CONFIG_CMD              0x08   /* MAC_CONF_GROUP */
#define LINK_CONFIG_CMD             0x09   /* MAC_CONF_GROUP */
#define SCAN_CFG_CMD                0x0C   /* LONG_GROUP */
#define SCAN_REQ_UMAC               0x0D   /* LONG_GROUP */
#define SCAN_COMPLETE_UMAC          0x0F   /* LEGACY/LONG */
#define SCAN_ITERATION_COMPLETE_UMAC 0xB5
#define REPLY_RX_MPDU_CMD           0xC1

#define FW_CTXT_ACTION_ADD          1
#define FW_CTXT_ACTION_MODIFY       2
#define FW_CTXT_ACTION_REMOVE       3
#define DATA_PATH_GROUP             0x5
#define PHY_CONTEXT_CMD             0x08   /* LEGACY/LONG, v4 */
#define TX_CMD                      0x1C   /* LEGACY/LONG, v10; notif v7 */
#define RLC_CONFIG_CMD              0x08   /* DATA_PATH_GROUP, v2 */
#define SCD_QUEUE_CONFIG_CMD        0x17   /* DATA_PATH_GROUP, v3 */
#define SESSION_PROTECTION_CMD      0x05   /* MAC_CONF_GROUP, v2 */
#define SESSION_PROTECTION_NOTIF    0xFB   /* MAC_CONF_GROUP */
#define STA_CONFIG_CMD              0x0A   /* MAC_CONF_GROUP */
#define STA_REMOVE_CMD              0x0C   /* MAC_CONF_GROUP */
#define IWL_SCD_QUEUE_ADD           0
#define IWL_SCD_QUEUE_REMOVE        1
#define IWL_MGMT_TID                15
#define STATION_TYPE_PEER           0
#define SESSION_PROTECT_CONF_ASSOC  0
#define LINK_CONTEXT_MODIFY_ACTIVE      0x01
#define LINK_CONTEXT_MODIFY_RATES_INFO  0x02
#define PHY_VHT_CHANNEL_MODE20      0
#define PHY_VHT_CTRL_POS_1_BELOW    0
#define IWL_TX_FLAGS_ENCRYPT_DIS    0x0002
#define IWL_TX_FLAGS_HIGH_PRI       0x0004
#define TX_CMD_OFFLD_MH_SIZE        8
#define TX_STATUS_MSK               0x00FF
#define TX_STATUS_SUCCESS           0x01
#define FW_CTXT_INVALID             0xFFFFFFFF
#define FW_MAC_TYPE_BSS_STA         5
#define MAC_CFG_FILTER_ACCEPT_GRP   0x04
#define MAC_CFG_FILTER_ACCEPT_BEACON 0x08

#define IWL_UMAC_SCAN_GEN_FLAGS_V2_PASS_ALL           0x0002
#define IWL_UMAC_SCAN_GEN_FLAGS_V2_NTFY_ITER_COMPLETE 0x0004
#define IWL_UMAC_SCAN_GEN_FLAGS_V2_ADAPTIVE_DWELL     0x0080
#define IWL_UMAC_SCAN_GEN_FLAGS_V2_FORCE_PASSIVE      0x0800
#define IWL_SCAN_CHANNEL_FLAG_ENABLE_CHAN_ORDER       0x20
#define IWL_CHAN_CFG_FLAGS_BAND_POS 30
#define PHY_BAND_5                  0
#define PHY_BAND_24                 1
#define IWL_SCAN_PRIORITY_EXT_6     6
#define IWL_SCAN_DWELL_ACTIVE       10
#define IWL_SCAN_DWELL_PASSIVE      110
#define IWL_SCAN_ADWELL_DEFAULT_N_APS_SOCIAL 10
#define IWL_SCAN_ADWELL_DEFAULT_LB_N_APS     2
#define IWL_SCAN_ADWELL_DEFAULT_HB_N_APS     8
#define IWL_SCAN_ADWELL_MAX_BUDGET_FULL_SCAN 300
#define IWL_SCAN_ADWELL_N_APS_GO_FRIENDLY    10
#define IWL_SCAN_ADWELL_N_APS_SOCIAL_CHS     2
#define SCAN_MAX_NUM_CHANS_V3       67
#define NVM_CHANNEL_VALID           0x0001

#define IWL_RX_MPDU_MFLG2_PAD       0x20
#define IWL_RX_MPDU_STATUS_CRC_OK   0x01
#define IWL_RX_MPDU_STATUS_OVERRUN_OK 0x02

/* firmware / PNVM TLVs */
#define IWL_UCODE_TLV_MEM_DESC      7
#define IWL_UCODE_TLV_ENABLED_CAPABILITIES 30
#define IWL_UCODE_TLV_HW_TYPE       58
#define IWL_UCODE_TLV_PNVM_VERSION  62
#define IWL_UCODE_TLV_PNVM_SKU      64
#define IWL_UCODE_TLV_CAPA_FRAGMENTED_PNVM_IMG 32
#define IPC_DRAM_MAP_ENTRY_NUM_MAX  64
#define CSR_HW_REV_TYPE(v)          (((v) & 0x000FFF0) >> 4)
#define CSR_HW_RFID_TYPE(v)         (((v) & 0x0FFF000) >> 12)

/* ---------- firmware file (TLV) ---------- */
#define IWL_TLV_UCODE_MAGIC         0x0A4C5749
#define IWL_UCODE_TLV_SEC_RT        19
#define IWL_UCODE_TLV_IML           52
#define CPU1_CPU2_SEPARATOR_SECTION 0xFFFFCCCC
#define PAGING_SEPARATOR_SECTION    0xAAAABBBB
#define IWL_TLV_HEADER_SIZE         88   /* zero, magic, name[64], ver, build, ignore */

#define IWL_MAX_DRAM_ENTRY          64

/* ---------- gen3 context info structures ---------- */
#define IWL_PRPH_SCRATCH_RB_SIZE_4K     0x00010000
#define IWL_PRPH_SCRATCH_MTR_MODE       0x00020000
#define IWL_PRPH_SCRATCH_MTR_FORMAT     0x000C0000
#define IWL_PRPH_MTR_FORMAT_256B        0x000C0000

#pragma pack(push, 1)

typedef struct _IWL_PRPH_SCRATCH {
    /* ctrl_cfg */
    USHORT  ver_mac_id;
    USHORT  ver_version;
    USHORT  ver_size;
    USHORT  ver_reserved;
    ULONG   control_flags;
    ULONG   control_reserved;
    ULONGLONG pnvm_base_addr;
    ULONG   pnvm_size;
    ULONG   pnvm_reserved;
    ULONGLONG hwm_base_addr;
    ULONG   hwm_size;
    ULONG   hwm_debug_token_config;
    ULONGLONG free_rbd_addr;
    ULONG   rbd_reserved;
    ULONGLONG reduce_power_base_addr;
    ULONG   reduce_power_size;
    ULONG   reduce_power_reserved;
    ULONG   step_mbx_addr_0;
    ULONG   step_mbx_addr_1;
    /* rest */
    ULONG   fseq_override;
    ULONG   step_analog_params;
    ULONG   reserved[8];
    /* dram */
    ULONGLONG umac_img[IWL_MAX_DRAM_ENTRY];
    ULONGLONG lmac_img[IWL_MAX_DRAM_ENTRY];
    ULONGLONG virtual_img[IWL_MAX_DRAM_ENTRY];
} IWL_PRPH_SCRATCH;

typedef struct _IWL_PRPH_INFO {
    ULONG boot_stage_mirror;
    ULONG ipc_status_mirror;
    ULONG sleep_notif;
    ULONG reserved;
} IWL_PRPH_INFO;

typedef struct _IWL_CONTEXT_INFO_GEN3 {
    USHORT    version;
    USHORT    size;
    ULONG     config;
    ULONGLONG prph_info_base_addr;
    ULONGLONG cr_head_idx_arr_base_addr;
    ULONGLONG tr_tail_idx_arr_base_addr;
    ULONGLONG cr_tail_idx_arr_base_addr;
    ULONGLONG tr_head_idx_arr_base_addr;
    USHORT    cr_idx_arr_size;
    USHORT    tr_idx_arr_size;
    ULONGLONG mtr_base_addr;
    ULONGLONG mcr_base_addr;
    USHORT    mtr_size;
    USHORT    mcr_size;
    USHORT    mtr_doorbell_vec;
    USHORT    mcr_doorbell_vec;
    USHORT    mtr_msi_vec;
    USHORT    mcr_msi_vec;
    UCHAR     mtr_opt_header_size;
    UCHAR     mtr_opt_footer_size;
    UCHAR     mcr_opt_header_size;
    UCHAR     mcr_opt_footer_size;
    USHORT    msg_rings_ctrl_flags;
    USHORT    prph_info_msi_vec;
    ULONGLONG prph_scratch_base_addr;
    ULONG     prph_scratch_size;
    ULONG     reserved;
} IWL_CONTEXT_INFO_GEN3;

/* RX free (transfer) descriptor, AX210 */
typedef struct _IWL_RX_TRANSFER_DESC {
    USHORT    rbid;
    USHORT    reserved[3];
    ULONGLONG addr;
} IWL_RX_TRANSFER_DESC;

/* RX used (completion) descriptor, AX210 */
typedef struct _IWL_RX_COMPLETION_DESC {
    ULONG  reserved1;
    USHORT rbid;
    UCHAR  flags;
    UCHAR  reserved2[25];
} IWL_RX_COMPLETION_DESC;

/* TX TFD, 256-byte format */
typedef struct _IWL_TFH_TB {
    USHORT    tb_len;
    ULONGLONG addr;
} IWL_TFH_TB;

typedef struct _IWL_TFH_TFD {
    USHORT     num_tbs;
    IWL_TFH_TB tbs[25];
    ULONG      pad;
} IWL_TFH_TFD;

/* RX packet header */
typedef struct _IWL_RX_PACKET_HDR {
    ULONG  len_n_flags;
    UCHAR  cmd;
    UCHAR  group_id;
    USHORT sequence;
} IWL_RX_PACKET_HDR;

/* ALIVE notification (v5/v6 share the start) */
typedef struct _IWL_LMAC_ALIVE {
    ULONG ucode_major;
    ULONG ucode_minor;
    UCHAR ver_subtype, ver_type, mac, opt;
    ULONG timestamp;
    ULONG dbg[8];
} IWL_LMAC_ALIVE;

typedef struct _IWL_ALIVE_NTF {
    USHORT status;
    USHORT flags;
    IWL_LMAC_ALIVE lmac[2];
    ULONG umac_major;
    ULONG umac_minor;
    ULONG umac_error_info_addr;
    ULONG umac_dbg_print_buff_addr;
} IWL_ALIVE_NTF;

#pragma pack(pop)

#pragma pack(push, 1)
typedef struct _IWL_CMD_HEADER_WIDE {
    UCHAR  cmd;
    UCHAR  group_id;
    USHORT sequence;
    USHORT length;
    UCHAR  reserved;
    UCHAR  version;
} IWL_CMD_HEADER_WIDE;

/* NVM_GET_INFO response v4 (v3 = 51 x u16 channels) */
typedef struct _IWL_NVM_GET_INFO_RSP {
    ULONG  gen_flags;
    USHORT nvm_version;
    UCHAR  board_type;
    UCHAR  n_hw_addrs;
    ULONG  mac_sku_flags;
    ULONG  tx_chains;
    ULONG  rx_chains;
    ULONG  lar_enabled;
    ULONG  n_channels;
    ULONG  channel_profile[110];
} IWL_NVM_GET_INFO_RSP;

/* MLD MAC config (MAC_CONTEXT_CONFIG_CMD_API_S_VER_2) */
typedef struct _IWL_MAC_CONFIG_CMD {
    ULONG  id_and_color;
    ULONG  action;
    ULONG  mac_type;
    UCHAR  local_mld_addr[6];
    USHORT reserved_for_local_mld_addr;
    ULONG  filter_flags;
    USHORT he_support;
    USHORT he_ap_support;
    ULONG  eht_support;
    ULONG  nic_not_ack_enabled;
    /* client data */
    UCHAR  is_assoc;
    UCHAR  esr_transition_timeout;
    USHORT medium_sync_delay;
    USHORT assoc_id;
    USHORT reserved1;
    USHORT data_policy;
    USHORT reserved2;
    ULONG  ctwin;
} IWL_MAC_CONFIG_CMD;

typedef struct _IWL_AC_QOS { USHORT cw_min, cw_max; UCHAR aifsn, fifos_mask; USHORT edca_txop; } IWL_AC_QOS;
typedef struct _IWL_HE_BACKOFF { USHORT cwmin, cwmax, aifsn, mu_time; } IWL_HE_BACKOFF;

/* LINK_CONTEXT_CONFIG_CMD_API_S_VER_1 */
typedef struct _IWL_LINK_CONFIG_CMD {
    ULONG  action;
    ULONG  link_id;
    ULONG  mac_id;
    ULONG  phy_id;
    UCHAR  local_link_addr[6];
    USHORT reserved_for_local_link_addr;
    ULONG  modify_mask;
    ULONG  active;
    ULONG  listen_lmac;
    ULONG  cck_rates;
    ULONG  ofdm_rates;
    ULONG  cck_short_preamble;
    ULONG  short_slot;
    ULONG  protection_flags;
    ULONG  qos_flags;
    IWL_AC_QOS ac[5];
    UCHAR  htc_trig_based_pkt_ext;
    UCHAR  rand_alloc_ecwmin;
    UCHAR  rand_alloc_ecwmax;
    UCHAR  ndp_fdbk_buff_th_exp;
    IWL_HE_BACKOFF trig_based_txf[4];
    ULONG  bi;
    ULONG  dtim_interval;
    USHORT puncture_mask;
    USHORT frame_time_rts_th;
    ULONG  flags;
    ULONG  flags_mask;
    UCHAR  ref_bssid_addr[6];
    USHORT reserved_for_ref_bssid_addr;
    UCHAR  bssid_index;
    UCHAR  bss_color;
    UCHAR  spec_link_id;
    UCHAR  reserved;
    UCHAR  ibss_bssid_addr[6];
    USHORT reserved_for_ibss_bssid_addr;
    ULONG  reserved1[8];
} IWL_LINK_CONFIG_CMD;

/* LAR_UPDATE_MCC_CMD_API_S_VER_2 */
typedef struct _IWL_MCC_UPDATE_CMD {
    USHORT mcc;
    UCHAR  source_id;
    UCHAR  reserved;
    ULONG  key;
    UCHAR  reserved2[20];
} IWL_MCC_UPDATE_CMD;

/* LAR_UPDATE_MCC_CMD_RESP_S_VER_8 (header part) */
typedef struct _IWL_MCC_UPDATE_RESP {
    ULONG  status;
    USHORT mcc;
    UCHAR  padding[2];
    ULONG  cap;
    USHORT time;
    USHORT geo_info;
    UCHAR  source_id;
    UCHAR  reserved[3];
    ULONG  n_channels;
} IWL_MCC_UPDATE_RESP;

/* SCAN_CONFIG_DB_CMD_API_S_5 */
typedef struct _IWL_SCAN_CONFIG {
    UCHAR enable_cam_mode;
    UCHAR enable_promiscouos_mode;
    UCHAR bcast_sta_id;
    UCHAR reserved;
    ULONG tx_chains;
    ULONG rx_chains;
} IWL_SCAN_CONFIG;

typedef struct _IWL_SCAN_CHANNEL_CFG {
    ULONG flags;
    UCHAR channel_num;
    UCHAR psd_20;
    UCHAR iter_count;
    UCHAR iter_interval;
} IWL_SCAN_CHANNEL_CFG;

typedef struct _IWL_SCAN_PROBE_SEGMENT { USHORT offset, len; } IWL_SCAN_PROBE_SEGMENT;
typedef struct _IWL_SSID_IE { UCHAR id, len, ssid[32]; } IWL_SSID_IE;

/* SCAN_REQUEST_CMD_UMAC_API_S_VER_17 */
typedef struct _IWL_SCAN_REQ_UMAC_V17 {
    ULONG uid;
    ULONG ooc_priority;
    /* general params v11 */
    USHORT gp_flags;
    UCHAR  gp_reserved;
    UCHAR  scan_start_mac_or_link_id;
    UCHAR  active_dwell[2];
    UCHAR  adwell_default_2g;
    UCHAR  adwell_default_5g;
    UCHAR  adwell_default_social_chn;
    UCHAR  flags2;
    USHORT adwell_max_budget;
    ULONG  max_out_of_time[2];
    ULONG  suspend_time[2];
    ULONG  scan_priority;
    UCHAR  passive_dwell[2];
    UCHAR  num_of_fragments[2];
    /* channel params v7 */
    UCHAR  ch_flags;
    UCHAR  ch_count;
    UCHAR  n_aps_override[2];
    IWL_SCAN_CHANNEL_CFG channel_config[SCAN_MAX_NUM_CHANS_V3];
    /* periodic params v1 */
    struct { USHORT interval; UCHAR iter_count; UCHAR reserved; } schedule[2];
    USHORT delay;
    USHORT per_reserved;
    /* probe params v4 */
    IWL_SCAN_PROBE_SEGMENT mac_header;
    IWL_SCAN_PROBE_SEGMENT band_data[3];
    IWL_SCAN_PROBE_SEGMENT common_data;
    UCHAR  preq_buf[512];
    UCHAR  short_ssid_num;
    UCHAR  bssid_num;
    USHORT pb_reserved;
    IWL_SSID_IE direct_scan[20];
    ULONG  short_ssid[8];
    UCHAR  bssid_array[16][6];
} IWL_SCAN_REQ_UMAC_V17;

typedef struct _IWL_UMAC_SCAN_COMPLETE {
    ULONG uid;
    UCHAR last_schedule;
    UCHAR last_iter;
    UCHAR status;
    UCHAR ebs_status;
    ULONG time_from_last_iter;
    ULONG reserved;
} IWL_UMAC_SCAN_COMPLETE;

/* RX_MPDU_RES_START_API_S_VER_3 (AX210) */
typedef struct _IWL_RX_MPDU_DESC {
    USHORT mpdu_len;
    UCHAR  mac_flags1;
    UCHAR  mac_flags2;
    UCHAR  amsdu_info;
    USHORT phy_info;
    UCHAR  mac_phy_idx;
    ULONG  dw4;
    ULONG  status;
    ULONG  reorder_data;
    /* v3 */
    ULONG  phy_data3;
    ULONG  phy_data2;
    ULONG  partial_hash;
    USHORT raw_xsum;
    USHORT reserved_xsum;
    ULONG  rate_n_flags;
    UCHAR  energy_a;
    UCHAR  energy_b;
    UCHAR  channel;
    UCHAR  mac_context;
    ULONG  gp2_on_air_rise;
    ULONGLONG tsf_on_air_rise;
    ULONG  phy_data5;
    ULONG  reserved[1];
} IWL_RX_MPDU_DESC;
#pragma pack(pop)

#pragma pack(push, 1)
/* PHY_CONTEXT_CMD_API_VER_4 */
typedef struct _IWL_PHY_CONTEXT_CMD {
    ULONG id_and_color;
    ULONG action;
    ULONG channel;          /* iwl_fw_channel_info v2 */
    UCHAR band;
    UCHAR width;
    UCHAR ctrl_pos;
    UCHAR ci_reserved;
    ULONG lmac_id;
    ULONG rxchain_info;     /* reserved in v4 */
    ULONG dsp_cfg_flags;
    ULONG reserved;
} IWL_PHY_CONTEXT_CMD;

/* RLC_CONFIG_CMD_API_S_VER_2 */
typedef struct _IWL_RLC_CONFIG_CMD {
    ULONG phy_id;
    ULONG rx_chain_info;
    ULONG rlc_reserved;
    ULONG chain_a_sad_mode;
    ULONG chain_b_sad_mode;
    ULONG sad_mac_id;
    ULONG sad_reserved;
    UCHAR flags;
    UCHAR reserved[3];
} IWL_RLC_CONFIG_CMD;

/* STA_CMD_API_S_VER_1 */
typedef struct _IWL_STA_CFG_CMD {
    ULONG  sta_id;
    ULONG  link_id;
    UCHAR  peer_mld_address[6];
    USHORT reserved_for_peer_mld_address;
    UCHAR  peer_link_address[6];
    USHORT reserved_for_peer_link_address;
    ULONG  station_type;
    ULONG  assoc_id;
    ULONG  beamform_flags;
    ULONG  mfp;
    ULONG  mimo;
    ULONG  mimo_protection;
    ULONG  ack_enabled;
    ULONG  trig_rnd_alloc;
    ULONG  tx_ampdu_spacing;
    ULONG  tx_ampdu_max_size;
    ULONG  sp_length;
    ULONG  uapsd_acs;
    UCHAR  pkt_ext[2][5][2];
    ULONG  htc_flags;
} IWL_STA_CFG_CMD;

/* TX_QUEUE_CFG_CMD_API_S_VER_3 (add / remove) */
typedef struct _IWL_SCD_QUEUE_CFG_CMD {
    ULONG     operation;
    ULONG     sta_mask;
    UCHAR     tid;
    UCHAR     reserved[3];
    ULONG     flags;
    ULONG     cb_size;
    ULONGLONG bc_dram_addr;
    ULONGLONG tfdq_dram_addr;
} IWL_SCD_QUEUE_CFG_CMD;

typedef struct _IWL_TX_QUEUE_CFG_RSP {
    USHORT queue_number;
    USHORT flags;
    USHORT write_pointer;
    USHORT reserved;
} IWL_TX_QUEUE_CFG_RSP;

typedef struct _IWL_SESSION_PROT_CMD {
    ULONG id_and_color;
    ULONG action;
    ULONG conf_id;
    ULONG duration_tu;
    ULONG repetition_count;
    ULONG interval;
} IWL_SESSION_PROT_CMD;

/* TX_CMD_API_S_VER_8 (gen3) */
typedef struct _IWL_TX_CMD_GEN3 {
    USHORT len;
    USHORT flags;
    ULONG  offload_assist;
    ULONG  pn_low;
    USHORT pn_high;
    USHORT aux_info;
    ULONG  rate_n_flags;
    UCHAR  reserved[8];
} IWL_TX_CMD_GEN3;
#pragma pack(pop)

#define IWL_TX_RESP_STATUS_OFFSET 40   /* agg_tx_status.status in iwl_mvm_tx_resp */

#define UCODE_ALIVE_NTFY      0x01
#define IWL_ALIVE_STATUS_OK   0xCAFE

/* compile-time layout checks against the Linux structs */
typedef char xmtl_chk_scratch[(sizeof(IWL_PRPH_SCRATCH) == 1660) ? 1 : -1];
typedef char xmtl_chk_ctxt[(sizeof(IWL_CONTEXT_INFO_GEN3) == 104) ? 1 : -1];
typedef char xmtl_chk_tfd[(sizeof(IWL_TFH_TFD) == 256) ? 1 : -1];
typedef char xmtl_chk_rtd[(sizeof(IWL_RX_TRANSFER_DESC) == 16) ? 1 : -1];
typedef char xmtl_chk_hdr[(sizeof(IWL_CMD_HEADER_WIDE) == 8) ? 1 : -1];
typedef char xmtl_chk_nvm[(sizeof(IWL_NVM_GET_INFO_RSP) == 468) ? 1 : -1];
typedef char xmtl_chk_alive[(sizeof(IWL_ALIVE_NTF) == 116) ? 1 : -1];
typedef char xmtl_chk_phy[(sizeof(IWL_PHY_CONTEXT_CMD) == 32) ? 1 : -1];
typedef char xmtl_chk_rlc[(sizeof(IWL_RLC_CONFIG_CMD) == 32) ? 1 : -1];
typedef char xmtl_chk_sta[(sizeof(IWL_STA_CFG_CMD) == 96) ? 1 : -1];
typedef char xmtl_chk_scd[(sizeof(IWL_SCD_QUEUE_CFG_CMD) == 36) ? 1 : -1];
typedef char xmtl_chk_txr[(sizeof(IWL_TX_QUEUE_CFG_RSP) == 8) ? 1 : -1];
typedef char xmtl_chk_sp[(sizeof(IWL_SESSION_PROT_CMD) == 24) ? 1 : -1];
typedef char xmtl_chk_txc[(sizeof(IWL_TX_CMD_GEN3) == 28) ? 1 : -1];
typedef char xmtl_chk_mcc[(sizeof(IWL_MCC_UPDATE_CMD) == 28) ? 1 : -1];
typedef char xmtl_chk_mccr[(sizeof(IWL_MCC_UPDATE_RESP) == 24) ? 1 : -1];
typedef char xmtl_chk_mac[(sizeof(IWL_MAC_CONFIG_CMD) == 52) ? 1 : -1];
#pragma pack(push, 1)
/* SEC_KEY_CMD_API_S_VER_1 (add / remove share the first fields) */
typedef struct _IWL_SEC_KEY_CMD {
    ULONG     action;
    ULONG     sta_mask;
    ULONG     key_id;
    ULONG     key_flags;
    UCHAR     key[32];
    UCHAR     tkip_mic_rx_key[8];
    UCHAR     tkip_mic_tx_key[8];
    ULONGLONG rx_seq;
    ULONGLONG tx_seq;
} IWL_SEC_KEY_CMD;
#pragma pack(pop)
#define SEC_KEY_CMD                 0x18   /* DATA_PATH_GROUP */
#define IWL_SEC_KEY_FLAG_CIPHER_CCMP 0x02
#define IWL_SEC_KEY_FLAG_MCAST_KEY  0x40
#define IWL_RX_MPDU_STATUS_MIC_OK   0x40
#define IWL_RX_MPDU_STATUS_SEC_MASK 0x700
#define IWL_RX_MPDU_STATUS_SEC_CCM  0x200
#pragma pack(push, 1)
/* TLC_MNG_CONFIG_CMD_API_S_VER_4 */
typedef struct _IWL_TLC_CONFIG_CMD {
    UCHAR  sta_id;
    UCHAR  reserved1[3];
    UCHAR  max_ch_width;
    UCHAR  mode;
    UCHAR  chains;
    UCHAR  sgi_ch_width_supp;
    USHORT flags;
    USHORT non_ht_rates;
    USHORT ht_rates[2][3];
    USHORT max_mpdu_len;
    USHORT max_tx_op;
} IWL_TLC_CONFIG_CMD;
#pragma pack(pop)
#pragma pack(push, 1)
/* RX_BAID_ALLOCATION_CONFIG_CMD_API_S_VER_2 (add layout; remove uses sta_mask + tid as le32) */
typedef struct _IWL_RX_BAID_CFG_CMD {
    ULONG  action;
    ULONG  sta_id_mask;
    UCHAR  tid;
    UCHAR  reserved[3];
    USHORT ssn;
    USHORT win_size;
} IWL_RX_BAID_CFG_CMD;
#pragma pack(pop)
typedef char xmtl_chk_baid[(sizeof(IWL_RX_BAID_CFG_CMD) == 16) ? 1 : -1];
#define RX_BAID_ALLOCATION_CONFIG_CMD 0x16  /* DATA_PATH_GROUP */
#define IWL_RX_BAID_ACTION_ADD      0
#define IWL_RX_BAID_ACTION_REMOVE   2
#define BAR_FRAME_RELEASE           0xC2
#define FRAME_RELEASE               0xC3
#define IWL_RX_MPDU_STATUS_DUPLICATE 0x00400000
#define IWL_RX_REORDER_NSSN_MASK    0x00000FFF
#define IWL_RX_REORDER_SN_SHIFT     12
#define IWL_RX_REORDER_BAID_SHIFT   24
#define IWL_RX_REORDER_BAID_INVALID 0x7F
#define IWL_RX_REORDER_OLD_SN       0x80000000
typedef char xmtl_chk_tlc[(sizeof(IWL_TLC_CONFIG_CMD) == 28) ? 1 : -1];
#define POWER_TABLE_CMD             0x77
#define MAC_PM_POWER_TABLE          0xA9
#define SCAN_ABORT_UMAC             0x0E
#define TLC_MNG_CONFIG_CMD          0x0F   /* DATA_PATH_GROUP */
#define TLC_MNG_UPDATE_NOTIF        0xF7   /* DATA_PATH_GROUP */
#define MISSED_BEACONS_NOTIFICATION 0xA2
#define IWL_TLC_MNG_MODE_NON_HT     0
#define IWL_TLC_MNG_MODE_HT         1
#define IWL_TLC_MNG_CFG_FLAGS_STBC  0x01
#define IWL_TLC_MNG_CFG_FLAGS_LDPC  0x02
#define LINK_CONTEXT_MODIFY_PROTECT_FLAGS 0x04
#define LINK_CONTEXT_MODIFY_QOS_PARAMS    0x08
#define LINK_PROT_FLG_TGG_PROTECT   0x01
#define LINK_PROT_FLG_HT_PROT       0x02
#define MAC_QOS_FLG_UPDATE_EDCA     0x01
#define MAC_QOS_FLG_TGN             0x02
typedef char xmtl_chk_seckey[(sizeof(IWL_SEC_KEY_CMD) == 80) ? 1 : -1];
typedef char xmtl_chk_link[(sizeof(IWL_LINK_CONFIG_CMD) == 208) ? 1 : -1];
typedef char xmtl_chk_scfg[(sizeof(IWL_SCAN_CONFIG) == 12) ? 1 : -1];
typedef char xmtl_chk_sreq[(sizeof(IWL_SCAN_REQ_UMAC_V17) == 1940) ? 1 : -1];
typedef char xmtl_chk_mpdu[(sizeof(IWL_RX_MPDU_DESC) == 64) ? 1 : -1];
typedef char xmtl_chk_rcd[(sizeof(IWL_RX_COMPLETION_DESC) == 32) ? 1 : -1];

#endif
