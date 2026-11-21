#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

void cttr_gpu_poll_wait(void);
void cttr_gpu_tune_push_buffer(volatile uint32_t *ring, volatile uint32_t *kick);
int cttr_gpu_restore_push_buffer(volatile uint32_t *ring, volatile uint32_t *kick);

static volatile uint32_t flush_register, dma_put, dma_get;
static unsigned wake_count;

volatile uint32_t *xbox_Nv2aRegPtr(uint32_t offset)
{
    switch (offset) {
    case 0x100410: return &flush_register;
    case 0x800040: return &dma_put;
    case 0x800044: return &dma_get;
    default: return NULL;
    }
}

void xbox_Nv2aWake(void)
{
    wake_count++;
    flush_register &= ~0x10000u;
}

#define CHECK(condition) do { if (!(condition)) { \
    fprintf(stderr, "Line %d: %s\n", __LINE__, #condition); return 1; \
} } while (0)

int main(void)
{
    _putenv_s("RECOMP_GPU_POLL_YIELD", "1");
    _putenv_s("RECOMP_RENDER_DIAG", "");
    dma_put = dma_get = 0x1234;
    flush_register = 0x10005;
    cttr_gpu_poll_wait();
    CHECK(flush_register == 5 && wake_count == 0);
    CHECK(dma_put == 0x1234 && dma_get == 0x1234);

    flush_register = 0x10008;
    dma_get = 0x122C;
    cttr_gpu_poll_wait();
    CHECK(flush_register == 8 && wake_count == 1);
    CHECK(dma_put == 0x1234 && dma_get == 0x122C);

    cttr_gpu_poll_wait();
    CHECK(wake_count == 1);
    volatile uint32_t ring = 0x80000, kick = 0x8000;
    _putenv_s("CTTR_GPU_PUSH_BUFFER_FACTOR", "4");
    cttr_gpu_tune_push_buffer(&ring, &kick);
    CHECK(ring == 0x200000 && kick == 0x20000);
    cttr_gpu_tune_push_buffer(&ring, &kick);
    CHECK(ring == 0x200000 && kick == 0x20000);
    CHECK(cttr_gpu_restore_push_buffer(&ring, &kick));
    CHECK(ring == 0x80000 && kick == 0x8000);
    CHECK(!cttr_gpu_restore_push_buffer(&ring, &kick));
    puts("GPU flush wait and DMA ring fallback passed");
    return 0;
}
