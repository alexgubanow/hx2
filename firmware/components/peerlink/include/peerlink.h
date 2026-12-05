#pragma once
// BLE link between the two HX2 boards (NimBLE host).
//
// Both boards advertise the HX2 service (group number in the manufacturer data) and scan
// at a low duty cycle. When they see each other, the board with the lower BLE address
// connects as central; the other stays peripheral. Both then stop advertising and scanning,
// and the radio only wakes for connection events (50..100 ms interval, modem sleep between).
// Readings and tare requests go both ways over one characteristic: the central writes
// without response, the peripheral notifies.
//
// Callbacks run in the NimBLE host task: keep them short (post to a queue).

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    uint8_t group;   // only boards with the same group link up
    void (*on_peer_reading)(char belt, float tension_n, bool stable, void *ctx);
    void (*on_peer_tare)(char belt, void *ctx);          // belt: 'A', 'B' or '*'
    void (*on_peer_target)(float min_n, float max_n, void *ctx);
    void (*on_link_state)(bool linked, void *ctx);
    void *ctx;
} peerlink_config_t;

typedef struct {
    uint32_t adverts_seen;   // all BLE adverts heard while scanning
    uint32_t peers_seen;     // adverts from an HX2 board in our group
    uint32_t connects;       // connection attempts we initiated
    uint32_t failures;       // failed connects / discoveries
} peerlink_stats_t;

esp_err_t peerlink_init(const peerlink_config_t *cfg);
void peerlink_publish(char belt, float tension_n, bool stable);
void peerlink_request_tare(char belt);
void peerlink_send_target(float min_n, float max_n);   // target tension range, for both boards
bool peerlink_is_linked(void);
void peerlink_address(char *buf, size_t len);   // "aa:bb:cc:dd:ee:ff"
peerlink_stats_t peerlink_stats(void);

#ifdef __cplusplus
}
#endif
