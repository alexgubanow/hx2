#pragma once
// Between radio.c (host, GAP, connections, peer link) and app_service.c (the phone's GATT service).
// Everything here runs in the NimBLE host task unless noted.

#include <stdbool.h>
#include <stdint.h>
#include "radio.h"

/* radio.c */
bool radio_claim_phone(uint16_t conn);   /* this connection is the phone (replaces an older one); false: it can't be */
char radio_belt(void);                   /* any task */

/* app_service.c */
int  app_service_register(const radio_config_t *cfg);   /* before the host starts */
bool app_service_on_subscribe(uint16_t conn, uint16_t attr, bool notify);   /* false: not ours */
void app_service_attach(uint16_t conn);
void app_service_detach(uint16_t conn);
