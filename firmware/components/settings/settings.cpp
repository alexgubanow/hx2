#include "settings.hpp"

#include "nvs.h"
#include "nvs_flash.h"

namespace settings {
namespace {

constexpr const char* kNamespace = "hx2";
constexpr const char* kKey = "settings";
constexpr uint16_t kVersion = 1;   // bump when Record changes

struct Record {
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
    if (err != ESP_OK || len != sizeof r || r.version != kVersion) return false;
    if (r.belt != 'A' && r.belt != 'B') return false;
    out.belt = r.belt;
    out.cal = r.cal;
    return true;
}

esp_err_t save(const Data& data) {
    nvs_handle_t h;
    esp_err_t err = nvs_open(kNamespace, NVS_READWRITE, &h);
    if (err != ESP_OK) return err;
    const Record r{kVersion, data.belt, 0, data.cal};
    err = nvs_set_blob(h, kKey, &r, sizeof r);
    if (err == ESP_OK) err = nvs_commit(h);
    nvs_close(h);
    return err;
}

}  // namespace settings
