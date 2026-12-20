#include <psp2/kernel/cpu.h>
#include <psp2/kernel/processmgr.h>
#include <psp2/kernel/threadmgr.h>
#include <psp2/display.h>
#include <psp2/ctrl.h>
#include <psp2/io/stat.h>
#include <psp2/power.h>
#include <vitaGL.h>
#include <stdio.h>
#include <stdint.h>

#define DIR "ux0:data/" TITLE_ID
enum { CORE3 = SCE_KERNEL_CPU_MASK_SYSTEM, WARMUP = 180, COUNT = 3600 };
static struct { uint32_t submit, swap, blanks; } frames[COUNT];

static int check_mask(SceSize size, void *arg) {
    (void)size;
    (void)arg;
    return sceKernelGetThreadCpuAffinityMask(sceKernelGetThreadId());
}

static int probe_core(void) {
    SceUID id = sceKernelCreateThread("probe3", check_mask, 0x10000100, 32768, 0, CORE3, NULL);
    if (id < 0) return id;
    int result = 0;
    int rc = sceKernelStartThread(id, 0, NULL);
    if (rc >= 0) rc = sceKernelWaitThreadEnd(id, &result, NULL);
    sceKernelDeleteThread(id);
    return rc < 0 ? rc : result;
}

int main(void) {
    /* Fixed clocks for every measurement: the game will run at these. */
    scePowerSetArmClockFrequency(444);
    scePowerSetBusClockFrequency(222);
    scePowerSetGpuClockFrequency(222);
    scePowerSetGpuXbarClockFrequency(166);
    int mask = probe_core();
    sceIoMkdir(DIR, 0777);
    vglInitExtended(0, 960, 544, 0, SCE_GXM_MULTISAMPLE_NONE);
    vglWaitVblankStart(GL_TRUE);
    unsigned prev = sceDisplayGetVcount();
    uint64_t start = sceKernelGetProcessTimeWide();
    int n = 0;
    for (int i = 0; i < WARMUP + COUNT; ++i) {
        SceCtrlData pad = {0};
        sceCtrlPeekBufferPositive(0, &pad, 1);
        if (pad.buttons & SCE_CTRL_START) break;
        glClearColor(0.03f, 0.06f, 0.12f, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        glEnable(GL_SCISSOR_TEST);
        glScissor((i * 4) % 920, 72, 40, 400);
        glClearColor(mask == CORE3 ? 0.1f : 1.f, 0.8f, 0.25f, 1);
        glClear(GL_COLOR_BUFFER_BIT);
        glDisable(GL_SCISSOR_TEST);
        uint64_t mid = sceKernelGetProcessTimeWide();
        vglSwapBuffers(GL_FALSE);
        unsigned now = sceDisplayGetVcount();
        uint64_t end = sceKernelGetProcessTimeWide();
        if (i >= WARMUP) {
            frames[n].submit = mid - start;
            frames[n].swap = end - mid;
            frames[n++].blanks = now - prev;
        }
        start = end;
        prev = now;
    }
    FILE *f = fopen(DIR "/frames.csv", "w");
    if (!f) return 1;
    fprintf(f, "submit_us,swap_us,vblanks,affinity\n");
    for (int i = 0; i < n; ++i)
        fprintf(f, "%u,%u,%u,%d\n", (unsigned)frames[i].submit,
                (unsigned)frames[i].swap, (unsigned)frames[i].blanks, mask);
    return fclose(f) != 0;
}
