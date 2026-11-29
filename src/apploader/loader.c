#include <stdint.h>

typedef void (*Report)(const char *, ...);
typedef void (*Init)(Report);
typedef int (*Load)(void **, int *, int *);
typedef void *(*Finish)(void);

static uint32_t disc_header[0x440 / 4] __attribute__((aligned(32)));
static uint32_t dol_header[0x100 / 4] __attribute__((aligned(32)));
static unsigned phase;
static unsigned section;

static void init(Report report)
{
    (void)report;
    phase = 0;
    section = 0;
}

static int load(void **destination, int *size, int *offset)
{
    if (phase == 0) {
        *destination = disc_header;
        *offset = 0;
        *size = sizeof(disc_header);
        phase++;
        return 1;
    }
    if (phase == 1) {
        *destination = dol_header;
        *offset = disc_header[0x420 / 4];
        *size = sizeof(dol_header);
        phase++;
        return 1;
    }
    if (phase == 2) {
        while (section < 18) {
            unsigned index = section++;
            if (dol_header[36 + index] == 0)
                continue;
            *destination = (void *)dol_header[18 + index];
            *offset = disc_header[0x420 / 4] + dol_header[index];
            *size = (dol_header[36 + index] + 31) & ~31;
            return 1;
        }

        *destination = (void *)0x817f0000;
        *offset = disc_header[0x424 / 4];
        *size = (disc_header[0x428 / 4] + 31) & ~31;
        phase++;
        return 1;
    }
    return 0;
}

static void *finish(void)
{
    volatile uint32_t *boot_info = (volatile uint32_t *)0x80000000;
    boot_info[0] = disc_header[0];
    boot_info[1] = disc_header[1];
    boot_info[0x34 / 4] = 0x817f0000;
    boot_info[0x38 / 4] = 0x817f0000;
    boot_info[0x3c / 4] = disc_header[0x42c / 4];
    return (void *)dol_header[56];
}

void __attribute__((section(".entry"))) apploader_entry(Init *begin, Load *next, Finish *end)
{
    *begin = init;
    *next = load;
    *end = finish;
}
