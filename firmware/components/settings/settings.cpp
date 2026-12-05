#include "settings.hpp"

#include "nvs.h"
#include "nvs_flash.h"

namespace settings {
namespace {

constexpr const char* kNamespace = "hx2";
constexpr const char* kKey = "settings";
constexpr uint16_t kVersion = 2;   // bump when Record changes; keep reading older ones

struct Record {        // version 2: adds the target range
    uint16_t version;
    char     belt;
    uint8_t  reserved;
    probe::Calibration cal;
    float    target_min_n;
    float    target_max_n;
};

struct RecordV1 {
    uint16_t version;
    char     belt;
    uint8_t  reserved;
    probe::Calibration cal;
};

}  // namespace

esp_err_t init() {
    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    return err;
}

bool load(Data& out) {
    nvs_handle_t h;
    if (nvs_open(kNamespace, NVS_READONLY, &h) != ESP_OK) return false;
    Record r{};
    size_t len = sizeof r;
    const esp_err_t err = nvs_get_blob(h, kKey, &r, &len);
    nvs_close(h);
    if (err != ESP_OK) return false;

    Data d;   // defaults for fields an older record doesn't have
    if (len == sizeof(Record) && r.version == kVersion) {
        d.belt = r.belt;
        d.cal = r.cal;
        d.target_min_n = r.target_min_n;
        d.target_max_n = r.target_max_n;
    } else if (len == sizeof(RecordV1) && r.version == 1) {
        d.belt = r.belt;   // RecordV1 is a prefix of Record
        d.cal = r.cal;
    } else {
        return false;
    }
    if (d.belt != 'A' && d.belt != 'B') return false;
    if (!(d.target_min_n > 0.0f) || !(d.target_max_n >= d.target_min_n)) {
        d.target_min_n = Data{}.target_min_n;
        d.target_max_n = Data{}.target_max_n;
    }
    out = d;
    return true;
}

esp_err_t save(const Data& data) {
    nvs_handle_t h;
    esp_err_t err = nvs_open(kNamespace, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    const Record r{kVersion, data.belt, 0, data.cal, data.target_min_n, data.target_max_n};
    err = nvs_set_blob(h, kKey, &r, sizeof r);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}

}  // namespace settings
