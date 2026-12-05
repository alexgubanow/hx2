#include "peerlink.h"

#include <stdio.h>
#include <string.h>

#include "esp_bt.h"
#include "esp_check.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "host/ble_hs.h"
#include "host/util/util.h"
#include "nimble/nimble_port.h"
#include "nimble/nimble_port_freertos.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

static const char *TAG = "peerlink";

/* ---- wire format ------------------------------------------------------------------- */

#define PKT_MAGIC 0x52325848u   /* "HX2R" */
#define PKT_PROTO 2             /* bump when packet_t changes */

enum { MSG_READING = 1, MSG_TARE = 2, MSG_TARGET = 3 };
enum { FLAG_STABLE = 1 };

typedef struct __attribute__((packed)) {
    uint32_t magic;
    uint8_t  proto;
    uint8_t  group;
    uint8_t  type;
    uint8_t  belt;      /* 'A', 'B'; '*' = both (tare) */
    uint8_t  flags;
    float    value;     /* reading: tension N; target: range min N */
    float    value2;    /* target: range max N */
} packet_t;

/* ---- timing ------------------------------------------------------------------------ */

/* Unlinked, both boards advertise and scan. Every scan window is longer than the longest
 * advertising interval of either phase (plus its 0..10 ms random delay), so any window hears
 * the peer if it is advertising, whichever phase each board is in. Discovery then takes at most
 * one scan interval of the board that connects. (With a window shorter than the advertising
 * interval and periods that are multiples of each other, the window can sit between the
 * peer's adverts for a long time: a 120 ms / 1 s scan against 500 ms adverts took ~30 s.)
 *   fast: the first 30 s after boot or link loss, link within ~1 s
 *   slow: after that (peer off or away), link within ~10 s; 3.2 % scan duty
 * Linked, the radio only wakes for connection events, every 100 ms (the boards publish at
 * the HX711's 10 samples/s), and modem-sleeps in between (sdkconfig.defaults). */
#define FAST_PHASE_MS    30000
#define FAST_ADV_ITVL    BLE_GAP_ADV_ITVL_MS(100)
#define SLOW_ADV_ITVL    BLE_GAP_ADV_ITVL_MS(300)
#define SCAN_WINDOW      BLE_GAP_SCAN_WIN_MS(320)    /* > SLOW_ADV_ITVL + 10 ms */
#define FAST_SCAN_ITVL   BLE_GAP_SCAN_ITVL_MS(1000)
#define SLOW_SCAN_ITVL   BLE_GAP_SCAN_ITVL_MS(10000)
#define CONN_ITVL        BLE_GAP_CONN_ITVL_MS(100)
#define CONN_SUPERVISION 400                          /* 10 ms units: 4 s */
#define CONNECT_TIMEOUT  3000                         /* ms */

/* ---- GATT -------------------------------------------------------------------------- */

/* 6e0f4c10-8c3a-4b8e-9d4e-48583200a001 / ...a002, little-endian byte order */
static const ble_uuid128_t SVC_UUID = BLE_UUID128_INIT(
    0x01, 0xa0, 0x00, 0x32, 0x58, 0x48, 0x4e, 0x9d, 0x8e, 0x4b, 0x3a, 0x8c, 0x10, 0x4c, 0x0f, 0x6e);
static const ble_uuid128_t CHR_UUID = BLE_UUID128_INIT(
    0x02, 0xa0, 0x00, 0x32, 0x58, 0x48, 0x4e, 0x9d, 0x8e, 0x4b, 0x3a, 0x8c, 0x10, 0x4c, 0x0f, 0x6e);

static uint16_t s_local_val_handle;
static int chr_access(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt *ctxt, void *arg);

static const struct ble_gatt_svc_def SERVICES[] = {
    {
        .type = BLE_GATT_SVC_TYPE_PRIMARY,
        .uuid = &SVC_UUID.u,
        .characteristics = (struct ble_gatt_chr_def[]){
            {
                .uuid = &CHR_UUID.u,
                .access_cb = chr_access,
                .flags = BLE_GATT_CHR_F_WRITE_NO_RSP | BLE_GATT_CHR_F_NOTIFY,
                .val_handle = &s_local_val_handle,
            },
            {0},
        },
    },
    {0},
};

/* ---- state ------------------------------------------------------------------------- */

static peerlink_config_t s_cfg;
static uint8_t s_adv_tag[6];          /* manufacturer data: 0xFFFF (no company) "HX2" group */
static uint8_t s_own_addr_type;
static uint8_t s_own_addr[6];
static peerlink_stats_t s_stats;

/* Connection state, written by the host task, read by publishers on other tasks. */
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static struct {
    uint16_t conn;             /* BLE_HS_CONN_HANDLE_NONE when unlinked */
    bool     central;
    bool     connecting;
    uint16_t peer_val_handle;  /* central: peer's characteristic value */
    bool     ready;            /* data can flow both ways */
} s_link = {.conn = BLE_HS_CONN_HANDLE_NONE};

static int gap_event(struct ble_gap_event *ev, void *arg);

static void set_ready(bool ready) {
    taskENTER_CRITICAL(&s_lock);
    const bool changed = s_link.ready != ready;
    s_link.ready = ready;
    taskEXIT_CRITICAL(&s_lock);
    if (changed && s_cfg.on_link_state) s_cfg.on_link_state(ready, s_cfg.ctx);
}

/* ---- packets ----------------------------------------------------------------------- */

static void handle_packet(const uint8_t *data, size_t len) {
    if (len != sizeof(packet_t)) return;
    packet_t p;
    memcpy(&p, data, sizeof p);
    if (p.magic != PKT_MAGIC || p.proto != PKT_PROTO || p.group != s_cfg.group) return;

    if (p.type == MSG_READING && (p.belt == 'A' || p.belt == 'B')) {
        if (s_cfg.on_peer_reading) s_cfg.on_peer_reading((char)p.belt, p.value, p.flags & FLAG_STABLE, s_cfg.ctx);
    } else if (p.type == MSG_TARE && (p.belt == 'A' || p.belt == 'B' || p.belt == '*')) {
        if (s_cfg.on_peer_tare) s_cfg.on_peer_tare((char)p.belt, s_cfg.ctx);
    } else if (p.type == MSG_TARGET && p.value > 0.0f && p.value2 >= p.value) {
        if (s_cfg.on_peer_target) s_cfg.on_peer_target(p.value, p.value2, s_cfg.ctx);
    }
}

static void send_packet(const packet_t *p) {
    taskENTER_CRITICAL(&s_lock);
    const uint16_t conn = s_link.conn;
    const bool central = s_link.central;
    const uint16_t peer = s_link.peer_val_handle;
    const bool ready = s_link.ready;
    taskEXIT_CRITICAL(&s_lock);
    if (!ready || conn == BLE_HS_CONN_HANDLE_NONE) return;

    if (central) {
        ble_gattc_write_no_rsp_flat(conn, peer, p, sizeof *p);
    } else {
        struct os_mbuf *om = ble_hs_mbuf_from_flat(p, sizeof *p);
        if (om) ble_gatts_notify_custom(conn, s_local_val_handle, om);
    }
}

static int chr_access(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt *ctxt, void *arg) {
    if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR) return BLE_ATT_ERR_UNLIKELY;
    uint8_t buf[sizeof(packet_t)];
    uint16_t len = 0;
    if (ble_hs_mbuf_to_flat(ctxt->om, buf, sizeof buf, &len) == 0) handle_packet(buf, len);
    return 0;
}

/* ---- discovery and connection ------------------------------------------------------ */

static bool is_linked_or_busy(void) {
    taskENTER_CRITICAL(&s_lock);
    const bool busy = s_link.conn != BLE_HS_CONN_HANDLE_NONE || s_link.connecting;
    taskEXIT_CRITICAL(&s_lock);
    return busy;
}

static bool s_slow;                         /* discovery phase, host task only */
static struct ble_npl_callout s_phase_timer;

static void start_advertising(void) {
    if (ble_gap_adv_active()) return;
    struct ble_hs_adv_fields f = {0};
    f.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    f.uuids128 = &SVC_UUID;
    f.num_uuids128 = 1;
    f.uuids128_is_complete = 1;
    f.mfg_data = s_adv_tag;
    f.mfg_data_len = sizeof s_adv_tag;
    int rc = ble_gap_adv_set_fields(&f);
    if (rc == 0) {
        struct ble_gap_adv_params p = {0};
        p.conn_mode = BLE_GAP_CONN_MODE_UND;
        p.disc_mode = BLE_GAP_DISC_MODE_GEN;
        p.itvl_min = p.itvl_max = s_slow ? SLOW_ADV_ITVL : FAST_ADV_ITVL;
        rc = ble_gap_adv_start(s_own_addr_type, NULL, BLE_HS_FOREVER, &p, gap_event, NULL);
    }
    if (rc != 0) ESP_LOGW(TAG, "advertising failed: %d", rc);
}

static void start_scan(void) {
    if (ble_gap_disc_active()) return;
    struct ble_gap_disc_params d = {0};
    d.itvl = s_slow ? SLOW_SCAN_ITVL : FAST_SCAN_ITVL;
    d.window = SCAN_WINDOW;
    d.passive = 1;
    d.filter_duplicates = 1;
    const int rc = ble_gap_disc(s_own_addr_type, BLE_HS_FOREVER, &d, gap_event, NULL);
    if (rc != 0) ESP_LOGW(TAG, "scan failed: %d", rc);
}

/* Unlinked: be discoverable and look for the peer, in the current phase. */
static void resume_discovery(void) {
    if (is_linked_or_busy()) return;
    start_advertising();
    start_scan();
}

/* Start over in the fast phase (boot, link lost); the timer drops to the slow one. */
static void restart_discovery(void) {
    s_slow = false;
    ble_npl_callout_reset(&s_phase_timer, ble_npl_time_ms_to_ticks32(FAST_PHASE_MS));
    resume_discovery();
}

static void on_phase_timer(struct ble_npl_event *ev) {
    (void)ev;
    s_slow = true;
    if (is_linked_or_busy()) return;
    ble_gap_disc_cancel();   /* restart both with the slow timing */
    ble_gap_adv_stop();
    resume_discovery();
}

static bool is_hx2_advert(const struct ble_hs_adv_fields *f) {
    if (f->mfg_data_len != sizeof s_adv_tag || memcmp(f->mfg_data, s_adv_tag, sizeof s_adv_tag) != 0) return false;
    for (int i = 0; i < f->num_uuids128; ++i) {
        if (ble_uuid_cmp(&f->uuids128[i].u, &SVC_UUID.u) == 0) return true;
    }
    return false;
}

/* Exactly one side initiates: both compare the same 6 address bytes. */
static bool we_initiate(const ble_addr_t *peer) { return memcmp(s_own_addr, peer->val, 6) < 0; }

static void connect_to(const ble_addr_t *peer) {
    ble_gap_disc_cancel();
    ble_gap_adv_stop();
    taskENTER_CRITICAL(&s_lock);
    s_link.connecting = true;
    taskEXIT_CRITICAL(&s_lock);
    ++s_stats.connects;
    const struct ble_gap_conn_params cp = {
        .scan_itvl = BLE_GAP_SCAN_ITVL_MS(30),
        .scan_window = BLE_GAP_SCAN_WIN_MS(30),
        .itvl_min = CONN_ITVL,
        .itvl_max = CONN_ITVL,
        .latency = 0,
        .supervision_timeout = CONN_SUPERVISION,
        .min_ce_len = 0,
        .max_ce_len = 0,
    };
    if (ble_gap_connect(s_own_addr_type, peer, CONNECT_TIMEOUT, &cp, gap_event, NULL) != 0) {
        ++s_stats.failures;
        taskENTER_CRITICAL(&s_lock);
        s_link.connecting = false;
        taskEXIT_CRITICAL(&s_lock);
        resume_discovery();
    }
}

static int on_subscribed(uint16_t conn, const struct ble_gatt_error *err, struct ble_gatt_attr *attr, void *arg) {
    if (err->status == 0) {
        set_ready(true);
    } else {
        ++s_stats.failures;
        ble_gap_terminate(conn, BLE_ERR_REM_USER_CONN_TERM);
    }
    return 0;
}

/* Central: find the peer's characteristic, then enable its notifications. Both boards run
 * this firmware, so the CCCD is the descriptor right after the value handle. */
static int on_chr(uint16_t conn, const struct ble_gatt_error *err, const struct ble_gatt_chr *chr, void *arg) {
    if (err->status == 0 && chr) {
        taskENTER_CRITICAL(&s_lock);
        s_link.peer_val_handle = chr->val_handle;
        taskEXIT_CRITICAL(&s_lock);
        return 0;
    }
    uint16_t val = 0;
    taskENTER_CRITICAL(&s_lock);
    val = s_link.peer_val_handle;
    taskEXIT_CRITICAL(&s_lock);
    if (err->status == BLE_HS_EDONE && val != 0) {
        static const uint8_t enable_notify[2] = {0x01, 0x00};
        if (ble_gattc_write_flat(conn, val + 1, enable_notify, sizeof enable_notify, on_subscribed, NULL) == 0) return 0;
    }
    ++s_stats.failures;
    ble_gap_terminate(conn, BLE_ERR_REM_USER_CONN_TERM);
    return 0;
}

static int gap_event(struct ble_gap_event *ev, void *arg) {
    switch (ev->type) {
    case BLE_GAP_EVENT_DISC: {
        ++s_stats.adverts_seen;
        if (is_linked_or_busy()) return 0;
        struct ble_hs_adv_fields f;
        if (ble_hs_adv_parse_fields(&f, ev->disc.data, ev->disc.length_data) != 0 || !is_hx2_advert(&f)) return 0;
        ++s_stats.peers_seen;
        if (we_initiate(&ev->disc.addr)) connect_to(&ev->disc.addr);
        return 0;
    }

    case BLE_GAP_EVENT_CONNECT: {
        taskENTER_CRITICAL(&s_lock);
        s_link.connecting = false;
        taskEXIT_CRITICAL(&s_lock);
        if (ev->connect.status != 0) {
            ++s_stats.failures;
            resume_discovery();
            return 0;
        }
        struct ble_gap_conn_desc desc;
        const bool central = ble_gap_conn_find(ev->connect.conn_handle, &desc) == 0 &&
                             desc.role == BLE_GAP_ROLE_MASTER;
        taskENTER_CRITICAL(&s_lock);
        s_link.conn = ev->connect.conn_handle;
        s_link.central = central;
        s_link.peer_val_handle = 0;
        taskEXIT_CRITICAL(&s_lock);
        ble_npl_callout_stop(&s_phase_timer);
        ble_gap_disc_cancel();
        ble_gap_adv_stop();
        if (central) ble_gattc_disc_chrs_by_uuid(ev->connect.conn_handle, 1, 0xFFFF, &CHR_UUID.u, on_chr, NULL);
        /* peripheral: ready once the central subscribes (BLE_GAP_EVENT_SUBSCRIBE) */
        return 0;
    }

    case BLE_GAP_EVENT_DISCONNECT:
        taskENTER_CRITICAL(&s_lock);
        s_link.conn = BLE_HS_CONN_HANDLE_NONE;
        s_link.peer_val_handle = 0;
        taskEXIT_CRITICAL(&s_lock);
        set_ready(false);
        restart_discovery();
        return 0;

    case BLE_GAP_EVENT_SUBSCRIBE:
        if (ev->subscribe.attr_handle == s_local_val_handle) set_ready(ev->subscribe.cur_notify);
        return 0;

    case BLE_GAP_EVENT_NOTIFY_RX: {
        uint8_t buf[sizeof(packet_t)];
        uint16_t len = 0;
        if (ble_hs_mbuf_to_flat(ev->notify_rx.om, buf, sizeof buf, &len) == 0) handle_packet(buf, len);
        return 0;
    }

    case BLE_GAP_EVENT_DISC_COMPLETE:
    case BLE_GAP_EVENT_ADV_COMPLETE:
        resume_discovery();
        return 0;

    default:
        return 0;
    }
}

/* ---- host ------------------------------------------------------------------------- */

static void on_sync(void) {
    ble_hs_util_ensure_addr(0);
    ble_hs_id_infer_auto(0, &s_own_addr_type);
    ble_hs_id_copy_addr(s_own_addr_type, s_own_addr, NULL);
    restart_discovery();
}

static void on_reset(int reason) { ESP_LOGW(TAG, "host reset: %d", reason); }

static void host_task(void *param) {
    nimble_port_run();   /* returns only after nimble_port_stop() */
    nimble_port_freertos_deinit();
}

esp_err_t peerlink_init(const peerlink_config_t *cfg) {
    s_cfg = *cfg;
    const uint8_t tag[6] = {0xFF, 0xFF, 'H', 'X', '2', cfg->group};
    memcpy(s_adv_tag, tag, sizeof tag);

    ESP_RETURN_ON_ERROR(nimble_port_init(), TAG, "NimBLE init");
    /* Lowest TX power (-24 dBm): the boards pair at under a metre. Covers advertising, scanning
     * and connections (DEFAULT applies to every state not set on its own). */
    ESP_RETURN_ON_ERROR(esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_DEFAULT, ESP_PWR_LVL_N24), TAG, "TX power");

    ble_npl_callout_init(&s_phase_timer, nimble_port_get_dflt_eventq(), on_phase_timer, NULL);
    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.reset_cb = on_reset;

    ble_svc_gap_init();
    ble_svc_gatt_init();
    ESP_RETURN_ON_FALSE(ble_gatts_count_cfg(SERVICES) == 0, ESP_FAIL, TAG, "GATT count");
    ESP_RETURN_ON_FALSE(ble_gatts_add_svcs(SERVICES) == 0, ESP_FAIL, TAG, "GATT add");
    ble_svc_gap_device_name_set("HX2");

    nimble_port_freertos_init(host_task);
    return ESP_OK;
}

void peerlink_publish(char belt, float tension_n, bool stable) {
    const packet_t p = {PKT_MAGIC, PKT_PROTO, s_cfg.group, MSG_READING, (uint8_t)belt,
                        stable ? FLAG_STABLE : 0, tension_n, 0.0f};
    send_packet(&p);
}

void peerlink_request_tare(char belt) {
    const packet_t p = {PKT_MAGIC, PKT_PROTO, s_cfg.group, MSG_TARE, (uint8_t)belt, 0, 0.0f, 0.0f};
    send_packet(&p);
}

void peerlink_send_target(float min_n, float max_n) {
    const packet_t p = {PKT_MAGIC, PKT_PROTO, s_cfg.group, MSG_TARGET, '*', 0, min_n, max_n};
    send_packet(&p);
}

bool peerlink_is_linked(void) {
    taskENTER_CRITICAL(&s_lock);
    const bool ready = s_link.ready;
    taskEXIT_CRITICAL(&s_lock);
    return ready;
}

void peerlink_address(char *buf, size_t len) {
    /* NimBLE keeps addresses little-endian; print in the usual big-endian order */
    snprintf(buf, len, "%02x:%02x:%02x:%02x:%02x:%02x", s_own_addr[5], s_own_addr[4], s_own_addr[3],
             s_own_addr[2], s_own_addr[1], s_own_addr[0]);
}

peerlink_stats_t peerlink_stats(void) { return s_stats; }
