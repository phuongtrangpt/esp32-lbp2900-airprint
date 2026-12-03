#include "print_job.h"
#include "airprint.h"

#include <stdio.h>
#include <string.h>

#include "canon_bjl.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "sdkconfig.h"
#include "usb_printer.h"

static const char *TAG = "print_job";

#if CONFIG_PRINTER_RES_300
#define TEST_PAGE_DPI 300
#else
#define TEST_PAGE_DPI 600
#endif

static const printer_driver_t *configured_driver(void)
{
    static const printer_driver_t *d;
    if (!d) {
#if defined(PRINTSERVER_PROFILE_LBP6300)
        const char *id="canon-lbp6300";
#elif defined(PRINTSERVER_PROFILE_LBP3300)
        const char *id="canon-lbp3300";
#elif defined(PRINTSERVER_PROFILE_LBP6000)
        const char *id="canon-lbp6000";
#elif defined(PRINTSERVER_PROFILE_LBP6200)
        const char *id="canon-lbp6200";
#elif defined(PRINTSERVER_PROFILE_LBP3010)
        const char *id="canon-lbp3010";
#elif defined(PRINTSERVER_PROFILE_HP_P1008)
        const char *id="hp-p1008";
#elif defined(PRINTSERVER_PROFILE_HP)
        const char *id="hp-p1006";
#elif defined(PRINTSERVER_PROFILE_CANON)
        const char *id="canon-lbp2900";
#elif defined(PRINTSERVER_PROFILE_PIXMA)
        const char *id="canon-mg2500";
#elif defined(PRINTSERVER_PROFILE_STANDARD)
        const char *id="generic-pcl5";
#else
        const char *id=CONFIG_PRINTER_DRIVER;
#endif
        d = printer_driver_find(id);
        if (!d) {
            ESP_LOGE(TAG, "no printer driver \"%s\", using \"%s\"", id, printer_drivers[0]->id);
            d = printer_drivers[0];
        }
    }
    return d;
}

// the driver of the last printer plugged in, NULL if it had none
static const printer_driver_t *volatile s_attached;

const printer_driver_t *print_job_driver(void)
{
    const printer_driver_t *d = s_attached;
    return d ? d : configured_driver();
}

bool print_job_supported(void) { return s_attached != NULL; }

bool print_job_set_printer(const usb_printer_info_t *info)
{
    const printer_driver_t *before = print_job_driver();
    const printer_driver_t *d = printer_driver_match(info->vid, info->pid, info->device_id);
    s_attached = d;
    if (d)
        ESP_LOGI(TAG, "printer %04x:%04x: driver %s (%s)", info->vid, info->pid, d->id, d->make_model);
    else
        ESP_LOGW(TAG, "printer %04x:%04x \"%s\" is not a model the firmware knows: printing disabled (default metadata %s)",
                 info->vid, info->pid, info->product, print_job_driver()->id);
    return print_job_driver() != before;
}

int print_job_default_dpi(void)
{
    return printer_driver_has_dpi(print_job_driver(), TEST_PAGE_DPI) ? TEST_PAGE_DPI
                                                                     : print_job_driver()->resolutions[0];
}

// Canon's driver waits for each IVEC response; Gutenprint does not wait at
// all. Wait a bit, but carry on either way. The end of the job is answered
// once the page is out (which keeps the job "processing" until then), by a
// printer that answered the start of the job: one that did not (a model whose
// back channel we do not know) is not waited for for minutes.
int print_job_sync(const char *what)
{
    static bool s_start_answered;
    if (usb_printer_flush() != ESP_OK)
        return -1;
    bool end = strcmp(what, "EndJob") == 0;
    uint32_t timeout = !end ? 5000 : s_start_answered ? 180000 : 5000;
    esp_err_t err = usb_printer_wait_response(what, timeout);
    if (strcmp(what, "StartJob") == 0)
        s_start_answered = err == ESP_OK;
    if (err == ESP_OK)
        ESP_LOGI(TAG, "%s acknowledged", what);
    else if (err == ESP_ERR_TIMEOUT)
        ESP_LOGW(TAG, "no %s reply within %lu ms, continuing", what, (unsigned long)timeout);
    else if (err != ESP_ERR_NOT_SUPPORTED)
        return -1;
    return 0;
}

typedef struct {
    bool dry_run;
    uint32_t crc, bytes;
} test_out_t;

static int test_write(void *ctx, const uint8_t *data, size_t len)
{
    test_out_t *o = ctx;
    o->bytes += len;
    if (o->dry_run) {
        o->crc = bjl_crc32(o->crc, data, len);
        return 0;
    }
    return usb_printer_write(data, len) == ESP_OK ? 0 : -1;
}

static int test_read(void *ctx, uint8_t *data, size_t len, unsigned timeout_ms)
{
    return usb_printer_read(data, len, timeout_ms);
}
static int test_flush(void *ctx)
{
    return usb_printer_flush() == ESP_OK ? 0 : -1;
}

static int test_sync(void *ctx, const char *what)
{
    return print_job_sync(what);
}

static void test_restart_required(void *ctx, bool required)
{
    (void)ctx;
    airprint_set_restart_required(required);
}

static void test_progress(void *ctx, int line, int lines)
{
    vTaskDelay(1);      // let the idle task run (task watchdog)
    if (line % 1024 == 0)
        ESP_LOGI(TAG, "line %d/%d, %lu bytes", line, lines, (unsigned long)((test_out_t *)ctx)->bytes);
}

// "MDL:MG2500 series;" from the IEEE 1284 ID, else the USB product string
static void printer_label(char *out, size_t n)
{
    usb_printer_info_t info;
    if (!usb_printer_get_info(&info)) {
        snprintf(out, n, "PRINTER: ?");
        return;
    }
    const char *mdl = strstr(info.device_id, "MDL:");
    char model[sizeof(info.product)] = "";
    if (mdl) {
        mdl += 4;
        size_t i = 0;
        while (mdl[i] && mdl[i] != ';' && i < sizeof(model) - 1) {
            model[i] = mdl[i];
            i++;
        }
        model[i] = 0;
    } else {
        snprintf(model, sizeof(model), "%s", info.product);
    }
    snprintf(out, n, "PRINTER: %s %04X:%04X", model, info.vid, info.pid);
}

esp_err_t print_job_test_page(bool dry_run, int dpi, print_stats_t *stats)
{
    const printer_driver_t *d = print_job_driver();
    int64_t t0 = esp_timer_get_time();
    memset(stats, 0, sizeof(*stats));
    if (!d->test_page)
        return ESP_ERR_NOT_SUPPORTED;
    esp_err_t err;
    if (!dry_run && !print_job_supported()) return ESP_ERR_NOT_SUPPORTED;
    if (!dry_run && (err = usb_printer_job_begin()) != ESP_OK) {
        ESP_LOGE(TAG, "printer not ready: %s", esp_err_to_name(err));
        return err;
    }
    char label[64];
    if (dry_run)
        snprintf(label, sizeof(label), "DRY RUN");      // = TESTPAGE_DRYRUN_INFO, as the host harness
    else
        printer_label(label, sizeof(label));
    ESP_LOGI(TAG, "%s: %s test page at %d dpi, free heap %lu", dry_run ? "dry run" : "printing", d->id, dpi,
             (unsigned long)esp_get_free_heap_size());
    test_out_t out = {.dry_run = dry_run};
    printer_io_t io = {.write = test_write, .read = dry_run ? NULL : test_read, .flush = dry_run ? NULL : test_flush, .sync = dry_run ? NULL : test_sync, .progress = test_progress, .restart_required = dry_run ? NULL : test_restart_required, .ctx = &out};
    err = d->test_page(d, &io, dpi, label) == 0 ? ESP_OK : ESP_FAIL;
    if (!dry_run)
        usb_printer_job_end(err == ESP_OK);
    stats->bytes = out.bytes;
    stats->crc32 = out.crc;
    stats->ms = (uint32_t)((esp_timer_get_time() - t0) / 1000);
    return err;
}
