/* The console around the game: interrupts, clock, pads, events, disc drive, memory cards and the change from one program to the next.
   Nothing here runs by itself: interrupts are looked for (hle_poll) wherever the game waits or lets them in again. */
#include "plat_api.h"
#include "spad.h"
#include <kernel.h>
#include <stdarg.h>
typedef unsigned char u8; typedef unsigned short u16; typedef unsigned u32; typedef unsigned long long u64; typedef long long s64;
void *memcpy(void *, const void *, __SIZE_TYPE__); void *memset(void *, int, __SIZE_TYPE__); int memcmp(const void *, const void *, __SIZE_TYPE__);
unsigned g_scratch[256] __attribute__((aligned(1024))); unsigned g_arenaSize = 0x300000; char g_arena[0x300000] __attribute__((aligned(16)));

/* ---- small library ---- */
static int fmt(char *o, int cap, const char *f, const u32 *a) { int n = 0;
#define PUT(c) { if (n < cap - 1) o[n] = c; n++; }
	for (; *f; f++) { int w = 0, z = 0, left = 0, i = 0, neg = 0; char t[16]; u32 v; if (*f != '%') { PUT(*f); continue; } f++; if (*f == '-') { left = 1; f++; } if (*f == '0') z = 1; while (*f >= '0' && *f <= '9') w = w * 10 + *f++ - '0'; while (*f == 'l' || *f == 'h') f++;
		if (*f == '%') { PUT('%'); continue; } if (*f == 'c') { PUT((char)*a++); continue; }
		if (*f == 's') { const char *s = (const char *)*a++; int l = 0; if (!s) s = "(null)"; while (s[l]) l++; if (!left) for (i = l; i < w; i++) PUT(' '); for (i = 0; i < l; i++) PUT(s[i]); if (left) for (; i < w; i++) PUT(' '); continue; }
		v = *a++; if (*f == 'd' || *f == 'i') { if ((int)v < 0) { neg = 1; v = -v; } } else if (*f != 'u' && *f != 'x' && *f != 'X' && *f != 'p') continue;
		if (*f == 'x' || *f == 'X' || *f == 'p') do t[i++] = "0123456789abcdef"[v & 15]; while (v >>= 4); else do t[i++] = '0' + v % 10; while (v /= 10);
		if (neg) { if (z) { PUT('-'); w--; } else t[i++] = '-'; } if (!left) for (; w > i; w--) PUT(z ? '0' : ' '); neg = i; while (i) PUT(t[--i]); if (left) for (; w > neg; w--) PUT(' '); }
	o[n < cap ? n : cap - 1] = 0; return n; }
void hle_log(const char *f, ...) { char b[300]; va_list a; va_start(a, f); fmt(b, sizeof b, f, (const u32 *)a); plat_log(b); }
int hle_printf(const char *f, ...) { char b[300]; va_list a; va_start(a, f); fmt(b, sizeof b, f, (const u32 *)a); plat_log(b); return 0; }
int hle_sprintf(char *o, const char *f, ...) { va_list a; va_start(a, f); return fmt(o, 240, f, (const u32 *)a); }
/* null pointers: address 0 could be read on the console */
int hle_strcmp(const char *a, const char *b) { if (!a) a = ""; if (!b) b = ""; while (*a && *a == *b) a++, b++; return (u8)*a - (u8)*b; }
int hle_strncmp(const char *a, const char *b, int n) { if (!a) a = ""; if (!b) b = ""; for (; n > 0; n--, a++, b++) { if (*a != *b) return (u8)*a - (u8)*b; if (!*a) break; } return 0; }
char *hle_strcpy(char *d, const char *s) { char *r = d; if (!s) s = ""; while ((*d++ = *s++)) ; return r; }
int hle_strlen(const char *s) { int n = 0; if (!s) return 0; while (s[n]) n++; return n; }
char *hle_strstr(const char *a, const char *b) { int n = hle_strlen(b); for (; *a; a++) if (!hle_strncmp(a, b, n)) return (char *)a; return n ? 0 : (char *)a; }
char *crt_strcpy(char *d, const char *s) { return hle_strcpy(d, s); }
int crt_strlen(const char *s) { return hle_strlen(s); }
char *crt_strrchr(const char *s, int c) { char *r = 0; do if (*s == (char)c) r = (char *)s; while (*s++); return r; }
int hle_abs(int v) { return v < 0 ? -v : v; }
int hle_tolower(int c) { return c >= 'A' && c <= 'Z' ? c + 32 : c; }

/* ---- interrupts ---- */
static int in_irq, crit; static int s_got; static u32 s_polls;
#define VB_US 16718
static u64 s_next; static int s_vb, s_seen; static void (*vb_cb)(void);
static void pad_put(void); static int cd_poll(void); static int ev_poll(void);
static void vblank(void) { s_vb++; pad_put(); if (vb_cb) vb_cb(); spu_sync(); }
void hle_quit(void);
void hle_poll(void) { u64 n; int k = 0;
	if (in_irq || crit) return; if (plat_quit()) hle_quit();
	in_irq = 1; s_polls++; n = plat_us(); if (!s_next) s_next = n + VB_US;
	if (n > s_next + 30 * VB_US) s_next = n;                              /* the phone was busy elsewhere */
	while (n >= s_next) { vblank(); s_next += VB_US; s_got = 1; }
	while (k++ < 64 && (cd_poll() | ev_poll() | mdec_poll())) s_got = 1;
	gpu_vblank(); in_irq = 0; }
static unsigned cd_wait(u64 n);
/* an empty waiting loop of the game */
void hle_wait(void) { s_got = 0; hle_poll(); if (!s_got && !in_irq) { u64 n = plat_us(); unsigned w = n < s_next ? (unsigned)(s_next - n) : 0, c = cd_wait(n); if (c < w) w = c; if (w) plat_sleep_us(w); hle_poll(); } }
/* The race advances one fixed step per picture, `want` blanks each. When a picture was late the blanks lost are made up: shorter waits, and at most two pictures in a row are not drawn.
   Returns the blanks to wait for, counted from the last flip; ticks: how many have passed. 0: the loop is over */
extern int s_skipDraw, s_noShow; int g_skipped, g_testSplit;
int hle_pace(int ticks, int want) { static int due; int late; hle_poll(); s_noShow = s_skipDraw; if (!want) { s_noShow = s_skipDraw = 0; due = 0; return 0; }
	if (!due || due > s_vb || s_vb - due > 12) due = s_vb - ticks; due += want; late = s_vb - due;
	if (late > 0 && s_skipDraw < 2) { s_skipDraw++; g_skipped++; } else { s_skipDraw = 0; if (late > 4) due = s_vb - 4; }
	return late >= 0 ? ticks : ticks - late; }
/* A race: called before the keys are looked at; waits until the next picture is due. 1: too late, this one is only calculated and neither built nor drawn (at most two in a row). want 0: the race is over */
int hle_race(int want) { static int due; int late; hle_poll(); if (!want) { s_noShow = s_skipDraw = 0; due = 0; return 0; }
	if (!due || due > s_vb || s_vb - due > 12) due = s_vb; else due += want; while (s_vb < due) hle_wait(); late = s_vb - due; s_noShow = 1;
	if (late > 0 && s_skipDraw < 2) { s_skipDraw++; g_skipped++; return 1; } s_skipDraw = 0; if (late > 4) due = s_vb - 4; return 0; }
int EnterCriticalSection(void) { int r = !crit; if (!in_irq) crit = 1; return r; }
void ExitCriticalSection(void) { if (in_irq) return; crit = 0; hle_poll(); }
int VSync(int mode) { int t; if (mode < 0) { hle_poll(); return s_vb; } if (mode == 1) return (int)((plat_us() / 64) & 0xffff);
	hle_poll(); if (mode == 0) t = s_vb + 1; else { t = s_seen + mode; if (t <= s_vb) t = s_vb; }
	if (in_irq) return 0; crit = 0; while (s_vb < t) hle_wait(); s_seen = s_vb; return 0; }
void *VSyncCallback(void (*f)(void)) { void *o = (void *)vb_cb; vb_cb = f; return o; }
int ResetCallback(void) { return 0; }
int StopCallback(void) { vb_cb = 0; return 0; }
void FlushCache(void) {}
/* counters: system clock / 8 */
static unsigned s_cnt, s_target, s_stat;
unsigned hw_rcnt2(void) { s_cnt = (unsigned)(plat_us() * 42336 / 10000) & 0xffff; return (unsigned)&s_cnt; }
unsigned hw_rcnt2target(void) { return (unsigned)&s_target; }
unsigned hw_gpustat(void) { hle_poll(); s_stat = 0x14802000u | (s_vb & 1 ? 0x80000000u : 0); return (unsigned)&s_stat; }
int SetRCnt(int s, u16 t, int m) { return 1; } int StartRCnt(int s) { return 1; } int StopRCnt(int s) { return 1; } int ResetRCnt(int s) { return 1; }

/* ---- pads: port 1 a digital pad, port 2 empty ---- */
static u8 *s_pad[2]; static int s_padOn;
static void pad_put(void) { static u8 h0[16], r0[16]; static unsigned carry, last; const volatile u8 *n = plat_key_counts(); unsigned hit = 0, rel = 0, b, again; int i;
	if (!s_padOn || !s_pad[0]) return;
	for (i = 0; n && i < 16; i++) { u8 h = n[i], r = n[16 + i]; if ((signed char)(h - h0[i]) > 0) hit |= 1u << i; if (r != r0[i]) rel |= 1u << i; h0[i] = h; r0[i] = r; }
	b = plat_buttons() | hit | carry; again = last & rel & hit; b &= ~again; carry = again; last = b; b = ~b;      /* a short press still lasts one picture */
	s_pad[0][0] = 0; s_pad[0][1] = 0x41; s_pad[0][2] = b; s_pad[0][3] = b >> 8; if (s_pad[1]) s_pad[1][0] = 0xff; }
void PadInitDirect(u8 *a, u8 *b) { s_pad[0] = a; s_pad[1] = b; if (a) a[0] = 0xff; if (b) b[0] = 0xff; }
void PadStartCom(void) { s_padOn = 1; }
void PadStopCom(void) { s_padOn = 0; }
int PadGetState(int port) { return port == 0 ? 6 : 0; }
int PadInfoAct(int p, int a, int t) { return 0; }
void PadSetAct(int p, u8 *t, int n) {}
int PadSetActAlign(int p, u8 *t) { return 1; }

/* ---- events ---- */
static struct { u32 desc; int spec, mode, on; int (*fn)(void); } s_ev[32]; static struct { u32 desc; int spec; } s_evq[8]; static int s_evn;
int OpenEvent(u32 desc, int spec, int mode, int (*fn)(void)) { int i; for (i = 0; i < 32; i++) if (!s_ev[i].desc) { s_ev[i].desc = desc; s_ev[i].spec = spec; s_ev[i].mode = mode; s_ev[i].fn = fn; s_ev[i].on = 0; return i; } return -1; }
int CloseEvent(int e) { if ((u32)e < 32) s_ev[e].desc = 0; return 1; }
int EnableEvent(int e) { if ((u32)e < 32) s_ev[e].on = 1; return 1; }
int DisableEvent(int e) { if ((u32)e < 32) s_ev[e].on = 0; return 1; }
static void deliver(u32 desc, int spec) { if (s_evn < 8) { s_evq[s_evn].desc = desc; s_evq[s_evn++].spec = spec; } }
static int ev_poll(void) { int i, q; if (!s_evn) return 0; for (q = 0; q < s_evn; q++) for (i = 0; i < 32; i++) if (s_ev[i].desc == s_evq[q].desc && s_ev[i].spec == s_evq[q].spec && s_ev[i].on && s_ev[i].fn) s_ev[i].fn(); s_evn = 0; return 1; }

/* ---- memory card: one image in port 1, the usual 128 KB format of the emulators ---- */
#define SW(e) deliver(SwCARD, e)
#define HW(e) deliver(HwCARD, e)
static u8 s_card[0x20000]; static char s_cardPath[256]; static int s_cardOk;
#define DIR(b) (s_card + (b) * 128)
#define RD32(p) ((p)[0] | (p)[1] << 8 | (p)[2] << 16 | (p)[3] << 24)
static void wr32(u8 *p, u32 v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }
static void sum(u8 *f) { int i, x = 0; for (i = 0; i < 127; i++) x ^= f[i]; f[127] = x; }
static void freeBlock(int b) { u8 *d = DIR(b); memset(d, 0, 128); d[0] = 0xa0; d[8] = d[9] = 0xff; sum(d); }
static void cardFormat(void) { int i; memset(s_card, 0, sizeof s_card); s_card[0] = 'M'; s_card[1] = 'C'; sum(s_card); for (i = 1; i < 16; i++) freeBlock(i); for (i = 16; i < 36; i++) { memset(DIR(i), 0xff, 128); memset(DIR(i) + 4, 0, 4); DIR(i)[127] = 0; sum(DIR(i)); } memcpy(DIR(63), s_card, 128); }
static void cardSave(int pos, int n) { int h = p_open(s_cardPath, 2), r; if (h < 0) { h = p_open(s_cardPath, 1); pos = 0; n = sizeof s_card; } if (h < 0) { hle_log("memory card file cannot be written: %s\n", s_cardPath); return; }
	r = p_write(h, pos, s_card + pos, n); p_close(h); if (r != n) hle_log("memory card file: write failed\n"); }
static void cardLoad(void) { int h = p_open(s_cardPath, 0); if (h >= 0 && p_read(h, 0, s_card, sizeof s_card) == (int)sizeof s_card) s_cardOk = 1; else cardFormat(); if (h >= 0) p_close(h); s_cardOk = 1; }
static int s_newCard = 1;
void _bu_init(void) {} void InitCARD(int v) {} int StartCARD(void) { return 1; } int StopCARD(void) { return 1; }
int _card_info(int ch) { if (ch >> 4) SW(EvSpTIMOUT); else if (s_newCard) SW(EvSpNEW); else SW(EvSpIOE); return 1; }
int _card_clear(int ch) { s_newCard = 0; HW(EvSpIOE); return 1; }
int _card_load(int ch) { if (ch >> 4) SW(EvSpTIMOUT); else if (s_card[0] != 'M' || s_card[1] != 'C') SW(EvSpNEW); else SW(EvSpIOE); return 1; }
int _card_read(int ch, int b, u8 *d) { if (ch >> 4 || (u32)b >= 1024) { HW(EvSpTIMOUT); return 1; } memcpy(d, s_card + b * 128, 128); HW(EvSpIOE); return 1; }
int _card_write(int ch, int b, u8 *d) { if (ch >> 4 || (u32)b >= 1024) { HW(EvSpTIMOUT); return 1; } if (d) { memcpy(s_card + b * 128, d, 128); cardSave(b * 128, 128); } HW(EvSpIOE); return 1; }
/* files on it: "bu00:NAME" */
static const char *cardName(const char *p) { if (p[0] != 'b' || p[1] != 'u' || p[2] != '0') return 0; while (*p && *p != ':') p++; return *p ? p + 1 : 0; }
static int s_scan; static char s_pat[24];
static int match(const char *p, const char *n) { for (; *p; p++, n++) { if (*p == '*') { p++; do if (match(p, n)) return 1; while (*n++); return 0; } if (*p == '?' ? !*n : *p != *n) return 0; } return !*n; }
static int cardFind(const char *n) { int i; if (n) for (i = 1; i < 16; i++) if (DIR(i)[0] == 0x51 && !hle_strncmp((char *)DIR(i) + 10, n, 20)) return i; return 0; }
struct DIRENTRY *nextfile(struct DIRENTRY *e) { for (; s_scan < 16; s_scan++) { u8 *d = DIR(s_scan); if (d[0] == 0x51 && match(s_pat, (char *)d + 10)) { memset(e, 0, sizeof *e); memcpy(e->name, d + 10, 20); e->attr = 0x50; e->size = RD32(d + 4); e->head = s_scan; s_scan++; return e; } } return 0; }
struct DIRENTRY *hle_firstfile(char *path, struct DIRENTRY *e) { const char *n = cardName(path); int i; if (!n) return 0; for (i = 0; i < 23 && n[i]; i++) s_pat[i] = n[i]; s_pat[i] = 0; s_scan = 1; return nextfile(e); }
static struct { int used, blk, pos, size, nowait; } s_fd[4];
int hle_open(const char *path, int mode) { const char *n = cardName(path); int b, i; if (!n) return -1; b = cardFind(n);
	if (mode & 0x200) { int want = (u32)mode >> 16, fr = 0, prev = 0, first = 0; if (b) return -1; if (want < 1) want = 1; for (i = 1; i < 16; i++) if ((DIR(i)[0] & 0xf0) == 0xa0) fr++; if (fr < want) return -1;
		for (i = 1, fr = 0; fr < want; i++) if ((DIR(i)[0] & 0xf0) == 0xa0) { u8 *d = DIR(i); memset(d, 0, 128); d[0] = fr == 0 ? 0x51 : fr == want - 1 ? 0x53 : 0x52; d[8] = d[9] = 0xff; if (!fr) { int k; first = i; wr32(d + 4, want * 8192); for (k = 0; k < 20 && n[k]; k++) d[10 + k] = n[k]; } else { DIR(prev)[8] = i - 1; DIR(prev)[9] = 0; sum(DIR(prev)); } sum(d); prev = i; fr++; }
		cardSave(0, 2048); b = first; }
	if (!b) return -1; for (i = 0; i < 4; i++) if (!s_fd[i].used) { s_fd[i].used = 1; s_fd[i].blk = b; s_fd[i].pos = 0; s_fd[i].size = RD32(DIR(b) + 4); s_fd[i].nowait = mode & 0x8000; return i; } return -1; }
int hle_close(int f) { if ((u32)f >= 4 || !s_fd[f].used) return -1; s_fd[f].used = 0; return f; }
int hle_lseek(int f, int o, int w) { if ((u32)f >= 4 || !s_fd[f].used) return -1; return s_fd[f].pos = w == 1 ? s_fd[f].pos + o : o; }
static int cardIo(int f, u8 *p, int n, int wr) { int done = 0; if ((u32)f >= 4 || !s_fd[f].used) return -1; if (n > s_fd[f].size - s_fd[f].pos) { SW(EvSpERROR); return -1; }
	while (done < n) { int b = s_fd[f].blk, k = s_fd[f].pos >> 13, o = s_fd[f].pos & 8191, m = 8192 - o; while (k-- > 0) b = DIR(b)[8] + 1; if (b < 1 || b > 15) { SW(EvSpERROR); return -1; } if (m > n - done) m = n - done;
		if (wr) { memcpy(s_card + b * 8192 + o, p, m); cardSave(b * 8192 + o, m); } else memcpy(p, s_card + b * 8192 + o, m); p += m; done += m; s_fd[f].pos += m; }
	SW(EvSpIOE); return s_fd[f].nowait ? 0 : n; }
int hle_read(int f, void *p, int n) { return cardIo(f, p, n, 0); }
int hle_write(int f, void *p, int n) { return cardIo(f, p, n, 1); }
int hle_erase(const char *path) { int b = cardFind(cardName(path)), k; if (!b) { HW(EvSpERROR); return 0; } for (k = 0; k < 15 && b >= 1 && b < 16; k++) { int nx = DIR(b)[9] == 0xff ? 0 : DIR(b)[8] + 1; freeBlock(b); b = nx; } cardSave(0, 2048); HW(EvSpIOE); return 1; }
int hle_rename(const char *a, const char *c) { int b = cardFind(cardName(a)), k; const char *n = cardName(c); if (!b || !n || cardFind(n)) { HW(EvSpERROR); return 0; } memset(DIR(b) + 10, 0, 21); for (k = 0; k < 20 && n[k]; k++) DIR(b)[10 + k] = n[k]; sum(DIR(b)); cardSave(0, 2048); HW(EvSpIOE); return 1; }
int hle_format(const char *path) { if (!cardName(path)) { HW(EvSpTIMOUT); return 0; } cardFormat(); cardSave(0, sizeof s_card); HW(EvSpIOE); return 1; }
/* the console's font has only Japanese characters */
u16 *Krom2RawAdd2(int code) { static u16 blank[16]; return blank; }

/* ---- disc drive ---- */
typedef struct { u8 minute, second, sector, track; } Loc; typedef void (*Cb)(int, u8 *);
#define BCD(v) ((v) / 10 << 4 | (v) % 10)
#define UNB(v) (((v) >> 4) * 10 + ((v) & 15))
static int s_disc = -1, s_discSec;
/* Music and films are read 16 sectors at a time, and the next 16 already while the game goes on: waiting for the card takes 5-10 ms, nine times a second. s_ra[0] the ones in use, s_ra[1] the next */
#define RAN 16
static u8 s_raB[2][RAN][2352]; static struct { int at, n; } s_ra = { -1, 0 }; static int s_raCur, s_raNext = -1;            /* s_raNext: first sector on its way */
int disc_read(int lba, u8 *raw) { if (lba < 0 || lba >= s_discSec) return 0;
	if (s_ra.at < 0 || lba < s_ra.at || lba >= s_ra.at + s_ra.n) { int seq = s_ra.at >= 0 && lba == s_ra.at + s_ra.n, n; 
		if (s_raNext >= 0) { n = p_read_wait() / 2352; if (s_raNext == lba && n > 0) { s_raCur ^= 1; s_ra.n = n; } else s_raNext = -1; }
		if (s_raNext < 0) { n = p_read(s_disc, lba * 2352, s_raB[s_raCur], (seq ? RAN : 4) * 2352) / 2352; s_ra.n = n; if (n <= 0) { s_ra.at = -1; return 0; } }
		s_ra.at = lba; s_raNext = -1; if (seq && lba + s_ra.n < s_discSec) { s_raNext = lba + s_ra.n; p_read_start(s_disc, s_raNext * 2352, s_raB[s_raCur ^ 1], RAN * 2352); } }
	memcpy(raw, s_raB[s_raCur][lba - s_ra.at], 2352); return 1; }
static struct { Cb sync, ready; int pend; u8 res[8]; int intr, mode, ff, fc, set, lba, reading, first, video; u64 t0; int n; u8 sec[2352]; int secPos, xa; u32 began; u64 due; } cd = { 0, 0, 0, {0}, 0, 0, 0, 0, 0, 0, 0 };
Loc *CdIntToPos(int i, Loc *p) { i += 150; p->sector = BCD(i % 75); i /= 75; p->second = BCD(i % 60); p->minute = BCD(i / 60); return p; }
int CdPosToInt(Loc *p) { return (UNB(p->minute) * 60 + UNB(p->second)) * 75 + UNB(p->sector) - 150; }
int CdInit(void) { cd.sync = cd.ready = 0; cd.pend = cd.reading = cd.mode = 0; return 1; }
void *CdSyncCallback(Cb f) { void *o = (void *)cd.sync; cd.sync = f; return o; }
void *CdReadyCallback(Cb f) { void *o = (void *)cd.ready; cd.ready = f; return o; }
static int cd_stat(void) { return 2 | (cd.reading ? 0x20 : 0); }
static void cd_stopread(void) { cd.reading = 0; if (cd.xa) { cd.xa = 0; xa_stop(); } }
int CdControlF(int com, u8 *p) { u8 *r = cd.res; int i; memset(r, 0, 8); cd.intr = 2; cd.pend = 1; cd.due = plat_us() + 1000;   /* the drive takes its time, and the music player asks again at once after each answer */
	switch (com & 255) {
	case 2: cd.set = CdPosToInt((Loc *)p); break;
	case 6: case 0x1b: cd_stopread(); cd.lba = cd.set; cd.reading = 1; cd.t0 = plat_us(); cd.n = 0; cd.began = s_polls; cd.video = 0; break;
	case 7: case 8: case 9: case 0x15: case 0x16: cd_stopread(); break;
	case 0x0d: cd.ff = p[0]; cd.fc = p[1]; break;
	case 0x0e: cd.mode = p[0]; break;
	case 0x10: memcpy(r, cd.sec + 12, 8); return 1;
	case 0x13: r[0] = 2; r[1] = 1; r[2] = 1; return 1;
	case 0x14: { Loc l; CdIntToPos(p[0] == 0 ? s_discSec : 0, &l); r[0] = 2; r[1] = l.minute; r[2] = l.second; return 1; }
	case 1: case 0xb: case 0xc: case 0xa: break;
	default: hle_log("cd: command %x\n", com); }
	r[0] = cd_stat(); return 1; }
int CdControl(int com, u8 *p, u8 *res) { int r = CdControlF(com, p); cd.pend = 0; if (res) memcpy(res, cd.res, 8); return r; }
int CdGetSector(void *d, int words) { int n = words * 4, l = sizeof cd.sec - cd.secPos; if (n > l) { memset((u8 *)d + l, 0, n - l); n = l; } memcpy(d, cd.sec + cd.secPos, n); cd.secPos += n; return 1; }
/* one sector of a running read; plain data comes as fast as it can be read, streams at the drive's speed (music up to half a second early: the sound buffer takes it) */
static u64 cd_due(void) { int per = cd.mode & 0x80 ? 6667 : 13333; if (!(cd.mode & 0x40)) return 0; { u64 t = cd.t0 + (u64)cd.n * per; return cd.video ? t : t > 400000 ? t - 400000 : 0; } }
static unsigned cd_wait(u64 n) { u64 d; if (cd.pend) return cd.due <= n ? 0 : (unsigned)(cd.due - n); if (!cd.reading) return ~0u; d = cd_due(); return d <= n ? 0 : (unsigned)(d - n); }
static int s_budget;
static int cd_poll(void) { u8 res[8];
	if (cd.pend && plat_us() >= cd.due) { cd.pend = 0; memcpy(res, cd.res, 8); if (cd.sync) cd.sync(cd.intr, res); return 1; }
	if (!cd.reading || cd.began == s_polls) return 0;                       /* never in the call that started the read: the game counts on some time in between */
	{ u64 n = plat_us(), d = cd_due(); if (n < d) return 0; }
	if (!disc_read(cd.lba, cd.sec)) { cd_stopread(); hle_log("cd: read error at %d\n", cd.lba); res[0] = 3; res[1] = 0x10; if (cd.ready) cd.ready(5, res); return 1; }
	cd.lba++; cd.n++;
	if ((cd.mode & 0x40) && (cd.sec[18] & 0x44) == 0x44) { if (!(cd.mode & 8) || (cd.sec[16] == cd.ff && cd.sec[17] == cd.fc)) { if (!cd.xa) { cd.xa = 1; xa_start(cd.video); } xa_sector(cd.sec); } return 1; }
	if (cd.mode & 0x40) cd.video = 1;
	cd.secPos = cd.mode & 0x20 ? 12 : cd.mode & 0x10 ? 12 : 24; res[0] = cd_stat(); memset(res + 1, 0, 7); if (cd.ready) cd.ready(1, res); return 1; }

/* ---- programs ---- */
extern int BOOT_main(int, char **), GTOS_main(int, char **), GTMENU_main(int, char **), GTMAIN_main(int, char **), GTEND_main(int, char **);
extern void BOOT_crt_runtime_init(void), GTOS_crt_runtime_init(void), GTMENU_crt_runtime_init(void), GTMAIN_crt_runtime_init(void), GTEND_crt_runtime_init(void);
#define X(p) extern char p##_data0[], p##_data1[], p##_bss0[], p##_bss1[];
#define ALL X(BOOT) X(GTOS) X(GTMENU) X(GTMAIN) X(GTEND)
ALL
#undef X
#define X(p) { #p, p##_main, p##_crt_runtime_init, p##_data0, p##_data1, p##_bss0, p##_bss1, 0 },
static struct { const char *name; int (*main)(int, char **); void (*init)(void); char *d0, *d1, *b0, *b1, *copy; } s_prog[] = { ALL };
static char s_copies[0xc0000]; static int s_copied; static int s_prog_n, s_running; static void *s_jmp[32]; int hle_setjmp(void **); void hle_longjmp(void **, int);
void hle_next(const char *exe) { int i; hle_log("next: %s\n", exe); for (i = 0; i < 5; i++) { const char *a = s_prog[i].name, *b = exe; while (*a && hle_tolower(*a) == hle_tolower(*b)) a++, b++; if (!*a && *b == '.') { s_prog_n = i; return; } } hle_log("unknown program\n"); }
int g_finishAt;    /* tests: the player crosses the line at this step of a race */
int g_autoDrive;   /* tests: the game's own driver steers the player's car */
#ifdef __arm__
__asm__(".text\n.arm\n.align 2\n.global hle_setjmp\n.type hle_setjmp,%function\nhle_setjmp:\n stmia r0, {r4-r11, sp, lr}\n mov r0, #0\n bx lr\n"
	".global hle_longjmp\n.type hle_longjmp,%function\nhle_longjmp:\n ldmia r0, {r4-r11, sp, lr}\n mov r0, r1\n bx lr\n");
#endif
void hle_exec(void) { hle_longjmp(s_jmp, 1); }
void hle_quit(void) { hle_longjmp(s_jmp, 2); }
void _crt_exit(int c) { hle_log("exit %d\n", c); hle_quit(); }
void _crt_return(void) { hle_quit(); }
void (*__DTOR_LIST__[2])(void);
int hle_program(void) { return s_running; }
static int run(const char *disc, const char *carddir) { int i, n; char *c = s_cardPath;
	s_disc = p_open(disc, 0); if (s_disc < 0) { hle_log("disc image missing: %s\n", disc); return 1; } s_discSec = p_size(s_disc) / 2352; if (s_discSec < 1000) { hle_log("disc image too small\n"); return 2; }
	if (!disc_read(16, cd.sec) || memcmp(cd.sec + 25, "CD001", 5)) { hle_log("not a disc image with 2352 byte sectors\n"); return 3; }
	while (*carddir) *c++ = *carddir++; hle_strcpy(c, "/card1.mcr"); cardLoad(); gte_init(); gpu_init(); spu_init();
	n = hle_setjmp(s_jmp); if (n == 2) { hle_log("end\n"); xa_stop(); p_close(s_disc); return 0; }
	in_irq = crit = s_evn = 0; vb_cb = 0; cd.sync = cd.ready = 0; cd.pend = 0; cd_stopread(); memset(s_ev, 0, sizeof s_ev); memset(s_fd, 0, sizeof s_fd); s_padOn = 0;
	i = s_running = s_prog_n; { int l = s_prog[i].d1 - s_prog[i].d0;
		if (!s_prog[i].copy) { if (s_copied + l > (int)sizeof s_copies) { hle_log("copy space too small: %d\n", s_copied + l); return 4; } s_prog[i].copy = s_copies + s_copied; s_copied += (l + 15) & ~15; memcpy(s_prog[i].copy, s_prog[i].d0, l); } else memcpy(s_prog[i].d0, s_prog[i].copy, l); }
	memset(s_prog[i].b0, 0, s_prog[i].b1 - s_prog[i].b0); memset(g_scratch, 0, sizeof g_scratch);
	hle_log("program %s\n", s_prog[i].name); s_prog[i].init(); s_prog[i].main(0, 0); hle_log("main returned\n"); hle_quit(); return 0; }
unsigned g_boot_saved_sp, g_boot_saved_ra, g_boot_saved_regs[16];
/* the game keeps display lists on its stack, and their links have only 24 bits: the stack must lie among our variables */
static u32 s_stack[0x40000 / 4] __attribute__((aligned(16))); static const char *s_a, *s_b; static int s_r;
static __attribute__((used)) void run2(void) { s_r = run(s_a, s_b); }
__attribute__((noinline)) int gt_run(const char *disc, const char *carddir, int z) { u32 *top = s_stack + sizeof s_stack / 4 - 8; s_a = disc; s_b = carddir; s_stack[0] = 0x51ac4;
#if defined(__arm__)
	__asm__ volatile("mov r4, sp\n mov sp, %0\n bl run2\n mov sp, r4" : : "r"(top) : "r0", "r1", "r2", "r3", "r4", "r12", "lr", "cc", "memory");
#else
	__asm__ volatile("mov %%esp, %%ebx\n mov %0, %%esp\n call run2\n mov %%ebx, %%esp" : : "r"(top) : "eax", "ebx", "ecx", "edx", "cc", "memory");
#endif
	if (s_stack[0] != 0x51ac4) hle_log("stack too small\n"); return s_r; }
/* where the stack is and the highest address of our variables: display list links hold 24 bits, so all must lie below the same 16 MB border */
void hle_stack(unsigned *low, unsigned *top, unsigned *end) { int i; u32 e = (u32)g_arena + sizeof g_arena; *low = (u32)s_stack; *top = (u32)s_stack + sizeof s_stack; if (*top > e) e = *top; for (i = 0; i < 5; i++) { if ((u32)s_prog[i].b1 > e) e = (u32)s_prog[i].b1; if ((u32)s_prog[i].d1 > e) e = (u32)s_prog[i].d1; } *end = e; }
