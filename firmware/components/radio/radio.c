#include "radio.h"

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
#include "radio_internal.h"
#include "services/gap/ble_svc_gap.h"
#include "services/gatt/ble_svc_gatt.h"

static const char *TAG = "radio";

/* ---- peer wire format -------------------------------------------------------------- */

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
 * Linked, the boards stop scanning. Each keeps advertising every 417.5 ms for the phone, also
 * while one is connected, so a phone can always reconnect (see radio_claim_phone). Not a multiple of the 100 ms connection interval: at 1000 ms every advertising
 * event fell on the same slot of the peer link's connection events, the controller kept
 * deferring it, and a phone took from 15 s to over a minute to find and connect to the board. Connections (peer and phone) wake the radio every 100 ms (the boards publish at
 * the HX711's 10 samples/s) and it modem-sleeps in between (sdkconfig.defaults). */
#define FAST_PHASE_MS    30000
#define FAST_ADV_ITVL    BLE_GAP_ADV_ITVL_MS(100)
#define SLOW_ADV_ITVL    BLE_GAP_ADV_ITVL_MS(300)
#define APP_ADV_ITVL     668                          /* 0.625 ms units: 417.5 ms */
#define SCAN_WINDOW      BLE_GAP_SCAN_WIN_MS(320)    /* > SLOW_ADV_ITVL + 10 ms */
#define FAST_SCAN_ITVL   BLE_GAP_SCAN_ITVL_MS(1000)
#define SLOW_SCAN_ITVL   BLE_GAP_SCAN_ITVL_MS(10000)
#define CONN_ITVL        BLE_GAP_CONN_ITVL_MS(100)
#define PHONE_ITVL_MIN   BLE_GAP_CONN_ITVL_MS(50)
#define CONN_SUPERVISION 400                          /* 10 ms units: 4 s */
#define CONNECT_TIMEOUT  3000                         /* ms */

/* ---- GATT: peer service ------------------------------------------------------------ */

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

static radio_config_t s_cfg;
static uint8_t s_adv_tag[6];          /* manufacturer data: 0xFFFF (no company) "HX2" group */
static uint8_t s_own_addr_type;
static uint8_t s_own_addr[6];
static radio_stats_t s_stats;
static volatile char s_belt = 'A';
static bool s_running;                 /* radio_init succeeded */

/* Peer link state, written by the host task, read by publishers on other tasks. */
static portMUX_TYPE s_lock = portMUX_INITIALIZER_UNLOCKED;
static struct {
    uint16_t conn;             /* BLE_HS_CONN_HANDLE_NONE when there is no peer connection */
    bool     central;
    bool     connecting;
    uint16_t peer_val_handle;  /* central: peer's characteristic value */
    bool     ready;            /* data can flow both ways */
} s_link = {.conn = BLE_HS_CONN_HANDLE_NONE};

/* Every connection, host task only. A connection we initiated is the peer. One that came in is
 * classified by what it touches: the peer characteristic (the other board) or the app service
 * (the phone). */
typedef enum { ROLE_FREE, ROLE_UNKNOWN, ROLE_PEER, ROLE_PHONE, ROLE_CLOSING } role_t;
#define MAX_CONNS CONFIG_BT_NIMBLE_MAX_CONNECTIONS
static struct { uint16_t conn; role_t role; } s_conns[MAX_CONNS];

/* Discovery and advertising, host task only. */
static bool s_slow;                     /* slow discovery phase */
static struct ble_npl_callout s_phase_timer;
static struct ble_npl_event s_refresh_event;   /* name changed: restart advertising */
static bool s_adv_stale;                /* advertised data out of date */
static uint16_t s_adv_itvl;             /* interval of the running advertising */
static uint16_t s_scan_itvl;            /* interval of the running scan */

static int gap_event(struct ble_gap_event *ev, void *arg);

static uint16_t peer_conn(void) {
    taskENTER_CRITICAL(&s_lock);
    const uint16_t conn = s_link.conn;
    taskEXIT_CRITICAL(&s_lock);
    return conn;
}

static bool connecting(void) {
    taskENTER_CRITICAL(&s_lock);
    const bool busy = s_link.connecting;
    taskEXIT_CRITICAL(&s_lock);
    return busy;
}

static void set_ready(bool ready) {
    taskENTER_CRITICAL(&s_lock);
    const bool changed = s_link.ready != ready;
    s_link.ready = ready;
    taskEXIT_CRITICAL(&s_lock);
    if (changed && s_cfg.on_link_state) s_cfg.on_link_state(ready, s_cfg.ctx);
}

static int conn_find(uint16_t conn) {
    for (int i = 0; i < MAX_CONNS; ++i) {
        if (s_conns[i].role != ROLE_FREE && s_conns[i].conn == conn) return i;
    }
    return -1;
}

static void conn_add(uint16_t conn, role_t role) {
    for (int i = 0; i < MAX_CONNS; ++i) {
        if (s_conns[i].role == ROLE_FREE) {
            s_conns[i].conn = conn;
            s_conns[i].role = role;
            return;
        }
    }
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

/* Only the peer writes here, and only after it subscribed (which made it the peer). */
static int chr_access(uint16_t conn, uint16_t attr, struct ble_gatt_access_ctxt *ctxt, void *arg) {
    if (ctxt->op != BLE_GATT_ACCESS_OP_WRITE_CHR || conn != peer_conn()) return BLE_ATT_ERR_WRITE_NOT_PERMITTED;
    uint8_t buf[sizeof(packet_t)];
    uint16_t len = 0;
    if (ble_hs_mbuf_to_flat(ctxt->om, buf, sizeof buf, &len) == 0) handle_packet(buf, len);
    return 0;
}

/* ---- advertising and scanning ------------------------------------------------------ */

/* Advert (18 of 31 bytes): flags, the HX2 tag (manufacturer data) and the name, so that the
 * peer and the browser's device chooser both find everything in the advert itself. A scanner
 * that never gets the scan response (Windows' did not, and Chrome then listed the boards as
 * "Unknown device") still sees "HX2 A". The 128-bit service UUID goes in the scan response. */
static int set_adv_data(void) {
    const char *name = ble_svc_gap_device_name();
    struct ble_hs_adv_fields f = {0};
    f.flags = BLE_HS_ADV_F_DISC_GEN | BLE_HS_ADV_F_BREDR_UNSUP;
    f.mfg_data = s_adv_tag;
    f.mfg_data_len = sizeof s_adv_tag;
    f.name = (const uint8_t *)name;
    f.name_len = (uint8_t)strlen(name);
    f.name_is_complete = 1;
    int rc = ble_gap_adv_set_fields(&f);
    if (rc != 0) return rc;

    struct ble_hs_adv_fields r = {0};
    r.uuids128 = &SVC_UUID;
    r.num_uuids128 = 1;
    r.uuids128_is_complete = 1;
    return ble_gap_adv_rsp_set_fields(&r);
}

static void start_advertising(uint16_t itvl) {
    int rc = 0;
    if (s_adv_stale) {
        rc = set_adv_data();
        if (rc == 0) s_adv_stale = false;
    }
    if (rc == 0) {
        struct ble_gap_adv_params p = {0};
        p.conn_mode = BLE_GAP_CONN_MODE_UND;
        p.disc_mode = BLE_GAP_DISC_MODE_GEN;
        p.itvl_min = p.itvl_max = itvl;
        rc = ble_gap_adv_start(s_own_addr_type, NULL, BLE_HS_FOREVER, &p, gap_event, NULL);
    }
    if (rc == 0) {
        s_adv_itvl = itvl;
    } else {
        ESP_LOGW(TAG, "advertising failed: %d", rc);
    }
}

static void start_scan(uint16_t itvl) {
    struct ble_gap_disc_params d = {0};
    d.itvl = itvl;
    d.window = SCAN_WINDOW;
    d.passive = 1;
    d.filter_duplicates = 1;
    const int rc = ble_gap_disc(s_own_addr_type, BLE_HS_FOREVER, &d, gap_event, NULL);
    if (rc == 0) {
        s_scan_itvl = itvl;
    } else {
        ESP_LOGW(TAG, "scan failed: %d", rc);
    }
}

/* Bring advertising and scanning in line with the state. Call after anything changes:
 *   no peer:  advertise and scan, at the discovery phase's timing
 *   peer:     advertise for the phone, no scan
 * While connecting to the peer, neither (connect_to stopped both). */
static void update_radio(void) {
    if (connecting()) return;
    const bool peer = peer_conn() != BLE_HS_CONN_HANDLE_NONE;

    const uint16_t scan_itvl = s_slow ? SLOW_SCAN_ITVL : FAST_SCAN_ITVL;
    if (peer) {
        ble_gap_disc_cancel();
    } else if (!ble_gap_disc_active() || s_scan_itvl != scan_itvl) {
        ble_gap_disc_cancel();
        start_scan(scan_itvl);
    }

    const uint16_t adv_itvl = peer ? APP_ADV_ITVL : s_slow ? SLOW_ADV_ITVL : FAST_ADV_ITVL;
    if (!ble_gap_adv_active() || s_adv_itvl != adv_itvl || s_adv_stale) {
        ble_gap_adv_stop();
        start_advertising(adv_itvl);
    }
}

/* Start over in the fast phase (boot, link lost); the timer drops to the slow one. */
static void restart_discovery(void) {
    s_slow = false;
    ble_npl_callout_reset(&s_phase_timer, ble_npl_time_ms_to_ticks32(FAST_PHASE_MS));
    update_radio();
}

static void on_phase_timer(struct ble_npl_event *ev) {
    (void)ev;
    s_slow = true;
    update_radio();
}

static void on_refresh(struct ble_npl_event *ev) {
    (void)ev;
    char name[8];
    snprintf(name, sizeof name, "HX2 %c", s_belt);
    ble_svc_gap_device_name_set(name);
    s_adv_stale = true;
    update_radio();
}

/* ---- peer discovery and connection ------------------------------------------------- */

/* The peer scans passively, so it only sees the advert: the tag ("HX2" and the group) is the match. */
static bool is_hx2_advert(const struct ble_hs_adv_fields *f) {
    return f->mfg_data_len == sizeof s_adv_tag && memcmp(f->mfg_data, s_adv_tag, sizeof s_adv_tag) == 0;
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
        update_radio();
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

static void set_peer(uint16_t conn, bool central) {
    taskENTER_CRITICAL(&s_lock);
    s_link.conn = conn;
    s_link.central = central;
    s_link.peer_val_handle = 0;
    taskEXIT_CRITICAL(&s_lock);
    ble_npl_callout_stop(&s_phase_timer);
}

/* An incoming connection subscribed to the peer characteristic: it is the other board. */
static void on_peer_subscribe(uint16_t conn, bool notify) {
    const int i = conn_find(conn);
    if (i < 0) return;
    if (s_conns[i].role == ROLE_UNKNOWN && notify && peer_conn() == BLE_HS_CONN_HANDLE_NONE) {
        s_conns[i].role = ROLE_PEER;
        set_peer(conn, false);
        update_radio();
    }
    if (s_conns[i].role == ROLE_PEER) set_ready(notify);
}

bool radio_claim_phone(uint16_t conn) {
    const int i = conn_find(conn);
    if (i < 0) return false;
    if (s_conns[i].role == ROLE_PHONE) return true;
    if (s_conns[i].role != ROLE_UNKNOWN) return false;

    /* The newest phone wins. An older phone connection is usually stale: the page was reloaded or
     * closed, and the phone's OS keeps the link open for a while after the page let go of it. */
    for (int j = 0; j < MAX_CONNS; ++j) {
        if (s_conns[j].role == ROLE_PHONE) {
            s_conns[j].role = ROLE_CLOSING;
            ble_gap_terminate(s_conns[j].conn, BLE_ERR_REM_USER_CONN_TERM);
        }
    }
    s_conns[i].role = ROLE_PHONE;
    ++s_stats.app_connects;
    /* The phone picks the interval; ask for the same pace as the peer link (10 updates/s). */
    const struct ble_gap_upd_params up = {
        .itvl_min = PHONE_ITVL_MIN,
        .itvl_max = CONN_ITVL,
        .latency = 0,
        .supervision_timeout = CONN_SUPERVISION,
        .min_ce_len = 0,
        .max_ce_len = 0,
    };
    ble_gap_update_params(conn, &up);
    app_service_attach(conn);
    update_radio();
    return true;
}

static int gap_event(struct ble_gap_event *ev, void *arg) {
    switch (ev->type) {
    case BLE_GAP_EVENT_DISC: {
        ++s_stats.adverts_seen;
        if (peer_conn() != BLE_HS_CONN_HANDLE_NONE || connecting()) return 0;
        struct ble_hs_adv_fields f;
        if (ble_hs_adv_parse_fields(&f, ev->disc.data, ev->disc.length_data) != 0 || !is_hx2_advert(&f)) return 0;
        ++s_stats.peers_seen;
        if (we_initiate(&ev->disc.addr)) connect_to(&ev->disc.addr);
        return 0;
    }

    case BLE_GAP_EVENT_CONNECT: {
        struct ble_gap_conn_desc desc;
        const bool ok = ev->connect.status == 0 && ble_gap_conn_find(ev->connect.conn_handle, &desc) == 0;
        const bool central = ok && desc.role == BLE_GAP_ROLE_MASTER;
        if (central || ev->connect.status != 0) {   /* the outcome of our connect_to */
            taskENTER_CRITICAL(&s_lock);
            s_link.connecting = false;
            taskEXIT_CRITICAL(&s_lock);
        }
        if (!ok) {
            if (ev->connect.status != 0) ++s_stats.failures;
            update_radio();
            return 0;
        }
        if (central) {
            conn_add(ev->connect.conn_handle, ROLE_PEER);
            set_peer(ev->connect.conn_handle, true);
            ble_gattc_disc_chrs_by_uuid(ev->connect.conn_handle, 1, 0xFFFF, &CHR_UUID.u, on_chr, NULL);
        } else {
            conn_add(ev->connect.conn_handle, ROLE_UNKNOWN);   /* the peer or a phone: see subscribe */
        }
        update_radio();   /* advertising stopped with the connection */
        return 0;
    }

    case BLE_GAP_EVENT_DISCONNECT: {
        const uint16_t conn = ev->disconnect.conn.conn_handle;
        const int i = conn_find(conn);
        const role_t role = i >= 0 ? s_conns[i].role : ROLE_FREE;
        if (i >= 0) s_conns[i].role = ROLE_FREE;
        if (conn == peer_conn()) {
            taskENTER_CRITICAL(&s_lock);
            s_link.conn = BLE_HS_CONN_HANDLE_NONE;
            s_link.peer_val_handle = 0;
            taskEXIT_CRITICAL(&s_lock);
            set_ready(false);
            restart_discovery();
            return 0;
        }
        if (role == ROLE_PHONE) app_service_detach(conn);
        update_radio();
        return 0;
    }

    case BLE_GAP_EVENT_SUBSCRIBE:
        if (ev->subscribe.attr_handle == s_local_val_handle) {
            on_peer_subscribe(ev->subscribe.conn_handle, ev->subscribe.cur_notify);
        } else {
            app_service_on_subscribe(ev->subscribe.conn_handle, ev->subscribe.attr_handle,
                                     ev->subscribe.cur_notify);
        }
        return 0;

    case BLE_GAP_EVENT_NOTIFY_RX: {
        if (ev->notify_rx.conn_handle != peer_conn()) return 0;
        uint8_t buf[sizeof(packet_t)];
        uint16_t len = 0;
        if (ble_hs_mbuf_to_flat(ev->notify_rx.om, buf, sizeof buf, &len) == 0) handle_packet(buf, len);
        return 0;
    }

    case BLE_GAP_EVENT_DISC_COMPLETE:
    case BLE_GAP_EVENT_ADV_COMPLETE:
        update_radio();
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
    s_adv_stale = true;
    restart_discovery();
}

static void on_reset(int reason) { ESP_LOGW(TAG, "host reset: %d", reason); }

static void host_task(void *param) {
    nimble_port_run();   /* returns only after nimble_port_stop() */
    nimble_port_freertos_deinit();
}

esp_err_t radio_init(const radio_config_t *cfg, char belt) {
    s_cfg = *cfg;
    s_belt = belt;
    const uint8_t tag[6] = {0xFF, 0xFF, 'H', 'X', '2', cfg->group};
    memcpy(s_adv_tag, tag, sizeof tag);

    ESP_RETURN_ON_ERROR(nimble_port_init(), TAG, "NimBLE init");
    /* Lowest TX power (-24 dBm): the boards are under a metre apart, the phone is in the hand.
     * Covers advertising, scanning and connections (DEFAULT applies to every state not set on
     * its own). */
    ESP_RETURN_ON_ERROR(esp_ble_tx_power_set(ESP_BLE_PWR_TYPE_DEFAULT, ESP_PWR_LVL_N24), TAG, "TX power");

    ble_npl_callout_init(&s_phase_timer, nimble_port_get_dflt_eventq(), on_phase_timer, NULL);
    ble_npl_event_init(&s_refresh_event, on_refresh, NULL);
    ble_hs_cfg.sync_cb = on_sync;
    ble_hs_cfg.reset_cb = on_reset;

    ble_svc_gap_init();
    ble_svc_gatt_init();
    ESP_RETURN_ON_FALSE(ble_gatts_count_cfg(SERVICES) == 0, ESP_FAIL, TAG, "GATT count");
    ESP_RETURN_ON_FALSE(ble_gatts_add_svcs(SERVICES) == 0, ESP_FAIL, TAG, "GATT add");
    ESP_RETURN_ON_FALSE(app_service_register(cfg) == 0, ESP_FAIL, TAG, "app service");
    char name[8];
    snprintf(name, sizeof name, "HX2 %c", belt);
    ble_svc_gap_device_name_set(name);

    nimble_port_freertos_init(host_task);
    s_running = true;
    return ESP_OK;
}

void radio_set_belt(char belt) {
    if (belt == s_belt) return;
    s_belt = belt;
    if (s_running) ble_npl_eventq_put(nimble_port_get_dflt_eventq(), &s_refresh_event);
}

char radio_belt(void) { return s_belt; }

void radio_address(char *buf, size_t len) {
    /* NimBLE keeps addresses little-endian; print in the usual big-endian order */
    snprintf(buf, len, "%02x:%02x:%02x:%02x:%02x:%02x", s_own_addr[5], s_own_addr[4], s_own_addr[3],
             s_own_addr[2], s_own_addr[1], s_own_addr[0]);
}

radio_stats_t radio_stats(void) { return s_stats; }

void radio_peer_publish(char belt, float tension_n, bool stable) {
    const packet_t p = {PKT_MAGIC, PKT_PROTO, s_cfg.group, MSG_READING, (uint8_t)belt,
                        stable ? FLAG_STABLE : 0, tension_n, 0.0f};
    send_packet(&p);
}

void radio_peer_request_tare(char belt) {
    const packet_t p = {PKT_MAGIC, PKT_PROTO, s_cfg.group, MSG_TARE, (uint8_t)belt, 0, 0.0f, 0.0f};
    send_packet(&p);
}

void radio_peer_send_target(float min_n, float max_n) {
    const packet_t p = {PKT_MAGIC, PKT_PROTO, s_cfg.group, MSG_TARGET, '*', 0, min_n, max_n};
    send_packet(&p);
}

bool radio_peer_linked(void) {
    taskENTER_CRITICAL(&s_lock);
    const bool ready = s_link.ready;
    taskEXIT_CRITICAL(&s_lock);
    return ready;
}
