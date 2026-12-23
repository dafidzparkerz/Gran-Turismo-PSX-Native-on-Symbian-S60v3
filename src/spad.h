/* The console's fixed addresses that the game uses, as our own memory (hw.c) */
#ifndef SPAD_H
#define SPAD_H
extern unsigned g_scratch[256]; extern unsigned short g_spureg[256];
unsigned hw_gpustat(void); unsigned hw_rcnt2(void); unsigned hw_rcnt2target(void); void hle_exec(void); void hle_next(const char *exe); void hle_wait(void); int hle_pace(int ticks, int want); int hle_race(int want); void gpu_showNow(void);
#ifdef PHONE
#define OURS_FILE "/d/ours.bin"
#else
#define OURS_FILE "build/ref/ours.bin"
#endif
 extern int g_autoDrive, g_finishAt; void hle_log(const char *f, ...); void hle_poll(void); extern char g_arena[]; extern unsigned g_arenaSize;
#endif
