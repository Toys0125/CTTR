#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>

extern volatile uint32_t *xbox_Nv2aRegPtr(uint32_t offset);
extern void xbox_Nv2aWake(void);

static struct {
    uint32_t ring_bytes, kick_bytes, factor;
} original_dma_sizes;

void cttr_gpu_tune_push_buffer(volatile uint32_t *ring, volatile uint32_t *kick)
{
    const char *setting = getenv("CTTR_GPU_PUSH_BUFFER_FACTOR");
    if (!setting || (setting[0] != '2' && setting[0] != '4') || setting[1]) return;
    unsigned factor = (unsigned)(setting[0] - '0');
    uint32_t ring_bytes = *ring ? *ring : 0x80000u;
    uint32_t kick_bytes = *kick ? *kick : 0x8000u;
    if (original_dma_sizes.factor &&
        ring_bytes == original_dma_sizes.ring_bytes * original_dma_sizes.factor &&
        kick_bytes == original_dma_sizes.kick_bytes * original_dma_sizes.factor) return;
    if (ring_bytes > 0x400000u / factor || kick_bytes > ring_bytes / 2) return;
    original_dma_sizes.ring_bytes = ring_bytes;
    original_dma_sizes.kick_bytes = kick_bytes;
    original_dma_sizes.factor = factor;
    *ring = ring_bytes * factor;
    *kick = kick_bytes * factor;
    fprintf(stderr, "[GPU DMA] ring %u -> %u bytes, kick %u -> %u bytes\n",
            ring_bytes, ring_bytes * factor, kick_bytes, kick_bytes * factor);
}

int cttr_gpu_restore_push_buffer(volatile uint32_t *ring, volatile uint32_t *kick)
{
    if (!original_dma_sizes.factor ||
        *ring != original_dma_sizes.ring_bytes * original_dma_sizes.factor ||
        *kick != original_dma_sizes.kick_bytes * original_dma_sizes.factor) return 0;
    *ring = original_dma_sizes.ring_bytes;
    *kick = original_dma_sizes.kick_bytes;
    original_dma_sizes.factor = 0;
    fprintf(stderr, "[GPU DMA] retrying allocation with %u-byte guest ring\n", *ring);
    return 1;
}

enum {
    CTTR_DISABLE_IDLE_FLUSH = 16384
};

static unsigned flush_diagnostic_mode(void)
{
    static int initialized;
    static const char *mode_path;
    static ULONGLONG checked;
    static unsigned mode;
    if (!initialized) {
        mode_path = getenv("RECOMP_RENDER_DIAG");
        initialized = 1;
    }
    if (mode_path) {
        ULONGLONG now = GetTickCount64();
        if (!checked || now - checked >= 250) {
            FILE *file = fopen(mode_path, "r");
            if (file) {
                unsigned requested;
                if (fscanf(file, "%u", &requested) == 1) mode = requested;
                fclose(file);
            }
            checked = now;
        }
    }
    return mode;
}

/* Called only after the original MMIO condition says the GPU is still busy.
 * The caller still tests the flag and publishes PUT in the original order. */
void cttr_gpu_poll_wait(void)
{
    static int enabled = -1;
    if (enabled < 0) {
        const char *setting = getenv("RECOMP_GPU_POLL_YIELD");
        enabled = !setting || atoi(setting) != 0;
    }
    if (!enabled) return;
    volatile uint32_t *word = xbox_Nv2aRegPtr(0x100410);
    if (word) {
        uint32_t expected = *word;
        if (!(expected & 0x10000)) return;
        unsigned mode = flush_diagnostic_mode();
        if (!(mode & CTTR_DISABLE_IDLE_FLUSH)) {
            volatile uint32_t *put = xbox_Nv2aRegPtr(0x800040);
            volatile uint32_t *get = xbox_Nv2aRegPtr(0x800044);
            if (put && get) {
                uint32_t submitted = *put;
                if (submitted && *get == submitted && *put == submitted) {
                    /* With no submitted DMA pending, the PFB flush has
                     * nothing to drain. The interlocked operation orders
                     * guest writes before the caller publishes its next PUT. */
                    InterlockedCompareExchange((volatile LONG *)word, (LONG)(expected & ~0x10000u), (LONG)expected);
                    return;
                }
            }
        }
        /* Wake the executor now, then wait on its actual acknowledgement.
         * WaitOnAddress checks the value again atomically before sleeping;
         * completion between this read and the wait cannot be lost. The
         * bounded timeout leaves the original generated loop authoritative. */
        xbox_Nv2aWake();
        WaitOnAddress((volatile void *)word,&expected,sizeof expected,1);
        return;
    }
    SwitchToThread();
}
