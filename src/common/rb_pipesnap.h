/* rb_pipesnap.h - 3bnd-bn: periodic READ-ONLY snapshot of display pipe 1 (OTG1 and
 * its neighbours) with OTG0 as the positive control. Pure logic, shared by the
 * plugin and hosttest (tools/hosttest/pipesnap_test.c).
 *
 * Question: after -rbgpudalpipe moved the stream to pipe 1 (OTG1 -> DIG2/DP2), is
 * the pipe-1 chain running (OTG1 frames advancing, DP2 stream enabled, HUBP1 and
 * MPCC1 driven) while the monitor stays dark? OTG0 frames advancing is the control:
 * the panel is known to scan.
 *
 * READ ONLY. Nothing here writes. The plugin reads on the live tick (its own
 * thread_call, never a DAL hook) through the DAL's original accessor, and
 * publishes RBPipe1Snap from the refresh thread (RBGPU_PUB_PIPESNAP).
 *
 * WHICH REGISTERS. One exact list, rb_pipesnap_tbl, of absolute BAR5 dwords
 * (base[BASE_IDX] + offset, third_party/linux-ref/dcn_3_1_2_offset.h). Each entry
 * is checked by the hosttest: unique, inside BAR5 (512 KB = 0x20000 dwords), not in
 * the DPCS wedge band (rb_dpg_in_wedge), and a named anchor. The wedge band is
 * [0x5de8..0x624e]; no entry lies in it.
 *
 * Rule 14: a register not read in a snapshot is marked in read_mask, never shown as
 * a value. Rule 20: changed_mask (sticky) says a value moved from its first read,
 * beside the value itself. Frame counters: first, last, changes, samples.
 */
#ifndef RB_PIPESNAP_H
#define RB_PIPESNAP_H

#include <stdint.h>

#include "rb_dalphy.h"   /* rb_dpg_in_wedge */

#define RB_PIPESNAP_BAR5_DW     0x20000u     /* BAR5 512 KB, absolute dwords */
#define RB_PIPESNAP_CAP         256u
#define RB_PIPESNAP_N           175u
#define RB_PIPESNAP_MASK_DW     8u           /* 256 bits (3bnd-bq: was 4 = 128) */
#define RB_PIPESNAP_UNREAD      0xffffffffu  /* never a value: see read_mask */
#define RB_PIPESNAP_VER         2u           /* 3bnd-bq: layout grew; v1 decoders refuse */

/* Indices of the two frame counters in rb_pipesnap_tbl (checked by name in the test). */
#define RB_PIPESNAP_IX_OTG1_FC  2u           /* OTG1_OTG_STATUS_FRAME_COUNT */
#define RB_PIPESNAP_IX_OTG0_FC  105u         /* OTG0_OTG_STATUS_FRAME_COUNT */

/* Why a snapshot read nothing (or only some of the table). */
#define RB_PIPESNAP_WHY_OK      0u           /* read */
#define RB_PIPESNAP_WHY_NOSELF  1u           /* DAL DMCUB object not live */
#define RB_PIPESNAP_WHY_NOENC   2u           /* DAL register units unknown */

/* Blob (RBPipe1Snap), version 2: dword 0 version, 1 seq, 2 ms of latest, 3 why,
 * 4 N, 5 nolive count, 6..13 read_mask, 14..21 changed_mask, 22 skipped,
 * 23..26 OTG1 frame (first,last,changes,samples), 27..30 OTG0 frame (same),
 * 31 table violations at arm, 32..33 zero, 34.. one value per entry (UNREAD when
 * not read). The word indices below are what the decoder and hosttest read. */
#define RB_PIPESNAP_W_RMASK     6u
#define RB_PIPESNAP_W_CMASK     14u
#define RB_PIPESNAP_W_SKIPPED   22u
#define RB_PIPESNAP_W_OTG1_FC   23u
#define RB_PIPESNAP_W_OTG0_FC   27u
#define RB_PIPESNAP_W_VIOL      31u
#define RB_PIPESNAP_HDR_DW      34u
#define RB_PIPESNAP_BLOB_DW     (RB_PIPESNAP_HDR_DW + RB_PIPESNAP_N)

typedef struct {
    uint32_t dw;        /* absolute BAR5 dword */
    const char *name;   /* the dcn_3_1_2_offset.h name, for the decoder and the log */
} rb_pipesnap_reg_t;

/* Grouped by block in dcn_3_1_2_offset.h order, not sorted by address. Each line
 * gives base[BASE_IDX] + offset from that header. */
static const rb_pipesnap_reg_t rb_pipesnap_tbl[RB_PIPESNAP_N] = {
    { 0x5081u, "OTG1_OTG_CONTROL" },  /* base 2 + 0x1bc1 */
    { 0x5089u, "OTG1_OTG_STATUS" },  /* base 2 + 0x1bc9 */
    { 0x508cu, "OTG1_OTG_STATUS_FRAME_COUNT" },  /* base 2 + 0x1bcc */
    { 0x508eu, "OTG1_OTG_STATUS_HV_COUNT" },  /* base 2 + 0x1bce */
    { 0x508au, "OTG1_OTG_STATUS_POSITION" },  /* base 2 + 0x1bca */
    { 0x506au, "OTG1_OTG_H_TOTAL" },  /* base 2 + 0x1baa */
    { 0x506fu, "OTG1_OTG_V_TOTAL" },  /* base 2 + 0x1baf */
    { 0x5073u, "OTG1_OTG_V_TOTAL_CONTROL" },  /* base 2 + 0x1bb3 */
    { 0x506bu, "OTG1_OTG_H_BLANK_START_END" },  /* base 2 + 0x1bab */
    { 0x5076u, "OTG1_OTG_V_BLANK_START_END" },  /* base 2 + 0x1bb6 */
    { 0x506cu, "OTG1_OTG_H_SYNC_A" },  /* base 2 + 0x1bac */
    { 0x5077u, "OTG1_OTG_V_SYNC_A" },  /* base 2 + 0x1bb7 */
    { 0x50cbu, "OTG1_OTG_MASTER_UPDATE_LOCK" },  /* base 2 + 0x1c0b */
    { 0x509au, "OTG1_OTG_UPDATE_LOCK" },  /* base 2 + 0x1bda */
    { 0x509bu, "OTG1_OTG_DOUBLE_BUFFER_CONTROL" },  /* base 2 + 0x1bdb */
    { 0x50e0u, "OTG1_OTG_PIPE_UPDATE_STATUS" },  /* base 2 + 0x1c20 */
    { 0x5099u, "OTG1_OTG_INTERRUPT_CONTROL" },  /* base 2 + 0x1bd9 */
    { 0x50a3u, "OTG1_OTG_VERTICAL_INTERRUPT0_CONTROL" },  /* base 2 + 0x1be3 */
    { 0x509cu, "OTG1_OTG_MASTER_EN" },  /* base 2 + 0x1bdc */
    { 0x50c6u, "OTG1_OTG_CLOCK_CONTROL" },  /* base 2 + 0x1c06 */
    { 0x50cau, "OTG1_OTG_GLOBAL_SYNC_STATUS" },  /* base 2 + 0x1c0a */
    { 0x507eu, "OTG1_OTG_FLOW_CONTROL" },  /* base 2 + 0x1bbe */
    { 0x5079u, "OTG1_OTG_TRIGA_CNTL" },  /* base 2 + 0x1bb9 */
    { 0x50dbu, "OTG1_OTG_DRR_CONTROL" },  /* base 2 + 0x1c1b */
    { 0x0144u, "OTG1_PIXEL_RATE_CNTL" },  /* base 1 + 0x0084 */
    { 0x0147u, "OTG1_PHYPLL_PIXEL_RATE_CNTL" },  /* base 1 + 0x0087 */
    { 0x0145u, "DP_DTO1_PHASE" },  /* base 1 + 0x0085 */
    { 0x0146u, "DP_DTO1_MODULO" },  /* base 1 + 0x0086 */
    { 0x015au, "DPPCLK1_DTO_PARAM" },  /* base 1 + 0x009a */
    { 0x0162u, "SYMCLKC_CLOCK_ENABLE" },  /* base 1 + 0x00a2 */
    { 0x34d9u, "DTBCLK_DTO1_PHASE" },  /* base 2 + 0x0019 */
    { 0x34e0u, "DTBCLK_DTO1_MODULO" },  /* base 2 + 0x0020 */
    { 0x3523u, "DTBCLK_DTO_DBUF_EN" },  /* base 2 + 0x0063 */
    { 0x4f9bu, "ODM1_OPTC_DATA_SOURCE_SELECT" },  /* base 2 + 0x1adb */
    { 0x4f9fu, "ODM1_OPTC_INPUT_CLOCK_CONTROL" },  /* base 2 + 0x1adf */
    { 0x4f9au, "ODM1_OPTC_INPUT_GLOBAL_CONTROL" },  /* base 2 + 0x1ada */
    { 0x4f9cu, "ODM1_OPTC_DATA_FORMAT_CONTROL" },  /* base 2 + 0x1adc */
    { 0x4f9eu, "ODM1_OPTC_WIDTH_CONTROL" },  /* base 2 + 0x1ade */
    { 0x4f9du, "ODM1_OPTC_BYTES_PER_PIXEL" },  /* base 2 + 0x1add */
    { 0x4d6eu, "DPG1_DPG_CONTROL" },  /* base 2 + 0x18ae */
    { 0x4d75u, "DPG1_DPG_STATUS" },  /* base 2 + 0x18b5 */
    { 0x4d70u, "DPG1_DPG_DIMENSIONS" },  /* base 2 + 0x18b0 */
    { 0x4d5au, "FMT1_FMT_CONTROL" },  /* base 2 + 0x189a */
    { 0x4d5bu, "FMT1_FMT_BIT_DEPTH_CONTROL" },  /* base 2 + 0x189b */
    { 0x4d5fu, "FMT1_FMT_CLAMP_CNTL" },  /* base 2 + 0x189f */
    { 0x4d9eu, "OPPBUF1_OPPBUF_CONTROL" },  /* base 2 + 0x18de */
    { 0x4d9fu, "OPPBUF1_OPPBUF_3D_PARAMETERS_0" },  /* base 2 + 0x18df */
    { 0x4da6u, "OPP_PIPE1_OPP_PIPE_CONTROL" },  /* base 2 + 0x18e6 */
    { 0x9580u, "MPC_OUT0_MUX" },  /* base 3 + 0x0580 */
    { 0x9584u, "MPC_OUT1_MUX" },  /* base 3 + 0x0584 */
    { 0x9588u, "MPC_OUT2_MUX" },  /* base 3 + 0x0588 */
    { 0x958cu, "MPC_OUT3_MUX" },  /* base 3 + 0x058c */
    { 0x9000u, "MPCC0_MPCC_TOP_SEL" },  /* base 3 + 0x0000 */
    { 0x9002u, "MPCC0_MPCC_OPP_ID" },  /* base 3 + 0x0002 */
    { 0x900du, "MPCC0_MPCC_STATUS" },  /* base 3 + 0x000d */
    { 0x9020u, "MPCC1_MPCC_TOP_SEL" },  /* base 3 + 0x0020 */
    { 0x9022u, "MPCC1_MPCC_OPP_ID" },  /* base 3 + 0x0022 */
    { 0x902du, "MPCC1_MPCC_STATUS" },  /* base 3 + 0x002d */
    { 0x9040u, "MPCC2_MPCC_TOP_SEL" },  /* base 3 + 0x0040 */
    { 0x9042u, "MPCC2_MPCC_OPP_ID" },  /* base 3 + 0x0042 */
    { 0x904du, "MPCC2_MPCC_STATUS" },  /* base 3 + 0x004d */
    { 0x9060u, "MPCC3_MPCC_TOP_SEL" },  /* base 3 + 0x0060 */
    { 0x9062u, "MPCC3_MPCC_OPP_ID" },  /* base 3 + 0x0062 */
    { 0x906du, "MPCC3_MPCC_STATUS" },  /* base 3 + 0x006d */
    { 0x434bu, "CM1_CM_CONTROL" },  /* base 2 + 0x0e8b */
    { 0x4328u, "DSCL1_DSCL_CONTROL" },  /* base 2 + 0x0e68 */
    { 0x3b8fu, "HUBP1_DCHUBP_CNTL" },  /* base 2 + 0x06cf */
    { 0x3b81u, "HUBP1_DCSURF_SURFACE_CONFIG" },  /* base 2 + 0x06c1 */
    { 0x3b85u, "HUBP1_DCSURF_PRI_VIEWPORT_START" },  /* base 2 + 0x06c5 */
    { 0x3b86u, "HUBP1_DCSURF_PRI_VIEWPORT_DIMENSION" },  /* base 2 + 0x06c6 */
    { 0x3b90u, "HUBP1_HUBP_CLK_CNTL" },  /* base 2 + 0x06d0 */
    { 0x3ba6u, "HUBPREQ1_DCSURF_PRIMARY_SURFACE_ADDRESS" },  /* base 2 + 0x06e6 */
    { 0x3ba7u, "HUBPREQ1_DCSURF_PRIMARY_SURFACE_ADDRESS_HIGH" },  /* base 2 + 0x06e7 */
    { 0x3ba3u, "HUBPREQ1_DCSURF_SURFACE_PITCH" },  /* base 2 + 0x06e3 */
    { 0x3bb7u, "HUBPREQ1_DCSURF_FLIP_CONTROL" },  /* base 2 + 0x06f7 */
    { 0x3bbcu, "HUBPREQ1_DCSURF_SURFACE_FLIP_INTERRUPT" },  /* base 2 + 0x06fc */
    { 0x3bbdu, "HUBPREQ1_DCSURF_SURFACE_INUSE" },  /* base 2 + 0x06fd */
    { 0x3bbeu, "HUBPREQ1_DCSURF_SURFACE_INUSE_HIGH" },  /* base 2 + 0x06fe */
    { 0x3bc1u, "HUBPREQ1_DCSURF_SURFACE_EARLIEST_INUSE" },  /* base 2 + 0x0701 */
    { 0x39eeu, "VTG1_CONTROL" },  /* base 2 + 0x052e */
    { 0x574bu, "DIG2_DIG_FE_CNTL" },  /* base 2 + 0x228b */
    { 0x5770u, "DIG2_DIG_BE_CNTL" },  /* base 2 + 0x22b0 */
    { 0x5771u, "DIG2_DIG_BE_EN_CNTL" },  /* base 2 + 0x22b1 */
    { 0x5751u, "DIG2_DIG_FIFO_STATUS" },  /* base 2 + 0x2291 */
    { 0x574cu, "DIG2_DIG_OUTPUT_CRC_CNTL" },  /* base 2 + 0x228c */
    { 0x574du, "DIG2_DIG_OUTPUT_CRC_RESULT" },  /* base 2 + 0x228d */
    { 0x57c8u, "DP2_DP_LINK_CNTL" },  /* base 2 + 0x2308 */
    { 0x57c9u, "DP2_DP_PIXEL_FORMAT" },  /* base 2 + 0x2309 */
    { 0x57ccu, "DP2_DP_VID_STREAM_CNTL" },  /* base 2 + 0x230c */
    { 0x57d0u, "DP2_DP_VID_TIMING" },  /* base 2 + 0x2310 */
    { 0x57d1u, "DP2_DP_VID_N" },  /* base 2 + 0x2311 */
    { 0x57d2u, "DP2_DP_VID_M" },  /* base 2 + 0x2312 */
    { 0x57cau, "DP2_DP_MSA_COLORIMETRY" },  /* base 2 + 0x230a */
    { 0x580cu, "DP2_DP_MSA_TIMING_PARAM1" },  /* base 2 + 0x234c */
    { 0x580du, "DP2_DP_MSA_TIMING_PARAM2" },  /* base 2 + 0x234d */
    { 0x580eu, "DP2_DP_MSA_TIMING_PARAM3" },  /* base 2 + 0x234e */
    { 0x580fu, "DP2_DP_MSA_TIMING_PARAM4" },  /* base 2 + 0x234f */
    { 0x57ceu, "DP2_DP_MSA_MISC" },  /* base 2 + 0x230e */
    { 0x57cdu, "DP2_DP_STEER_FIFO" },  /* base 2 + 0x230d */
    { 0x57ebu, "DP2_DP_SEC_CNTL" },  /* base 2 + 0x232b */
    { 0x3543u, "DOMAIN1_PG_STATUS" },  /* base 2 + 0x0083 */
    { 0x3545u, "DOMAIN2_PG_STATUS" },  /* base 2 + 0x0085 */
    { 0x3547u, "DOMAIN3_PG_STATUS" },  /* base 2 + 0x0087 */
    { 0x5001u, "OTG0_OTG_CONTROL" },  /* base 2 + 0x1b41 */
    { 0x5009u, "OTG0_OTG_STATUS" },  /* base 2 + 0x1b49 */
    { 0x500cu, "OTG0_OTG_STATUS_FRAME_COUNT" },  /* base 2 + 0x1b4c */
    /* 3bnd-bq: DIG/DP video-output registers, instance 0 (working panel) and 2
     * (the external link), OTG0/1 timing, OPP_PIPE0/1, DIO, SYMCLK, DPSTREAMCLK.
     * Appended so the indices of the frame counters above do not move. */
    { 0x554bu, "DIG0_DIG_FE_CNTL" },  /* base 2 + 0x208b */
    { 0x5570u, "DIG0_DIG_BE_CNTL" },  /* base 2 + 0x20b0 */
    { 0x5571u, "DIG0_DIG_BE_EN_CNTL" },  /* base 2 + 0x20b1 */
    { 0x5551u, "DIG0_DIG_FIFO_STATUS" },  /* base 2 + 0x2091 */
    { 0x55c8u, "DP0_DP_LINK_CNTL" },  /* base 2 + 0x2108 */
    { 0x55c9u, "DP0_DP_PIXEL_FORMAT" },  /* base 2 + 0x2109 */
    { 0x55cbu, "DP0_DP_CONFIG" },  /* base 2 + 0x210b */
    { 0x55ccu, "DP0_DP_VID_STREAM_CNTL" },  /* base 2 + 0x210c */
    { 0x55cdu, "DP0_DP_STEER_FIFO" },  /* base 2 + 0x210d */
    { 0x55d0u, "DP0_DP_VID_TIMING" },  /* base 2 + 0x2110 */
    { 0x55d1u, "DP0_DP_VID_N" },  /* base 2 + 0x2111 */
    { 0x55d2u, "DP0_DP_VID_M" },  /* base 2 + 0x2112 */
    { 0x55d3u, "DP0_DP_LINK_FRAMING_CNTL" },  /* base 2 + 0x2113 */
    { 0x55cau, "DP0_DP_MSA_COLORIMETRY" },  /* base 2 + 0x210a */
    { 0x55ceu, "DP0_DP_MSA_MISC" },  /* base 2 + 0x210e */
    { 0x560cu, "DP0_DP_MSA_TIMING_PARAM1" },  /* base 2 + 0x214c */
    { 0x560du, "DP0_DP_MSA_TIMING_PARAM2" },  /* base 2 + 0x214d */
    { 0x560eu, "DP0_DP_MSA_TIMING_PARAM3" },  /* base 2 + 0x214e */
    { 0x560fu, "DP0_DP_MSA_TIMING_PARAM4" },  /* base 2 + 0x214f */
    { 0x55ebu, "DP0_DP_SEC_CNTL" },  /* base 2 + 0x212b */
    { 0x55cfu, "DP0_DP_DPHY_INTERNAL_CTRL" },  /* base 2 + 0x210f */
    { 0x55d7u, "DP0_DP_DPHY_CNTL" },  /* base 2 + 0x2117 */
    { 0x55d8u, "DP0_DP_DPHY_TRAINING_PATTERN_SEL" },  /* base 2 + 0x2118 */
    { 0x55d9u, "DP0_DP_DPHY_SYM0" },  /* base 2 + 0x2119 */
    { 0x55dau, "DP0_DP_DPHY_SYM1" },  /* base 2 + 0x211a */
    { 0x55dbu, "DP0_DP_DPHY_SYM2" },  /* base 2 + 0x211b */
    { 0x55dcu, "DP0_DP_DPHY_8B10B_CNTL" },  /* base 2 + 0x211c */
    { 0x55deu, "DP0_DP_DPHY_SCRAM_CNTL" },  /* base 2 + 0x211e */
    { 0x55e4u, "DP0_DP_DPHY_FAST_TRAINING" },  /* base 2 + 0x2124 */
    { 0x55e5u, "DP0_DP_DPHY_FAST_TRAINING_STATUS" },  /* base 2 + 0x2125 */
    { 0x5604u, "DP0_DP_DPHY_BS_SR_SWAP_CNTL" },  /* base 2 + 0x2144 */
    { 0x5605u, "DP0_DP_DPHY_HBR2_PATTERN_CONTROL" },  /* base 2 + 0x2145 */
    { 0x57cbu, "DP2_DP_CONFIG" },  /* base 2 + 0x230b */
    { 0x57d3u, "DP2_DP_LINK_FRAMING_CNTL" },  /* base 2 + 0x2313 */
    { 0x57cfu, "DP2_DP_DPHY_INTERNAL_CTRL" },  /* base 2 + 0x230f */
    { 0x57d7u, "DP2_DP_DPHY_CNTL" },  /* base 2 + 0x2317 */
    { 0x57d8u, "DP2_DP_DPHY_TRAINING_PATTERN_SEL" },  /* base 2 + 0x2318 */
    { 0x57d9u, "DP2_DP_DPHY_SYM0" },  /* base 2 + 0x2319 */
    { 0x57dau, "DP2_DP_DPHY_SYM1" },  /* base 2 + 0x231a */
    { 0x57dbu, "DP2_DP_DPHY_SYM2" },  /* base 2 + 0x231b */
    { 0x57dcu, "DP2_DP_DPHY_8B10B_CNTL" },  /* base 2 + 0x231c */
    { 0x57deu, "DP2_DP_DPHY_SCRAM_CNTL" },  /* base 2 + 0x231e */
    { 0x57e4u, "DP2_DP_DPHY_FAST_TRAINING" },  /* base 2 + 0x2324 */
    { 0x57e5u, "DP2_DP_DPHY_FAST_TRAINING_STATUS" },  /* base 2 + 0x2325 */
    { 0x5804u, "DP2_DP_DPHY_BS_SR_SWAP_CNTL" },  /* base 2 + 0x2344 */
    { 0x5805u, "DP2_DP_DPHY_HBR2_PATTERN_CONTROL" },  /* base 2 + 0x2345 */
    { 0x53c4u, "DIO_LINKA_CNTL" },  /* base 2 + 0x1f04 */
    { 0x53c6u, "DIO_LINKC_CNTL" },  /* base 2 + 0x1f06 */
    { 0x010au, "DPSTREAMCLK_CNTL" },  /* base 1 + 0x004a */
    { 0x0160u, "SYMCLKA_CLOCK_ENABLE" },  /* base 1 + 0x00a0 */
    { 0x0161u, "SYMCLKB_CLOCK_ENABLE" },  /* base 1 + 0x00a1 */
    { 0x0163u, "SYMCLKD_CLOCK_ENABLE" },  /* base 1 + 0x00a3 */
    { 0x0164u, "SYMCLKE_CLOCK_ENABLE" },  /* base 1 + 0x00a4 */
    { 0x0125u, "SYMCLK32_SE_CNTL" },  /* base 1 + 0x0065 */
    { 0x4d4cu, "OPP_PIPE0_OPP_PIPE_CONTROL" },  /* base 2 + 0x188c */
    { 0x0140u, "OTG0_PIXEL_RATE_CNTL" },  /* base 1 + 0x0080 */
    { 0x4feau, "OTG0_OTG_H_TOTAL" },  /* base 2 + 0x1b2a */
    { 0x4febu, "OTG0_OTG_H_BLANK_START_END" },  /* base 2 + 0x1b2b */
    { 0x4fecu, "OTG0_OTG_H_SYNC_A" },  /* base 2 + 0x1b2c */
    { 0x4fedu, "OTG0_OTG_H_SYNC_A_CNTL" },  /* base 2 + 0x1b2d */
    { 0x4feeu, "OTG0_OTG_H_TIMING_CNTL" },  /* base 2 + 0x1b2e */
    { 0x4fefu, "OTG0_OTG_V_TOTAL" },  /* base 2 + 0x1b2f */
    { 0x4ff3u, "OTG0_OTG_V_TOTAL_CONTROL" },  /* base 2 + 0x1b33 */
    { 0x4ff6u, "OTG0_OTG_V_BLANK_START_END" },  /* base 2 + 0x1b36 */
    { 0x4ff7u, "OTG0_OTG_V_SYNC_A" },  /* base 2 + 0x1b37 */
    { 0x4ff8u, "OTG0_OTG_V_SYNC_A_CNTL" },  /* base 2 + 0x1b38 */
    { 0x506du, "OTG1_OTG_H_SYNC_A_CNTL" },  /* base 2 + 0x1bad */
    { 0x506eu, "OTG1_OTG_H_TIMING_CNTL" },  /* base 2 + 0x1bae */
    { 0x5078u, "OTG1_OTG_V_SYNC_A_CNTL" },  /* base 2 + 0x1bb8 */
};

typedef struct {
    uint32_t first;
    uint32_t last;
    uint32_t changes;   /* samples whose value differed from the one before */
    uint32_t samples;   /* reads that completed */
} rb_pipesnap_fc_t;

typedef struct {
    uint32_t seq;
    uint32_t ms;
    uint32_t why;
    uint32_t nolive;
    uint32_t skipped;
    uint32_t viol;
    uint32_t read_mask[RB_PIPESNAP_MASK_DW];     /* read in the latest snapshot */
    uint32_t changed_mask[RB_PIPESNAP_MASK_DW];  /* sticky: moved from first read */
    uint32_t first_mask[RB_PIPESNAP_MASK_DW];    /* internal: first[i] is set */
    uint32_t first[RB_PIPESNAP_N];
    uint32_t last[RB_PIPESNAP_N];
    rb_pipesnap_fc_t fc1;
    rb_pipesnap_fc_t fc0;
} rb_pipesnap_t;

/* The absolute dword of entry i, or 0 when i is out of range. */
static inline uint32_t rb_pipesnap_dw(uint32_t i)
{
    return (i < RB_PIPESNAP_N) ? rb_pipesnap_tbl[i].dw : 0u;
}

/* 1 when the plugin may read entry i: in the table, inside BAR5, and outside the
 * DPCS wedge band. Any other entry is never read. */
static inline int rb_pipesnap_read_ok(uint32_t i)
{
    uint32_t dw;
    if (i >= RB_PIPESNAP_N)
        return 0;
    dw = rb_pipesnap_tbl[i].dw;
    if (dw == 0u || dw >= RB_PIPESNAP_BAR5_DW)
        return 0;
    return rb_dpg_in_wedge(dw) ? 0 : 1;
}

/* Table violations over the first n entries of t: a null name, a dword of 0 or
 * outside BAR5, a dword inside the wedge band, a repeated dword, and n out of
 * range. 0 means the table is sound. Takes a pointer so the test can run it on a
 * copy with a break in it. */
static inline uint32_t rb_pipesnap_check(const rb_pipesnap_reg_t *t, uint32_t n)
{
    uint32_t v = 0u, i, j;
    if (n == 0u || n > RB_PIPESNAP_CAP)
        v++;
    for (i = 0u; i < n; i++) {
        if (t[i].name == 0)
            v++;
        if (t[i].dw == 0u || t[i].dw >= RB_PIPESNAP_BAR5_DW)
            v++;
        if (rb_dpg_in_wedge(t[i].dw))
            v++;
        for (j = 0u; j < i; j++) {
            if (t[j].dw == t[i].dw)
                v++;
        }
    }
    return v;
}

static inline void rb_pipesnap_mask_set(uint32_t *m, uint32_t i)
{
    m[i >> 5] |= (1u << (i & 31u));
}

static inline int rb_pipesnap_mask_get(const uint32_t *m, uint32_t i)
{
    return (int)((m[i >> 5] >> (i & 31u)) & 1u);
}

static inline void rb_pipesnap_fc_note(rb_pipesnap_fc_t *f, int got, uint32_t v)
{
    if (!got)
        return;
    if (f->samples == 0u)
        f->first = v;
    else if (v != f->last)
        f->changes++;
    f->last = v;
    f->samples++;
}

/* Record one read set. vals[i] is used only where mask bit i is set. */
static inline void rb_pipesnap_note(rb_pipesnap_t *s, const uint32_t *vals,
                                    const uint32_t *mask, uint32_t ms, uint32_t why)
{
    uint32_t i, v;
    s->seq++;
    s->ms = ms;
    s->why = why;
    if (why == RB_PIPESNAP_WHY_NOSELF)
        s->nolive++;
    s->skipped = 0u;
    for (i = 0u; i < RB_PIPESNAP_MASK_DW; i++)
        s->read_mask[i] = mask[i];
    for (i = 0u; i < RB_PIPESNAP_N; i++) {
        if (!rb_pipesnap_mask_get(mask, i)) {
            s->skipped++;
            continue;
        }
        v = vals[i];
        s->last[i] = v;
        if (!rb_pipesnap_mask_get(s->first_mask, i)) {
            rb_pipesnap_mask_set(s->first_mask, i);
            s->first[i] = v;
        } else if (v != s->first[i]) {
            rb_pipesnap_mask_set(s->changed_mask, i);
        }
    }
    rb_pipesnap_fc_note(&s->fc1, rb_pipesnap_mask_get(mask, RB_PIPESNAP_IX_OTG1_FC),
                        vals[RB_PIPESNAP_IX_OTG1_FC]);
    rb_pipesnap_fc_note(&s->fc0, rb_pipesnap_mask_get(mask, RB_PIPESNAP_IX_OTG0_FC),
                        vals[RB_PIPESNAP_IX_OTG0_FC]);
}

/* Pack the blob. out must hold RB_PIPESNAP_BLOB_DW dwords. Returns the dword count. */
static inline uint32_t rb_pipesnap_pack(const rb_pipesnap_t *s, uint32_t *out)
{
    uint32_t i;
    out[0] = RB_PIPESNAP_VER;
    out[1] = s->seq;
    out[2] = s->ms;
    out[3] = s->why;
    out[4] = RB_PIPESNAP_N;
    out[5] = s->nolive;
    for (i = 0u; i < RB_PIPESNAP_MASK_DW; i++) {
        out[RB_PIPESNAP_W_RMASK + i] = s->read_mask[i];
        out[RB_PIPESNAP_W_CMASK + i] = s->changed_mask[i];
    }
    out[RB_PIPESNAP_W_SKIPPED] = s->skipped;
    out[RB_PIPESNAP_W_OTG1_FC + 0u] = s->fc1.first;
    out[RB_PIPESNAP_W_OTG1_FC + 1u] = s->fc1.last;
    out[RB_PIPESNAP_W_OTG1_FC + 2u] = s->fc1.changes;
    out[RB_PIPESNAP_W_OTG1_FC + 3u] = s->fc1.samples;
    out[RB_PIPESNAP_W_OTG0_FC + 0u] = s->fc0.first;
    out[RB_PIPESNAP_W_OTG0_FC + 1u] = s->fc0.last;
    out[RB_PIPESNAP_W_OTG0_FC + 2u] = s->fc0.changes;
    out[RB_PIPESNAP_W_OTG0_FC + 3u] = s->fc0.samples;
    out[RB_PIPESNAP_W_VIOL] = s->viol;
    out[32] = 0u;
    out[33] = 0u;
    for (i = 0u; i < RB_PIPESNAP_N; i++)
        out[RB_PIPESNAP_HDR_DW + i] = rb_pipesnap_mask_get(s->read_mask, i) ? s->last[i]
                                                                             : RB_PIPESNAP_UNREAD;
    return RB_PIPESNAP_BLOB_DW;
}

#endif /* RB_PIPESNAP_H */
