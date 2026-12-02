#ifndef BTSTACK_CONFIG_H
#define BTSTACK_CONFIG_H

/*
 * BT360 Xbox 360 System Plugin — Pure-C Static BTstack Configuration
 * - ZERO malloc/free (HAVE_MALLOC deliberately undefined)
 * - Classic BR/EDR (HID Host + SDP Client + SSP) + BLE Central (SM + GATT + HIDS Host / HOGP)
 * - Bounded static pools for up to 4 controllers + 1 future A2DP audio link
 * - Respects CSR8510 REV_2520 real hardware limits (ACL 640 B x 4)
 */

#define ENABLE_CLASSIC
#define ENABLE_BLE
#define ENABLE_LE_CENTRAL
#define ENABLE_GATT_CLIENT_PAIRING
#define ENABLE_LE_DATA_LENGTH_EXTENSION

/* Route BTstack error/info logs through hci_dump_t -> BtLog_Printf (ZERO libcmt printf!) */
#define ENABLE_LOG_ERROR
#define ENABLE_LOG_INFO

/* Hardware-verified CSR8510 REV_2520 ACL limits (from Phase 1 HCI_Read_Buffer_Size) */
#define HCI_ACL_PAYLOAD_SIZE              640
#define HCI_INCOMING_PRE_BUFFER_SIZE      6
#define HCI_OUTGOING_PRE_BUFFER_SIZE      4
#define MAX_NR_CONTROLLER_ACL_BUFFERS     4
#define MAX_NR_CONTROLLER_SCO_PACKETS     8

/* Static object pools (ZERO dynamic heap allocation — sized generously for 4 pads + 1 A2DP audio) */
#define MAX_NR_HCI_CONNECTIONS            8
#define MAX_NR_L2CAP_SERVICES             10
#define MAX_NR_L2CAP_CHANNELS             24
#define MAX_NR_HID_HOST_CONNECTIONS       4
#define MAX_NR_SERVICE_RECORD_ITEMS       8
#define MAX_NR_GATT_CLIENTS               4
#define MAX_NR_HIDS_HOSTS                 4
#define MAX_NR_SM_LOOKUP_ENTRIES          4
#define MAX_NR_WHITELIST_ENTRIES          8
#define MAX_NR_LE_DEVICE_DB_ENTRIES       8
#define MAX_NR_BTSTACK_LINK_KEY_DB_MEMORY_ENTRIES 8

/* Phase 3 A2DP Source + AVDTP + SBC (1 simultaneous audio device alongside controllers) */
#define MAX_NR_AVDTP_STREAM_ENDPOINTS     1
#define MAX_NR_AVDTP_CONNECTIONS          1
#define MAX_NR_AVRCP_CONNECTIONS          0
#define MAX_NR_AVRCP_BROWSING_CONNECTIONS 0
#define MAX_NR_RFCOMM_MULTIPLEXERS        0
#define MAX_NR_RFCOMM_SERVICES            0
#define MAX_NR_RFCOMM_CHANNELS            0
#define MAX_NR_BNEP_SERVICES              0
#define MAX_NR_BNEP_CHANNELS              0
#define MAX_NR_HFP_CONNECTIONS            0

/* Persistent TLV / Link Key / LE Bonding counts (saved in /Hdd1/bt360_keys.bin) */
#define NVM_NUM_LINK_KEYS                 12
#define NVM_NUM_DEVICE_DB_ENTRIES         12

/* Max ATT/GATT MTU for Xbox One S / Series X|S BLE HOGP */
#define MAX_ATT_DB_SIZE                   256
#define MAX_NR_GATT_SUBCLIENTS            4

/* Custom assert routed to BtLog_Printf (never crashes Xbox 360 kernel!) */
#define HAVE_ASSERT
#ifdef __cplusplus
extern "C" {
#endif
void bt360_btstack_assert_failed(const char* file, int line);
#ifdef __cplusplus
}
#endif
#define btstack_assert(condition) do { if (!(condition)) { bt360_btstack_assert_failed(__FILE__, __LINE__); } } while (0)

#endif /* BTSTACK_CONFIG_H */
