#pragma once
// BLE for HX2 (NimBLE host): the link to the other board, and the phone app.
//
// Peer link. Both boards advertise their name ("HX2 A") and an HX2 tag with the group number
// (manufacturer data), and scan at a low duty cycle. When they see each other, the board with the lower BLE address
// connects as central; the other stays peripheral. Readings, tare requests and the target range
// go both ways over one characteristic: the central writes without response, the peripheral
// notifies. Linked, the boards stop scanning.
//
// Phone app. Either board accepts one phone (Web Bluetooth page, app/index.html) on a second
// GATT service: live readings of both belts, commands, a status text. Wire format: the comment
// at the top of app_service.c. A linked board keeps advertising for the phone; a new phone
// connection replaces the old one.
//
// Callbacks run in the NimBLE host task: keep them short (post to a queue).

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

/* A command from the phone. Answer it with radio_app_reply(token, ok), from any task. */
typedef enum {
    RADIO_APP_OP_TARE = 1,         /* belt: 'A', 'B' or '*' */
    RADIO_APP_OP_HOLD = 2,         /* value: 1 = freeze the display, 0 = live */
    RADIO_APP_OP_SET_TARGET = 3,   /* value: range min N, value2: range max N (both boards, saved) */
    RADIO_APP_OP_SET_BELT = 4,     /* belt: 'A' or 'B', this board's probe */
    RADIO_APP_OP_CAL_FORCE = 5,    /* value: known force on the probe's nose, N */
    RADIO_APP_OP_CAL_TENSION = 6,  /* value: known belt tension, N */
    RADIO_APP_OP_SET_GEOMETRY = 7, /* value: span mm, value2: deflection mm */
    RADIO_APP_OP_SAVE = 8,         /* belt letter and calibration to flash */
    RADIO_APP_OP_STATUS = 9,       /* refresh the status text (radio_app_set_status) */
    RADIO_APP_OP_CAL_MODE = 10,    /* value: 1 = this board's belt shows nose force in grams, 0 = tension */
    RADIO_APP_OP_CAL_RESET = 11,   /* calibration back to defaults, tare offset kept; saved */
} radio_app_op_t;

typedef struct {
    radio_app_op_t op;
    char     belt;
    float    value;
    float    value2;
    uint32_t token;   /* pass to radio_app_reply */
} radio_app_cmd_t;

/* What the phone shows, sent at most every display frame while a phone listens. */
typedef struct {
    bool  a_online, b_online;
    bool  a_stable, b_stable;
    bool  hold;   /* the values are frozen */
    bool  busy;   /* tare or calibration capture running */
    bool  cal_mode;   /* this board's belt value is the force on its probe's nose, in grams */
    float a_n, b_n;
    float target_min_n, target_max_n;
} radio_live_t;

typedef struct {
    uint8_t group;   /* only boards with the same group link up */
    void (*on_peer_reading)(char belt, float tension_n, bool stable, void *ctx);
    void (*on_peer_tare)(char belt, void *ctx);          /* belt: 'A', 'B' or '*' */
    void (*on_peer_target)(float min_n, float max_n, void *ctx);
    void (*on_link_state)(bool linked, void *ctx);
    /* false: not accepted (queue full); the phone gets a GATT error */
    bool (*on_app_command)(const radio_app_cmd_t *cmd, void *ctx);
    void (*on_app_state)(bool connected, void *ctx);
    void *ctx;
} radio_config_t;

typedef struct {
    uint32_t adverts_seen;   /* all BLE adverts heard while scanning */
    uint32_t peers_seen;     /* adverts from an HX2 board in our group */
    uint32_t connects;       /* connection attempts we initiated */
    uint32_t failures;       /* failed connects / discoveries */
    uint32_t app_connects;   /* phone connections */
} radio_stats_t;

esp_err_t radio_init(const radio_config_t *cfg, char belt);
void radio_set_belt(char belt);   /* advertised name "HX2 A" / "HX2 B" */
void radio_address(char *buf, size_t len);   /* "aa:bb:cc:dd:ee:ff" */
radio_stats_t radio_stats(void);

/* Peer link */
void radio_peer_publish(char belt, float tension_n, bool stable);
void radio_peer_request_tare(char belt);
void radio_peer_send_target(float min_n, float max_n);
bool radio_peer_linked(void);

/* Phone app */
bool radio_app_connected(void);
void radio_app_publish(const radio_live_t *live);
void radio_app_reply(uint32_t token, bool ok);
void radio_app_set_status(const char *text);   /* up to RADIO_STATUS_MAX - 1 bytes */

#define RADIO_STATUS_MAX 512

#ifdef __cplusplus
}
#endif
