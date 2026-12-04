// SPDX-License-Identifier: GPL-3.0-or-later
// Deterministic CAPT device simulator, not a claim of physical compatibility.
#include "printer_driver.h"
#include "capt_transport.h"
#include "capt-command.h"
#include "capt-status.h"
#include "hiscoa-common.h"
#include "capt_reference/hiscoa-decompress.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern const printer_driver_t canon_lbp2900_driver;
#include "capt_sim.h"
#include "../service/lbp2900/page_encoder.h"
#include "../service/lbp2900/protocol.h"
#include "../components/printers/lbp2900_offload.h"

static void protocol_frames(void)
{
    uint8_t header[LBP2900_HEADER_SIZE];
    lbp2900_frame frame = {
        .type = LBP2900_BAND, .job_id = {1, 2, 3, 4}, .page = 100,
        .block = 23, .size = 9, .payload_crc = lbp2900_crc32("123456789", 9)
    };
    assert(frame.payload_crc == UINT32_C(0xcbf43926));
    assert(frame.payload_crc != lbp2900_crc32("123456780", 9));
    assert(lbp2900_frame_write(header, &frame));
    lbp2900_frame decoded;
    assert(lbp2900_frame_read(header, &decoded));
    assert(decoded.type == frame.type && decoded.page == frame.page &&
           decoded.block == frame.block && decoded.payload_crc == frame.payload_crc &&
           decoded.size == frame.size && !memcmp(decoded.job_id, frame.job_id, 16));
    header[4]++;
    assert(!lbp2900_frame_read(header, &decoded));
    frame.size = LBP2900_MAX_PAYLOAD + 1;
    assert(!lbp2900_frame_write(header, &frame));
}
typedef struct {
    int bpp, rows;
    unsigned bands;
    uint64_t hash;
    void *offload;
} encode_check_t;

static int encoder_row(void *ctx, int y, uint8_t *pixels, size_t size)
{
    encode_check_t *check = ctx;
    assert(y == check->rows++);
    if (y % 5 == 0) return 1;
    for (size_t x = 0; x < size; x++)
        pixels[x] = ((x / check->bpp + y) & 1) ? 255 : 0;
    return 0;
}

static int encoder_band(void *ctx, unsigned index, const uint8_t *band, size_t size)
{
    encode_check_t *check = ctx;
    assert(index == check->bands++);
    for (size_t i = 0; i < size; i++)
        check->hash = (check->hash ^ band[i]) * UINT64_C(1099511628211);
    return lbp2900_offload_band(check->offload, index, band, size);
}
static void lifecycle(int paper, int rgb, int dpi)
{
    fake_t f={.force_full=(unsigned)rgb,.input_scale=600/dpi}; printer_io_t link=io(&f); const printer_driver_t *d=&canon_lbp2900_driver;
    f.crop_width=(d->papers[paper].width-d->margin_left-d->margin_right)*600/2540;
    void *j=d->job_begin(d,&link,dpi,paper); assert(j);
    for(int page=0;page<2;page++) {
        int w=d->papers[paper].width*dpi/2540, h=d->papers[paper].height*dpi/2540, bpp=rgb?3:1;
        uint8_t *line=malloc(w*bpp); assert(line);
        assert(!d->page_begin(j,w,h,bpp));
        for(int y=0;y<h;y++) {
            for(int x=0;x<w*bpp;x++) line[x]=((x/bpp+y)&1)?255:0;
            assert(!d->page_line(j,y,(y%5)?line:NULL));
        }
        free(line); assert(!d->page_end(j));
    }
    assert(!d->job_end(j));
    const printer_paper_t *media = &d->papers[paper];
    fake_t relay = {.input_scale = 600 / dpi, .crop_width = f.crop_width, .force_full = (unsigned)rgb};
    printer_io_t relay_io = io(&relay);
    encode_check_t check = {
        .bpp = rgb ? 3 : 1,
        .offload = lbp2900_offload_begin(&relay_io, paper)
    };
    assert(check.offload);
    for (int page = 0; page < 2; page++) {
        check.rows = 0;
        check.bands = 0;
        int band_count = lbp2900_offload_page_begin(check.offload);
        assert(band_count > 0);
        uint8_t invalid = 0;
        assert(lbp2900_offload_band(check.offload, 1, &invalid, sizeof(invalid)) < 0);
        assert(lbp2900_offload_page_end(check.offload) < 0);
        assert(lbp2900_encode_page(media->width, media->height, dpi, check.bpp,
                                   encoder_row, encoder_band, &check) == 0);
        assert(check.rows == media->height * dpi / 2540);
        assert(check.bands == (unsigned)band_count);
        assert(!lbp2900_offload_page_end(check.offload));
    }
    assert(!lbp2900_offload_finish(check.offload, false));
    assert(check.bands * 2 == f.video && check.hash == f.video_hash);
    assert(relay.bytes == f.bytes && relay.pages == f.pages && relay.video_hash == f.video_hash);
    assert(f.paper_width==(unsigned)(d->papers[paper].width*600/2540));
    assert(f.paper_height==(unsigned)(d->papers[paper].height*600/2540));
    assert(f.paper_code==(paper==1?13:paper==2?3:2));
    assert(f.pages==2 && f.black_end==2 && f.start_print==2 && f.video==2*(((d->papers[paper].height-d->margin_top-d->margin_bottom)*600/2540+69)/70) && f.bytes>1000);
}
static void failures(void)
{
    const printer_driver_t *d=&canon_lbp2900_driver;
    fake_t f={.fail_read=1}; printer_io_t link=io(&f);
    assert(!d->job_begin(d,&link,150,0));
    assert(!d->job_begin(d,&link,600,9));
    void *j=d->job_begin(d,&link,600,0); assert(j);
    assert(d->page_begin(j,4960,7015,1)<0); assert(d->job_end(j)<0);
    memset(&f,0,sizeof(f)); f.bad_cmd=1;
    j=d->job_begin(d,&link,600,0); assert(j);
    assert(d->page_begin(j,4960,7015,1)<0); assert(d->job_end(j)<0);
    memset(&f,0,sizeof(f));
    j=d->job_begin(d,&link,600,0); assert(j);
    assert(!d->page_begin(j,4960,7015,1));
    assert(d->page_line(j,1,NULL)<0); // no out-of-order line accepted
    assert(d->job_end(j)<0); // unfinished page triggers cleanup
    memset(&f,0,sizeof(f));
    j=d->job_begin(d,&link,600,0); assert(j);
    assert(!d->page_begin(j,4960,7015,1));
    f.fail_read=1;
    int failed=0;
    for(int y=0;y<7015;y++) if(d->page_line(j,y,NULL)<0) { failed=1;break; }
    assert(failed); assert(d->job_end(j)<0);
}
static void consecutive_jobs(void)
{
    fake_t f={.strict_session=1,.next_job_id=40};
    printer_io_t link=io(&f); const printer_driver_t *d=&canon_lbp2900_driver;
    for(int id=1;id<=3;id++) {
        void *j=d->job_begin(d,&link,600,0);assert(j);
        assert(!d->page_begin(j,4961,7016,1));
        for(int y=0;y<7016;y++) assert(!d->page_line(j,y,NULL));
        assert(!d->page_end(j));assert(!d->job_end(j));
        assert(f.released_jobs==(unsigned)id && !f.reserved && f.job_id==(unsigned)(40+id));
    }
    // The previous known ID can be stale even though the transport is alive.
    f.reserved=1;
    void *recovered=d->job_begin(d,&link,600,0);assert(recovered);
    assert(!d->page_begin(recovered,4961,7016,1));
    for(int y=0;y<7016;y++)assert(!d->page_line(recovered,y,NULL));
    assert(!d->page_end(recovered));assert(!d->job_end(recovered));
    assert(f.job_id==44 && f.released_jobs==5 && !f.reserved);
    assert(!f.discard_before_abort);
    f.refuse_release=1;
    void *j=d->job_begin(d,&link,600,0);assert(j);
    assert(!d->page_begin(j,4961,7016,1));
    for(int y=0;y<7016;y++)assert(!d->page_line(j,y,NULL));
    assert(!d->page_end(j));assert(d->job_end(j)<0);
}

static void abort_recovery(void)
{
    const printer_driver_t *d = &canon_lbp2900_driver;
    fake_t f = {.strict_session = 1, .next_job_id = 80};
    printer_io_t link = io(&f);
    void *j = d->job_begin(d, &link, 300, 0);
    assert(j && !d->page_begin(j, 2480, 3508, 1));
    f.canceled = true;
    assert(!d->job_abort(j));
    assert(!f.reserved && f.aborts == 1 && !f.restart_needed);
    f.canceled = false;

    f.refuse_release = 1;
    j = d->job_begin(d, &link, 300, 0);
    assert(j && !d->page_begin(j, 2480, 3508, 1));
    assert(d->job_abort(j) < 0 && f.restart_needed);
    j = d->job_begin(d, &link, 300, 0);
    assert(j && d->page_begin(j, 2480, 3508, 1) < 0);
    assert(d->job_abort(j) < 0 && f.restart_needed);

    // The same simulated printer accepts recovery again, without a USB reset.
    f.refuse_release = 0;
    for (int i = 0; i < 3; i++) {
        j = d->job_begin(d, &link, 300, 0);
        assert(j && !d->page_begin(j, 2480, 3508, 1));
        assert(!f.restart_needed);
        for (int y = 0; y < 3508; y++) assert(!d->page_line(j, y, NULL));
        assert(!d->page_end(j) && !d->job_end(j));
    }
    assert(!f.reserved);
    j = d->job_begin(d, &link, 300, 0);
    assert(j && !d->page_begin(j, 2480, 3508, 1));
    for (int y = 0; y < 3508; y++) assert(!d->page_line(j, y, NULL));
    assert(!d->page_end(j));
    f.reject_release_once = 1;
    assert(d->job_end(j) > 0 && !f.reserved && !f.restart_needed);
    puts("CAPT recovery: cancel, release rejection, restart warning, and three following jobs");
}
static void paper_refill(unsigned confirmation_delay)
{
    const printer_driver_t *d=&canon_lbp2900_driver;
    fake_t f={.strict_session=1,.paper_out_page=2,.paper_out_confirmation_delay=confirmation_delay};
    printer_io_t link=io(&f);
    void *j=d->job_begin(d,&link,300,0); assert(j);
    for (int page=0; page<2; page++) {
        assert(!d->page_begin(j,2480,3508,1));
        for (int y=0; y<3508; y++) assert(!d->page_line(j,y,NULL));
        assert(!d->page_end(j));
    }
    assert(!d->job_end(j));
    assert(f.paper_pauses==1 && f.paper_resumes==1);
    assert(f.begin_pages==3 && f.start_print==3 && f.released_jobs==1);
    printf("CAPT paper-out: second page waited, reported refill, and replayed once (confirmation delay %u)\n",
           confirmation_delay);
}

static void stalled_drain_recovery(void)
{
    const printer_driver_t *d = &canon_lbp2900_driver;
    fake_t f = {.strict_session = 1, .next_job_id = 100};
    printer_io_t link = io(&f);
    for (int attempt = 0; attempt < 2; attempt++) {
        void *j = d->job_begin(d, &link, 300, 0);
        assert(j && !d->page_begin(j, 2480, 3508, 1));
        for (int y = 0; y < 3508; y++) assert(!d->page_line(j, y, NULL));
        assert(!d->page_end(j));
        f.stall_drain = attempt == 0;
        assert(d->job_end(j) == (attempt == 0 ? 1 : 0));
        assert(!f.reserved && !f.restart_needed && f.aborts == 1);
        assert(f.released_jobs == (unsigned)attempt + 1);
    }
    puts("CAPT stalled drain: recovered the reservation and printed the next job on the same connection");
}

int main(void)
{
    protocol_frames();
    assert(printer_driver_match(0x04a9,0x2676,"")==&canon_lbp2900_driver);
    for (int dpi=300; dpi<=600; dpi+=300) for(int paper=0;paper<4;paper++) for(int rgb=0;rgb<2;rgb++) lifecycle(paper,rgb,dpi);
    failures();
    consecutive_jobs();
    abort_recovery();
    stalled_drain_recovery();
    paper_refill(0);
    paper_refill(8);
    puts("CAPT sessions: 3 consecutive jobs on one device, incrementing IDs 41-43, delayed delivery and rejected ReleaseUnit passed");
    puts("CAPT: PASS: A4/Letter/A5/A6, grayscale/RGB, two pages, full-buffer streaming, fragmented replies, disconnect, malformed reply, incomplete/canceled job");
}
