#include "radio.h"
#include "config.h"
#include <NimBLEDevice.h>

// BLE link between two boards. Both advertise the HX2 service (with LINK_GROUP in the
// manufacturer data) and scan at a low duty cycle. When they see each other, the board
// with the lower BLE address connects (central), the other stays peripheral. After that
// both stop scanning and the radio only wakes for connection events (every 50..100 ms).
// Readings and tare requests go both ways over one characteristic: the central writes
// (without response), the peripheral notifies. Same Packet either way.

namespace {
constexpr uint32_t MAGIC = 0x52325848;  // "HX2R"
constexpr uint8_t  PROTO = 1;           // bump when Packet changes
enum : uint8_t { MSG_READING = 1, MSG_TARE = 2 };
enum : uint8_t { FLAG_STABLE = 1 };

struct __attribute__((packed)) Packet {
    uint32_t magic;
    uint8_t  proto;
    uint8_t  group;
    uint8_t  type;
    uint8_t  channel;   // 'A', 'B' ('*' for MSG_TARE = all)
    uint8_t  flags;
    float    tensionN;
};

const NimBLEUUID SVC_UUID("6e0f4c10-8c3a-4b8e-9d4e-48583200a001");
const NimBLEUUID CHR_UUID("6e0f4c10-8c3a-4b8e-9d4e-48583200a002");

// Manufacturer data: 0xFFFF (no company, for testing) + "HX2" + group.
std::string advTag() { return std::string("\xFF\xFFHX2", 5) + static_cast<char>(LINK_GROUP); }

// Connection: 50..100 ms interval (units of 1.25 ms), no slave latency, 4 s supervision timeout.
constexpr uint16_t CONN_MIN = 40, CONN_MAX = 80, CONN_LATENCY = 0, CONN_TIMEOUT = 400;
// While unlinked: advertise every 100 ms, scan 37 ms of every 307 ms (~12 % receiver duty).
// The periods must not be (near) multiples of each other: with advertising and scanning both
// at ~300 ms, the adverts kept landing outside the other board's scan window and the boards
// could go minutes without seeing each other. 100 vs 307 ms drifts through the window in a
// few cycles.
constexpr uint16_t ADV_INTERVAL = 160;   // 100 ms, units of 0.625 ms
constexpr uint16_t SCAN_INTERVAL_MS = 307, SCAN_WINDOW_MS = 37;

struct Slot {
    float    tensionN = 0;
    bool     stable = false;
    bool     valid = false;
    uint32_t atMs = 0;
};

// Written from the NimBLE host task, read from loop(): guard with a spinlock.
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
Slot slots[2];
volatile char tareReq = 0;

bool up = false;
NimBLEServer*               server = nullptr;
NimBLECharacteristic*       localChr = nullptr;    // we are peripheral: notify on this
NimBLEClient*               client = nullptr;
NimBLERemoteCharacteristic* remoteChr = nullptr;   // we are central: write to this

volatile bool peerSeen = false;                     // set by the scan callback
volatile uint32_t nAdv = 0, nMatch = 0, nTry = 0, nFail = 0;   // for `show`
NimBLEAddress peerAddr;

int slotIndex(uint8_t ch) { return ch == 'A' ? 0 : ch == 'B' ? 1 : -1; }

void handle(const uint8_t* data, size_t len) {
    if (len != sizeof(Packet)) return;
    Packet p;
    memcpy(&p, data, sizeof p);
    if (p.magic != MAGIC || p.proto != PROTO || p.group != LINK_GROUP) return;

    if (p.type == MSG_TARE) {
        if (p.channel == 'A' || p.channel == 'B' || p.channel == '*') tareReq = static_cast<char>(p.channel);
        return;
    }
    const int i = slotIndex(p.channel);
    if (p.type != MSG_READING || i < 0) return;
    portENTER_CRITICAL(&mux);
    slots[i].tensionN = p.tensionN;
    slots[i].stable = (p.flags & FLAG_STABLE) != 0;
    slots[i].valid = true;
    slots[i].atMs = millis();
    portEXIT_CRITICAL(&mux);
}

bool asPeripheral() { return server && server->getConnectedCount() > 0; }
bool asCentral() { return client && client->isConnected() && remoteChr; }

// Lower address connects. Both boards compare the same 6 bytes, so exactly one side wins.
bool weConnect(const NimBLEAddress& peer) {
    return memcmp(NimBLEDevice::getAddress().getNative(), peer.getNative(), 6) < 0;
}

class ChrCallbacks : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic* c) override {
        const NimBLEAttValue v = c->getValue();
        handle(v.data(), v.length());
    }
};

void onNotify(NimBLERemoteCharacteristic*, uint8_t* data, size_t len, bool) { handle(data, len); }

class ScanCallbacks : public NimBLEAdvertisedDeviceCallbacks {
    void onResult(NimBLEAdvertisedDevice* d) override {
        ++nAdv;
        if (!d->isAdvertisingService(SVC_UUID) || d->getManufacturerData() != advTag()) return;
        ++nMatch;
        if (peerSeen) return;
        peerAddr = d->getAddress();
        peerSeen = true;
    }
};

void startScan() {
    NimBLEScan* scan = NimBLEDevice::getScan();
    if (!scan->isScanning()) scan->start(0, nullptr, false);   // 0 = until stopped
}

void stopScan() {
    NimBLEScan* scan = NimBLEDevice::getScan();
    if (scan->isScanning()) scan->stop();
}

// Central side: connect to the peer, find the characteristic, subscribe to its notifications.
bool connectPeer() {
    if (!client) {
        client = NimBLEDevice::createClient();
        client->setConnectionParams(CONN_MIN, CONN_MAX, CONN_LATENCY, CONN_TIMEOUT);
        client->setConnectTimeout(3);   // seconds
    }
    remoteChr = nullptr;
    ++nTry;
    if (!client->connect(peerAddr)) { ++nFail; return false; }
    NimBLERemoteService* svc = client->getService(SVC_UUID);
    NimBLERemoteCharacteristic* chr = svc ? svc->getCharacteristic(CHR_UUID) : nullptr;
    if (!chr || !chr->canNotify() || !chr->subscribe(true, onNotify)) {
        ++nFail;
        client->disconnect();
        return false;
    }
    remoteChr = chr;
    return true;
}

void send(uint8_t type, char channel, uint8_t flags, float tensionN) {
    if (!up) return;
    const Packet p{MAGIC, PROTO, LINK_GROUP, type, static_cast<uint8_t>(channel), flags, tensionN};
    const uint8_t* b = reinterpret_cast<const uint8_t*>(&p);
    if (asCentral()) {
        remoteChr->writeValue(b, sizeof p, false);
    } else if (asPeripheral()) {
        localChr->setValue(b, sizeof p);
        localChr->notify();
    }
}
}  // namespace

namespace radio {

bool begin() {
    NimBLEDevice::init("HX2");
    NimBLEDevice::setPower(ESP_PWR_LVL_N0);   // 0 dBm: the boards are within a metre or two

    server = NimBLEDevice::createServer();
    server->advertiseOnDisconnect(true);
    NimBLEService* svc = server->createService(SVC_UUID);
    localChr = svc->createCharacteristic(CHR_UUID, NIMBLE_PROPERTY::WRITE_NR | NIMBLE_PROPERTY::NOTIFY);
    localChr->setCallbacks(new ChrCallbacks());
    svc->start();

    NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
    adv->addServiceUUID(SVC_UUID);
    adv->setManufacturerData(advTag());
    adv->setMinInterval(ADV_INTERVAL);
    adv->setMaxInterval(ADV_INTERVAL);
    if (!adv->start()) return false;

    NimBLEScan* scan = NimBLEDevice::getScan();
    // Report every advert: the controller's duplicate filter remembers devices across scans,
    // so a peer that rebooted would never be reported again. onResult filters cheaply.
    scan->setAdvertisedDeviceCallbacks(new ScanCallbacks(), true);
    scan->setActiveScan(false);
    scan->setInterval(SCAN_INTERVAL_MS);
    scan->setWindow(SCAN_WINDOW_MS);
    scan->setMaxResults(0);     // don't keep results, the callback is enough
    startScan();

    up = true;
    return true;
}

void poll() {
    if (!up) return;
    if (asCentral() || asPeripheral()) {
        stopScan();
        peerSeen = false;
        return;
    }
    // Not linked: keep advertising (NimBLE restarts it after a disconnect) and scanning.
    NimBLEAdvertising* adv = NimBLEDevice::getAdvertising();
    if (!adv->isAdvertising()) adv->start();
    if (peerSeen && weConnect(peerAddr)) {
        stopScan();
        connectPeer();          // blocks up to the connect timeout
        peerSeen = false;       // on failure, wait for the next advertisement
    } else if (peerSeen) {
        peerSeen = false;       // the peer connects to us; keep listening
    }
    startScan();
}

bool linked() { return asCentral() || asPeripheral(); }

String stats() {
    char b[96];
    snprintf(b, sizeof b, "adv heard %lu, HX2 peers %lu, connects %lu, failed %lu, scanning %s",
             (unsigned long)nAdv, (unsigned long)nMatch, (unsigned long)nTry, (unsigned long)nFail,
             NimBLEDevice::getScan()->isScanning() ? "yes" : "no");
    return String(b);
}

String address() { return String(NimBLEDevice::getAddress().toString().c_str()); }

void publish(char channel, float tensionN, bool stable) {
    send(MSG_READING, channel, stable ? FLAG_STABLE : 0, tensionN);
}

void requestTare(char channel) { send(MSG_TARE, channel, 0, 0.0f); }

bool remote(char channel, float& tensionN, bool& stable) {
    const int i = slotIndex(static_cast<uint8_t>(channel));
    if (i < 0) return false;
    portENTER_CRITICAL(&mux);
    const Slot s = slots[i];
    portEXIT_CRITICAL(&mux);
    // atMs can be a hair newer than now if the packet landed after millis() was read.
    const int32_t age = static_cast<int32_t>(millis() - s.atMs);
    if (!s.valid || age > static_cast<int32_t>(LINK_TIMEOUT_MS)) return false;
    tensionN = s.tensionN;
    stable = s.stable;
    return true;
}

char takeTareRequest() {
    const char r = tareReq;
    if (r) tareReq = 0;
    return r;
}

}  // namespace radio
