/*
 * horizon: a Schwarzschild black hole in the terminal.
 *
 * The Asciiverse edition of Corg-Labs' horizon (horizon.c in this
 * repository, MIT). Every pixel is a photon traced backwards from the
 * camera through the curved space round a non-rotating black hole: it falls
 * in (black), crosses the glowing accretion disk, or escapes to the stars,
 * bent on the way, so the far side of the disk shows above and below the
 * shadow. The light is kept in HDR, brightened on the side of the disk that
 * turns towards you, tone mapped, and drawn two pixels to a cell in half
 * blocks, in 24-bit colour (256 colours where the terminal has no more).
 *
 * Keys: arrows orbit and tilt, + and - zoom, space pauses the orbit,
 * d spins the disk or stops it, q or Esc quits.
 *
 * One C99 file, the C library and threads alone; Linux, macOS and Windows.
 */
#ifdef _WIN32
#include <windows.h>
#include <conio.h>
#else
#define _DEFAULT_SOURCE
#define _DARWIN_C_SOURCE
#include <poll.h>
#include <signal.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>
#endif
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

/* ---- the terminal ---- */

static char *outbuf;
static size_t outlen, outcap;
static volatile int stop;

static void
flush(void)
{
#ifdef _WIN32
	DWORD done;
	WriteFile(GetStdHandle(STD_OUTPUT_HANDLE), outbuf, (DWORD)outlen, &done,
	    NULL);
#else
	size_t off = 0;
	while (off < outlen) {
		ssize_t n = write(STDOUT_FILENO, outbuf + off, outlen - off);
		if (n <= 0)
			break;
		off += (size_t)n;
	}
#endif
	outlen = 0;
}

static void
outn(const char *s, size_t n)
{
	if (outlen + n > outcap) {
		size_t cap = outcap ? outcap * 2 : 1 << 16;
		while (cap < outlen + n)
			cap *= 2;
		char *p = realloc(outbuf, cap);
		if (!p) {
			flush();
			if (n > outcap)
				return;
		} else {
			outbuf = p;
			outcap = cap;
		}
	}
	memcpy(outbuf + outlen, s, n);
	outlen += n;
}

static void
out(const char *s)
{
	outn(s, strlen(s));
}

static double
now(void)
{
#ifdef _WIN32
	static LARGE_INTEGER f;
	LARGE_INTEGER c;
	if (!f.QuadPart)
		QueryPerformanceFrequency(&f);
	QueryPerformanceCounter(&c);
	return (double)c.QuadPart / (double)f.QuadPart;
#else
	struct timespec ts;
	clock_gettime(CLOCK_MONOTONIC, &ts);
	return ts.tv_sec + ts.tv_nsec * 1e-9;
#endif
}

/* keys, as read: arrows come back as these codes */
enum { K_NONE = 0, K_UP = 256, K_DOWN, K_LEFT, K_RIGHT, K_ESC };

#ifdef _WIN32
static DWORD in_mode, out_mode;
static UINT out_cp;

static BOOL WINAPI
on_ctrl(DWORD type)
{
	(void)type;
	stop = 1;
	return TRUE;
}

static void
term_start(void)
{
	HANDLE in = GetStdHandle(STD_INPUT_HANDLE);
	HANDLE o = GetStdHandle(STD_OUTPUT_HANDLE);

	GetConsoleMode(in, &in_mode);
	GetConsoleMode(o, &out_mode);
	SetConsoleMode(o, out_mode | ENABLE_PROCESSED_OUTPUT |
	    ENABLE_VIRTUAL_TERMINAL_PROCESSING);
	out_cp = GetConsoleOutputCP();
	SetConsoleOutputCP(CP_UTF8);
	SetConsoleCtrlHandler(on_ctrl, TRUE);
}

static void
term_end(void)
{
	SetConsoleMode(GetStdHandle(STD_INPUT_HANDLE), in_mode);
	SetConsoleMode(GetStdHandle(STD_OUTPUT_HANDLE), out_mode);
	SetConsoleOutputCP(out_cp);
}

static void
term_size(int *rows, int *cols)
{
	CONSOLE_SCREEN_BUFFER_INFO info;

	*rows = 24;
	*cols = 80;
	if (GetConsoleScreenBufferInfo(GetStdHandle(STD_OUTPUT_HANDLE), &info)) {
		*rows = info.srWindow.Bottom - info.srWindow.Top + 1;
		*cols = info.srWindow.Right - info.srWindow.Left + 1;
	}
}

static int
read_key(void)
{
	if (!_kbhit())
		return K_NONE;
	int c = _getch();
	if (c == 0 || c == 224) {
		switch (_getch()) {
		case 72: return K_UP;
		case 80: return K_DOWN;
		case 75: return K_LEFT;
		case 77: return K_RIGHT;
		}
		return K_NONE;
	}
	if (c == 27)
		return K_ESC;
	return c;
}

static void
nap(double s)
{
	if (s > 0)
		Sleep((DWORD)(s * 1000));
}

static int
ncpu(void)
{
	SYSTEM_INFO si;
	GetSystemInfo(&si);
	return (int)si.dwNumberOfProcessors;
}
#else
static struct termios saved;
static int have_saved;

static void
on_signal(int sig)
{
	(void)sig;
	stop = 1;
}

static void
term_start(void)
{
	struct termios t;
	struct sigaction sa;

	if (tcgetattr(STDIN_FILENO, &saved) == 0) {
		have_saved = 1;
		t = saved;
		t.c_lflag &= ~(ICANON | ECHO | ISIG | IEXTEN);
		t.c_iflag &= ~(IXON | ICRNL);
		t.c_cc[VMIN] = 0;
		t.c_cc[VTIME] = 0;
		tcsetattr(STDIN_FILENO, TCSANOW, &t);
	}
	memset(&sa, 0, sizeof sa);
	sigemptyset(&sa.sa_mask);
	sa.sa_handler = on_signal;
	sigaction(SIGINT, &sa, NULL);
	sigaction(SIGTERM, &sa, NULL);
	sigaction(SIGHUP, &sa, NULL);
}

static void
term_end(void)
{
	if (have_saved)
		tcsetattr(STDIN_FILENO, TCSANOW, &saved);
}

static void
term_size(int *rows, int *cols)
{
	struct winsize ws;

	*rows = 24;
	*cols = 80;
	if (ioctl(STDOUT_FILENO, TIOCGWINSZ, &ws) == 0 && ws.ws_row > 0 &&
	    ws.ws_col > 0) {
		*rows = ws.ws_row;
		*cols = ws.ws_col;
	}
}

static unsigned char kbuf[64];
static int klen, kpos;

static int
read_key(void)
{
	if (kpos >= klen) {
		struct pollfd p = { STDIN_FILENO, POLLIN, 0 };
		kpos = klen = 0;
		if (poll(&p, 1, 0) <= 0)
			return K_NONE;
		ssize_t n = read(STDIN_FILENO, kbuf, sizeof kbuf);
		if (n == 0) {	/* the terminal went away */
			stop = 1;
			return K_NONE;
		}
		if (n < 0)
			return K_NONE;
		klen = (int)n;
	}
	int c = kbuf[kpos++];
	if (c != 27)
		return c;
	/* Esc alone, or the start of an arrow: ESC [ A or ESC O A */
	if (kpos + 1 < klen && (kbuf[kpos] == '[' || kbuf[kpos] == 'O')) {
		int f = kbuf[kpos + 1];
		kpos += 2;
		/* skip any parameters, as in ESC [ 1 ; 2 A */
		while (kpos <= klen && f >= '0' && f <= ';' && kpos < klen)
			f = kbuf[kpos++];
		switch (f) {
		case 'A': return K_UP;
		case 'B': return K_DOWN;
		case 'C': return K_RIGHT;
		case 'D': return K_LEFT;
		}
		return K_NONE;
	}
	return K_ESC;
}

static void
nap(double s)
{
	if (s <= 0)
		return;
	struct timespec ts = { (time_t)s, (long)((s - (time_t)s) * 1e9) };
	nanosleep(&ts, NULL);
}

static int
ncpu(void)
{
	long n = sysconf(_SC_NPROCESSORS_ONLN);
	return n > 0 ? (int)n : 1;
}
#endif

/* ---- vectors ---- */

typedef struct { float x, y, z; } V3;
static inline V3 v3(float x, float y, float z) { V3 r = { x, y, z }; return r; }
static inline V3 vadd(V3 a, V3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline V3 vsub(V3 a, V3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline V3 vmul(V3 a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
static inline float vdot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline float vlen(V3 a) { return sqrtf(vdot(a, a)); }
static inline V3 vnorm(V3 a) { return vmul(a, 1.0f / vlen(a)); }
static inline V3 vcross(V3 a, V3 b)
{
	return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z,
	    a.x * b.y - a.y * b.x);
}
static inline float fractf(float x) { return x - floorf(x); }

/* ---- the black hole (upstream's sizes, in Schwarzschild radii) ---- */

static const float EH = 1.0f;	/* the event horizon */
static const float DIN = 2.5f;	/* the disk, inner and outer edge */
static const float DOUT = 8.0f;
static const float ESCAPE_R = 60.0f;	/* past this, a photon has escaped */

static float disk_t;		/* the disk's own clock, for its spin */

/* the background: a dim violet gradient and stars, from the photon's last
 * direction (upstream's sky, with a second layer of fainter stars) */
static V3
sky(V3 d)
{
	float t = 0.5f * (d.y + 1.0f);
	/* upstream's gradient, darkened: tone mapping lifted it to lilac */
	V3 c = vmul(v3(0.01f + 0.04f * t, 0.01f + 0.02f * t, 0.04f + 0.08f * t), 0.18f);
	float h = fractf(sinf(d.x * 91 + d.y * 37 + d.z * 53) * 43758.5f);
	if (h > 0.9985f)
		return v3(1.3f, 1.3f, 1.3f);	/* under the glow threshold: no square halo */
	if (h > 0.997f)
		return v3(1.5f, 1.5f, 2.5f);
	float g = fractf(sinf(d.x * 173 + d.y * 241 + d.z * 97) * 24634.6f);
	if (g > 0.996f)
		return vadd(c, v3(0.5f, 0.45f, 0.4f));
	return c;
}

/* upstream's disk: white hot inside, red outside, a spiral of brightness;
 * here the spiral turns, each ring at its own orbital speed (r^-1.5) */
static V3
disk(float r, float phi)
{
	float t = (r - DIN) / (DOUT - DIN);
	if (t < 0)
		t = 0;
	if (t > 1)
		t = 1;
	/* three stops, in linear light: gamma later lifts every channel, so
	 * the gas is kept saturated here or it comes out peach */
	V3 hot = v3(5.0f, 3.4f, 1.6f), mid = v3(2.6f, 0.75f, 0.08f),
	   cool = v3(0.9f, 0.07f, 0.01f);
	float u = sqrtf(t);
	V3 c = u < 0.35f ? vadd(vmul(hot, 1 - u / 0.35f), vmul(mid, u / 0.35f))
			 : vadd(vmul(mid, 1 - (u - 0.35f) / 0.65f),
				vmul(cool, (u - 0.35f) / 0.65f));
	float spin = phi + disk_t * 4.0f / (r * sqrtf(r));
	float spiral = 0.65f + 0.35f * sinf(spin * 10 + r * 3);
	spiral *= 0.85f + 0.15f * sinf(spin * 23 - r * 7);
	/* soft edges instead of a hard cut */
	float edge = fminf(1.0f, (r - DIN) * 4.0f) * fminf(1.0f, (DOUT - r) * 0.8f);
	return vmul(c, spiral * edge);
}

/* One photon, traced backwards from the camera. The bending is the
 * Schwarzschild null geodesic written as a force in flat space,
 * a = -1.5 h^2 x / r^5 with h = |x x v| (upstream used -1.5 x / r^3); the
 * step grows with the distance, so rays that escape reach the stars
 * instead of running out of steps. */
static V3
trace(V3 pos, V3 dir)
{
	V3 hv = vcross(pos, dir);
	float h2 = vdot(hv, hv);

	for (int i = 0; i < 600; i++) {
		float r2 = vdot(pos, pos), r = sqrtf(r2);
		if (r < EH)
			return v3(0, 0, 0);
		if (r > ESCAPE_R && vdot(pos, dir) > 0)
			return sky(dir);
		float step = fminf(0.06f + 0.05f * r, 1.5f);
		V3 acc = vmul(pos, -1.5f * h2 / (r2 * r2 * r));
		V3 prev = pos;
		dir = vnorm(vadd(dir, vmul(acc, step)));
		pos = vadd(pos, vmul(dir, step));
		if (prev.y * pos.y < 0.0f) {
			float t = prev.y / (prev.y - pos.y);
			V3 hit = vadd(prev, vmul(vsub(pos, prev), t));
			float rr = sqrtf(hit.x * hit.x + hit.z * hit.z);
			if (rr >= DIN && rr <= DOUT) {
				float phi = atan2f(hit.z, hit.x);
				/* upstream's beaming: brighter where the gas
				 * moves towards the camera */
				float dop = 0.7f + 0.8f * (dir.x * hit.z - dir.z * hit.x) / rr;
				if (dop < 0.3f)
					dop = 0.3f;
				return vmul(disk(rr, phi), dop);
			}
		}
	}
	return v3(0, 0, 0);
}

/* ---- the picture ---- */

static int W, H;		/* pixels: columns, and two per row */
static V3 *hdr, *glow;		/* the light, and a blurred copy of its peaks */
static unsigned char *rgb;	/* the finished picture */
static V3 cam, right, up, fwd;
static float fov = 1.0f;
static int samples = 4;		/* rays per pixel: 4, or 1 when it is slow */

/* light into the tone map: below upstream's 1, so the disk keeps its
 * colour instead of burning out to white */
static const float EXPOSURE = 0.75f;

struct job { int y0, y1; };

static void *
render_rows(void *arg)
{
	struct job *j = arg;
	static const float off4[4][2] = {
		{ -0.125f, -0.375f }, { 0.375f, -0.125f },
		{ 0.125f, 0.375f }, { -0.375f, 0.125f } };
	for (int y = j->y0; y < j->y1; y++)
		for (int x = 0; x < W; x++) {
			V3 c = v3(0, 0, 0);
			for (int s = 0; s < samples; s++) {
				float ox = samples == 1 ? 0 : off4[s][0];
				float oy = samples == 1 ? 0 : off4[s][1];
				float u = (2.0f * (x + 0.5f + ox) - W) / (float)H;
				float v = (H - 2.0f * (y + 0.5f + oy)) / (float)H;
				V3 d = vnorm(vadd(vadd(vmul(right, u * fov),
				    vmul(up, v * fov)), fwd));
				c = vadd(c, trace(cam, d));
			}
			hdr[y * W + x] = vmul(c, 1.0f / samples);
		}
	return NULL;
}

static int nthreads = 1;

static void
render(void)
{
	pthread_t th[64];
	struct job jobs[64];
	int n = nthreads < 64 ? nthreads : 64;
	/* interleaved bands: the disk's rows cost more than the sky's */
	int band = (H + n * 4 - 1) / (n * 4);
	int next = 0;
	while (next < H) {
		int k = 0;
		for (; k < n && next < H; k++) {
			jobs[k].y0 = next;
			jobs[k].y1 = next + band < H ? next + band : H;
			next = jobs[k].y1;
			if (pthread_create(&th[k], NULL, render_rows, &jobs[k])) {
				render_rows(&jobs[k]);
				th[k] = 0;
				jobs[k].y0 = -1;
			}
		}
		for (int i = 0; i < k; i++)
			if (jobs[i].y0 >= 0)
				pthread_join(th[i], NULL);
	}

	/* a soft glow round the brightest light: the excess over 1, blurred */
	for (int i = 0; i < W * H; i++) {
		V3 c = hdr[i];
		glow[i] = v3(fmaxf(c.x - 1, 0), fmaxf(c.y - 1, 0), fmaxf(c.z - 1, 0));
	}
	V3 *tmp = malloc(sizeof(V3) * W * H);
	if (tmp) {
		const int R = 3;
		for (int pass = 0; pass < 2; pass++) {
			V3 *src = pass ? tmp : glow, *dst = pass ? glow : tmp;
			for (int y = 0; y < H; y++)
				for (int x = 0; x < W; x++) {
					V3 s = v3(0, 0, 0);
					for (int k = -R; k <= R; k++) {
						int xx = pass ? x : x + k, yy = pass ? y + k : y;
						if (xx < 0 || yy < 0 || xx >= W || yy >= H)
							continue;
						s = vadd(s, src[yy * W + xx]);
					}
					dst[y * W + x] = vmul(s, 1.0f / (2 * R + 1));
				}
		}
		free(tmp);
	}

	/* tone map: upstream's c / (1 + c), taken on the brightness so the
	 * hue stays (per channel it bleached the hot gas to beige), with
	 * what runs past white spilling into the other channels; then gamma */
	for (int i = 0; i < W * H; i++) {
		V3 c = vmul(vadd(hdr[i], vmul(glow[i], 0.35f)), EXPOSURE);
		float L = 0.2126f * c.x + 0.7152f * c.y + 0.0722f * c.z;
		if (L > 1e-6f)
			c = vmul(c, (L / (1 + L)) / L);
		float mx = fmaxf(c.x, fmaxf(c.y, c.z));
		if (mx > 1) {
			float spill = fminf((mx - 1) * 0.35f, 1.0f);
			c = vmul(c, 1.0f / mx);
			c = vadd(vmul(c, 1 - spill), v3(spill, spill, spill));
		}
		float ch[3] = { c.x, c.y, c.z };
		for (int k = 0; k < 3; k++) {
			float v = powf(fmaxf(ch[k], 0), 1.0f / 2.2f);
			int b = (int)(v * 255 + 0.5f);
			rgb[i * 3 + k] = (unsigned char)(b > 255 ? 255 : b < 0 ? 0 : b);
		}
	}
}


/* ---- drawing the picture as half blocks ---- */

static int truecolor;
static int rows, cols;
static unsigned *prevcell;	/* what each cell shows now, to send changes only */

static int
ansi256(const unsigned char *c)
{
	int r = c[0], g = c[1], b = c[2];
	if (abs(r - g) < 10 && abs(g - b) < 10) {
		int v = (r + g + b) / 3;
		if (v < 8)
			return 16;
		if (v > 238)
			return 231;
		return 232 + ((v - 8) / 10 > 23 ? 23 : (v - 8) / 10);
	}
#define S(v) ((v) < 48 ? 0 : (v) < 115 ? 1 : ((v) - 35) / 40)
	return 16 + 36 * S(r) + 6 * S(g) + S(b);
#undef S
}

static unsigned
pack(const unsigned char *c)
{
	if (truecolor)
		return (unsigned)c[0] << 16 | (unsigned)c[1] << 8 | c[2];
	return (unsigned)ansi256(c);
}

static const char *hint = " arrows orbit   + - zoom   space pause   d disk   q quit ";
static double hint_until;

static void
draw(double t)
{
	char buf[96];
	int at_r = -1, at_c = -1;
	unsigned cur_fg = ~0u, cur_bg = ~0u;
	int show_hint = t < hint_until;
	int hlen = (int)strlen(hint), hcol = (cols - hlen) / 2;

	for (int r = 0; r < rows; r++)
		for (int c = 0; c < cols; c++) {
			const unsigned char *top = rgb + ((2 * r) * W + c) * 3;
			const unsigned char *bot = rgb + ((2 * r + 1) * W + c) * 3;
			unsigned fg = pack(top), bg = pack(bot);
			int hinted = show_hint && r == rows - 1 && hcol >= 0 &&
			    c >= hcol && c < hcol + hlen;
			/* two cells that look alike are one key; a hint cell
			 * is marked so it is redrawn when the hint goes */
			unsigned key = (fg * 2654435761u) ^ bg ^ (hinted ? 0x9e3779b9u : 0);
			if (prevcell[r * cols + c] == key)
				continue;
			prevcell[r * cols + c] = key;
			if (r != at_r || c != at_c) {
				snprintf(buf, sizeof buf, "\x1b[%d;%dH", r + 1, c + 1);
				out(buf);
			}
			if (hinted) {
				out("\x1b[0m\x1b[38;5;250;48;5;234m");
				char ch[2] = { hint[c - hcol], 0 };
				out(ch);
				cur_fg = cur_bg = ~0u;
			} else {
				if (truecolor) {
					if (fg != cur_fg) {
						snprintf(buf, sizeof buf, "\x1b[38;2;%u;%u;%um",
						    fg >> 16, (fg >> 8) & 255, fg & 255);
						out(buf);
					}
					if (bg != cur_bg) {
						snprintf(buf, sizeof buf, "\x1b[48;2;%u;%u;%um",
						    bg >> 16, (bg >> 8) & 255, bg & 255);
						out(buf);
					}
				} else {
					if (fg != cur_fg) {
						snprintf(buf, sizeof buf, "\x1b[38;5;%um", fg);
						out(buf);
					}
					if (bg != cur_bg) {
						snprintf(buf, sizeof buf, "\x1b[48;5;%um", bg);
						out(buf);
					}
				}
				cur_fg = fg;
				cur_bg = bg;
				out("\xe2\x96\x80");	/* U+2580, the upper half block */
			}
			at_r = r;
			at_c = c + 1;
		}
	flush();
}

static int
setup(void)
{
	term_size(&rows, &cols);
	if (rows < 1)
		rows = 1;
	if (cols < 1)
		cols = 1;
	W = cols;
	H = rows * 2;
	free(hdr);
	free(glow);
	free(rgb);
	free(prevcell);
	hdr = malloc(sizeof(V3) * W * H);
	glow = malloc(sizeof(V3) * W * H);
	rgb = malloc((size_t)W * H * 3);
	prevcell = malloc(sizeof(unsigned) * rows * cols);
	if (!hdr || !glow || !rgb || !prevcell)
		return -1;
	memset(prevcell, 0xff, sizeof(unsigned) * rows * cols);
	out("\x1b[0m\x1b[2J");
	return 0;
}

/* ---- the camera: an orbit round the hole ---- */

static float orbit, tilt = 0.18f, dist = 10.0f;

static void
place_camera(void)
{
	float y = dist * sinf(tilt), d = dist * cosf(tilt);
	cam = v3(d * cosf(orbit), y, d * sinf(orbit));
	fwd = vnorm(vmul(cam, -1));
	right = vnorm(vcross(fwd, v3(0, 1, 0)));
	up = vcross(right, fwd);
}

static void
usage(void)
{
	printf("horizon: a Schwarzschild black hole in the terminal\n\n"
	    "usage: horizon [--bench [COLSxROWS]]\n\n"
	    "  --bench [WxH]  render 60 frames off screen and print the speed\n\n"
	    "Arrows orbit and tilt, + and - zoom, space pauses the orbit,\n"
	    "d spins the disk or stops it, q or Esc quits.\n");
}

static int
bench(const char *size)
{
	int c = 100, r = 30;
	if (size && sscanf(size, "%dx%d", &c, &r) != 2) {
		c = 100;
		r = 30;
	}
	cols = c;
	rows = r;
	W = cols;
	H = rows * 2;
	hdr = malloc(sizeof(V3) * W * H);
	glow = malloc(sizeof(V3) * W * H);
	rgb = malloc((size_t)W * H * 3);
	if (!hdr || !glow || !rgb)
		return 1;
	nthreads = ncpu();
	double t0 = now();
	for (int i = 0; i < 60; i++) {
		orbit += 0.05f;
		disk_t += 0.033f;
		place_camera();
		render();
	}
	double el = now() - t0;
	printf("%dx%d, %d threads, %d rays a pixel: %.1f ms a frame\n", c, r,
	    nthreads, samples, el * 1000 / 60);
	return 0;
}

int
main(int argc, char **argv)
{
	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "--bench"))
			return bench(i + 1 < argc ? argv[i + 1] : NULL);
		if (!strcmp(argv[i], "-h") || !strcmp(argv[i], "--help")) {
			usage();
			return 0;
		}
		fprintf(stderr, "horizon: unknown option %s\n", argv[i]);
		usage();
		return 2;
	}
	const char *ct = getenv("COLORTERM");
	truecolor = (ct && (strstr(ct, "truecolor") || strstr(ct, "24bit"))) ||
	    getenv("WT_SESSION") != NULL;
#ifdef _WIN32
	truecolor = 1;
#endif
	nthreads = ncpu();

	term_start();
	out("\x1b[?1049h\x1b[?25l");
	if (setup()) {
		out("\x1b[0m\x1b[?25h\x1b[?1049l");
		flush();
		term_end();
		fprintf(stderr, "horizon: out of memory\n");
		return 1;
	}

	const double frame = 1.0 / 30;
	double last = now(), start = last;
	int paused = 0, spinning = 1;
	float orbit_speed = 0.12f;	/* radians a second */
	hint_until = start + 5;

	while (!stop) {
		double t = now();
		double dt = t - last;
		if (dt > 0.1)
			dt = 0.1;
		last = t;

		for (int k; (k = read_key()) != K_NONE;) {
			switch (k) {
			case 'q': case 'Q': case K_ESC: case 3:
				stop = 1;
				break;
			case K_LEFT: orbit += 0.08f; break;
			case K_RIGHT: orbit -= 0.08f; break;
			case K_UP: tilt = fminf(tilt + 0.05f, 1.45f); break;
			case K_DOWN: tilt = fmaxf(tilt - 0.05f, -1.45f); break;
			case '+': case '=': dist = fmaxf(dist / 1.08f, 3.2f); break;
			case '-': case '_': dist = fminf(dist * 1.08f, 40.0f); break;
			case ' ': paused = !paused; break;
			case 'd': case 'D': spinning = !spinning; break;
			}
		}
		if (stop)
			break;

		int nr, nc;
		term_size(&nr, &nc);
		if (nr != rows || nc != cols) {
			if (setup())
				break;
		}

		if (!paused)
			orbit += orbit_speed * (float)dt;
		if (spinning)
			disk_t += (float)dt;
		place_camera();
		double r0 = now();
		render();
		double took = now() - r0;
		/* four rays a pixel while that keeps up, one when it does not */
		if (samples == 4 && took > frame * 0.9)
			samples = 1;
		else if (samples == 1 && took * 4 < frame * 0.5)
			samples = 4;
		draw(t);

		nap(frame - (now() - t));
	}

	out("\x1b[0m\x1b[2J\x1b[?25h\x1b[?1049l");
	flush();
	term_end();
	return 0;
}
