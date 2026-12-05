#pragma once
// The app task's inbox. Every input (HX711 samples, the peer board, the button, console
// commands) arrives here as an Event, so all application state lives in one task and
// needs no locking.

#include <cstdint>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

namespace hx2 {

enum class CommandId : uint8_t {
    SetBelt,       // belt
    Tare,          // belt: 'A', 'B' or '*'
    CalForce,      // value: known nose force, N
    CalTension,    // value: known belt tension, N
    SetGeometry,   // value: span mm, value2: deflection mm
    SetTarget,     // value: range min N, value2: range max N (both boards, saved)
    Show,
    Save,
    Load,
    Stream,
};

// Console command. The console task blocks until the app calls finish().
struct Command {
    CommandId    id;
    char         belt;
    float        value;
    float        value2;
    TaskHandle_t reply_to;   // gets xTaskNotify(1 = ok, 2 = failed)

    void finish(bool ok) const;
};

struct Event {
    enum class Type : uint8_t {
        Sample,        // sample: new HX711 conversion
        PeerReading,   // peer: reading from the other board
        PeerTare,      // belt: the other board asks us to tare
        PeerTarget,    // target: the other board set the target range
        LinkState,     // linked
        ButtonShort,
        ButtonLong,
        Command,       // command
    };

    Type type;
    union {
        struct { int32_t raw; uint32_t ms; } sample;
        struct { char belt; bool stable; float tension_n; } peer;
        struct { float min_n, max_n; } target;
        char    belt;
        bool    linked;
        Command command;
    };
};

namespace events {

void init();
bool post(const Event& e, TickType_t wait = 0);
bool receive(Event& e, TickType_t wait);

}  // namespace events

uint32_t now_ms();

}  // namespace hx2
