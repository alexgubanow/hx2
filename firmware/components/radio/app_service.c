// The phone's GATT service. One phone at a time; the page is app/index.html.
//
// Service 6e0f4c10-8c3a-4b8e-9d4e-48583200a010. All numbers little-endian, floats IEEE 754.
//
// live    ...a011  read, notify; 20 bytes, sent every display frame (up to 10/s) while subscribed
//     0  u8   protocol version (APP_PROTO)
//     1  u8   flags: 0 A online, 1 B online, 2 A stable, 3 B stable, 4 hold, 5 busy (tare or
//             calibration running), 6 linked to the other board, 7 calibration mode: this board's
//             belt value is the force on its probe's nose in grams, not the tension
//     2  u8   this board's belt, 'A' or 'B'
//     3  u8   0
//     4  f32  belt A tension, N
//     8  f32  belt B tension, N
//    12  f32  target range min, N
//    16  f32  target range max, N
//
// command ...a012  write (with response), notify
//     write, 12 bytes: u8 seq, u8 op (radio_app_op_t), u8 belt, u8 0, f32 value, f32 value2
//     The write fails at once if the command is malformed (0x80) or not accepted (0x81).
//     Otherwise the result follows as a notification, 2 bytes: u8 seq, u8 result (1 ok, 2 failed).
//
// status  ...a013  read; text (this board's calibration, link, chip), refreshed after every
//                  command; send RADIO_APP_OP_STATUS to refresh it on demand
//
// board   ...a014  read; text, this board's BLE address, "aa:bb:cc:dd:ee:ff" (browsers don't
//                  tell a page the address of the device it connected to)

#include <string.h>

#include "freertos/FreeRTOS.h"
#include "host/ble_hs.h"
#include "radio_internal.h"

#define APP_PROTO 1
#define ATT_ERR_BAD_COMMAND  0x80
#define ATT_ERR_NOT_ACCEPTED 0x81

enum {
    LIVE_A_ONLINE = 1 << 0,
    LIVE_B_ONLINE = 1 << 1,
    LIVE_A_STABLE = 1 << 2,
    LIVE_B_STABLE = 1 << 3,
    LIVE_HOLD     = 1 << 4,
    LIVE_BUSY     = 1 << 5,
    LIVE_LINKED   = 1 << 6,
    LIVE_CAL_MODE = 1 << 7,
};

typedef struct __attribute__((packed)) {
    uint8_t proto;
    uint8_t flags;
    uint8_t belt;
    uint8_t reserved;
    float   a_n, b_n;
    float   target_min_n, target_max_n;
} live_t;

typedef struct __attribute__((packed)) {
    uint8_t seq;
    uint8_t op;
    uint8_t belt;
    uint8_t reserved;
    float   value, value2;
} command_t;

typedef struct __attribute__((packed)) {
    uint8_t seq;
    uint8_t result;
} reply_t;

_Static_assert(sizeof(live_t) == 20, "live: fits a default 23-byte ATT MTU");
_Static_assert(sizeof(command_t) == 12, "command layout");

/* base 6e0f4c10-8c3a-4b8e-9d4e-48583200a0xx, little-endian byte order */
#define APP_UUID(x) BLE_UUID128_INIT(x, 0xa0, 0x00, 0x32, 0x58, 0x48, 0x4e, 0x9d, 0x8e, 0x4b, 0x3a, 0x8c, 0x10, 0x4c, 0x0f, 0x6e)
static const ble_uuid128_t SVC_UUID = APP_UUID(0x10);
static const ble_uuid128_t LIVE_UUID = APP_UUID(0x11);
static const ble_uuid128_t COMMAND_UUID = APP_UUID(0x12);
static const ble_uuid128_t STATUS_UUID = APP_UUID(0x13);
static const ble_uuid128_t BOARD_UUID = APP_UUID(0x14);

static radio_config_t s_cfg;
static uint16_t s_live_handle, s_command_handle, s_status_handle, s_board_handle;

/* Shared with the app task (publish, reply, status): under s_lock. */
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static uint16_t s_phone = BLE_HS_CONN_HANDLE_NONE;
static bool s_live_notify, s_command_notify;
static live_t s_live = {.proto = APP_PROTO};
static char s_status[RADIO_STATUS_MAX];

static int access_cb(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt *ctxt, void *arg);

static const struct ble_gatt_svc_def SERVICES[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &SVC_UUID.u,
        .characteristics = (struct ble_gatt_chr_def[]){
            {
                .uuid = &LIVE_UUID.u,
                .access_cb = access_cb,
                .flags = BLE_GATT_CHR_F_READ | BLE_GATT_CHR_F_NOTIFY,
                .val_handle = &s_live_handle,
            },
            {
                .uuid = &COMMAND_UUID.u,
                .access_cb = access_cb,
                .flags = BLE_GATT_CHR_F_WRITE | BLE_GATT_CHR_F_NOTIFY,
                .val_handle = &s_command_handle,
            },
            {
                .uuid = &STATUS_UUID.u,
                .access_cb = access_cb,
                .flags = BLE_GATT_CHR_F_READ,
                .val_handle = &s_status_handle,
            },
            {
                .uuid = &BOARD_UUID.u,
                .access_cb = access_cb,
                .flags = BLE_GATT_CHR_F_READ,
                .val_handle = &s_board_handle,
            },
            {0},
        },
    },
    {0},
};

static bool valid_command(const command_t *c) {
    switch (c->op) {
    case RADIO_APP_OP_TARE:
        return c->belt == 'A' || c->belt == 'B' || c->belt == '*';
    case RADIO_APP_OP_SET_BELT:
        return c->belt == 'A' || c->belt == 'B';
    case RADIO_APP_OP_HOLD:
    case RADIO_APP_OP_SET_TARGET:
    case RADIO_APP_OP_CAL_FORCE:
    case RADIO_APP_OP_CAL_TENSION:
    case RADIO_APP_OP_SET_GEOMETRY:
    case RADIO_APP_OP_SAVE:
    case RADIO_APP_OP_STATUS:
    case RADIO_APP_OP_CAL_MODE:
    case RADIO_APP_OP_CAL_RESET:
        return true;   /* values are checked by the app, which answers "failed" */
    default:
        return false;
    }
}

static int on_command(uint16_t conn, struct os_mbuf *om) {
    command_t c;
    uint16_t len = 0;
    if (OS_MBUF_PKTLEN(om) != sizeof c || ble_hs_mbuf_to_flat(om, &c, sizeof c, &len) != 0) {
        return BLE_ATT_ERR_INVALID_ATTR_VALUE_LEN;
    }
    if (!valid_command(&c)) return ATT_ERR_BAD_COMMAND;
    const radio_app_cmd_t cmd = {
        .op = (radio_app_op_t)c.op,
        .belt = (char)c.belt,
        .value = c.value,
        .value2 = c.value2,
        .token = ((uint32_t)conn << 8) | c.seq,
    };
    if (!s_cfg.on_app_command || !s_cfg.on_app_command(&cmd, s_cfg.ctx)) return ATT_ERR_NOT_ACCEPTED;
    return 0;
}

static int access_cb(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt *ctxt, void *arg) {
    if (!radio_claim_phone(conn)) return BLE_ATT_ERR_INSUFFICIENT_RES;   /* the peer, or a replaced phone */

    if (attr == s_command_handle && ctxt->op == BLE_GATT_ACCESS_OP_WRITE_CHR) return on_command(conn, ctxt->om);
    if (ctxt->op != BLE_GATT_ACCESS_OP_READ_CHR) return BLE_ATT_ERR_UNLIKELY;

    /* NimBLE takes the whole value and serves long reads from it by offset. */
    int rc = BLE_ATT_ERR_UNLIKELY;
    if (attr == s_live_handle) {
        live_t live;
        taskENTER_CRITICAL(&s_lock);
        live = s_live;
        taskEXIT_CRITICAL(&s_lock);
        rc = os_mbuf_append(ctxt->om, &live, sizeof live);
    } else if (attr == s_status_handle) {
        static char text[RADIO_STATUS_MAX];   /* host task only */
        taskENTER_CRITICAL(&s_lock);
        memcpy(text, s_status, sizeof text);
        taskEXIT_CRITICAL(&s_lock);
        rc = os_mbuf_append(ctxt->om, text, strlen(text));
    } else if (attr == s_board_handle) {
        char addr[18];
        radio_address(addr, sizeof addr);
        rc = os_mbuf_append(ctxt->om, addr, strlen(addr));
    }
    return rc == 0 ? 0 : BLE_ATT_ERR_INSUFFICIENT_RES;
}

int app_service_register(const radio_config_t *cfg) {
    s_cfg = *cfg;
    int rc = ble_gatts_count_cfg(SERVICES);
    if (rc == 0) rc = ble_gatts_add_svcs(SERVICES);
    return rc;
}

bool app_service_on_subscribe(uint16_t conn, uint16_t attr, bool notify) {
    if (attr != s_live_handle && attr != s_command_handle) return false;
    if (!radio_claim_phone(conn)) {
        ble_gap_terminate(conn, BLE_ERR_REM_USER_CONN_TERM);
        return true;
    }
    taskENTER_CRITICAL(&s_lock);
    if (attr == s_live_handle) s_live_notify = notify;
    if (attr == s_command_handle) s_command_notify = notify;
    taskEXIT_CRITICAL(&s_lock);
    return true;
}

void app_service_attach(uint16_t conn) {
    taskENTER_CRITICAL(&s_lock);
    s_phone = conn;
    s_live_notify = s_command_notify = false;
    taskEXIT_CRITICAL(&s_lock);
    if (s_cfg.on_app_state) s_cfg.on_app_state(true, s_cfg.ctx);
}

void app_service_detach(uint16_t conn) {
    taskENTER_CRITICAL(&s_lock);
    const bool ours = s_phone == conn;
    if (ours) {
        s_phone = BLE_HS_CONN_HANDLE_NONE;
        s_live_notify = s_command_notify = false;
    }
    taskEXIT_CRITICAL(&s_lock);
    if (ours && s_cfg.on_app_state) s_cfg.on_app_state(false, s_cfg.ctx);
}

/* ---- from the app task ------------------------------------------------------------- */

bool radio_app_connected(void) {
    taskENTER_CRITICAL(&s_lock);
    const bool connected = s_phone != BLE_HS_CONN_HANDLE_NONE;
    taskEXIT_CRITICAL(&s_lock);
    return connected;
}

static void notify(uint16_t conn, uint16_t attr, const void *data, size_t len) {
    struct os_mbuf *om = ble_hs_mbuf_from_flat(data, len);
    if (om) ble_gatts_notify_custom(conn, attr, om);   /* takes the mbuf, also on failure */
}

void radio_app_publish(const radio_live_t *in) {
    live_t live = {
        .proto = APP_PROTO,
        .flags = (in->a_online ? LIVE_A_ONLINE : 0) | (in->b_online ? LIVE_B_ONLINE : 0) |
                 (in->a_stable ? LIVE_A_STABLE : 0) | (in->b_stable ? LIVE_B_STABLE : 0) |
                 (in->hold ? LIVE_HOLD : 0) | (in->busy ? LIVE_BUSY : 0) |
                 (radio_peer_linked() ? LIVE_LINKED : 0) | (in->cal_mode ? LIVE_CAL_MODE : 0),
        .belt = (uint8_t)radio_belt(),
        .reserved = 0,
        .a_n = in->a_n,
        .b_n = in->b_n,
        .target_min_n = in->target_min_n,
        .target_max_n = in->target_max_n,
    };
    taskENTER_CRITICAL(&s_lock);
    s_live = live;
    const uint16_t conn = s_phone;
    const bool send = s_live_notify;
    taskEXIT_CRITICAL(&s_lock);
    if (send && conn != BLE_HS_CONN_HANDLE_NONE) notify(conn, s_live_handle, &live, sizeof live);
}

void radio_app_reply(uint32_t token, bool ok) {
    const uint16_t conn = (uint16_t)(token >> 8);
    const reply_t r = {.seq = (uint8_t)token, .result = ok ? 1 : 2};
    taskENTER_CRITICAL(&s_lock);
    const bool send = s_phone == conn && s_command_notify;
    taskEXIT_CRITICAL(&s_lock);
    if (send) notify(conn, s_command_handle, &r, sizeof r);
}

void radio_app_set_status(const char *text) {
    taskENTER_CRITICAL(&s_lock);
    strlcpy(s_status, text, sizeof s_status);
    taskEXIT_CRITICAL(&s_lock);
}
