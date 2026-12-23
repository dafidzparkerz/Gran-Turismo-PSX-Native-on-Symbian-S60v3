/* Test program: gtpc <disc.bin> <script> <out dir>. Script lines: "<blank> <KEY[+KEY]> [length]", "<blank> shot", "<blank> end". Time is counted, not measured, so every run is the same. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <setjmp.h>
#include <signal.h>
#include <sys/stat.h>
#include "plat_api.h"
extern int g_autoDrive, g_finishAt; extern int g_optW, g_optH, g_testSplit; int g_statAt = 1 << 30;
static unsigned long long t_us = 1000000; static const char *out; static FILE *logf_, *sndf; static int nshot, ended; static unsigned short last[320 * 240]; static int npres; static double sndn; int g_shotEvery;
static struct { int at, len, kind; unsigned b; } ev[4000]; static int nev;
extern unsigned hle_polls;
static void sound(void) { static short b[4096 * 2]; long long want = (long long)((t_us - 1000000) * 22050 / 1000000); int n = (int)(want - (long long)sndn) & ~31; while (n > 0) { int k = n > 4096 ? 4096 : n; snd_render(b, k); if (sndf) fwrite(b, 4, k, sndf); sndn += k; n -= k; } }
static int rend; static void adv(unsigned u) { t_us += u; if (t_us - 1000000 > (unsigned long long)(sndn * 1000000 / 22050) + 5000 && !rend) { rend = 1; sound(); rend = 0; } }
unsigned long long plat_us(void) { adv(3); return t_us; }
void plat_sleep_us(unsigned u) { adv(u); }
static int blank(void) { return (int)((t_us - 1000000) / 16718); }
static void ppm(const char *n) { char p[300]; FILE *f; int i; snprintf(p, 300, "%s/%s.ppm", out, n); f = fopen(p, "wb"); fprintf(f, "P6 320 240 255\n"); for (i = 0; i < 320 * 240; i++) { int c = last[i]; fputc((c & 31) * 255 / 31, f); fputc((c >> 5 & 31) * 255 / 31, f); fputc((c >> 10 & 31) * 255 / 31, f); } fclose(f); }
void plat_present(const unsigned short *px, int w, int h, int st) { int y; for (y = 0; y < 240; y++) memcpy(last + y * 320, px + y * st, 640); npres++; { static int late = -1; if (late < 0) late = getenv("LATE") ? atoi(getenv("LATE")) : 0; if (late && blank() > 2100) adv(late); } }
unsigned plat_buttons(void) { int i, v = blank(); unsigned b = 0; for (i = 0; i < nev; i++) if (ev[i].kind == 0 && v >= ev[i].at && v < ev[i].at + ev[i].len) b |= ev[i].b; return b; }
const volatile unsigned char *plat_key_counts(void) { return 0; }
void plat_log(const char *s) { fprintf(logf_, "[%d] %s", blank(), s); fflush(logf_); fprintf(stdout, "[%d] %s", blank(), s); }
int plat_quit(void) { int i, v = blank(); char n[32]; for (i = 0; i < nev; i++) if (ev[i].kind && v >= ev[i].at) { if (ev[i].kind == 1) { snprintf(n, 32, "s%05d", ev[i].at); ppm(n); ev[i].kind = 3; } else if (ev[i].kind == 2) ended = 1; } return ended; }
void snd_lock(void) {} void snd_unlock(void) {}
int p_open(const char *p, int m) { return open(p, m == 0 ? O_RDONLY : m == 1 ? O_RDWR | O_CREAT | O_TRUNC : O_RDWR, 0644); }
int p_read(int h, int pos, void *b, int n) { return pread(h, b, n, pos); } int p_write(int h, int pos, const void *b, int n) { return pwrite(h, b, n, pos); }
static int s_rr; void p_read_start(int h, int pos, void *b, int n) { s_rr = p_read(h, pos, b, n); } int p_read_wait(void) { return s_rr; }
int p_size(int h) { struct stat s; fstat(h, &s); return s.st_size; } void p_close(int h) { close(h); } void p_exit(int c) { exit(c); }
int hle_setjmp(void **); 
static const char *kn[16] = { "SELECT", "L3", "R3", "START", "UP", "RIGHT", "DOWN", "LEFT", "L2", "R2", "L1", "R1", "TRI", "CIR", "X", "SQR" };
extern int gpu_dump(unsigned short *);
static void crash(int sig, siginfo_t *si, void *uc) { unsigned *fp, i; ucontext_t *c = uc; fp = (unsigned *)c->uc_mcontext.gregs[REG_EBP]; printf("[%d] CRASH signal %d at %08x address %p\nBT %08x", blank(), sig, (unsigned)c->uc_mcontext.gregs[REG_EIP], si->si_addr, (unsigned)c->uc_mcontext.gregs[REG_EIP]); for (i = 0; i < 16 && fp && (unsigned)fp > 0x1000 && !((unsigned)fp & 3); i++) { printf(" %08x", fp[1]); if (fp[0] <= (unsigned)fp) break; fp = (unsigned *)fp[0]; } printf("\n"); fflush(stdout); ppm("crash"); _exit(9); }
static void watch(int g, siginfo_t *si, void *uc) { static unsigned long long o; if (o == t_us) { printf("HANG\n"); crash(g, si, uc); } o = t_us; alarm(2); }
int main(int c, char **v) { FILE *f; char l[200]; struct sigaction sa; static char ss[65536]; stack_t st = { ss, 0, sizeof ss }; if (c < 4) return 1; out = v[3]; mkdir(out, 0755); snprintf(l, 200, "%s/log.txt", out); logf_ = fopen(l, "w"); if (getenv("SND")) sndf = fopen(getenv("SND"), "wb");
	sigaltstack(&st, 0); memset(&sa, 0, sizeof sa); sa.sa_sigaction = crash; sa.sa_flags = SA_SIGINFO | SA_ONSTACK; sigaction(SIGSEGV, &sa, 0); sigaction(SIGILL, &sa, 0); sigaction(SIGFPE, &sa, 0); sigaction(SIGBUS, &sa, 0); sigaction(SIGABRT, &sa, 0); sigaction(SIGTERM, &sa, 0); sigaction(SIGTRAP, &sa, 0); sa.sa_sigaction = watch; sigaction(SIGALRM, &sa, 0); alarm(2);
	f = fopen(v[2], "r"); while (f && fgets(l, 200, f)) { char w[100]; int at, len = 4, n = sscanf(l, "%d %99s %d", &at, w, &len); if (n < 2 || l[0] == '#') continue; ev[nev].at = at; ev[nev].len = len;
		if (!strcmp(w, "shot")) { ev[nev].kind = 1; if (n == 3) { int e; for (e = 1; e < 2000 && at + e * len < 100000 && nev < 3990; e++) {} } } else if (!strcmp(w, "shots")) { int k; for (k = 0; k < 60 && nev < 3990; k++) { ev[nev].at = at + k * len; ev[nev++].kind = 1; } continue; } else if (!strcmp(w, "end")) ev[nev].kind = 2; else { char *t = strtok(w, "+"); for (; t; t = strtok(0, "+")) { int i; for (i = 0; i < 16; i++) if (!strcmp(t, kn[i])) ev[nev].b |= 1u << i; } } nev++; }
	n_: ; g_autoDrive = getenv("AUTO") != 0; g_testSplit = getenv("SPLIT") != 0; if (getenv("LOW")) sscanf(getenv("LOW"), "%dx%d", &g_optW, &g_optH); if (getenv("STAT")) g_statAt = atoi(getenv("STAT")); g_finishAt = getenv("FIN") ? atoi(getenv("FIN")) : 0; int r = gt_run(v[1], getenv("CARD") ? getenv("CARD") : out, 0); if (getenv("VRAM")) { static unsigned short vr[1024 * 512]; int i; gpu_dump(vr); f = fopen(getenv("VRAM"), "wb"); fprintf(f, "P6 1024 512 255\n"); for (i = 0; i < 1024 * 512; i++) { int k = vr[i]; fputc((k & 31) * 8, f); fputc((k >> 5 & 31) * 8, f); fputc((k >> 10 & 31) * 8, f); } fclose(f); }
	{ extern int g_skipped; printf("skipped %d\n", g_skipped); } printf("result %d, %d pictures shown, %d blanks\n", r, npres, blank()); return r; }
__asm__(".globl hle_setjmp\nhle_setjmp: mov 4(%esp),%eax\n mov %ebx,(%eax)\n mov %esi,4(%eax)\n mov %edi,8(%eax)\n mov %ebp,12(%eax)\n lea 4(%esp),%ecx\n mov %ecx,16(%eax)\n mov (%esp),%ecx\n mov %ecx,20(%eax)\n xor %eax,%eax\n ret\n"
	".globl hle_longjmp\nhle_longjmp: mov 4(%esp),%edx\n mov 8(%esp),%eax\n mov (%edx),%ebx\n mov 4(%edx),%esi\n mov 8(%edx),%edi\n mov 12(%edx),%ebp\n mov 16(%edx),%esp\n jmp *20(%edx)\n");
int getenv_ours(void) { return getenv("OURS") != 0; }
