// SPDX-License-Identifier: GPL-3.0-or-later
#include "lbp2900_service.h"

#include "airprint.h"
#include "cloud_update.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lbp2900_offload.h"
#include "lbp2900_service_testpage.h"
#include "lwip/sockets.h"
#include "print_job.h"
#include "protocol.h"
#include "usb_printer.h"
#include "wifi.h"

#include <errno.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static const char *TAG = "lbp2900_service";
static atomic_uint completed_pages;

unsigned lbp2900_service_completed_pages(void)
{
    return atomic_load_explicit(&completed_pages, memory_order_relaxed);
}
enum { FRAME_TIMEOUT_MS = 20000, ERR_PROTOCOL = 1, ERR_BUSY = 2, ERR_UNKNOWN = 3 };

static bool transfer(int socket, uint8_t *data, size_t size, bool writing)
{
    int64_t deadline = esp_timer_get_time() + FRAME_TIMEOUT_MS * 1000LL;
    while (size && esp_timer_get_time() < deadline) {
        int count = writing ? send(socket, data, size, 0) : recv(socket, data, size, 0);
        if (count <= 0)
            return false;
        data += count;
        size -= count;
    }
    return size == 0;
}

static bool reply(int socket, const lbp2900_frame *frame, uint8_t error)
{
    uint8_t header[LBP2900_HEADER_SIZE];
    lbp2900_frame response = *frame;
    response.type = error ? LBP2900_ERROR : LBP2900_ACK;
    response.size = error ? 1 : 0;
    response.payload_crc = error ? lbp2900_crc32(&error, 1) : 0;
    return lbp2900_frame_write(header, &response) &&
           transfer(socket, header, sizeof(header), true) &&
           (!error || transfer(socket, &error, 1, true));
}

static int usb_write(void *ctx, const uint8_t *data, size_t size)
{
    (void)ctx;
    return usb_printer_write(data, size) == ESP_OK ? 0 : -1;
}

static int usb_read(void *ctx, uint8_t *data, size_t size, unsigned timeout)
{
    (void)ctx;
    return usb_printer_read(data, size, timeout);
}

static int usb_flush(void *ctx)
{
    (void)ctx;
    return usb_printer_flush() == ESP_OK ? 0 : -1;
}

static bool client_disconnected(void *ctx)
{
    int socket = *(const int *)ctx;
    uint8_t pending;
    int result = recv(socket, &pending, 1, MSG_PEEK | MSG_DONTWAIT);
    return result == 0 || (result < 0 && errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR);
}

static void restart_required(void *ctx, bool required)
{
    (void)ctx;
    airprint_set_restart_required(required);
}

int lbp2900_service_testpage(const printer_io_t *io)
{
    void *job = lbp2900_offload_begin(io, 0);
    if (!job)
        return -1;
    const unsigned bands = sizeof(test_page_bands) / sizeof(test_page_bands[0]);
    int expected = lbp2900_offload_page_begin(job);
    int result = expected == (int)bands ? 0 : -1;
    for (unsigned i = 0; i < bands && !result; i++) {
        result = lbp2900_offload_band(job, i, test_page_bands[i].data, test_page_bands[i].size);
        if (io->progress)
            io->progress(io->ctx, i + 1, bands);
    }
    if (!result)
        result = lbp2900_offload_page_end(job);
    int final = lbp2900_offload_finish(job, result != 0);
    return result ? result : final;
}

static void serve(int socket)
{
    uint8_t header[LBP2900_HEADER_SIZE], job_id[16];
    lbp2900_frame frame;
    if (!transfer(socket, header, sizeof(header), false) || !lbp2900_frame_read(header, &frame))
        return;
    uint8_t paper;
    if (frame.type != LBP2900_BEGIN_JOB || frame.page || frame.block || frame.size != 1 ||
        !transfer(socket, &paper, 1, false) || frame.payload_crc != lbp2900_crc32(&paper, 1) ||
        paper >= 4) {
        reply(socket, &frame, ERR_PROTOCOL);
        return;
    }
    if (cloud_update_busy() || wifi_setup_pending() || !print_job_supported() ||
        strcmp(print_job_driver()->id, "canon-lbp2900") ||
        usb_printer_job_begin() != ESP_OK) {
        reply(socket, &frame, ERR_BUSY);
        return;
    }

    const printer_io_t io = {
        .write = usb_write, .read = usb_read, .flush = usb_flush,
        .restart_required = restart_required, .canceled = client_disconnected, .ctx = &socket
    };
    uint8_t *payload = heap_caps_malloc(LBP2900_MAX_PAYLOAD, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    void *job = payload ? lbp2900_offload_begin(&io, paper) : NULL;
    if (!job) {
        free(payload);
        usb_printer_job_end(true);
        reply(socket, &frame, ERR_BUSY);
        return;
    }

    atomic_store_explicit(&completed_pages, 0, memory_order_relaxed);
    memcpy(job_id, frame.job_id, sizeof(job_id));
    uint32_t page = 1, block = 0;
    unsigned expected_blocks = 0;
    bool link_ok = false;
    if (!reply(socket, &frame, 0))
        goto cleanup;
    while (transfer(socket, header, sizeof(header), false) && lbp2900_frame_read(header, &frame)) {
        uint8_t error = ERR_PROTOCOL;
        if (memcmp(job_id, frame.job_id, sizeof(job_id)) ||
            (frame.type != LBP2900_BAND && (frame.size || frame.payload_crc))) {
            reply(socket, &frame, error);
            break;
        }
        if (frame.type == LBP2900_CANCEL_JOB ||
            (frame.type == LBP2900_END_JOB && !expected_blocks && page > 1 &&
             frame.page == page - 1 && frame.block == 0)) {
            bool cancel = frame.type == LBP2900_CANCEL_JOB;
            int result = lbp2900_offload_finish(job, cancel);
            job = NULL;
            link_ok = result >= 0;
            reply(socket, &frame, result == 0 ? 0 : ERR_UNKNOWN);
            break;
        }
        if (frame.page == page && frame.block == block) {
            switch (frame.type) {
            case LBP2900_BEGIN_PAGE:
                if (!expected_blocks && page <= UINT16_MAX) {
                    int count = lbp2900_offload_page_begin(job);
                    error = count > 0 ? 0 : ERR_UNKNOWN;
                    if (count > 0)
                        expected_blocks = (unsigned)count;
                }
                break;
            case LBP2900_BAND:
                if (block < expected_blocks && frame.size &&
                    transfer(socket, payload, frame.size, false) &&
                    lbp2900_crc32(payload, frame.size) == frame.payload_crc) {
                    error = lbp2900_offload_band(job, block, payload, frame.size) == 0 ? 0 : ERR_UNKNOWN;
                    if (!error)
                        block++;
                }
                break;
            case LBP2900_END_PAGE:
                if (expected_blocks && block == expected_blocks) {
                    error = lbp2900_offload_page_end(job) == 0 ? 0 : ERR_UNKNOWN;
                    if (!error) {
                        atomic_store_explicit(&completed_pages, page, memory_order_relaxed);
                        page++;
                        block = expected_blocks = 0;
                    }
                }
                break;
            default:
                break;
            }
        }
        if (!reply(socket, &frame, error) || error)
            break;
    }

cleanup:
    if (job)
        link_ok = lbp2900_offload_finish(job, true) == 0;
    usb_printer_job_end(link_ok);
    free(payload);
}

static void listener(void *ctx)
{
    (void)ctx;
    for (;;) {
        int server = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
        if (server >= 0) {
            struct sockaddr_in address = {
                .sin_family = AF_INET, .sin_port = htons(LBP2900_SERVICE_PORT),
                .sin_addr.s_addr = htonl(INADDR_ANY)
            };
            if (bind(server, (struct sockaddr *)&address, sizeof(address)) == 0 &&
                listen(server, 1) == 0) {
                for (;;) {
                    int client = accept(server, NULL, NULL);
                    if (client < 0)
                        break;
                    const struct timeval timeout = {.tv_sec = 5};
                    const int no_delay = 1;
                    setsockopt(client, IPPROTO_TCP, TCP_NODELAY, &no_delay, sizeof(no_delay));
                    if (setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout)) == 0 &&
                        setsockopt(client, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout)) == 0)
                        serve(client);
                    close(client);
                }
            }
            close(server);
        }
        ESP_LOGW(TAG, "Service socket unavailable, retrying");
        vTaskDelay(pdMS_TO_TICKS(2000));
    }
}

bool lbp2900_service_start(void)
{
    return xTaskCreate(listener, "lbp2900_service", 8192, NULL, 4, NULL) == pdPASS;
}
