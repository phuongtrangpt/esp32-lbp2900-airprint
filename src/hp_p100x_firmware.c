// SPDX-License-Identifier: GPL-3.0-or-later
#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "hp_firmware.h"
#include "hp_p100x_bootstrap.h"
#include "usb_printer.h"

extern const uint8_t hp_p1005_blob[], hp_p1006_blob[];
extern const size_t hp_p1005_blob_size, hp_p1006_blob_size;

bool hp_firmware_http(airprint_http_t *h, const char *method, const char *path)
{
    if (strcmp(path, "/hp-firmware"))
        return false;
    const char message[] = "ESP32 tự chọn và nạp file khởi động HP theo mã USB của máy in.";
    const char *status = strcmp(method, "GET") ? "405 Method Not Allowed" : "200 OK";
    airprint_http_send(h, status, "text/plain; charset=utf-8", message, sizeof(message) - 1);
    return true;
}

esp_err_t hp_firmware_load(void)
{
    usb_printer_info_t info;
    if (!usb_printer_get_info(&info))
        return ESP_ERR_INVALID_STATE;
    hp_p100x_bootstrap_t bootstrap = hp_p100x_bootstrap_for(info.vid, info.pid);
    if (bootstrap == HP_BOOTSTRAP_UNSUPPORTED)
        return ESP_ERR_NOT_SUPPORTED;

    // Both embedded payloads are checked against pinned SHA-256 values at build time.
    bool p1005 = bootstrap == HP_BOOTSTRAP_P1005;
    const uint8_t *data = p1005 ? hp_p1005_blob : hp_p1006_blob;
    size_t size = p1005 ? hp_p1005_blob_size : hp_p1006_blob_size;
    ESP_LOGI("hp_p100x", "USB %04x:%04x: sending %s (%zu bytes)", info.vid, info.pid,
             p1005 ? "sihpP1005.dl" : "sihpP1006.dl", size);
    esp_err_t err = usb_printer_write(data, size);
    if (err == ESP_OK)
        err = usb_printer_flush();
    if (err == ESP_OK)
        vTaskDelay(pdMS_TO_TICKS(6000));
    return err;
}
