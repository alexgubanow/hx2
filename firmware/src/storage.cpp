#include "storage.h"
#include <EEPROM.h>
#include <stddef.h>

namespace {
constexpr uint32_t MAGIC   = 0x48583243;  // "HX2C"
constexpr uint16_t VERSION = 2;           // bump when the Blob layout changes (v2: one probe per board)

struct Blob {
    uint32_t   magic;
    uint16_t   version;
    uint16_t   size;
    char       channel;   // 'A' or 'B': which belt this board's probe measures
    uint8_t    pad[3];
    ChannelCal cal;
    uint32_t   crc;
};

uint32_t crc32(const uint8_t* p, size_t n) {
    uint32_t c = 0xFFFFFFFFu;
    while (n--) {
        c ^= *p++;
        for (int i = 0; i < 8; ++i) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}

uint32_t blobCrc(const Blob& b) {
    return crc32(reinterpret_cast<const uint8_t*>(&b), offsetof(Blob, crc));
}
}  // namespace

namespace storage {

// EEPROM emulation, 256 bytes, backed by NVS.
void begin() {
    static_assert(sizeof(Blob) <= 256, "calibration blob outgrew the EEPROM area");
    EEPROM.begin(256);
}

bool load(char& channel, ChannelCal& cal) {
    Blob blob;
    EEPROM.get(0, blob);
    if (blob.magic != MAGIC || blob.version != VERSION || blob.size != sizeof(Blob)) return false;
    if (blob.crc != blobCrc(blob)) return false;
    if (blob.channel != 'A' && blob.channel != 'B') return false;
    channel = blob.channel;
    cal = blob.cal;
    return true;
}

bool save(char channel, const ChannelCal& cal) {
    Blob blob{};
    blob.magic   = MAGIC;
    blob.version = VERSION;
    blob.size    = sizeof(Blob);
    blob.channel = channel;
    blob.cal     = cal;
    blob.crc     = blobCrc(blob);
    EEPROM.put(0, blob);
    return EEPROM.commit();
}

}  // namespace storage
