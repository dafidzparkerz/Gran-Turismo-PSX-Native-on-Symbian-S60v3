// The PS1 graphics chip in software. Whole numbers only. Everything is drawn into VRAM as on the console; the shown part is brought to the phone's size.
#include <sys/types.h>
#include <libgte.h>
#include <libgpu.h>
#include <libetc.h>
#include "plat_api.h"
void *memcpy(void *, const void *, __SIZE_TYPE__); void *memset(void *, int, __SIZE_TYPE__); void *memmove(void *, const void *, __SIZE_TYPE__);
typedef short s16; typedef long long s64;
#define VW 1024
#define VH 512
#define CIN static inline __attribute__((always_inline))
static u16 s_vram[VW * VH + 2048] __attribute__((aligned(32)));
// The same texels for reading, one block of 128 bytes x 256 lines for every 64 words of VRAM. In VRAM itself the lines of a texture are 2048 bytes
// apart, so that a 16 KB cache with 4 ways holds only 8 of them. Uploads are repeated here at once, drawn parts (s_dirty, one bit a block) when they are used.
static u8 s_tex[36 * 32768] __attribute__((aligned(32)));
static u32 s_dirty; static int s_drawn;
static DISPENV s_disp; static DRAWENV activeDrawEnv; static int s_dispOn; int s_skipDraw, s_noShow;
struct GpuStats { unsigned tris, rects, px, texpx, semipx, gpx, spans, skipped; } g_gs;

// ---- target ------------------------------------------------------------------------------------------------------
static struct { u16 *base; int stride, x0, y0, x1, y1;       // clip, x1/y1 exclusive
	int ofx, ofy, kx, ky; u32 pages; } T;                      // a corner lies at ((x + ofx) * kx >> 8, ...) in 1/16 pixels
// The 3D part of a race can be drawn smaller, g_optW x g_optH: into s_lo, up to the list entry s_lowEnd where the instruments begin. Then it is stretched
// into its place in VRAM (lowEnd) and the instruments are drawn over it in full size. y0, y1: the lines in use (two players have half a picture each)
int g_optW = 320, g_optH = 240; u32 s_lowEnd; static u16 s_lo[320 * 240] __attribute__((aligned(32))); static struct { int on, x, y, y0, y1; } s_low;
static struct { const u8 *tex; const u16 *clut, *cl0; u32 key, mask; int solid, solid0; int mode, uand, uor, vand, vor, win; } X;
static int s_dirtyEnv = 1; static u16 s_clutMod[256];
static void setupTarget(void) {
	const RECT *c = &activeDrawEnv.clip; int i; s_dirtyEnv = 0; T.ofx = activeDrawEnv.ofs[0]; T.ofy = activeDrawEnv.ofs[1]; T.base = s_vram; T.stride = VW;
	T.x0 = c->x < 0 ? 0 : c->x; T.y0 = c->y < 0 ? 0 : c->y; T.x1 = c->x + c->w; T.y1 = c->y + c->h; if (T.x1 > VW) T.x1 = VW; if (T.y1 > VH) T.y1 = VH;
	T.pages = 0; for (i = T.x0 >> 6; i * 64 < T.x1; i++) { if (T.y0 < 256) T.pages |= 1u << i; if (T.y1 > 256) T.pages |= 0x10000u << i; }
	T.kx = T.ky = 4096;
	if (s_low.on) { int w = g_optW, h = g_optH, a = T.y0 - s_low.y, b = T.y1 - s_low.y; T.base = s_lo; T.stride = w; T.pages = 0; T.ofx -= s_low.x; T.ofy -= s_low.y; T.kx = w * 4096 / 320; T.ky = h * 4096 / 240;
		T.x0 = (T.x0 - s_low.x) * w; T.x0 = T.x0 < 0 ? 0 : (T.x0 + 319) / 320; T.x1 = ((T.x1 - s_low.x) * w + 319) / 320; if (T.x1 > w) T.x1 = w; if (a < 0) a = 0; if (b > 240) b = 240; if (b < a) b = a;
		T.y0 = (a * h + 239) / 240; T.y1 = (b * h + 239) / 240; if (a < s_low.y0) s_low.y0 = a; if (b > s_low.y1) s_low.y1 = b; }
	X.win = (activeDrawEnv.tw.w | activeDrawEnv.tw.h) != 0;
	X.uand = ~(activeDrawEnv.tw.w * 8) & 255; X.uor = (activeDrawEnv.tw.x & activeDrawEnv.tw.w) * 8;
	X.vand = ~(activeDrawEnv.tw.h * 8) & 255; X.vor = (activeDrawEnv.tw.y & activeDrawEnv.tw.h) * 8;
}
#define tx(x) ((x) * 16)
#define ty(y) ((y) * 16)
static void texSync(int x, int y, int w, int h) {
	int j; if (x < 0) { w += x; x = 0; } if (y < 0) { h += y; y = 0; } if (x + w > VW) w = VW - x; if (y + h > VH) h = VH - y;
	while (w > 0) { int k = 64 - (x & 63); if (k > w) k = w;
		for (j = y; j < y + h; j++) memcpy(s_tex + ((j >> 8) * 16 + (x >> 6)) * 32768 + (j & 255) * 128 + (x & 63) * 2, s_vram + j * VW + x, k * 2);
		x += k; w -= k; } }

// ---- colour arithmetic ---------------------------------------------------------------------------------------------
CIN u32 addSat(u32 b, u32 f) {
	u32 t = (b & 0x7c1f) + (f & 0x7c1f), g = (b & 0x3e0) + (f & 0x3e0), m = t & 0x8020; t |= m - (m >> 5); m = g & 0x400; g |= m - (m >> 5);
	return (t & 0x7c1f) | (g & 0x3e0);
}
CIN u32 blend(int k, u32 b, u32 f) {
	if (k == 0) return ((b & 0x7bde) >> 1) + ((f & 0x7bde) >> 1);
	if (k == 1) return addSat(b, f);
	if (k == 3) return addSat(b, (f >> 2) & 0x1ce7);
	{ u32 t = ((b & 0x7c1f) | 0x8020) - (f & 0x7c1f), g = ((b & 0x3e0) | 0x400) - (f & 0x3e0), m = t & 0x8020; t &= m - (m >> 5); m = g & 0x400; g &= m - (m >> 5);
	  return (t & 0x7c1f) | (g & 0x3e0); }
}
CIN u32 sat5(u32 v) { return v > 31 ? 31 : v; }
CIN u32 modc(u32 c, u32 r, u32 g, u32 b) {                            // r,g,b 0..255, 128 = unchanged
	return sat5(((c & 31) * r) >> 7) | sat5((((c >> 5) & 31) * g) >> 7) << 5 | sat5((((c >> 10) & 31) * b) >> 7) << 10 | (c & 0x8000);
}

// ---- spans ---------------------------------------------------------------------------------------------------------
// TM 0 none 1: 4 bit 2: 8 bit 3: 15 bit; GS gouraud; SM -1 opaque else blend mode
typedef struct { int u, v, r, g, b, du, dv, dr, dg, db; } Grad;
typedef void (*SpanFn)(u16 *d, int n, const Grad *g, u32 flat);
CIN u32 texel(int tm, const u8 *t, const u16 *cl, u32 u, u32 v) {     // u,v 16.16
	u32 o = (v >> 9) & (255 << 7);
	if (tm == 1) { u32 b = t[o + ((u >> 17) & 127)]; return cl[(b >> ((u >> 14) & 4)) & 15]; }
	if (tm == 2) return cl[t[o + ((u >> 16) & 127) + ((u >> 8) & 32768)]];
	return *(const u16 *)(t + o + ((u >> 15) & 126) + ((u >> 7) & (3 << 15)));
}
CIN void span(u16 *d, int n, const Grad *G, u32 flat, int tm, int gs, int sm, int win) {
	int u = G->u, v = G->v, du = G->du, dv = G->dv, r = G->r, g = G->g, b = G->b, dr = G->dr, dg = G->dg, db = G->db;
	const u8 *t = X.tex; const u16 *cl = X.clut; u16 *e = d + n;
	do {
		u32 c;
		if (tm) {
			u32 uu = u, vv = v;
			if (win) { uu = ((((u >> 16) & X.uand) | X.uor) << 16) | (u & 0xffff); vv = (((v >> 16) & X.vand) | X.vor) << 16; }
			c = texel(tm, t, cl, uu, vv); u += du; v += dv;
			if (c) {
				if (gs) c = modc(c, (u32)r >> 16, (u32)g >> 16, (u32)b >> 16);
				if (sm >= 0 && (c & 0x8000)) c = blend(sm, *d, c) | 0x8000;
				*d = c;
			}
		} else {
			c = gs ? ((u32)r >> 19) | ((u32)g >> 19) << 5 | ((u32)b >> 19) << 10 : flat;
			if (sm >= 0) c = blend(sm, *d, c);
			*d = c;
		}
		if (gs) { r += dr; g += dg; b += db; }
	} while (++d < e);
}
// one colour: eight words at a time (the phone writes a run of words much faster than single halves)
static void fillRow(u16 *d, int n, u32 c) { c |= c << 16; if ((u32)d & 2) { *d++ = c; if (!--n) return; }
#if defined(__arm__)
	if (n >= 24) { int k = -((u32)d >> 1) & 15; n -= k; for (; k > 0; k -= 2, d += 2) *(u32 *)d = c;
		__asm__ volatile("mov r4, %2\n mov r5, r4\n mov r6, r4\n mov r7, r4\n mov r8, r4\n mov r9, r4\n mov r12, r4\n mov lr, r4\n subs %1, %1, #16\n1: stmiage %0!, {r4-r9, r12, lr}\n subsge %1, %1, #16\n bge 1b\n add %1, %1, #16\n" : "+&r"(d), "+&r"(n) : "r"(c) : "r4", "r5", "r6", "r7", "r8", "r9", "r12", "lr", "cc", "memory"); }
#endif
	for (; n >= 2; n -= 2, d += 2) *(u32 *)d = c; if (n) *d = c; }
// sprites: 4 bit, one texel a pixel, two pixels from every byte
static void sp_spr(u16 *d, int n, const Grad *G, u32 f) { const u8 *t = X.tex + (G->v >> 9 & (255 << 7)); const u16 *cl = X.clut; u32 u = G->u >> 16 & 255, b, c;
	if (u & 1) { c = cl[t[u >> 1] >> 4]; if (c) *d = c; d++; n--; u++; }
	for (u >>= 1; n >= 2; n -= 2, d += 2, u++) { b = t[u & 127]; if (!b && !cl[0]) continue; c = cl[b & 15]; if (c) d[0] = c; c = cl[b >> 4]; if (c) d[1] = c; }
	if (n > 0) { c = cl[t[u & 127] & 15]; if (c) *d = c; } }
// a run of colours without a texture (the sky): one colour for two pixels, at most one step of 32 beside the exact one
static void sp_grad(u16 *d, int n, const Grad *G, u32 f) { u32 r = G->r, g = G->g, b = G->b, dr = G->dr, dg = G->dg, db = G->db, c;
	if ((u32)d & 2) { *d++ = r >> 19 | (g >> 19) << 5 | (b >> 19) << 10; r += dr; g += dg; b += db; n--; } dr *= 2; dg *= 2; db *= 2;
	for (; n >= 2; n -= 2, d += 2, r += dr, g += dg, b += db) { c = r >> 19 | (g >> 19) << 5; c |= (b >> 19) << 10; *(u32 *)d = c | c << 16; } if (n > 0) *d = r >> 19 | (g >> 19) << 5 | (b >> 19) << 10; }
static void sp_flat(u16 *d, int n, const Grad *G, u32 c) { fillRow(d, n, c); }
#define F(tm, gs, sm, nm) static void sp_##tm##gs##nm(u16 *d, int n, const Grad *G, u32 f) { span(d, n, G, f, tm, gs, sm, 0); } \
	static void sw_##tm##gs##nm(u16 *d, int n, const Grad *G, u32 f) { span(d, n, G, f, tm, gs, sm, 1); }
#define F5(tm, gs) F(tm, gs, -1, o) F(tm, gs, 0, a) F(tm, gs, 1, b) F(tm, gs, 2, c) F(tm, gs, 3, d)
F5(0,0) F5(0,1) F5(1,0) F5(1,1) F5(2,0) F5(2,1) F5(3,0) F5(3,1)
#define R5(p, tm, gs) { p##_##tm##gs##o, p##_##tm##gs##a, p##_##tm##gs##b, p##_##tm##gs##c, p##_##tm##gs##d }
static const SpanFn s_spans[2][4][2][5] = {
	{ { { sp_flat, sp_00a, sp_00b, sp_00c, sp_00d }, { sp_grad, sp_01a, sp_01b, sp_01c, sp_01d } }, { { sp_spr, sp_10a, sp_10b, sp_10c, sp_10d }, R5(sp,1,1) }, { R5(sp,2,0), R5(sp,2,1) }, { R5(sp,3,0), R5(sp,3,1) } },
	{ { { sp_flat, sp_00a, sp_00b, sp_00c, sp_00d }, { sp_grad, sp_01a, sp_01b, sp_01c, sp_01d } }, { R5(sw,1,0), R5(sw,1,1) }, { R5(sw,2,0), R5(sw,2,1) }, { R5(sw,3,0), R5(sw,3,1) } } };

// ---- fast rows: 4 bit texture on a picture page, no texture window ---------------------------------------------------
// uv: v 8.8 high, u 8.8 low; rb: b 8.7 high, r 8.7 low; g 8.7. Colour steps never leave 0..255 inside a triangle (+ a margin, see tri).
typedef struct { int xl, xr, dl, dr, n; u16 *row; int u, v, du, dv, uy, vy, r, g, b, dr_, dg_, db_, ry, gy, by; } Rows;
typedef void (*RowFn)(Rows *w);
#if defined(__arm__)
CIN u32 us5(int v) { u32 r; __asm__("usat %0, #5, %1, asr #14" : "=r"(r) : "r"(v)); return r; }
#else
CIN u32 us5(int v) { v >>= 14; return v < 0 ? 0 : v > 31 ? 31 : v; }
#endif
CIN void rows(Rows *w, int gs, int sm) {
	const u8 *tex = X.tex; const u16 *cl = X.clut; int xl = w->xl, xr = w->xr, n = w->n, cx0 = T.x0, cx1 = T.x1; u16 *row = w->row;
	int U = w->u, V = w->v, R = w->r, Gc = w->g, B = w->b; u32 duv = ((u32)(w->dv >> 8) << 16) + (u32)(w->du >> 8), drb = ((u32)(w->db_ >> 9) << 16) + (u32)(w->dr_ >> 9); int dg = w->dg_ >> 9;
	do {
		int p0 = (xl + 0xffff) >> 16, p1 = (xr + 0xffff) >> 16;
		if (p0 < cx0) p0 = cx0;
		if (p1 > cx1) p1 = cx1;
		while (p0 < p1) {
			u16 *d = row + p0, *e; int k = p1 - p0; u32 uv, rb = 0; int g = 0;
			if (k > 64) k = 64;                                // start values are exact again every 64 pixels
			e = d + k; uv = ((u32)((V + p0 * w->dv) >> 8) << 16) + ((u32)((U + p0 * w->du) >> 8) & 0xffff);
			if (gs) { rb = ((u32)((B + p0 * w->db_) >> 9) << 16) + ((u32)((R + p0 * w->dr_) >> 9) & 0xffff); g = (Gc + p0 * w->dg_) >> 9; }
			p0 += k; g_gs.px += k;
			do {
				u32 c = tex[((uv >> 17) & (255 << 7)) + ((uv >> 9) & 127)]; if (uv & 0x100) c >>= 4;
				c = cl[c & 15]; uv += duv;
				if (c) {
					u32 q = c;
					if (gs) q = us5((int)(s16)(c & 31) * (s16)rb) | us5((int)(s16)((c >> 5) & 31) * (s16)g) << 5 | us5((int)(s16)((c >> 10) & 31) * (s16)(rb >> 16)) << 10;
					if (sm >= 0 && (c & 0x8000)) q = blend(sm, *d, q);
					*d = q;
				}
				if (gs) { rb += drb; g += dg; }
			} while (++d < e);
		}
		xl += w->dl; xr += w->dr; row += T.stride; U += w->uy; V += w->vy; if (gs) { R += w->ry; Gc += w->gy; B += w->by; }
	} while (--n);
}
#if defined(__arm__)
void run_0s(u16 *d, int n, u32 uv, u32 duv, const u8 *tex, const u16 *clut); void run_0(u16 *d, int n, u32 uv, u32 duv, const u8 *tex, const u16 *clut); void run_1(u16 *d, u32 uv, const u32 *steps, u32 rb, u32 gg);   // below
static void rowsAsm(Rows *w, int gs) { const u8 *tex = X.tex; const u16 *cl = X.clut; int xl = w->xl, xr = w->xr, n = w->n, cx0 = T.x0, cx1 = T.x1, st = T.stride, sol = X.solid; u16 *row = w->row;
	int U = w->u, V = w->v, R = w->r, Gc = w->g, B = w->b; u32 s[5]; s[0] = ((u32)(w->dv >> 8) << 16) + (u32)(w->du >> 8); s[1] = ((u32)(w->db_ >> 9) << 16) + (u32)(w->dr_ >> 9); s[2] = ((u32)(w->dg_ >> 9) << 16) - 1; s[3] = (u32)tex; s[4] = (u32)cl;
	do { int p0 = (xl + 0xffff) >> 16, p1 = (xr + 0xffff) >> 16; if (p0 < cx0) p0 = cx0; if (p1 > cx1) p1 = cx1;
		while (p0 < p1) { int k = p1 - p0; u32 uv = ((u32)((V + p0 * w->dv) >> 8) << 16) + ((u32)((U + p0 * w->du) >> 8) & 0xffff); if (k > 64) k = 64;
			if (gs) run_1(row + p0, uv, s, ((u32)((B + p0 * w->db_) >> 9) << 16) + ((u32)((R + p0 * w->dr_) >> 9) & 0xffff), ((u32)((Gc + p0 * w->dg_) >> 9) << 16) | k); else (sol ? run_0s : run_0)(row + p0, k, uv, s[0], tex, cl);
			p0 += k; }
		xl += w->dl; xr += w->dr; row += st; U += w->uy; V += w->vy; if (gs) { R += w->ry; Gc += w->gy; B += w->by; } } while (--n); }
static void ra_0(Rows *w) { rowsAsm(w, 0); } static void ra_1(Rows *w) { rowsAsm(w, 1); }
#else
#define ra_0 rw_0o
#define ra_1 rw_1o
#endif
#define RF(gs, sm, nm) static void rw_##gs##nm(Rows *w) { rows(w, gs, sm); }
RF(0,-1,o) RF(0,0,a) RF(0,1,b) RF(0,2,c) RF(0,3,d) RF(1,-1,o) RF(1,0,a) RF(1,1,b) RF(1,2,c) RF(1,3,d)
static const RowFn s_rows[2][5] = { { ra_0, rw_0a, rw_0b, rw_0c, rw_0d }, { ra_1, rw_1a, rw_1b, rw_1c, rw_1d } };
static RowFn s_rowFn;

// ---- small opaque triangles (most of them): at most 64 x 64 pixels and inside the clip, everything stepped in packed form ------------------------
// uv as in Rows, relative to column 0 of the box; gg: green 8.7 high, pixels left low (its step also counts down). xl, xr: 16.16 + 0xffff from the box' left.
typedef struct { int xl, xr; u32 uv, rb, gg; u16 *row; int dl, dr; u32 uvy, rby, ggy; int stride; u32 duv, drb, dgg; const u8 *tex; const u16 *clut; int n; } Box;
void box_0(Box *w); void box_0s(Box *w); void box_1(Box *w);
typedef void (*BoxFn)(Box *w); static BoxFn s_boxFn;
#if defined(__arm__)
#define BOXROW " ldmia r0, {r1-r6}\n add r7, r0, #24\n ldmia r7, {r7-r12}\n"           /* xl xr uv rb gg row + their steps */ \
	" add r7, r1, r7\n add r8, r2, r8\n add r9, r3, r9\n add r10, r4, r10\n add r11, r5, r11\n add r12, r6, r12\n stmia r0, {r7-r12}\n mov r10, r1, asr #16\n mov r11, r2, asr #16\n cmp r10, r11\n bge 8f\n"
#define BOXEND "8: ldr r1, [r0, #68]\n subs r1, r1, #1\n str r1, [r0, #68]\n bne 1b\n ldmfd sp!, {r4-r11, pc}\n"
#define TX(uv, a, b) " uxtb " a ", " uv ", ror #8\n mov " b ", " uv ", lsr #24\n movs " a ", " a ", lsr #1\n add " b ", r8, " b ", lsl #7\n ldrb " b ", [" b ", " a "]\n"
__asm__(".text\n.arm\n.align 5\n.global box_1\n.type box_1,%function\nbox_1:\n stmfd sp!, {r4-r11, lr}\n1:" BOXROW
" add r1, r6, r10, lsl #1\n add r12, r0, #48\n mov r2, r3\n mov r3, r4\n add r4, r5, r11\n mov lr, r10\n ldmia r12, {r5-r9}\n"            /* r1 dst r2 uv r3 rb r4 gg r5 duv r6 drb r7 dgg r8 texels r9 palette */
" mla r2, lr, r5, r2\n mla r3, lr, r6, r3\n mla r4, lr, r7, r4\n"
"2:" TX("r2", "r10", "r11") " add r2, r2, r5\n movcs r11, r11, lsr #4\n andcc r11, r11, #15\n add r11, r9, r11, lsl #1\n ldrh r11, [r11]\n add r1, r1, #2\n cmp r11, #0\n beq 3f\n"
" and r10, r11, #0x1f\n and r12, r11, #0x3e0\n smulbb r10, r10, r3\n and lr, r11, #0x7c00\n smulbt r12, r12, r4\n smulbt lr, lr, r3\n usat r10, #5, r10, asr #14\n usat r12, #5, r12, asr #19\n usat lr, #5, lr, asr #24\n orr r10, r10, r12, lsl #5\n orr r10, r10, lr, lsl #10\n strh r10, [r1, #-2]\n"
"3: add r4, r4, r7\n add r3, r3, r6\n movs r10, r4, lsl #16\n bne 2b\n" BOXEND
".align 5\n.global box_0\n.type box_0,%function\nbox_0:\n stmfd sp!, {r4-r11, lr}\n1:" BOXROW
" add r1, r6, r10, lsl #1\n mov lr, r10\n sub r6, r11, r10\n ldr r5, [r0, #48]\n ldr r8, [r0, #60]\n ldr r9, [r0, #64]\n mla r2, lr, r5, r3\n"           /* r6 pixels left */
" tst r6, #1\n beq 4f\n" TX("r2", "r10", "r11") " add r2, r2, r5\n movcs r11, r11, lsr #4\n andcc r11, r11, #15\n add r11, r9, r11, lsl #1\n ldrh r11, [r11]\n sub r6, r6, #1\n cmp r11, #0\n strhne r11, [r1]\n add r1, r1, #2\n"
"4: subs r6, r6, #2\n bmi 8f\n"
"5:" TX("r2", "r10", "r11") " add r2, r2, r5\n movcs r11, r11, lsr #4\n andcc r11, r11, #15\n" TX("r2", "r10", "r12") " add r11, r9, r11, lsl #1\n add r2, r2, r5\n ldrh r11, [r11]\n movcs r12, r12, lsr #4\n andcc r12, r12, #15\n add r12, r9, r12, lsl #1\n ldrh r12, [r12]\n"
" cmp r11, #0\n strhne r11, [r1]\n cmp r12, #0\n strhne r12, [r1, #2]\n add r1, r1, #4\n subs r6, r6, #2\n bpl 5b\n" BOXEND
/* the same without holes: r1 pixels, r6 count, r2 uv, r5 step, r8 texels, r9 palette */
#define PX1 TX("r2", "r10", "r11") " add r2, r2, r5\n movcs r11, r11, lsr #4\n andcc r11, r11, #15\n add r11, r9, r11, lsl #1\n ldrh r11, [r11]\n strh r11, [r1], #2\n"
#define SOLID " tst r1, #2\n beq 4f\n" PX1 " sub r6, r6, #1\n4: subs r6, r6, #2\n bmi 6f\n" \
	"5:" TX("r2", "r10", "r11") " add r2, r2, r5\n movcs r11, r11, lsr #4\n andcc r11, r11, #15\n" TX("r2", "r10", "r12") " add r11, r9, r11, lsl #1\n add r2, r2, r5\n ldrh r11, [r11]\n movcs r12, r12, lsr #4\n andcc r12, r12, #15\n add r12, r9, r12, lsl #1\n ldrh r12, [r12]\n" \
	" subs r6, r6, #2\n orr r11, r11, r12, lsl #16\n str r11, [r1], #4\n bpl 5b\n6: tst r6, #1\n beq 8f\n" PX1
".align 5\n.global box_0s\n.type box_0s,%function\nbox_0s:\n stmfd sp!, {r4-r11, lr}\n1:" BOXROW
" add r1, r6, r10, lsl #1\n mov lr, r10\n sub r6, r11, r10\n ldr r5, [r0, #48]\n ldr r8, [r0, #60]\n ldr r9, [r0, #64]\n mla r2, lr, r5, r3\n" SOLID BOXEND
".align 5\n.global run_0s\n.type run_0s,%function\nrun_0s:\n stmfd sp!, {r4-r11, lr}\n mov r5, r3\n mov r6, r1\n mov r1, r0\n ldr r8, [sp, #36]\n ldr r9, [sp, #40]\n" SOLID "8: ldmfd sp!, {r4-r11, pc}\n"
/* one row: r0 pixels, r1 count, r2 uv, r3 step, [sp] texels, palette */
".align 5\n.global run_0\n.type run_0,%function\nrun_0:\n stmfd sp!, {r4-r11, lr}\n mov r5, r3\n mov r6, r1\n mov r1, r0\n ldr r8, [sp, #36]\n ldr r9, [sp, #40]\n"
" tst r6, #1\n beq 4f\n" TX("r2", "r10", "r11") " add r2, r2, r5\n movcs r11, r11, lsr #4\n andcc r11, r11, #15\n add r11, r9, r11, lsl #1\n ldrh r11, [r11]\n sub r6, r6, #1\n cmp r11, #0\n strhne r11, [r1]\n add r1, r1, #2\n"
"4: subs r6, r6, #2\n ldmfdmi sp!, {r4-r11, pc}\n"
"5:" TX("r2", "r10", "r11") " add r2, r2, r5\n movcs r11, r11, lsr #4\n andcc r11, r11, #15\n" TX("r2", "r10", "r12") " add r11, r9, r11, lsl #1\n add r2, r2, r5\n ldrh r11, [r11]\n movcs r12, r12, lsr #4\n andcc r12, r12, #15\n add r12, r9, r12, lsl #1\n ldrh r12, [r12]\n"
" cmp r11, #0\n strhne r11, [r1]\n cmp r12, #0\n strhne r12, [r1, #2]\n add r1, r1, #4\n subs r6, r6, #2\n bpl 5b\n ldmfd sp!, {r4-r11, pc}\n"
/* one lit row: r0 pixels, r1 uv, r2 steps (uv rb gg texels palette), r3 rb, [sp] gg with the count */
".align 5\n.global run_1\n.type run_1,%function\nrun_1:\n stmfd sp!, {r4-r11, lr}\n ldmia r2, {r5-r9}\n mov r2, r1\n mov r1, r0\n ldr r4, [sp, #36]\n"
"2:" TX("r2", "r10", "r11") " add r2, r2, r5\n movcs r11, r11, lsr #4\n andcc r11, r11, #15\n add r11, r9, r11, lsl #1\n ldrh r11, [r11]\n add r1, r1, #2\n cmp r11, #0\n beq 3f\n"
" and r10, r11, #0x1f\n and r12, r11, #0x3e0\n smulbb r10, r10, r3\n and lr, r11, #0x7c00\n smulbt r12, r12, r4\n smulbt lr, lr, r3\n usat r10, #5, r10, asr #14\n usat r12, #5, r12, asr #19\n usat lr, #5, lr, asr #24\n orr r10, r10, r12, lsl #5\n orr r10, r10, lr, lsl #10\n strh r10, [r1, #-2]\n"
"3: add r4, r4, r7\n add r3, r3, r6\n movs r10, r4, lsl #16\n bne 2b\n ldmfd sp!, {r4-r11, pc}\n");
#else
CIN void boxc(Box *w, int gs) { int i; do { int p0 = w->xl >> 16, p1 = w->xr >> 16; u32 uv = w->uv + p0 * w->duv, rb = w->rb + p0 * w->drb, gg = w->gg + p0 * w->dgg;
		for (i = p0; i < p1; i++, uv += w->duv, rb += w->drb, gg += w->dgg) { u32 c = w->tex[(uv >> 24) * 128 + ((uv >> 9) & 127)]; c = w->clut[uv & 0x100 ? c >> 4 : c & 15]; if (!c) continue;
			if (gs) c = us5((int)(s16)(c & 31) * (s16)rb) | us5((int)(s16)((c >> 5) & 31) * (s16)(gg >> 16)) << 5 | us5((int)(s16)((c >> 10) & 31) * (s16)(rb >> 16)) << 10; w->row[i] = c; }
		w->xl += w->dl; w->xr += w->dr; w->uv += w->uvy; w->rb += w->rby; w->gg += w->ggy; w->row = (u16 *)((char *)w->row + w->stride); } while (--w->n); }
void box_0(Box *w) { boxc(w, 0); } void box_0s(Box *w) { boxc(w, 0); } void box_1(Box *w) { boxc(w, 1); }
#endif

// ---- reciprocals: rcp(n) ~ 2^30 / n for 1 <= n < 2^31, as mantissa and shift ------------------------------------------
static u32 s_rcp[1025];                                             // 2^30/(1024+i) << 0
static u32 s_rcpy[8193];                                            // 2^28 / n (dy in 1/16)
static void initTables(void) { int i; for (i = 0; i <= 1024; i++) s_rcp[i] = (1u << 31) / (1024 + i);
	for (i = 1; i <= 8192; i++) s_rcpy[i] = (1u << 28) / i; }

typedef struct { int x, y, u, v; u32 c; } Vtx;

static u32 flat15(u32 c) { return ((c >> 3) & 31) | ((c >> 11) & 31) << 5 | ((c >> 19) & 31) << 10; }

// a palette without the colour 0 has no holes: its pixels can be written two at a time
CIN int solid(const u16 *c) { const u32 *w = (const u32 *)c; u32 z = 0; int i; for (i = 0; i < 8; i++) z |= (w[i] - 0x10001) & ~w[i]; return !(z & 0x80008000u); }
static void setTexture(int tpage, int clut) {
	u32 key = (u32)tpage << 16 | (clut & 0xffff); if (key == X.key && !(s_dirty & X.mask)) { X.clut = X.cl0; X.solid = X.solid0; return; }
	int py = (tpage >> 4) & 1, px = tpage & 15, i; u32 m; X.mode = (tpage >> 7) & 3; if (X.mode == 3) X.mode = 2;
	m = (X.mode == 0 ? 1u : X.mode == 1 ? 3u : 15u) << px; m = (m & 0xffff) << py * 16; X.mask = m; X.key = key; m &= s_dirty; if (m) { s_dirty &= ~m; for (i = 0; i < 32; i++) if (m >> i & 1) texSync((i & 15) * 64, (i >> 4) * 256, 64, 256); }
	X.mode++; X.tex = s_tex + (py * 16 + px) * 32768; X.clut = X.cl0 = s_vram + ((clut >> 6) & 511) * VW + (clut & 0x3f) * 16; X.solid = X.solid0 = X.mode == 1 && solid(X.cl0);
}
// colour * texture for one colour over the whole surface: change the palette instead of every pixel. Nearly every polygon of the course has a colour of its own,
// but from one picture to the next they are the same ones, so the finished palettes are kept. palGone: this part of VRAM has changed
#define PALS 512
static u16 s_pal[PALS][16] __attribute__((aligned(32))); static struct { u32 clut, col; } s_palKey[PALS]; static u8 s_palSolid[PALS]; static int s_pals;              // clut: place in VRAM + 1
static void palGone(int x, int y, int w, int h) { int i; X.key = ~0u; if (!s_pals) return; for (i = 0; i < PALS; i++) if (s_palKey[i].clut) { u32 k = s_palKey[i].clut - 1; int cx = k & 1023, cy = k >> 10; if (cx < x + w && cx + 16 > x && cy < y + h && cy >= y) s_palKey[i].clut = 0; } }
static void palMake(u16 *o, const u16 *s, int n, u32 col) { u32 r = col & 255, g = (col >> 8) & 255, b = (col >> 16) & 255; int i; for (i = 0; i < n; i++) { u32 c = s[i]; if (c) { c = modc(c, r, g, b); if (!c) c = 1 << 10; } o[i] = c; } }
CIN void modPalette(u32 col) {
	if (X.mode == 1) { u32 k = X.clut - s_vram + 1, h = (col * 0x9E3779B1u + k * 0x85EBCA6Bu) >> 23; if (s_palKey[h].clut != k || s_palKey[h].col != col) { palMake(s_pal[h], X.clut, 16, col); s_palKey[h].clut = k; s_palKey[h].col = col; s_pals = 1; s_palSolid[h] = solid(s_pal[h]); } X.clut = s_pal[h]; X.solid = s_palSolid[h]; return; }
	palMake(s_clutMod, X.clut, 256, col); X.clut = s_clutMod; X.solid = 0;
}

CIN int gradOf(int num, u32 rc, int z) { s64 p = (s64)num * (int)rc; return (int)((u32)(p >> 32) << z | (u32)p >> (32 - z)); }          // (num * rc) >> (32 - z), z 1..31

static void tri(const Vtx *a, const Vtx *b, const Vtx *c, SpanFn fn, int tex, int gs, u32 flat) {
	const Vtx *t; int area, y, yb, yc, i; int xl, xr, dl, dr, x02, d02, d; u16 *row; Grad G, L; int neg = 0;
	if (b->y < a->y) { t = a; a = b; b = t; }
	if (c->y < a->y) { t = a; a = c; c = t; }
	if (c->y < b->y) { t = b; b = c; c = t; }
	y = (a->y + 15) >> 4; yc = (c->y + 15) >> 4; if (y < T.y0) y = T.y0;
	if (yc > T.y1) yc = T.y1;
	if (y >= yc) return;
	{ int mn = a->x < b->x ? a->x : b->x, mx = a->x > b->x ? a->x : b->x; if (c->x < mn) mn = c->x; if (c->x > mx) mx = c->x;
	  if (((mn + 15) >> 4) >= T.x1 || ((mx + 15) >> 4) <= T.x0) return; }
	area = (b->x - a->x) * (c->y - a->y) - (c->x - a->x) * (b->y - a->y);      // > 0: b is right of a-c
	if (!area) return;
	g_gs.tris++;
	if (tex || gs) {
		u32 aa = area < 0 ? -area : area; int z = __builtin_clz(aa), sh; u32 rc; int x1 = b->x - a->x, y1 = b->y - a->y, x2 = c->x - a->x, y2 = c->y - a->y;
		// 1/aa = s_rcp[mant] / 2^(31 + 21 - z) ; mant = top 11 bits
		u32 m = aa << z; rc = s_rcp[(m >> 21) - 1024]; { u32 lo = (m >> 11) & 1023, r2 = s_rcp[(m >> 21) - 1023]; rc -= ((rc - r2) * lo) >> 10; }
		sh = z; (void)neg;                                       // result 16.16 per pixel (num is in 1/16 px)
		if (area < 0) { x1 = -x1; y1 = -y1; x2 = -x2; y2 = -y2; }
#define GR(f, dxn, dyn, v0, v1, v2) { int e1 = (v1) - (v0), e2 = (v2) - (v0); L.dxn = gradOf(e1 * y2 - e2 * y1, rc, sh); L.dyn = gradOf(e2 * x1 - e1 * x2, rc, sh); }
		int gxu = 0, gyu = 0;
		(void)gxu; (void)gyu;
		if (tex) { GR(u, du, u, a->u, b->u, c->u); GR(v, dv, v, a->v, b->v, c->v); }
		if (gs) { GR(r, dr, r, a->c & 255, b->c & 255, c->c & 255); GR(g, dg, g, (a->c >> 8) & 255, (b->c >> 8) & 255, (c->c >> 8) & 255);
			GR(b, db, b, (a->c >> 16) & 255, (b->c >> 16) & 255, (c->c >> 16) & 255); }
	}
	// L.u .. L.b hold d/dy for now; value at pixel (px,py) = v0 + (px*16-ax)*dx/16 + (py*16-ay)*dy/16
#define V0(f, dxn, val) (((val) << 16) + 0x8000 - (int)(((s64)a->x * L.dxn + (s64)a->y * L.f) >> 4))
	{ int bu = tex ? V0(u, du, a->u) : 0, bv = tex ? V0(v, dv, a->v) : 0, br = 0, bg = 0, bb = 0; if (gs) { br = V0(r, dr, a->c & 255); bg = V0(g, dg, (a->c >> 8) & 255); bb = V0(b, db, (a->c >> 16) & 255); }
	int lim = 0xff0000, box = 0, bx = 0; Box k;
	if (!s_rowFn) G = L;
	if (s_boxFn && yc - y <= 64) { int mn = a->x < b->x ? a->x : b->x, mx = a->x > b->x ? a->x : b->x; if (c->x < mn) mn = c->x; if (c->x > mx) mx = c->x; bx = mn >> 4; box = mx - mn <= 63 * 16 && mn >= T.x0 * 16 + 16 && mx <= T.x1 * 16; }
	if (box) {
#define PK(hi, lo, s) (((u32)(((hi) + (1 << (s - 1))) >> s) << 16) + (u32)(((lo) + (1 << (s - 1))) >> s))
		k.duv = PK(L.dv, L.du, 8); k.uvy = PK(L.v, L.u, 8); k.stride = T.stride * 2; k.tex = X.tex; k.clut = X.clut; k.rb = k.gg = k.drb = k.dgg = k.rby = k.ggy = 0;
		if (gs) { k.drb = PK(L.db, L.dr, 9); k.rby = PK(L.b, L.r, 9); k.dgg = ((u32)((L.dg + 256) >> 9) << 16) - 1; k.ggy = (u32)((L.g + 256) >> 9) << 16; } }
	d = c->y - a->y; d02 = d > 0 && d <= 8192 ? (int)(((s64)(c->x - a->x) * s_rcpy[d]) >> 12) : 0;          // 16.16 per 1/1 line, x in 1/16 -> 16.16
	x02 = (a->x << 12) + (int)(((s64)d02 * (y * 16 - a->y)) >> 4);
	yb = (b->y + 15) >> 4; if (yb > yc) yb = yc;
	row = T.base + y * T.stride;
	for (i = 0; i < 2; i++) {
		int ye = i ? yc : yb; const Vtx *p = i ? b : a, *q = i ? c : b; int e, de;
		if (y >= ye) continue;
		d = q->y - p->y; de = d > 0 && d <= 8192 ? (int)(((s64)(q->x - p->x) * s_rcpy[d]) >> 12) : 0;
		e = (p->x << 12) + (int)(((s64)de * (y * 16 - p->y)) >> 4);
		if (area > 0) { xl = x02; dl = d02; xr = e; dr = de; } else { xl = e; dl = de; xr = x02; dr = d02; }
		if (box) { int n = ye - y; k.n = n; k.xl = xl + 0xffff - (bx << 16); k.xr = xr + 0xffff - (bx << 16); k.dl = dl; k.dr = dr; k.row = row + bx;
			{ int u = bu + bx * L.du + y * L.u, v = bv + bx * L.dv + y * L.v; k.uv = ((u32)(v >> 8) << 16) + ((u32)(u >> 8) & 0xffff); }
			if (gs) { int r = br + bx * L.dr + y * L.r, g = bg + bx * L.dg + y * L.g, b_ = bb + bx * L.db + y * L.b; k.rb = ((u32)(b_ >> 9) << 16) + ((u32)(r >> 9) & 0xffff); k.gg = (u32)(g >> 9) << 16; }
			s_boxFn(&k); x02 += d02 * n; row += n * T.stride; y = ye; continue; }
		if (s_rowFn) { Rows w; w.xl = xl; w.xr = xr; w.dl = dl; w.dr = dr; w.n = ye - y; w.row = row; w.du = L.du; w.dv = L.dv; w.uy = L.u; w.vy = L.v; w.u = bu + y * L.u; w.v = bv + y * L.v;
			if (gs) { w.r = br + y * L.r; w.g = bg + y * L.g; w.b = bb + y * L.b; w.dr_ = L.dr; w.dg_ = L.dg; w.db_ = L.db; w.ry = L.r; w.gy = L.g; w.by = L.b; }
			s_rowFn(&w); x02 += d02 * w.n; row += w.n * T.stride; y = ye; continue; }
		for (; y < ye; y++, row += T.stride, xl += dl, xr += dr) {
			int p0 = (xl + 0xffff) >> 16, p1 = (xr + 0xffff) >> 16;
			if (p0 < T.x0) p0 = T.x0;
			if (p1 > T.x1) p1 = T.x1;
			if (p0 >= p1) continue;
			if (tex) { G.u = bu + p0 * L.du + y * L.u; G.v = bv + p0 * L.dv + y * L.v; }
			if (gs) {
				int w = p1 - p0 - 1, k;
				G.r = br + p0 * L.dr + y * L.r; G.g = bg + p0 * L.dg + y * L.g; G.b = bb + p0 * L.db + y * L.b;
#define CL(f, df) k = G.f + w * G.df; if (G.f < 0) G.f = 0; else if (G.f > lim) G.f = lim; if (k < 0 || k > 0xffffff) { if (k < 0) k = 0; else k = lim; G.df = w ? (k - G.f) / w : 0; }
				CL(r, dr) CL(g, dg) CL(b, db)
			}
			g_gs.spans++; g_gs.px += p1 - p0; if (tex) g_gs.texpx += p1 - p0; if (gs) g_gs.gpx += p1 - p0;
			fn(row + p0, p1 - p0, &G, flat);
			if (gs) { G.dr = L.dr; G.dg = L.dg; G.db = L.db; }
		}
		if (area > 0) x02 = xl; else x02 = xr;
	} }
}

// The way of nearly all triangles: 4 bit texture, opaque, at most 64 x 64 pixels, not cut at the sides. Same numbers as in tri(), without its detours. 0: not one of these
CIN int triFast(const Vtx *a, const Vtx *b, const Vtx *c, int gs) {
	const Vtx *t; int ax, ay, x1, y1, x2, y2, y, yb, yc, mn, mx, area, sh, i, bx; u32 rc, m, aa; Box k; int dl, dr, xl, xr, d02, d, e;
	if (b->y < a->y) { t = a; a = b; b = t; }
	if (c->y < a->y) { t = a; a = c; c = t; }
	if (c->y < b->y) { t = b; b = c; c = t; }
	ax = a->x; ay = a->y; y = (ay + 15) >> 4; yc = (c->y + 15) >> 4; if (y < T.y0) y = T.y0; if (yc > T.y1) yc = T.y1; if (y >= yc) return 1;
	mn = ax; mx = b->x; if (mx < mn) { mn = mx; mx = ax; } if (c->x < mn) mn = c->x; if (c->x > mx) mx = c->x;
	if (((mn + 15) >> 4) >= T.x1 || ((mx + 15) >> 4) <= T.x0) return 1;
	if (yc - y > 64 || mx - mn > 63 * 16 || mn < T.x0 * 16 + 16 || mx > T.x1 * 16) return 0;
	x1 = b->x - ax; y1 = b->y - ay; x2 = c->x - ax; y2 = c->y - ay; area = x1 * y2 - x2 * y1; if (!area) return 1; g_gs.tris++;
	aa = area; if (area < 0) { aa = -area; x1 = -x1; x2 = -x2; y1 = -y1; } else y2 = -y2;                         // y2 has the other sign from here on: e1 * y2 - e2 * y1 = -(e1 * y2' + e2 * y1)
	sh = __builtin_clz(aa); m = aa << sh; { const u32 *q = s_rcp + (m >> 21) - 1024; u32 r = q[0]; rc = r - (((r - q[1]) * ((m >> 11) & 1023)) >> 10); }
	bx = mn >> 4;
	{ int gx, gy, v0, X0 = ax, u0 = a->u, w0 = a->v, e1 = b->u - u0, e2 = c->u - u0, f1 = b->v - w0, f2 = c->v - w0, dx, dy;
#define GF(val, e1, e2) { dx = gradOf(-(e1 * y2 + e2 * y1), rc, sh); dy = gradOf(e2 * x1 - e1 * x2, rc, sh); v0 = ((val) << 16) + 0x8000 - (int)(((s64)X0 * dx + (s64)ay * dy) >> 4) + bx * dx + y * dy; }
	int du, uy, u_, dv, vy, v_;
	GF(u0, e1, e2) du = dx; uy = dy; u_ = v0; GF(w0, f1, f2) dv = dx; vy = dy; v_ = v0;
	k.duv = PK(dv, du, 8); k.uvy = PK(vy, uy, 8); k.uv = ((u32)(v_ >> 8) << 16) + ((u32)(u_ >> 8) & 0xffff);
	// after the first part the values start anew from the exact ones
	e = b->y; yb = (e + 15) >> 4; if (yb > yc) yb = yc;
	d = c->y - ay; d02 = d <= 8192 ? (int)(((s64)(c->x - ax) * s_rcpy[d]) >> 12) : 0;
	{ int x02 = (ax << 12) + (int)(((s64)d02 * (y * 16 - ay)) >> 4) + 0xffff - (bx << 16); int r_ = 0, g_ = 0, b_ = 0, ry = 0, gy_ = 0, by = 0;
	k.stride = T.stride * 2; k.tex = X.tex; k.clut = X.clut; k.row = T.base + y * T.stride + bx; (void)gx; (void)gy;
	if (gs) { u32 ca = a->c, cb = b->c, cc = c->c; int c0, dr1, dr2, drx, dgx, dbx;
#define GC(s) c0 = ca >> s & 255; dr1 = (int)(cb >> s & 255) - c0; dr2 = (int)(cc >> s & 255) - c0; GF(c0, dr1, dr2)
		GC(0) drx = dx; ry = dy; r_ = v0; GC(8) dgx = dx; gy_ = dy; g_ = v0; GC(16) dbx = dx; by = dy; b_ = v0;
		k.drb = PK(dbx, drx, 9); k.rby = PK(by, ry, 9); k.dgg = ((u32)((dgx + 256) >> 9) << 16) - 1; k.ggy = (u32)((gy_ + 256) >> 9) << 16; }
	else k.rb = k.gg = k.rby = k.ggy = 0;
	for (i = 0; i < 2; i++) { const Vtx *p = i ? b : a, *q = i ? c : b; int ye = i ? yc : yb, n = ye - y, de; if (n <= 0) continue;
		d = q->y - p->y; de = d <= 8192 ? (int)(((s64)(q->x - p->x) * s_rcpy[d]) >> 12) : 0; e = (p->x << 12) + (int)(((s64)de * (y * 16 - p->y)) >> 4) + 0xffff - (bx << 16);
		if (area > 0) { xl = x02; dl = d02; xr = e; dr = de; } else { xl = e; dl = de; xr = x02; dr = d02; }
		k.xl = xl; k.xr = xr; k.dl = dl; k.dr = dr; k.n = n; if (gs) { k.rb = ((u32)(b_ >> 9) << 16) + ((u32)(r_ >> 9) & 0xffff); k.gg = (u32)(g_ >> 9) << 16; }
		if (gs) box_1(&k); else if (X.solid) box_0s(&k); else box_0(&k);
		if (ye >= yc) break; { x02 += d02 * n; u_ += uy * n; v_ += vy * n; k.uv = ((u32)(v_ >> 8) << 16) + ((u32)(u_ >> 8) & 0xffff); k.row = T.base + ye * T.stride + bx; if (gs) { r_ += ry * n; g_ += gy_ * n; b_ += by * n; } y = ye; } } } }
	return 1;
}
static __attribute__((noinline)) int tri0(const Vtx *a, const Vtx *b, const Vtx *c) { return triFast(a, b, c, 0); }
static __attribute__((noinline)) int tri1(const Vtx *a, const Vtx *b, const Vtx *c) { return triFast(a, b, c, 1); }

// one colour, no texture: only the edges
static __attribute__((noinline)) void triFlat(const Vtx *a, const Vtx *b, const Vtx *c, SpanFn fn, u32 flat) {
	const Vtx *t; int y, yb, yc, i, area, d, d02, x02, st = T.stride; u16 *row; Grad G;
	if (b->y < a->y) { t = a; a = b; b = t; }
	if (c->y < a->y) { t = a; a = c; c = t; }
	if (c->y < b->y) { t = b; b = c; c = t; }
	y = (a->y + 15) >> 4; yc = (c->y + 15) >> 4; if (y < T.y0) y = T.y0; if (yc > T.y1) yc = T.y1; if (y >= yc) return;
	area = (b->x - a->x) * (c->y - a->y) - (c->x - a->x) * (b->y - a->y); if (!area) return; g_gs.tris++;
	d = c->y - a->y; d02 = d <= 8192 ? (int)(((s64)(c->x - a->x) * s_rcpy[d]) >> 12) : 0; x02 = (a->x << 12) + (int)(((s64)d02 * (y * 16 - a->y)) >> 4); yb = (b->y + 15) >> 4; if (yb > yc) yb = yc; row = T.base + y * st;
	for (i = 0; i < 2; i++) { const Vtx *p = i ? b : a, *q = i ? c : b; int ye = i ? yc : yb, e, de; if (y >= ye) continue; d = q->y - p->y; de = d <= 8192 ? (int)(((s64)(q->x - p->x) * s_rcpy[d]) >> 12) : 0; e = (p->x << 12) + (int)(((s64)de * (y * 16 - p->y)) >> 4);
		for (; y < ye; y++, row += st, x02 += d02, e += de) { int p0 = ((area > 0 ? x02 : e) + 0xffff) >> 16, p1 = ((area > 0 ? e : x02) + 0xffff) >> 16; if (p0 < T.x0) p0 = T.x0; if (p1 > T.x1) p1 = T.x1; if (p0 < p1) fn(row + p0, p1 - p0, &G, flat); } } }

static void poly(Vtx *v, int n, u32 code, int tpage, int clut) {
	int tex = (code & 4) != 0, gs = (code & 0x10) != 0, sm = (code & 2) ? (tpage >> 5) & 3 : -1, i, tm = 0; u32 flat = 0; SpanFn fn;
	for (i = 0; i < n; i++) { v[i].x = (v[i].x + T.ofx) * T.kx >> 8; v[i].y = (v[i].y + T.ofy) * T.ky >> 8; }
	if (tex) {
		setTexture(tpage, clut); tm = X.mode;
		if (code & 1) gs = 0;
		else {
			if (gs && ((v[0].c ^ v[1].c) & 0xf8f8f8) == 0 && ((v[0].c ^ v[2].c) & 0xf8f8f8) == 0 && (n == 3 || ((v[0].c ^ v[3].c) & 0xf8f8f8) == 0)) gs = 0;
			if (!gs) { if ((v[0].c & 0xf8f8f8) != 0x808080) { if (tm == 1) modPalette(v[0].c); else gs = 1; } }
			if (!(code & 0x10)) for (i = 1; i < n; i++) v[i].c = v[0].c;
		}
	} else { if (gs && !((v[0].c ^ v[1].c) & 0xf8f8f8) && !((v[0].c ^ v[2].c) & 0xf8f8f8) && (n == 3 || !((v[0].c ^ v[3].c) & 0xf8f8f8))) gs = 0;
		if (!gs) flat = flat15(v[0].c); }
	fn = s_spans[X.win][tm][gs][sm + 1]; s_rowFn = tm == 1 && !X.win ? s_rows[gs][sm + 1] : 0; s_boxFn = s_rowFn && sm < 0 ? gs ? box_1 : box_0 : 0;
	if (s_rowFn && gs) for (i = 0; i < n; i++) { u32 c = v[i].c, k = c & 0xfcfcfc; if ((c & 0xff) > 252) c = (c & ~0xffu) | 252; if ((c & 0xff00) > 0xfc00) c = (c & ~0xff00u) | 0xfc00; if ((c & 0xff0000) > 0xfc0000) c = (c & ~0xff0000u) | 0xfc0000; v[i].c = c; (void)k; }
	if (!tex && !gs) { triFlat(&v[0], &v[1], &v[2], fn, flat); if (n == 4) triFlat(&v[1], &v[3], &v[2], fn, flat); s_dirty |= T.pages; s_drawn = 1; return; }
	for (i = 0; i < n - 2; i++) { const Vtx *a = &v[i], *b = &v[i ? 3 : 1]; if (!s_boxFn || !(gs ? tri1(a, b, &v[2]) : tri0(a, b, &v[2]))) tri(a, b, &v[2], fn, tex, gs, flat); }
	s_dirty |= T.pages; s_drawn = 1;
}
static __attribute__((noinline)) void triBig(const Vtx *a, const Vtx *b, const Vtx *c) { s_rowFn = s_rows[0][0]; s_boxFn = 0; tri(a, b, c, 0, 1, 0, 0); }
static void rectp(int x, int y, int w, int h, u32 col, u32 code, int u, int v, int clut) {
	if (s_low.on) { Vtx q[4]; int i; for (i = 0; i < 4; i++) { q[i].x = i & 1 ? x + w : x; q[i].y = i & 2 ? y + h : y; q[i].u = i & 1 ? u + w : u; q[i].v = i & 2 ? v + h : v; q[i].c = col; } poly(q, 4, code & 7, activeDrawEnv.tpage, clut); return; }
	int x0, x1, y0, y1, tex = (code & 4) != 0, sm = (code & 2) ? (activeDrawEnv.tpage >> 5) & 3 : -1, tm = 0, gs = 0; Grad G; SpanFn fn; u16 *row; u32 flat = 0;
	x += T.ofx; y += T.ofy; x0 = (tx(x) + 15) >> 4; x1 = (tx(x + w) + 15) >> 4; y0 = (ty(y) + 15) >> 4; y1 = (ty(y + h) + 15) >> 4;
	memset(&G, 0, sizeof(G)); g_gs.rects++;
	if (tex) {
		Vtx q[2]; setTexture(activeDrawEnv.tpage, clut); tm = X.mode; q[0].u = u; q[0].v = v; q[1].u = (u + w - 1) & 255; q[1].v = (v + h - 1) & 255;
		if (q[1].u < u) { q[0].u = 0; q[1].u = 255; } if (q[1].v < v) { q[0].v = 0; q[1].v = 255; }
		if (!(code & 1) && (col & 0xf8f8f8) != 0x808080) { if (tm == 1) modPalette(col); else { gs = 1; G.r = (col & 255) << 16; G.g = ((col >> 8) & 255) << 16; G.b = ((col >> 16) & 255) << 16; } }
	} else flat = flat15(col);
	if (x1 > T.x1) x1 = T.x1;
	if (y1 > T.y1) y1 = T.y1;
	{ int cx = x0 < T.x0 ? T.x0 : x0, cy = y0 < T.y0 ? T.y0 : y0, du = 65536, dv = 65536;
	int un = (u << 16) + (cx - x0) * du + (du >> 2), vn = (v << 16) + (cy - y0) * dv + (dv >> 2);
	if (cx >= x1 || cy >= y1) return;
	fn = s_spans[X.win][tm][gs][sm + 1]; row = T.base + cy * T.stride; G.du = du;
	for (; cy < y1; cy++, row += T.stride, vn += dv) { G.u = un; G.v = vn; g_gs.px += x1 - cx; fn(row + cx, x1 - cx, &G, flat); } }
	s_dirty |= T.pages; s_drawn = 1;
}
static void line(int x0, int y0, u32 c0, int x1, int y1, u32 c1, u32 code) {
	int dx, dy, n, i, sm = (code & 2) ? (activeDrawEnv.tpage >> 5) & 3 : -1, X0, Y0; Grad G; SpanFn fn = s_spans[0][0][1][sm + 1];
	x0 = (x0 + T.ofx) * T.kx >> 8 << 12; y0 = (y0 + T.ofy) * T.ky >> 8 << 12; x1 = (x1 + T.ofx) * T.kx >> 8 << 12; y1 = (y1 + T.ofy) * T.ky >> 8 << 12;
	dx = (x1 - x0) >> 16; dy = (y1 - y0) >> 16; if (dx < 0) dx = -dx; if (dy < 0) dy = -dy; n = dx > dy ? dx : dy;
	if (n > 2048) return;
	memset(&G, 0, sizeof(G)); { int k = n ? n : 1; dx = (x1 - x0) / k; dy = (y1 - y0) / k;
	int r = (c0 & 255) << 16, g = ((c0 >> 8) & 255) << 16, b = ((c0 >> 16) & 255) << 16, dr = ((int)(c1 & 255) - (int)(c0 & 255)) * 65536 / k,
	    dg = ((int)((c1 >> 8) & 255) - (int)((c0 >> 8) & 255)) * 65536 / k, db = ((int)((c1 >> 16) & 255) - (int)((c0 >> 16) & 255)) * 65536 / k;
	for (i = 0; i <= n; i++, x0 += dx, y0 += dy, r += dr, g += dg, b += db) { X0 = (x0 + 0x8000) >> 16; Y0 = (y0 + 0x8000) >> 16;
		if (X0 < T.x0 || X0 >= T.x1 || Y0 < T.y0 || Y0 >= T.y1) continue;
		G.r = r; G.g = g; G.b = b; fn(T.base + Y0 * T.stride + X0, 1, &G, 0); } }
	g_gs.px += n; s_dirty |= T.pages; s_drawn = 1;
}

// ---- packets -------------------------------------------------------------------------------------------------------
CIN void xy(Vtx *v, u32 w) { v->x = (int)(w << 21) >> 21; v->y = (int)(w << 5) >> 21; }
static int sext11(u32 v) { v &= 0x7ff; return (int)(v ^ 0x400) - 0x400; }
static void fill(int x, int y, int w, int h, u32 c) { int i, j; if (x < 0) { w += x; x = 0; } if (y < 0) { h += y; y = 0; } if (x + w > VW) w = VW - x; if (y + h > VH) h = VH - y; if (w <= 0 || h <= 0) return;
	for (j = 0; j < h; j++) fillRow(s_vram + (y + j) * VW + x, w, c); palGone(x, y, w, h);
	for (i = x >> 6; i * 64 < x + w; i++) { if (y < 256) s_dirty |= 1u << i; if (y + h > 256) s_dirty |= 0x10000u << i; } s_drawn = 1; }
static u32 col15(u32 w) { return (w >> 3 & 31) | (w >> 11 & 31) << 5 | (w >> 19 & 31) << 10; }
static int toobig(const Vtx *a, const Vtx *b) { int dx = a->x - b->x, dy = a->y - b->y; return dx > 1023 || dx < -1023 || dy > 511 || dy < -511; }
// a polygon. The usual one of the course has one colour and a texture, everything else takes the long way
static __attribute__((noinline)) int polyLong(const u32 *p, int left) { u32 w = p[0], code = w >> 24; Vtx v[4];
		int n = (code & 8) ? 4 : 3, tex = code & 4, gs = code & 0x10, i, k = 0, tp = activeDrawEnv.tpage, cl = 0, len = 1 + n + (tex ? n : 0) + (gs ? n - 1 : 0); u32 c = w & 0xffffff;
		if (len > left) return 0;
		for (i = 0; i < n; i++) {
			if (i == 0) k++; else if (gs) c = p[k++] & 0xffffff;
			v[i].c = c; xy(&v[i], p[k++]);
			if (tex) { u32 t = p[k++]; v[i].u = t & 255; v[i].v = (t >> 8) & 255; if (i == 0) cl = t >> 16; else if (i == 1) tp = t >> 16; } }
		if (tex) activeDrawEnv.tpage = (activeDrawEnv.tpage & ~0x9ff) | (tp & 0x9ff);
		if (s_dirtyEnv) setupTarget();
		if (s_skipDraw) return len;
		if (toobig(&v[0], &v[1]) || toobig(&v[1], &v[2]) || toobig(&v[0], &v[2])) { if (n == 3 || toobig(&v[1], &v[3]) || toobig(&v[2], &v[3]) || toobig(&v[1], &v[2])) return len; v[0] = v[1]; v[1] = v[3]; n = 3; }
		else if (n == 4 && (toobig(&v[1], &v[3]) || toobig(&v[2], &v[3]))) n = 3;
		poly(v, n, code, tp, cl); return len; }
CIN int polyFast(const u32 *p, u32 w, int n) { Vtx v[4]; int i, tp = p[4] >> 16, ox = T.ofx, oy = T.ofy, kx = T.kx, ky = T.ky; u32 far = 0, col = w & 0xffffff;
	setTexture(tp, p[2] >> 16); if (X.mode != 1) return 0;
	for (i = 0; i < n; i++) { u32 a = p[1 + i * 2], t = p[2 + i * 2]; int x = (int)(a << 21) >> 21, y = (int)(a << 5) >> 21; far |= (x + 512) | (y + 256) << 1; v[i].x = (x + ox) * kx >> 8; v[i].y = (y + oy) * ky >> 8; v[i].u = t & 255; v[i].v = t >> 8 & 255; }
	if (far & ~1023u) return 0;                                 // a side could be too long
	activeDrawEnv.tpage = (activeDrawEnv.tpage & ~0x9ff) | (tp & 0x9ff); if (!(w >> 24 & 1) && (col & 0xf8f8f8) != 0x808080) modPalette(col);
	if (!tri0(&v[0], &v[1], &v[2])) triBig(&v[0], &v[1], &v[2]); if (n == 4 && !tri0(&v[1], &v[3], &v[2])) triBig(&v[1], &v[3], &v[2]);
	s_dirty |= T.pages; s_drawn = 1; return 1; }
static __attribute__((noinline)) int polyCmd(const u32 *p, int left) { u32 w = p[0], c = w >> 24 & 0x16; int quad = w >> 27 & 1;
	if (c == 4 && left >= (quad ? 9 : 7)) { if (s_skipDraw) { activeDrawEnv.tpage = (activeDrawEnv.tpage & ~0x9ff) | (p[4] >> 16 & 0x9ff); return quad ? 9 : 7; } if (s_dirtyEnv) setupTarget(); if (!X.win && (quad ? polyFast(p, w, 4) : polyFast(p, w, 3))) return quad ? 9 : 7; }
	return polyLong(p, left); }
// one command; returns its length in words, 0 = unknown
static __attribute__((noinline)) int command(const u32 *p, int left) {
	u32 w = p[0], code = w >> 24;
	switch (code >> 5) {
	case 0: if (code == 2) { if (!s_skipDraw) fill(p[1] & 0x3f0, p[1] >> 16 & 511, ((p[2] & 0x3ff) + 15) & ~15, p[2] >> 16 & 511, col15(w)); return 3; } return 1;
	case 1: return polyCmd(p, left);
	case 2: {
		int gs = code & 0x10, k = 1; u32 c0 = w & 0xffffff, c1 = c0, a, b; if (left < (gs ? 4 : 3)) return 0;
		if (s_dirtyEnv) setupTarget(); a = p[k++];
		for (;;) { if (k >= left || ((code & 8) && k > 2 && (p[k] & 0xf000f000) == 0x50005000)) { if (code & 8) k++; break; } if (gs) c1 = p[k++] & 0xffffff; b = p[k++];
			if (!s_skipDraw) line((int)(a << 21) >> 21, (int)(a << 5) >> 21, c0, (int)(b << 21) >> 21, (int)(b << 5) >> 21, c1, code); a = b; c0 = c1; if (!(code & 8)) break; }
		return k; }
	case 3: {
		int tex = code & 4, sz = (code >> 3) & 3, ww, hh, len = 2 + (tex ? 1 : 0) + (sz ? 0 : 1), k = 2, u = 0, vv = 0, cl = 0; if (len > left) return 0;
		if (tex) { u = p[k] & 255; vv = (p[k] >> 8) & 255; cl = p[k] >> 16; k++; }
		if (sz == 0) { ww = p[k] & 1023; hh = p[k] >> 16 & 511; } else ww = hh = sz == 1 ? 1 : sz == 2 ? 8 : 16;
		if (s_dirtyEnv) setupTarget();
		if (!s_skipDraw && ww > 0 && hh > 0) rectp((int)(p[1] << 21) >> 21, (int)(p[1] << 5) >> 21, ww, hh, w & 0xffffff, code, u, vv, cl);
		return len; }
	case 4: { RECT r; if (left < 4) return 0; r.x = p[1] & 1023; r.y = p[1] >> 16 & 511; r.w = p[3]; r.h = p[3] >> 16; MoveImage(&r, p[2] & 1023, p[2] >> 16 & 511); return 4; }
	case 5: { RECT r; int n; if (left < 3) return 0; r.x = p[1] & 1023; r.y = p[1] >> 16 & 511; r.w = p[2]; r.h = p[2] >> 16; n = 3 + (r.w * r.h + 1) / 2; if (n > left) return 0; LoadImage(&r, (u32 *)p + 3); return n; }
	case 7: {
		DRAWENV *e = &activeDrawEnv;
		switch (code & 15) {
		case 1: e->tpage = w & 0x9ff; return 1;
		case 2: e->tw.w = w & 31; e->tw.h = (w >> 5) & 31; e->tw.x = (w >> 10) & 31; e->tw.y = (w >> 15) & 31; break;
		case 3: e->clip.w += e->clip.x; e->clip.h += e->clip.y; e->clip.x = w & 1023; e->clip.y = (w >> 10) & 1023; e->clip.w -= e->clip.x; e->clip.h -= e->clip.y; break;
		case 4: e->clip.w = (w & 1023) - e->clip.x + 1; e->clip.h = ((w >> 10) & 1023) - e->clip.y + 1; break;
		case 5: e->ofs[0] = sext11(w); e->ofs[1] = sext11(w >> 11); break;
		default: return 1; }
		s_dirtyEnv = 1; return 1; }
	}
	return 0;
}
// the small picture into its place, nearest pixels
static void lowEnd(void) { int w = g_optW, h = g_optH, x, y; static u16 xm[320]; static int xw; if (!s_low.on) return; s_low.on = 0; s_dirtyEnv = 1;
	if (xw != w) { xw = w; for (x = 0; x < 320; x++) xm[x] = x * w / 320; }
	for (y = s_low.y0; y < s_low.y1; ) { int sy = y * h / 240, two = y + 1 < s_low.y1 && (y + 1) * h / 240 == sy; const u16 *s = s_lo + sy * w, *m = xm; u32 *q = (u32 *)(s_vram + (s_low.y + y) * VW + s_low.x), *e = q + 160;        // two lines from the same one: written together
		do {
#if defined(__arm__)
			register u32 c0 __asm__("r4") = s[m[0]] | s[m[1]] << 16, c1 __asm__("r5") = s[m[2]] | s[m[3]] << 16, c2 __asm__("r6") = s[m[4]] | s[m[5]] << 16, c3 __asm__("r8") = s[m[6]] | s[m[7]] << 16; __asm__("pld [%0]" : : "r"(s + m[0] + 48));
			if (two) { u32 *z = q + VW / 2; __asm__("stmia %0, {r4, r5, r6, r8}" : : "r"(z), "r"(c0), "r"(c1), "r"(c2), "r"(c3) : "memory"); } __asm__("stmia %0!, {r4, r5, r6, r8}" : "+r"(q) : "r"(c0), "r"(c1), "r"(c2), "r"(c3) : "memory"); m += 8;
#else
			u32 c = s[m[0]] | s[m[1]] << 16; q[0] = c; if (two) q[VW / 2] = c; q++; m += 2;
#endif
		} while (q < e); y += 1 + two; }
	for (x = s_low.x >> 6; x * 64 < s_low.x + 320; x++) s_dirty |= (s_low.y < 256 ? 1u : 0x10000u) << x; if (s_low.y < 256 && s_low.y + s_low.y1 > 256) s_dirty |= s_dirty << 16; s_drawn = 1; }
static void lowBegin(void) { const RECT *c = &activeDrawEnv.clip; if (g_optW >= 320 || s_skipDraw || (c->x & 1) || c->x < 0 || c->y < 0 || c->x + 320 > VW || c->y + 240 > VH) return;
	s_low.on = 1; s_low.x = c->x; s_low.y = c->y; s_low.y0 = 240; s_low.y1 = 0; s_dirtyEnv = 1; if (activeDrawEnv.isbg) memset(s_lo, 0, g_optW * g_optH * 2); }
int g_gpuBad;
void DrawOTag(void *p_) { const u32 *p = p_, *low = (const u32 *)s_lowEnd;
	int guard = 0; const u32 hi = (u32)s_vram & 0xff000000u;             // the lists hold only 24 bits: all data of the program lies in one 16 MB block
	if (low) lowBegin();
	for (;;) { u32 t = *p, a; int n, i = 0; while (t < 0x1000000 && !(t & 3) && t && p != low && guard < 100000) { if (!(t & 28)) __builtin_prefetch((const char *)(hi | t) - 32); p = (const u32 *)(hi | t); guard++; t = *p; }        // the empty ones, four of five
		a = t & 0xffffff; n = t >> 24; if (p == low) lowEnd();
		if (n) { do { int k = command(p + 1 + i, n - i); if (!k) { if (g_gpuBad++ < 20) hle_log("gpu: command %08x at %x (%d of %d)\n", p[1 + i], (u32)p, i, n); break; } i += k; } while (i < n); }
		if (a & 3 || !a) { if (a != 0xffffff && g_gpuBad++ < 20) hle_log("gpu: broken list %x\n", a); break; }
		if (++guard > 100000) { hle_log("gpu: endless list\n"); break; }
		p = (const u32 *)(hi | a); }
	lowEnd(); }

// ---- libgpu --------------------------------------------------------------------------------------------------------
int ClearImage(RECT *r, u8 cr, u8 cg, u8 cb) { fill(r->x, r->y, r->w, r->h, (cr >> 3) | (cg >> 3) << 5 | (cb >> 3) << 10); return 0; }
int LoadImage(RECT *r, void *src) {
	const u8 *s = (const u8 *)src; int j, x = r->x, y = r->y, w = r->w, h = r->h, cw; if (!s || w <= 0 || h <= 0 || x < 0 || y < 0 || x >= VW) return 0;
	cw = x + w > VW ? VW - x : w; if (y + h > VH) h = VH - y;
	for (j = 0; j < h; j++) memcpy(s_vram + (y + j) * VW + x, s + j * w * 2, cw * 2);
	texSync(x, y, cw, h); palGone(x, y, cw, h); s_drawn = 1; return 0;
}
int MoveImage(RECT *r, int dx, int dy) {
	int j, w = r->w, h = r->h, k; if (w <= 0 || h <= 0 || r->x < 0 || r->y < 0 || dx < 0 || dy < 0 || r->x + w > VW || dx + w > VW) return 0;
	if (r->y + h > VH) h = VH - r->y;
	if (dy + h > VH) h = VH - dy;
	for (j = 0; j < h; j++) { k = dy > r->y ? h - 1 - j : j; memmove(s_vram + (dy + k) * VW + dx, s_vram + (r->y + k) * VW + r->x, w * 2); }
	texSync(dx, dy, w, h); palGone(dx, dy, w, h); s_drawn = 1; return 0;
}
int StoreImage(RECT *r, u32 *p) { u8 *d = (u8 *)p; int j; for (j = 0; j < r->h && r->y + j < VH; j++) memcpy(d + j * r->w * 2, s_vram + (r->y + j) * VW + r->x, r->w * 2); return 0; }
int DrawSync(int mode) { hle_poll(); return 0; }
int ResetGraph(int mode) { return 0; }
void gpu_init(void) { initTables(); }
int SetVideoMode(int m) { return 0; }
u32 *ClearOTagR(u32 *ot, int n) { int i; u32 t = (u32)ot & 0xffffff; ot[0] = 0xffffff; for (i = 1; i < n; i++, t += 4) ot[i] = t; return ot; }
DRAWENV *SetDefDrawEnv(DRAWENV *e, int x, int y, int w, int h) { memset(e, 0, sizeof *e); e->clip.x = x; e->clip.y = y; e->clip.w = w; e->clip.h = h; e->dtd = 1; e->dfe = h <= 256; e->ofs[0] = x; e->ofs[1] = y; e->tpage = 10; return e; }
DISPENV *SetDefDispEnv(DISPENV *e, int x, int y, int w, int h) { memset(e, 0, sizeof *e); e->disp.x = x; e->disp.y = y; e->disp.w = w; e->disp.h = h; return e; }
static RECT s_frame;                                                   // the picture being drawn; lists change the clip of activeDrawEnv
DRAWENV *PutDrawEnv(DRAWENV *e) { RECT w = e->tw; activeDrawEnv = *e; s_frame = e->clip;                       // window in units of 8, as the command has it
	activeDrawEnv.tw.w = (256 - w.w) >> 3 & 31; activeDrawEnv.tw.h = (256 - w.h) >> 3 & 31; activeDrawEnv.tw.x = w.x >> 3 & 31; activeDrawEnv.tw.y = w.y >> 3 & 31;
	s_dirtyEnv = 1; if (e->isbg && !s_skipDraw) fill(e->clip.x, e->clip.y, e->clip.w, e->clip.h, (e->r0 >> 3) | (e->g0 >> 3) << 5 | (e->b0 >> 3) << 10); return e; }
u32 DrawSyncCallback(void (*f)(void)) { return 0; }

// ---- showing a picture ---------------------------------------------------------------------------------------------
#define OW 320
#define OH 240
static u16 s_view[OW * OH]; static int s_quiet;
CIN u32 avg(u32 a, u32 b) { return ((a & 0x7bde) + (b & 0x7bde)) >> 1; }
static void show(void) { int x = s_disp.disp.x, y = s_disp.disp.y, w = s_disp.disp.w, h = s_disp.disp.h, i, j; s_drawn = s_quiet = 0; if (!s_dispOn) { static int black; memset(s_view, 0, sizeof s_view); plat_present(s_view, OW, OH, OW); (void)black; return; } if (w <= 0 || h <= 0) return;
	if (w == OW && h == OH && !s_disp.isrgb24 && x + w <= VW && y + h <= VH) { plat_present(s_vram + y * VW + x, OW, OH, VW); return; }
	for (j = 0; j < OH; j++) { int sy = y + j * h / OH; const u16 *s = s_vram + (sy & 511) * VW + x, *s2 = h > 256 ? s_vram + ((sy + 1) & 511) * VW + x : s; u16 *d = s_view + j * OW;
		if (s_disp.isrgb24) { for (i = 0; i < OW; i++) { const u8 *q = (const u8 *)s + i * w / OW * 3; d[i] = q[0] >> 3 | (q[1] >> 3) << 5 | (q[2] >> 3) << 10; } continue; }
		if (w == OW * 2) for (i = 0; i < OW; i++, s += 2, s2 += 2) d[i] = avg(avg(s[0], s2[1]), avg(s[1], s2[0]));
		else { int st = w * 256 / OW, p = 0; for (i = 0; i < OW; i++, p += st) { int a = p >> 8, f = p & 255; u32 c = avg(s[a], s2[a]); if (w > OW) { int e = (p + st - 1) >> 8; if (e < w && e != a) c = avg(c, avg(s[e], s2[e])); } d[i] = c; (void)f; } } }
	plat_present(s_view, OW, OH, OW); }
void SetDispMask(int m) { if (s_dispOn != m) { s_dispOn = m; s_drawn = 1; s_quiet = 100; } }
DISPENV *PutDispEnv(DISPENV *e) { s_disp = *e; if (s_noShow) s_drawn = 0; else show(); return e; }
// a race: the picture just drawn, without waiting for the flip
void gpu_showNow(void) { if (s_frame.w == 320 && s_frame.h == 240) { s_disp.disp = s_frame; s_disp.isrgb24 = 0; } show(); }
// pictures that change without a page flip (films, stills)
void gpu_vblank(void) { static int last; int v = VSync(-1); if (v != last) { s_quiet += v - last; last = v; if (s_quiet > 5 && s_drawn) show(); } }
int gpu_dump(u16 *d) { memcpy(d, s_vram, VW * VH * 2); return 0; }
