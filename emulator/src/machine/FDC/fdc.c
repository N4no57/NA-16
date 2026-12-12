#include "fdc.h"

#include <stdlib.h>

#include "../PIC/pic.h"

#define TICKS_PER_CYLINDER 5

void seek(FloppyController *fdc, const u64 cylinder) {
    if (cylinder >= fdc->cylinders) return;

    const u64 distance = _abs64((i64)cylinder - fdc->cylinders);

    fdc->operation_ticks = TICKS_PER_CYLINDER * distance;
    fdc->current_command = SEEK;
}

bool validate_chs(const FloppyController *fdc, const u64 cylinder, const u64 head, const u64 sector) {

    if (cylinder >= fdc->cylinders) return false;

    if (head >= fdc->heads) return false;

    if (sector == 0) return false;

    if (sector >= fdc->sectors_per_track) return false;

    return true;
}

u64 CHS_to_LBA(const FloppyController *fdc, const u64 cylinder, const u64 head, const u64 sector) {
    return (cylinder * fdc->heads + head) * fdc->sectors_per_track + (sector - 1);
}

void recalibrate(FloppyController *fdc) {
    const u64 distance = _abs64(fdc->cylinders);

    fdc->operation_ticks = TICKS_PER_CYLINDER * distance;
    fdc->current_command = RECALIBRATE;
}

void read(FloppyController *fdc, u64 cylinder, u64 head, u64 sector) {
    validate_chs(fdc, cylinder, head, sector);


}

void write(FloppyController *fdc);

void fdc_tick(FloppyController *fdc, InterruptController *PIC) {
    if (fdc->busy) {
        fdc->operation_ticks--;

        if (fdc->operation_ticks == 0) {
            // complete operation
            switch (fdc->current_command) {
                case SEEK:
                    fdc->current_cylinder = 0xFFFFFFFFFFFFFF;
                    break;
                case RECALIBRATE:
                    fdc->current_cylinder = 0;
                    break;
                case READ:
                    break;
                case WRITE:
                    break;
            }

            fdc->busy = false;
            pic_raise(PIC, 0xFF); // TODO
        }
    }
}
