#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "hp_p100x_bootstrap.h"
#include "printer_driver.h"

static int write_file(void *ctx, const uint8_t *data, size_t size)
{
    return fwrite(data, 1, size, ctx) == size ? 0 : -1;
}

int main(void)
{
    const struct {
        uint16_t pid;
        const char *driver;
        hp_p100x_bootstrap_t bootstrap;
    } models[] = {
        {0x3d17, "hp-p1005", HP_BOOTSTRAP_P1005},
        {0x3e17, "hp-p1006", HP_BOOTSTRAP_P1006},
        {0x4817, "hp-p1007", HP_BOOTSTRAP_P1005},
        {0x4917, "hp-p1008", HP_BOOTSTRAP_P1006},
    };
    const char *untrusted_device_id = "MFG:HP;MDL:LaserJet P1006;CMD:PCL,XQX;";
    assert(printer_driver_match(0x03f0, 0xffff, untrusted_device_id) == NULL);
    assert(printer_driver_match(0x1234, 0x3e17, untrusted_device_id) == NULL);
    assert(hp_p100x_bootstrap_for(0x03f0, 0xffff) == HP_BOOTSTRAP_UNSUPPORTED);
    assert(hp_p100x_bootstrap_for(0x1234, 0x3e17) == HP_BOOTSTRAP_UNSUPPORTED);

    for (size_t i = 0; i < sizeof(models) / sizeof(models[0]); ++i) {
        const printer_driver_t *driver = printer_driver_match(0x03f0, models[i].pid, untrusted_device_id);
        assert(driver && !strcmp(driver->id, models[i].driver));
        assert(hp_p100x_bootstrap_for(0x03f0, models[i].pid) == models[i].bootstrap);

        FILE *stream = tmpfile();
        assert(stream);
        printer_io_t io = {.write = write_file, .ctx = stream};
        if (models[i].pid != 0x3e17)
            assert(!driver->job_begin(driver, &io, 300, 0));
        assert(driver->test_page(driver, &io, driver->resolutions[0], NULL) == 0);
        rewind(stream);
        char header[512] = {0};
        assert(fread(header, 1, sizeof(header), stream) == sizeof(header));
        bool has_xqx = false;
        for (size_t at = 0; at + 4 <= sizeof(header); ++at)
            if (!memcmp(header + at, ",XQX", 4))
                has_xqx = true;
        assert(has_xqx);
        fclose(stream);
        printf("%s: exact USB ID, bootstrap route and XQX test page passed\n", driver->make_model);
    }
}
