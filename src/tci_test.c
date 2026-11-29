/*
 * sdrfl-tci-test — offline gate for the TCI server (F6d-2a). No radio, no GUI.
 *
 * Starts tci_server on 127.0.0.1:40123 with stub ops, connects a real
 * WebSocket client (libwebsockets), and verifies:
 *   - the init handshake arrives and ends with "ready;" (protocol line first),
 *   - set commands round-trip: vfo / modulation / drive / cw_macros_speed
 *     land in the stub AND are broadcast back,
 *   - cw_macros text reaches the stub with reserved chars un-escaped,
 *   - cw_macros_stop aborts, trx with source "tci" is refused (F6d-2c),
 *     plain trx keys the stub.
 *
 * The server dispatches commands to the GLib default main context, so the
 * test pumps it; the LWS client runs in its own thread.
 */
#include <glib.h>
#include <glib/gstdio.h>
#include <libwebsockets.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <signal.h>

#include "tci_server.h"

/* ---- stub radio state ------------------------------------------------------ */

typedef struct {
  long long freq;
  char      mode[16];
  int       flo, fhi;
  double    drive, tdrive, vol;
  int       trx, tune, mute, wpm;
  char      cw_text[256];
  int       cw_stopped;
  char      rtty_text[256];
  int       rtty_stopped;
  int       tx_src;         /* TCI is the TX audio source                  */
  int       txa_samples;    /* TX audio samples received                   */
  char      spot_call[20];  /* last spot received (F6d-2e)                 */
  long long spot_hz;
  unsigned  spot_argb;
  int       spot_deleted, spot_cleared;
  long long freq_b; int split;   /* VFO B + split (SDR-12) — LAST: positional init */
  long long centre;              /* DDC centre (CTUN, SDR-18) */
  int       ctun;                /* 0 = Model A; 1 = dial and centre move apart (issue #51) */
} Stub;
/* The suite runs once per transport (issue #46) — S is reset from S_INIT
 * before each pass, or the second pass would inherit the first one's state. */
static const Stub S_INIT = { 14100000, "usb", 150, 2850, 25, 10, -12, 0, 0, 0, 20, "", 0, "", 0,
                             0, 0, "", 0, 0, 0, 0, 0, 0, 14100000, 0 };
static Stub S;

static long long s_get_freq(void) { return S.freq; }
static void s_set_freq(long long f) {
  S.freq = f;
  if (!S.ctun) { S.centre = f; }            /* Model A: the centre follows */
}
static const char *s_get_mode(void) { return S.mode; }
static int s_set_mode(const char *m) { g_strlcpy(S.mode, m, sizeof(S.mode)); return 0; }
static void s_get_filter(int *lo, int *hi) { *lo = S.flo; *hi = S.fhi; }
static void s_set_filter(int lo, int hi) { S.flo = lo; S.fhi = hi; }
static double s_get_drive(void) { return S.drive; }
static void s_set_drive(double v) { S.drive = v; }
static double s_get_tdrive(void) { return S.tdrive; }
static void s_set_tdrive(double v) { S.tdrive = v; }
static int s_get_trx(void) { return S.trx; }
static int s_set_trx(int on) { S.trx = on; return 0; }
static int s_get_tune(void) { return S.tune; }
static int s_set_tune(int on) { S.tune = on; return 0; }
static double s_get_vol(void) { return S.vol; }
static void s_set_vol(double v) { S.vol = v; }
static int s_get_mute(void) { return S.mute; }
static void s_set_mute(int on) { S.mute = on; }
static int s_get_wpm(void) { return S.wpm; }
static void s_set_wpm(int w) { S.wpm = w; }
static void s_cw_send(const char *t) { g_strlcat(S.cw_text, t, sizeof(S.cw_text)); }
static void s_cw_stop(void) { S.cw_stopped = 1; }
static void s_rtty_send(const char *t) { g_strlcat(S.rtty_text, t, sizeof(S.rtty_text)); }
static void s_rtty_stop(void) { S.rtty_stopped = 1; }
static int s_get_txen(void) { return 1; }
static int s_get_rate(void) { return 192000; }
static double s_get_smeter(void) { return -73.5; }
static void s_get_txm(double *mic, double *rms, double *pep, double *swr) {
  *mic = -20.0; *rms = 47.4; *pep = 67.5; *swr = 1.7;
}
static int s_set_tx_src(int on) { S.tx_src = on; return 0; }
static void s_txa_push(const float *m, int n) { (void)m; S.txa_samples += n; }
static void s_spot_add(const char *call, const char *mode, long long hz,
                       unsigned argb, const char *text) {
  (void)mode; (void)text;
  g_strlcpy(S.spot_call, call, sizeof(S.spot_call));
  S.spot_hz = hz;
  S.spot_argb = argb;
}
static void s_spot_del(const char *call) { (void)call; S.spot_deleted = 1; }
static void s_spot_clear(void) { S.spot_cleared = 1; }
static long long s_get_freq_b(void) { return S.freq_b; }
static void s_set_freq_b(long long f) { S.freq_b = f; }
static int s_get_split(void) { return S.split; }
static void s_set_split(int on) { S.split = on; }
/* Model-A stub by default: the centre follows the dial (as the GUI keeps it
 * without CTUN) and dds moves both. With S.ctun set (the issue-#51 section)
 * the two move apart the way the GUI moves them under CTUN: vfo moves the
 * dial alone, dds moves the centre and the dial rides along on its IF offset
 * (gui.c tci_set_centre). The span-edge arithmetic stays in the GUI. */
static long long s_get_centre(void) { return S.centre; }
static void s_set_centre(long long f) {
  if (S.ctun) { S.freq += f - S.centre; S.centre = f; }
  else        { S.centre = f; S.freq = f; }
}

static const TciOps STUB_OPS = {
  s_get_freq, s_set_freq, s_get_mode, s_set_mode, s_get_filter, s_set_filter,
  s_get_drive, s_set_drive, s_get_tdrive, s_set_tdrive, s_get_trx, s_set_trx,
  s_get_tune, s_set_tune, s_get_vol, s_set_vol, s_get_mute, s_set_mute,
  s_get_wpm, s_set_wpm, s_cw_send, s_cw_stop, s_get_txen, s_get_rate,
  s_get_smeter, s_get_txm, s_set_tx_src, s_txa_push,
  NULL,                                    /* iq_rate_changed: no persistence */
  s_spot_add, s_spot_del, s_spot_clear,
  s_rtty_send, s_rtty_stop,                /* RTTY extension                  */
  s_get_freq_b, s_set_freq_b, s_get_split, s_set_split,   /* VFO B + split (SDR-12) */
  s_get_centre, s_set_centre,                             /* CTUN centre (SDR-18)   */
};

/* ---- LWS test client -------------------------------------------------------- */

static GMutex      c_lock;
static GString    *c_rx;          /* text the client received                 */
static GByteArray *c_bin;         /* binary frames (audio Stream blocks)      */
static struct lws *c_wsi;
static struct lws_context *c_ctx;
static volatile int c_up, c_run = 1, c_send_pending, c_bin_pending;
static char        c_out[512];
static uint8_t     c_bin_out[4096];
static size_t      c_bin_len;

static int client_cb(struct lws *wsi, enum lws_callback_reasons reason,
                     void *user, void *in, size_t len) {
  (void)user;
  switch (reason) {
  case LWS_CALLBACK_CLIENT_ESTABLISHED:
    c_wsi = wsi;
    c_up = 1;
    return 0;
  case LWS_CALLBACK_CLIENT_RECEIVE:
    g_mutex_lock(&c_lock);
    if (lws_frame_is_binary(wsi)) {
      g_byte_array_append(c_bin, (const guint8 *)in, (guint)len);
    } else {
      g_string_append_len(c_rx, (const char *)in, (gssize)len);
    }
    g_mutex_unlock(&c_lock);
    return 0;
  case LWS_CALLBACK_CLIENT_WRITEABLE:
    if (c_send_pending) {
      unsigned char buf[LWS_PRE + sizeof(c_out)];
      size_t n = strlen(c_out);
      memcpy(buf + LWS_PRE, c_out, n);
      lws_write(wsi, buf + LWS_PRE, n, LWS_WRITE_TEXT);
      c_send_pending = 0;
    }
    if (c_bin_pending) {
      unsigned char buf[LWS_PRE + sizeof(c_bin_out)];
      memcpy(buf + LWS_PRE, c_bin_out, c_bin_len);
      lws_write(wsi, buf + LWS_PRE, c_bin_len, LWS_WRITE_BINARY);
      c_bin_pending = 0;
    }
    return 0;
  case LWS_CALLBACK_CLIENT_CONNECTION_ERROR:
    fprintf(stderr, "client: connection error: %s\n", in ? (char *)in : "?");
    c_run = 0;
    return -1;
  case LWS_CALLBACK_CLOSED_CLIENT_HTTP:
  case LWS_CALLBACK_CLIENT_CLOSED:
    c_up = 0;
    return 0;
  default:
    return 0;
  }
}

static const struct lws_protocols c_protocols[] = {
  { "tci", client_cb, 0, 8192, 0, NULL, 0 },
  { NULL, NULL, 0, 0, 0, NULL, 0 }
};

static gpointer client_thread(gpointer data) {
  struct lws_context *ctx = (struct lws_context *)data;
  while (c_run) {
    if ((c_send_pending || c_bin_pending) && c_wsi) { lws_callback_on_writable(c_wsi); }
    lws_service(ctx, 0);
    g_usleep(1000);
  }
  return NULL;
}

static void client_send(const char *msg) {
  g_strlcpy(c_out, msg, sizeof(c_out));
  c_send_pending = 1;
  /* lws_service blocks on socket events — wake the client loop so the
   * pending write goes out even when the connection is otherwise quiet. */
  if (c_ctx) { lws_cancel_service(c_ctx); }
}

static void client_send_bin(const void *data, size_t len) {
  if (len > sizeof(c_bin_out)) { return; }
  memcpy(c_bin_out, data, len);
  c_bin_len = len;
  c_bin_pending = 1;
  if (c_ctx) { lws_cancel_service(c_ctx); }
}

/* ---- helpers ---------------------------------------------------------------- */

static int rx_contains(const char *needle) {
  g_mutex_lock(&c_lock);
  int hit = strstr(c_rx->str, needle) != NULL;
  g_mutex_unlock(&c_lock);
  return hit;
}

/* How many times the server has said `needle` so far (echoes repeat). */
static int rx_count(const char *needle) {
  int n = 0;
  g_mutex_lock(&c_lock);
  for (const char *q = c_rx->str; (q = strstr(q, needle)) != NULL; q += strlen(needle)) { n++; }
  g_mutex_unlock(&c_lock);
  return n;
}

/* Pump until the server has said `needle` more than `base` times (≤ ms). */
static int wait_echo(const char *needle, int base, int ms) {
  for (int t = 0; t < ms; t += 10) {
    while (g_main_context_iteration(NULL, FALSE)) {}
    if (rx_count(needle) > base) { return 1; }
    g_usleep(10 * 1000);
  }
  return rx_count(needle) > base;
}

/* The number after the LAST `prefix` the server has sent (-1 = never). */
static long long rx_last_ll(const char *prefix) {
  long long v = -1;
  g_mutex_lock(&c_lock);
  for (const char *q = c_rx->str; (q = strstr(q, prefix)) != NULL; ) {
    q += strlen(prefix);
    v = g_ascii_strtoll(q, NULL, 10);
  }
  g_mutex_unlock(&c_lock);
  return v;
}

/* TCI 2.1 `count` (issue #43): walk the fixed-size Stream blocks captured in
 * c_bin — *first = word 8 of block 0, *n = block count; returns 1 when word 8
 * counts up by one per block and words zlo..zhi are zero in every block. */
static int bin_counts(size_t blk, guint32 *first, int *n, int zlo, int zhi) {
  int ok = 1;
  *first = 0;
  g_mutex_lock(&c_lock);
  *n = (int)(c_bin->len / blk);
  for (int b = 0; b < *n; b++) {
    guint32 hh[16]; memcpy(hh, c_bin->data + (size_t)b * blk, sizeof hh);
    if (b == 0) { *first = hh[8]; }
    if (hh[8] != *first + (guint32)b) { ok = 0; }
    for (int w = zlo; w <= zhi; w++) { if (hh[w] != 0) { ok = 0; } }
  }
  g_mutex_unlock(&c_lock);
  return ok;
}

/* Layout-2 stamps around a centre move f_old → f_new in the Stream blocks
 * captured in c_bin. *first_new = the first block that carries the move (the
 * boundary inside it, or already starting on f_new), -1 = none. Returns how
 * many blocks break the pattern {f_old,0,0}… [f_old,offset,f_new] {f_new,0,0}…
 * and prints the blocks when the move is missing, late or broken. */
static int stamp_move_scan(const char *tag, size_t blk, guint32 f_old, guint32 f_new,
                           int *nb, int *first_new) {
  int bad = 0;
  *first_new = -1;
  g_mutex_lock(&c_lock);
  *nb = (int)(c_bin->len / blk);
  for (int b = 0; b < *nb; b++) {
    guint32 hh[16]; memcpy(hh, c_bin->data + (size_t)b * blk, sizeof hh);
    if (*first_new < 0 && (hh[9] == f_new || hh[10] != 0)) {
      *first_new = b;
      if (hh[10] != 0 && (hh[9] != f_old || hh[10] >= 2048 || hh[11] != f_new)) { bad++; }
    } else if (*first_new < 0) {
      if (hh[9] != f_old || hh[10] != 0 || hh[11] != 0) { bad++; }
    } else {
      if (hh[9] != f_new || hh[10] != 0 || hh[11] != 0) { bad++; }
    }
  }
  printf("  note  %s: %d blocks, first on the new centre = #%d, %d off-pattern\n", tag, *nb, *first_new, bad);
  if (bad || *first_new < 0 || *first_new > 1) {
    for (int b = 0; b < *nb; b++) {
      guint32 hh[16]; memcpy(hh, c_bin->data + (size_t)b * blk, sizeof hh);
      printf("  note    block %d: count %u, stamps %u / %u / %u\n", b, hh[8], hh[9], hh[10], hh[11]);
    }
  }
  g_mutex_unlock(&c_lock);
  return bad;
}

/* Pump the GLib main context (server command dispatch) until cond() or timeout. */
static int wait_for(int (*cond)(void), int ms) {
  for (int i = 0; i < ms; i++) {
    while (g_main_context_iteration(NULL, FALSE)) {}
    if (cond()) { return 1; }
    g_usleep(1000);
  }
  return 0;
}

static int fails, checks;
static void check(const char *what, int ok) {
  checks++;
  if (!ok) { fails++; }
  printf("  %-4s %s\n", ok ? "ok" : "FAIL", what);
}

static int cond_ready(void)   { return rx_contains("ready;"); }
static int cond_freq(void)    { return S.freq == 7020000; }
static int cond_freq_b(void)  { return S.freq_b == 7025000 && S.freq == 7020000; }
static int cond_split_on(void)  { return S.split == 1; }
static int cond_split_off(void) { return S.split == 0; }
static int cond_bc_b(void)    { return rx_contains("vfo:0,1,7025000;"); }
static int cond_bc_split(void) { return rx_contains("split_enable:0,true;"); }
static int cond_bc_b_alias(void) { return rx_contains("vfo:0,1,7030000;") && S.freq_b == 7030000; }
static int cond_if_set(void)   { return S.freq == 7021000 && rx_contains("vfo:0,0,7021000;"); }
static int cond_dds_set(void)  { return S.centre == 7040000 && S.freq == 7040000 && rx_contains("dds:0,7040000;"); }
static int cond_mode(void)    { return strcmp(S.mode, "cw") == 0; }
static int cond_mode_sam(void) { return strcmp(S.mode, "sam") == 0 && rx_contains("modulation:0,sam;"); }
static int cond_drive(void)   { return (int)(S.drive + 0.5) == 42; }
static int cond_wpm(void)     { return S.wpm == 31; }
static int cond_cwtext(void)  { return strstr(S.cw_text, "TEST: DE OK1BR") != NULL; }
static int cond_stopped(void) { return S.cw_stopped; }
static int cond_rttytext(void)    { return strstr(S.rtty_text, "UR 599, 001") != NULL; }
static int cond_rtty_stopped(void) { return S.rtty_stopped; }
static int cond_trx_on(void)  { return S.trx == 1; }
static int cond_trx_off(void) { return S.trx == 0; }
static int cond_tci_keyed(void)   { return S.trx == 1 && S.tx_src == 1; }
static int cond_tci_unkeyed(void) { return S.trx == 0 && S.tx_src == 0; }
static int cond_txa(void)         { return S.txa_samples >= 512; }
static int cond_chrono(void) {
  g_mutex_lock(&c_lock);
  int hit = 0;
  if (c_bin->len >= 64) {
    const guint32 *h = (const guint32 *)c_bin->data;
    hit = (h[6] == 3 && h[5] == 512);            /* TX_CHRONO for 512 samples */
  }
  g_mutex_unlock(&c_lock);
  return hit;
}
static int cond_chrono2(void) {           /* two TX_CHRONO frames captured */
  g_mutex_lock(&c_lock);
  int hit = c_bin->len >= 128;
  g_mutex_unlock(&c_lock);
  return hit;
}
static int cond_bc(void)      { return rx_contains("vfo:0,0,7020000;") && rx_contains("modulation:0,cw;"); }

/* Stamp-section pusher: 1920 frames of silence per 10 ms of REAL time, as
 * the P2 listener would (it never pauses), so the server's capture clock
 * holds through the whole section. */
static volatile gint pusher_run;
static gpointer pusher_thread(gpointer data) {
  (void)data;
  static double zz[2 * 1920];
  gint64 next = g_get_monotonic_time();
  while (g_atomic_int_get(&pusher_run)) {
    tci_server_iq_push(zz, 1920, 192000);
    next += 10 * 1000;
    const gint64 wait = next - g_get_monotonic_time();
    if (wait > 0) { g_usleep((gulong)wait); }
  }
  return NULL;
}

/* Bring the harness client up on one transport. addr = "127.0.0.1" (TCP) or
 * "+/path/to/tci.sock" — lws dials a Unix socket when the ADDRESS starts
 * with '+' (lib/core-net/client/connect2.c; the URL path stays "/"). */
static GThread *c_thread;
static void client_start(const char *addr, int port) {
  g_mutex_lock(&c_lock);
  g_string_truncate(c_rx, 0);
  g_byte_array_set_size(c_bin, 0);
  g_mutex_unlock(&c_lock);
  c_up = 0; c_run = 1; c_wsi = NULL; c_send_pending = 0; c_bin_pending = 0;

  struct lws_context_creation_info info;
  memset(&info, 0, sizeof(info));
  lws_set_log_level(LLL_ERR, NULL);
  info.port = CONTEXT_PORT_NO_LISTEN;
  info.protocols = c_protocols;
  info.gid = -1;
  info.uid = -1;
  c_ctx = lws_create_context(&info);

  struct lws_client_connect_info ci;
  memset(&ci, 0, sizeof(ci));
  ci.context = c_ctx;
  ci.address = addr;
  ci.port = port;
  ci.path = "/";
  ci.host = "localhost";
  ci.origin = "localhost";
  ci.protocol = "tci";
  lws_client_connect_via_info(&ci);
  c_thread = g_thread_new("tci-test-client", client_thread, c_ctx);
}
static void client_stop(void) {
  c_run = 0;
  g_thread_join(c_thread);
  c_thread = NULL;
  lws_context_destroy(c_ctx);
  c_ctx = NULL;
}

/* A second, minimal text-only client (issue #46): sits on the OTHER
 * transport while the harness client runs, to prove both listeners share
 * one state tick — a set from one must be broadcast to the other. */
static GMutex   c2_lock;
static GString *c2_rx;
static struct lws_context *c2_ctx;
static GThread *c2_thread;
static volatile int c2_run;
static int c2_cb(struct lws *wsi, enum lws_callback_reasons reason,
                 void *user, void *in, size_t len) {
  (void)user;
  if (reason == LWS_CALLBACK_CLIENT_RECEIVE && !lws_frame_is_binary(wsi)) {
    g_mutex_lock(&c2_lock);
    g_string_append_len(c2_rx, (const char *)in, (gssize)len);
    g_mutex_unlock(&c2_lock);
  } else if (reason == LWS_CALLBACK_CLIENT_CONNECTION_ERROR) {
    fprintf(stderr, "client2: connection error: %s\n", in ? (char *)in : "?");
    return -1;
  }
  return 0;
}
static const struct lws_protocols c2_protocols[] = {
  { "tci", c2_cb, 0, 8192, 0, NULL, 0 },
  { NULL, NULL, 0, 0, 0, NULL, 0 }
};
static gpointer c2_service(gpointer data) {
  while (c2_run) { lws_service((struct lws_context *)data, 0); g_usleep(1000); }
  return NULL;
}
static void client2_start(const char *addr, int port) {
  g_mutex_lock(&c2_lock); g_string_truncate(c2_rx, 0); g_mutex_unlock(&c2_lock);
  struct lws_context_creation_info info;
  memset(&info, 0, sizeof(info));
  info.port = CONTEXT_PORT_NO_LISTEN;
  info.protocols = c2_protocols;
  info.gid = -1; info.uid = -1;
  c2_ctx = lws_create_context(&info);
  struct lws_client_connect_info ci;
  memset(&ci, 0, sizeof(ci));
  ci.context = c2_ctx; ci.address = addr; ci.port = port; ci.path = "/";
  ci.host = "localhost"; ci.origin = "localhost"; ci.protocol = "tci";
  lws_client_connect_via_info(&ci);
  c2_run = 1;
  c2_thread = g_thread_new("tci-test-client2", c2_service, c2_ctx);
}
static void client2_stop(void) {
  c2_run = 0;
  g_thread_join(c2_thread);
  lws_context_destroy(c2_ctx);
  c2_ctx = NULL;
}
static int c2_contains(const char *needle) {
  g_mutex_lock(&c2_lock);
  int hit = strstr(c2_rx->str, needle) != NULL;
  g_mutex_unlock(&c2_lock);
  return hit;
}
static int cond_c2_ready(void) { return c2_contains("ready;"); }
static int cond_c2_vfo(void)   { return c2_contains("vfo:0,0,7033000;"); }
static int cond_c1_vfo(void)   { return rx_contains("vfo:0,0,7033000;"); }
static int cond_freq_both(void) { return S.freq == 7033000; }

/* Does anything accept TCP on ip:port? A raw connect() tells "listening"
 * from "refused" at the kernel, no WebSocket handshake needed. */
static int tcp_accepts(const char *ip, int port) {
  int fd = socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
  if (fd < 0) { return 0; }
  struct sockaddr_in sa;
  memset(&sa, 0, sizeof(sa));
  sa.sin_family = AF_INET;
  sa.sin_port = htons((uint16_t)port);
  inet_pton(AF_INET, ip, &sa.sin_addr);
  int ok = connect(fd, (struct sockaddr *)&sa, sizeof(sa)) == 0;
  close(fd);
  return ok;
}
/* Same for a Unix socket path. */
static int unix_accepts(const char *path) {
  int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
  if (fd < 0) { return 0; }
  struct sockaddr_un sa;
  memset(&sa, 0, sizeof(sa));
  sa.sun_family = AF_UNIX;
  g_strlcpy(sa.sun_path, path, sizeof(sa.sun_path));
  int ok = connect(fd, (struct sockaddr *)&sa, sizeof(sa)) == 0;
  close(fd);
  return ok;
}
/* First non-loopback IPv4 of this machine ("" if none — e.g. a container
 * without a network): the scope checks need an address that is NOT
 * 127.0.0.1 to show "localhost only" really refuses it. */
static int first_nonloopback_ipv4(char *buf, int len) {
  struct ifaddrs *ifa = NULL;
  int found = 0;
  if (getifaddrs(&ifa) != 0) { return 0; }
  for (struct ifaddrs *p = ifa; p && !found; p = p->ifa_next) {
    if (!p->ifa_addr || p->ifa_addr->sa_family != AF_INET) { continue; }
    if (p->ifa_flags & IFF_LOOPBACK) { continue; }
    if (!(p->ifa_flags & IFF_UP)) { continue; }
    inet_ntop(AF_INET, &((struct sockaddr_in *)p->ifa_addr)->sin_addr, buf, (socklen_t)len);
    found = 1;
  }
  freeifaddrs(ifa);
  return found;
}

/* One full pass of the suite over one transport (issue #46: the same checks
 * must hold on TCP and on the Unix socket). Returns 0 when the server came
 * up; the checks themselves count into checks/fails. */
static int run_suite(const char *label, const TciListen *l, const char *addr, int port) {
  printf("\n--- %s ---\n", label);
  S = S_INIT;
  /* The GUI frees its expanded socket path the moment tci_server_start
   * returns — hand the server a TRANSIENT copy the same way, so a server that
   * kept the caller's pointer (lws stores info->iface and unlinks it at
   * destroy) would fail "socket file is removed on stop" here. */
  TciListen lc = *l;
  char *transient = l->unix_path ? g_strdup(l->unix_path) : NULL;
  lc.unix_path = transient;
  int started = tci_server_start(&lc, &STUB_OPS);
  if (transient) { memset(transient, 'x', strlen(transient)); g_free(transient); }
  if (started != 0) {
    printf("  FAIL server would not start (%s)\n", label);
    checks++; fails++;
    return 1;
  }
  /* The device IQ rate deliberately survives a server restart (SDC sets it
   * once); the previous pass left it at 96 k — seed 48 k like the GUI does
   * from its persisted value, so the handshake check holds on every pass. */
  tci_server_set_iq_rate(48000);
  /* transport facts, checked while the server is up */
  if (l->unix_on) {
    struct stat st;
    int ok = stat(l->unix_path, &st) == 0;
    check("socket file exists and is a socket", ok && S_ISSOCK(st.st_mode));
    check("socket file mode is 0600", ok && (st.st_mode & 07777) == 0600);
    char *dir = g_path_get_dirname(l->unix_path);
    struct stat sd;
    check("socket directory is 0700", stat(dir, &sd) == 0 && (sd.st_mode & 07777) == 0700);
    g_free(dir);
  }
  if (!l->tcp_on) {
    check("TCP off: nothing accepts on 127.0.0.1:40123", !tcp_accepts("127.0.0.1", 40123));
  }
  if (!l->unix_on && l->unix_path) {
    check("socket off: no socket file at the path", !g_file_test(l->unix_path, G_FILE_TEST_EXISTS));
  }

  client_start(addr, port);
  GThread *ct = c_thread;
  struct lws_context *cctx = c_ctx;

  check("client connects + full handshake ends with ready;", wait_for(cond_ready, 3000));
  check("handshake announces protocol:ExpertSDR3", rx_contains("protocol:ExpertSDR3,1.9;"));
  check("handshake carries device + vfo + modulation state",
        rx_contains("device:") && rx_contains("vfo:0,0,14100000;") && rx_contains("modulation:0,usb;"));
  check("handshake announces the device IQ rate", rx_contains("iq_samplerate:48000;"));

  client_send("vfo:0,0,7020000;modulation:0,CW;drive:0,42;cw_macros_speed:31;");
  check("vfo set lands in the radio (7.020 MHz)", wait_for(cond_freq, 2000));
  check("modulation set lands (cw, case-insensitive)", wait_for(cond_mode, 1000));
  check("drive set lands (42)", wait_for(cond_drive, 1000));
  check("cw speed set lands (31 WPM)", wait_for(cond_wpm, 1000));
  check("server broadcasts the new state back", wait_for(cond_bc, 2000));
  client_send("modulation:0,SAM;");                   /* issue #30: SAM round-trips like any mode */
  check("modulation set lands (sam) + is echoed", wait_for(cond_mode_sam, 1000));
  client_send("modulation:0,CW;");
  check("back to cw", wait_for(cond_mode, 1000));

  client_send("cw_macros:0,TEST^ DE OK1BR;");
  check("cw_macros queues text with ^ unescaped to :", wait_for(cond_cwtext, 2000));

  client_send("cw_macros_stop;");
  check("cw_macros_stop aborts", wait_for(cond_stopped, 2000));

  /* VFO B + split (SDR-12): the JTDX / tciadapter pair. */
  client_send("vfo:0,1,7025000;");
  check("vfo:0,1 sets VFO B and leaves A alone", wait_for(cond_freq_b, 2000));
  check("server broadcasts vfo:0,1 back", wait_for(cond_bc_b, 2000));
  client_send("vfo:1,0,7030000;");
  check("piHPSDR spelling vfo:1,0 also addresses B", wait_for(cond_bc_b_alias, 2000));
  client_send("split_enable:0,true;");
  check("split_enable:0,true lands in the radio", wait_for(cond_split_on, 2000));
  check("server broadcasts split_enable true", wait_for(cond_bc_split, 2000));
  client_send("split_enable:0,false;");
  check("split_enable:0,false lands", wait_for(cond_split_off, 2000));

  /* CTUN (SDR-18): if = dial − centre; dds moves the centre. */
  client_send("if:0,0,1000;");
  check("if:0,0,1000 puts the dial at centre + 1 kHz (7.021) and echoes vfo", wait_for(cond_if_set, 2000));
  client_send("dds:0,7040000;");
  check("dds:0 goes through set_centre (centre + dial, Model-A stub) and echoes dds", wait_for(cond_dds_set, 2000));

  check("handshake advertises sam after am, rtty appended LAST",
        rx_contains("modulations_list:am,sam,lsb,usb,cw,cwl,cwu,digu,digl,rtty;"));
  client_send("rtty_macros:0,UR 599~ 001;");
  check("rtty_macros queues text with ~ unescaped to ,", wait_for(cond_rttytext, 2000));
  client_send("rtty_macros_stop;");
  check("rtty_macros_stop aborts", wait_for(cond_rtty_stopped, 2000));

  client_send("trx:0,true;");
  check("plain trx keys through the ops path", wait_for(cond_trx_on, 2000));
  client_send("trx:0,false;");
  check("trx unkey lands", wait_for(cond_trx_off, 2000));

  /* ---- RX audio stream (F6d-2b): subscribe at 12 kHz mono int-block 512,
   * feed the 48 k tap like the demod would, expect Stream blocks back. */
  client_send("audio_samplerate:12000;audio_stream_channels:1;audio_start:0;");
  g_usleep(300 * 1000);
  while (g_main_context_iteration(NULL, FALSE)) {}
  float ramp[480];
  for (int i = 0; i < 480; i++) { ramp[i] = (float)(i % 96) / 96.0f - 0.5f; }
  int got_audio = 0;
  for (int ms = 0; ms < 3000 && !got_audio; ms += 10) {
    tci_server_audio_push(ramp, 480);        /* 10 ms of 48 k mono           */
    while (g_main_context_iteration(NULL, FALSE)) {}
    g_mutex_lock(&c_lock);
    got_audio = c_bin->len >= 64 + 512 * 4;  /* header + one 512-scalar block */
    g_mutex_unlock(&c_lock);
    g_usleep(10 * 1000);
  }
  check("audio_start delivers a binary Stream block", got_audio);
  /* ⛔ ACK echo (2026-07-12): without the confirmation Decodium retries
   * audio_start forever — and every retry used to reset the accumulator,
   * chopping 20-40 ms out of the running stream (broken FT4/FT8 decodes). */
  check("audio_start is echoed back (ACK)", rx_contains("audio_start:0;"));
  if (got_audio) {
    g_mutex_lock(&c_lock);
    const guint32 *h = (const guint32 *)c_bin->data;
    g_mutex_unlock(&c_lock);
    check("stream header: rate 12000",       h[1] == 12000);
    check("stream header: format float32",   h[2] == 3);
    check("stream header: length 512",       h[5] == 512);
    check("stream header: type RX_AUDIO(1)", h[6] == 1);
    check("stream header: 1 channel",        h[7] == 1);
  } else {
    checks += 5; fails += 5;
    printf("  FAIL stream header checks skipped (no audio arrived)\n");
  }
  /* ---- TCI 2.1 packet counter (issue #43): word 8 of the RX-audio blocks
   * counts from 0 at audio_start (words 9–15 stay zero) and restarts with
   * every `trx:` notification — the spec resets it "when switching between
   * TX and RX" and the server ties that to the notification a client can
   * see. The pushes are ours: nothing is emitted between a key and the
   * clear that follows it, so the first block after the clear is the first
   * block after the switch. */
  {
    const size_t ablk = 64 + 512 * 4;
    #define AU_PUSH_BLOCKS(n) do { \
      int ok_ = 0; \
      for (int ms_ = 0; ms_ < 3000 && !ok_; ms_ += 10) { \
        tci_server_audio_push(ramp, 480); \
        while (g_main_context_iteration(NULL, FALSE)) {} \
        g_mutex_lock(&c_lock); ok_ = c_bin->len >= (n) * ablk; g_mutex_unlock(&c_lock); \
        g_usleep(10 * 1000); \
      } } while (0)
    #define AU_CLEAR() do { g_mutex_lock(&c_lock); g_byte_array_set_size(c_bin, 0); g_mutex_unlock(&c_lock); } while (0)
    guint32 first; int n;
    AU_PUSH_BLOCKS(3);
    int ok = bin_counts(ablk, &first, &n, 9, 15);
    check("count: RX-audio word 8 counts from 0 at audio_start, +1 per block, words 9–15 zero",
          n >= 3 && ok && first == 0);
    client_send("trx:0,true;");
    check("count: key (trx:0,true) while the audio streams", wait_for(cond_trx_on, 2000));
    AU_CLEAR(); AU_PUSH_BLOCKS(2);
    ok = bin_counts(ablk, &first, &n, 9, 15);
    check("count: the RX-audio count restarts at 0 with the trx:true notification", n >= 2 && ok && first == 0);
    client_send("trx:0,false;");
    check("count: unkey lands", wait_for(cond_trx_off, 2000));
    AU_CLEAR(); AU_PUSH_BLOCKS(2);
    ok = bin_counts(ablk, &first, &n, 9, 15);
    check("count: … and again with trx:false", n >= 2 && ok && first == 0);
    #undef AU_CLEAR
    #undef AU_PUSH_BLOCKS
  }
  client_send("audio_stop:0;");
  int got_stop_ack = 0;
  for (int ms = 0; ms < 1000 && !got_stop_ack; ms += 10) {
    while (g_main_context_iteration(NULL, FALSE)) {}
    got_stop_ack = rx_contains("audio_stop:0;");
    g_usleep(10 * 1000);
  }
  check("audio_stop is echoed back (ACK)", got_stop_ack);

  /* Sensors (2b): subscribe at the fastest cadence, expect both streams. */
  client_send("rx_sensors_enable:true,100;tx_sensors_enable:true,100;");
  int got_sens = 0;
  for (int ms = 0; ms < 2000 && !got_sens; ms += 10) {
    while (g_main_context_iteration(NULL, FALSE)) {}
    got_sens = rx_contains("rx_channel_sensors:0,0,-73.5;") &&
               rx_contains("tx_sensors:0,-20.0,47.4,67.5,1.70;");
    g_usleep(10 * 1000);
  }
  check("rx_channel_sensors + tx_sensors flow at the asked cadence", got_sens);

  /* Sensors OFF before the IQ test: their 100 ms text traffic wakes the
   * blocking lws_service loop and would mask a missing IQ wakeup kick —
   * exactly the bug SDC found live (IQ only flushed on dds broadcasts). */
  client_send("rx_sensors_enable:false;tx_sensors_enable:false;");
  g_usleep(300 * 1000);
  while (g_main_context_iteration(NULL, FALSE)) {}

  /* ---- IQ stream (F6d-2d): subscribe at 48 k (stub engine rate 192 k → ÷4
   * WDSP decimation), feed a +12 kHz complex tone. ExpertSDR's IQ
   * orientation is the CONJUGATE of the DDC feed (live-verified with
   * SDC/CW Skimmer), so the tone must appear at −12 kHz on the wire and
   * nothing at +12 kHz. 12 kHz sits on an exact DFT bin of the 2048-frame
   * block (512 cycles). */
  g_mutex_lock(&c_lock);
  g_byte_array_set_size(c_bin, 0);
  g_mutex_unlock(&c_lock);
  client_send("iq_samplerate:48000;iq_start:0;");
  int got_iq_echo = 0;
  for (int ms = 0; ms < 2000 && !got_iq_echo; ms += 10) {
    while (g_main_context_iteration(NULL, FALSE)) {}
    got_iq_echo = rx_contains("iq_samplerate:48000;") && rx_contains("iq_start:0;");
    g_usleep(10 * 1000);
  }
  check("iq_samplerate + iq_start echo back", got_iq_echo);
  {
    static double tone[2 * 1920];
    double ph = 0.0;
    const double dph = 2.0 * G_PI * 12000.0 / 192000.0;
    const size_t need = 64 + 2048 * 2 * sizeof(float);   /* header + 1 block */
    int got_iq = 0;
    for (int ms = 0; ms < 5000 && !got_iq; ms += 10) {
      for (int i = 0; i < 1920; i++) {                   /* 10 ms of 192 k IQ */
        tone[2 * i]     = 0.5 * cos(ph);
        tone[2 * i + 1] = 0.5 * sin(ph);
        ph += dph;
        if (ph > G_PI) { ph -= 2.0 * G_PI; }
      }
      tci_server_iq_push(tone, 1920, 192000);
      while (g_main_context_iteration(NULL, FALSE)) {}
      g_mutex_lock(&c_lock);
      got_iq = c_bin->len >= need;
      g_mutex_unlock(&c_lock);
      g_usleep(10 * 1000);
    }
    check("iq_start delivers a type-0 Stream block", got_iq);
    if (got_iq) {
      g_mutex_lock(&c_lock);
      guint8 *copy = g_memdup2(c_bin->data, need);
      g_mutex_unlock(&c_lock);
      const guint32 *h = (const guint32 *)copy;
      check("IQ header: rate 48000",       h[1] == 48000);
      check("IQ header: format float32",   h[2] == 3);
      check("IQ header: length 4096",      h[5] == 4096);
      check("IQ header: type IQ(0)",       h[6] == 0);
      check("IQ header: 2 channels",       h[7] == 2);
      /* Correlate the payload against e^{∓j2π·12k·t}: the −12 kHz bin must
       * carry ~the full 0.5 amplitude (conjugated wire orientation), the
       * +12 kHz image ~nothing. */
      const float *p = (const float *)(copy + 64);
      double pr = 0, pi = 0, nr = 0, ni = 0;
      for (int i = 0; i < 2048; i++) {
        double a = 2.0 * G_PI * 12000.0 * (double)i / 48000.0;
        double ci = p[2 * i], cq = p[2 * i + 1];
        pr += ci * cos(a) + cq * sin(a);
        pi += cq * cos(a) - ci * sin(a);
        nr += ci * cos(a) - cq * sin(a);
        ni += cq * cos(a) + ci * sin(a);
      }
      double pos = sqrt(pr * pr + pi * pi) / 2048.0;
      double neg = sqrt(nr * nr + ni * ni) / 2048.0;
      check("tone lands at −12 kHz, amp ~0.5 (ExpertSDR = conjugated DDC)",
            neg > 0.4 && neg < 0.6);
      check("+12 kHz image suppressed > 40 dB", pos < neg * 0.01);
      g_free(copy);
    } else {
      checks += 7; fails += 7;
      printf("  FAIL IQ header/content checks skipped (no IQ arrived)\n");
    }
  }
  client_send("iq_stop:0;");
  {
    int got_stop = 0;
    for (int ms = 0; ms < 2000 && !got_stop; ms += 10) {
      while (g_main_context_iteration(NULL, FALSE)) {}
      got_stop = rx_contains("iq_stop:0;");
      g_usleep(10 * 1000);
    }
    check("iq_stop echoes back", got_stop);
  }

  /* Sticky device rate: an accepted iq_samplerate becomes the default new
   * clients inherit — SDC sends it only at its own startup and expects it
   * to survive reconnects (the second live SDC bug). */
  client_send("iq_samplerate:96000;");
  {
    int sticky = 0;
    for (int ms = 0; ms < 2000 && !sticky; ms += 10) {
      while (g_main_context_iteration(NULL, FALSE)) {}
      sticky = rx_contains("iq_samplerate:96000;") && tci_server_get_iq_rate() == 96000;
      g_usleep(10 * 1000);
    }
    check("accepted iq_samplerate sticks as the device default", sticky);
  }

  /* ---- Stream word 8 + IQ centre stamps (TCI 2.1 `count`, issue #43; the
   * family extension for skimmer-for-linux M8). Word 8 of every IQ block is
   * the packet counter: 0 at iq_start, +1 per block, continuous across
   * layout changes. `iq_stamp:N` picks the layout of words 8–11 and the
   * server echoes the layout it SERVES — 0 = count only; 1 = the legacy
   * image (centre at 8, offset at 9, new centre at 10, NO counter: what a
   * skimmer-for-linux before its #38 reads); 2 = count at 8, stamps at
   * 9–11; N > 2 is served as 2. A retune INSIDE a block puts the frame
   * offset and the new centre in the stamps — placed by the server's
   * capture clock (built from the pushes) + SDRFL_DDC_LAT_MS, mapped through
   * the decimation. The stream must RUN continuously through all of it (the
   * listener never pauses live): a pusher thread feeds 1920 frames of
   * silence every 10 ms of real time. The layout flag flips under s_lock
   * BEFORE the echo is queued and the per-client FIFO carries text and
   * binary in order, so the first block captured after the echo already
   * carries the new layout — the checks are strict about that. */
  {
    const size_t blk = 64 + 2048 * 2 * sizeof(float);
    #define CLEAR_BIN() do { g_mutex_lock(&c_lock); g_byte_array_set_size(c_bin, 0); g_mutex_unlock(&c_lock); } while (0)
    /* wait (pumping the client) until c_bin holds ≥ n blocks, ≤ 5 s */
    #define WAIT_BLOCKS(n) do { \
      int ok_ = 0; \
      for (int ms_ = 0; ms_ < 5000 && !ok_; ms_ += 5) { \
        while (g_main_context_iteration(NULL, FALSE)) {} \
        g_mutex_lock(&c_lock); ok_ = c_bin->len >= (n) * blk; g_mutex_unlock(&c_lock); \
        g_usleep(5 * 1000); \
      } } while (0)
    const long long f0 = S.freq;
    guint32 first; int n, ok;
    /* the IQ section above ended with iq_stop — subscribe again, then stream */
    client_send("iq_start:0;");
    for (int ms = 0; ms < 2000 && !rx_contains("iq_stop:0;iq_start:0;"); ms += 10) {
      while (g_main_context_iteration(NULL, FALSE)) {}
      g_usleep(10 * 1000);
    }
    g_atomic_int_set(&pusher_run, 1);
    GThread *pt = g_thread_new("iq-pusher", pusher_thread, NULL);
    /* 1. a stock client: word 8 counts from 0, words 9–15 zero */
    CLEAR_BIN(); WAIT_BLOCKS(3);
    ok = bin_counts(blk, &first, &n, 9, 15);
    check("count: a stock client's IQ word 8 counts from 0 at iq_start, +1 per block, words 9–15 zero",
          n >= 3 && ok && first == 0);
    const guint32 cnt_before = first + (guint32)n;      /* the count keeps running from here */
    /* 2. layout 1 (legacy): centre at 8, 0 at 9–10, no counter, 11–15 zero —
     * byte-identical to the pre-2.1 stamps the live skimmer reads */
    int b1 = rx_count("iq_stamp:1;");
    client_send("iq_stamp:1;");
    check("stamps: iq_stamp:1 echoes back", wait_echo("iq_stamp:1;", b1, 2000));
    CLEAR_BIN(); WAIT_BLOCKS(6);
    int l1_n = 0, l1_bad = 0;
    g_mutex_lock(&c_lock);
    l1_n = (int)(c_bin->len / blk);
    for (int b = 0; b < l1_n; b++) {
      guint32 hh[16]; memcpy(hh, c_bin->data + (size_t)b * blk, sizeof hh);
      if (hh[8] != (guint32)f0 || hh[9] != 0 || hh[10] != 0) { l1_bad++; }
      for (int w = 11; w < 16; w++) { if (hh[w] != 0) { l1_bad++; } }
    }
    g_mutex_unlock(&c_lock);
    check("stamps: layout 1 = centre at 8, 0 at 9–10, no counter, 11–15 zero — from the first block after the echo",
          l1_n >= 6 && l1_bad == 0);
    /* 3. layout 2 (TCI 2.1): count at 8 — continuing, not restarted — and
     * the stamps at 9–11 */
    int b2 = rx_count("iq_stamp:2;");
    client_send("iq_stamp:2;");
    check("stamps: iq_stamp:2 echoes back", wait_echo("iq_stamp:2;", b2, 2000));
    CLEAR_BIN(); WAIT_BLOCKS(6);
    ok = bin_counts(blk, &first, &n, 12, 15);
    check("count: word 8 keeps counting across the layout changes (consecutive, > the count before, 12–15 zero)",
          n >= 6 && ok && first > cnt_before);
    int l2_bad = 0;
    g_mutex_lock(&c_lock);
    for (int b = 0; b < n; b++) {
      guint32 hh[16]; memcpy(hh, c_bin->data + (size_t)b * blk, sizeof hh);
      if (hh[9] != (guint32)f0 || hh[10] != 0 || hh[11] != 0) { l2_bad++; }
    }
    g_mutex_unlock(&c_lock);
    check("stamps: layout 2 = centre at 9, 0 at 10–11 — from the first block after the echo", n >= 6 && l2_bad == 0);
    /* 4. a retune over TCI mid-stream under layout 2: exactly one block
     * carries the boundary (offset at 10, new centre at 11) — or, if the
     * boundary fell on a block edge, the first block simply starts on the
     * new centre — and every block after it starts on the new centre. The
     * boundary must land within the first two blocks (≤ 85 ms): the capture
     * clock places it at the moment of the command + 1 ms. */
    CLEAR_BIN();
    const long long f1 = f0 + 5000;
    char cmd[64]; g_snprintf(cmd, sizeof cmd, "vfo:0,0,%lld;", f1);
    client_send(cmd);
    WAIT_BLOCKS(4);
    check("stamps: the TCI retune reached the stub (S.freq)", S.freq == f1);
    int nblk = 0, first_new = -1, boundary_blk = -1, bad_after = 0, off = -1; guint32 hz1 = 0;
    g_mutex_lock(&c_lock);
    nblk = (int)(c_bin->len / blk);
    for (int b = 0; b < nblk; b++) {
      guint32 hh[16]; memcpy(hh, c_bin->data + (size_t)b * blk, sizeof hh);
      if (first_new < 0 && (hh[9] == (guint32)f1 || hh[10] != 0)) {
        first_new = b;
        if (hh[10] != 0) { boundary_blk = b; off = (int)hh[10]; hz1 = hh[11]; }
      } else if (first_new >= 0 && b > first_new) {
        if (hh[9] != (guint32)f1 || hh[10] != 0) { bad_after++; }
      }
    }
    g_mutex_unlock(&c_lock);
    printf("  note  retune: %d blocks, first on the new centre = #%d, boundary block = #%d (offset %d, h[11] %u)\n",
           nblk, first_new, boundary_blk, off, hz1);
    check("stamps: a retune shows up within the first two blocks", first_new >= 0 && first_new <= 1);
    check("stamps: a mid-block boundary carries 0 < h[10] < 2048 and h[11] = the new centre",
          boundary_blk < 0 || (off > 0 && off < 2048 && hz1 == (guint32)f1));
    check("stamps: every block after the retune starts on the new centre", first_new >= 0 && bad_after == 0);
    ok = bin_counts(blk, &first, &n, 12, 15);
    check("count: word 8 counted straight through the retune", n >= 4 && ok);
    /* 5. an unknown higher layout is served — and echoed — as 2 */
    int b3 = rx_count("iq_stamp:2;");
    client_send("iq_stamp:3;");
    check("stamps: iq_stamp:3 is answered iq_stamp:2 (the layout actually served)",
          wait_echo("iq_stamp:2;", b3, 2000) && rx_count("iq_stamp:3;") == 0);
    /* 6. opt out again: the count stays at 8, 9–15 zero */
    int b0 = rx_count("iq_stamp:0;");
    client_send("iq_stamp:0;");
    check("stamps: iq_stamp:0 echoes back", wait_echo("iq_stamp:0;", b0, 2000));
    CLEAR_BIN(); WAIT_BLOCKS(6);
    ok = bin_counts(blk, &first, &n, 9, 15);
    check("stamps: iq_stamp:0 leaves the count at 8 and zeros 9–15 — from the first block after the echo",
          n >= 6 && ok && first > cnt_before);
    /* 7. iq_stop + iq_start: the count restarts at 0 */
    int bs = rx_count("iq_stop:0;");
    client_send("iq_stop:0;");
    check("count: iq_stop echoes back", wait_echo("iq_stop:0;", bs, 2000));
    CLEAR_BIN();
    int bt = rx_count("iq_start:0;");
    client_send("iq_start:0;");
    check("count: iq_start echoes back", wait_echo("iq_start:0;", bt, 2000));
    WAIT_BLOCKS(2);
    ok = bin_counts(blk, &first, &n, 9, 15);
    check("count: iq_start restarts word 8 at 0", n >= 2 && ok && first == 0);
    /* 8. Issue #51 — the stamps carry the DDC CENTRE, never the dial. All
     * of the above ran on the Model-A stub, where the two are one number, so
     * a stamp site reading the dial was invisible to this gate — and
     * iq_start did seed the stamp from get_freq() (since CTUN, a724786): a
     * stream started with the dial off-centre was stamped with the dial
     * until the centre next moved (a 26-minute recording 18 kHz off,
     * 2026-11-21). The stub goes CTUN here: vfo moves the dial alone, dds
     * moves the centre. */
    {
      const long long ctr = S.centre, dial = ctr - 18000;
      S.ctun = 1;
      int bi = rx_count("if:0,0,-18000;");
      g_snprintf(cmd, sizeof cmd, "vfo:0,0,%lld;", dial);
      client_send(cmd);
      check("ctun: a vfo set moves the dial alone — the server reports if:0,0,-18000",
            wait_echo("if:0,0,-18000;", bi, 2000) && S.freq == dial && S.centre == ctr);
      /* a) a stream STARTED with the dial off-centre, under both stamp
       * layouts (1 is what the live skimmer reads): the centre from block 0 */
      guint32 stamp0[3] = { 0, 0, 0 };
      for (int lay = 1; lay <= 2; lay++) {
        char want[24]; g_snprintf(want, sizeof want, "iq_stamp:%d;", lay);
        int bq = rx_count("iq_stop:0;");
        client_send("iq_stop:0;");
        int up = wait_echo("iq_stop:0;", bq, 2000);
        bq = rx_count(want);
        client_send(want);
        up = up && wait_echo(want, bq, 2000);
        CLEAR_BIN();
        bq = rx_count("iq_start:0;");
        client_send("iq_start:0;");
        up = up && wait_echo("iq_start:0;", bq, 2000);
        WAIT_BLOCKS(3);
        int nb = 0, bad = 0;
        g_mutex_lock(&c_lock);
        nb = (int)(c_bin->len / blk);
        for (int b = 0; b < nb; b++) {
          guint32 hh[16]; memcpy(hh, c_bin->data + (size_t)b * blk, sizeof hh);
          const int s = lay == 1 ? 8 : 9;          /* centre, offset, new centre */
          if (b == 0) { stamp0[lay] = hh[s]; }
          if (hh[s] != (guint32)ctr || hh[s + 1] != 0 || hh[s + 2] != 0) { bad++; }
          if (lay == 2 && hh[8] != (guint32)b) { bad++; }
        }
        g_mutex_unlock(&c_lock);
        printf("  note  ctun start, layout %d: first stamp %u (centre %lld, dial %lld), %d blocks\n",
               lay, stamp0[lay], ctr, dial, nb);
        check(lay == 1
              ? "ctun: a stream started with the dial off-centre carries the CENTRE from block 0 (layout 1)"
              : "ctun: a stream started with the dial off-centre carries the CENTRE from block 0 (layout 2, count from 0)",
              up && nb >= 3 && bad == 0);
      }
      /* the label and the stamp say the same thing */
      int bd = rx_count("dds:0,");
      client_send("dds:0;");
      int got_dds = wait_echo("dds:0,", bd, 2000);
      check("ctun: the first block's stamp equals the dds: label",
            got_dds && rx_last_ll("dds:0,") == ctr && stamp0[2] == (guint32)ctr);
      /* b) the dial moves inside the span, the centre stays: no stamp moves */
      {
        const long long dial2 = dial + 700;
        char echo[64]; g_snprintf(echo, sizeof echo, "vfo:0,0,%lld;", dial2);
        int bv = rx_count(echo);
        client_send(echo);
        int moved = wait_echo(echo, bv, 2000) && S.freq == dial2 && S.centre == ctr;
        CLEAR_BIN(); WAIT_BLOCKS(3);
        int nb = 0, bad = 0;
        g_mutex_lock(&c_lock);
        nb = (int)(c_bin->len / blk);
        for (int b = 0; b < nb; b++) {
          guint32 hh[16]; memcpy(hh, c_bin->data + (size_t)b * blk, sizeof hh);
          if (hh[9] != (guint32)ctr || hh[10] != 0 || hh[11] != 0) { bad++; }
        }
        g_mutex_unlock(&c_lock);
        check("ctun: a dial move inside the span leaves every stamp on the centre, no boundary",
              moved && nb >= 3 && bad == 0);
      }
      /* c) the centre moves (dds), the dial rides along: the stamps go to
       * the new CENTRE — one boundary block at most, within the first two */
      const long long ctr2 = ctr + 5000, ctr3 = ctr + 10000;
      {
        CLEAR_BIN();
        g_snprintf(cmd, sizeof cmd, "dds:0,%lld;", ctr2);
        client_send(cmd);
        WAIT_BLOCKS(4);
        check("ctun: dds moved the centre, the dial rode along on its IF offset (stub)",
              S.centre == ctr2 && S.freq == dial + 700 + 5000);
        int nb, first_new;
        int bad = stamp_move_scan("ctun centre move", blk, (guint32)ctr, (guint32)ctr2, &nb, &first_new);
        check("ctun: a centre move reaches the stamps within two blocks as the new centre, never the dial",
              nb >= 4 && first_new >= 0 && first_new <= 1 && bad == 0);
      }
      /* d) the capture clock across a quick restart. While nobody listens the
       * pusher drops the frames — the frame count stands still, wall time
       * runs on — so iq_start has to start the clock over, or the boundary
       * of the next centre move lands late by the length of the pause (the
       * pusher's own stall test only sees pauses above 200 ms). 100 ms of
       * pause = 2.3 blocks late on a clock that was not restarted. */
      {
        int bq = rx_count("iq_stop:0;");
        client_send("iq_stop:0;");
        int up = wait_echo("iq_stop:0;", bq, 2000);
        g_usleep(100 * 1000);
        bq = rx_count("iq_start:0;");
        client_send("iq_start:0;");
        up = up && wait_echo("iq_start:0;", bq, 2000);
        CLEAR_BIN(); WAIT_BLOCKS(1);                 /* the stream is flowing again */
        CLEAR_BIN();
        g_snprintf(cmd, sizeof cmd, "dds:0,%lld;", ctr3);
        client_send(cmd);
        WAIT_BLOCKS(4);
        int nb, first_new;
        int bad = stamp_move_scan("centre move after a quick restart", blk, (guint32)ctr2, (guint32)ctr3, &nb, &first_new);
        check("stamps: a centre move right after iq_stop + iq_start (100 ms apart) still lands within two blocks",
              up && S.centre == ctr3 && nb >= 4 && first_new >= 0 && first_new <= 1 && bad == 0);
      }
      /* back to Model A and a stock client for what follows */
      S.ctun = 0;
      int bz = rx_count("iq_stamp:0;");
      client_send("iq_stamp:0;");
      wait_echo("iq_stamp:0;", bz, 2000);
      bz = rx_count("if:0,0,0;");
      g_snprintf(cmd, sizeof cmd, "vfo:0,0,%lld;", ctr);
      client_send(cmd);
      wait_echo("if:0,0,0;", bz, 2000);
    }
    g_atomic_int_set(&pusher_run, 0);
    g_thread_join(pt);
    client_send("iq_stop:0;");                /* leave the stream as we found it */
    g_usleep(200 * 1000);
    while (g_main_context_iteration(NULL, FALSE)) {}
    #undef WAIT_BLOCKS
    #undef CLEAR_BIN
  }

  /* ---- DX spots (F6d-2e): client pushes a spot (SDC skimmer style), the
   * ops table receives it; a panadapter click broadcasts back. */
  client_send("spot:LZ2PP,CW,14010840,4278255615,test;spot_delete:LZ2PP;spot_clear;");
  {
    int got_spot = 0;
    for (int ms = 0; ms < 2000 && !got_spot; ms += 10) {
      while (g_main_context_iteration(NULL, FALSE)) {}
      got_spot = strcmp(S.spot_call, "LZ2PP") == 0 && S.spot_hz == 14010840 &&
                 S.spot_argb == 4278255615u && S.spot_deleted && S.spot_cleared;
      g_usleep(10 * 1000);
    }
    check("spot + spot_delete + spot_clear land in the ops", got_spot);
  }
  tci_server_spot_clicked("LZ2PP", 14010840);
  {
    int got_click = 0;
    for (int ms = 0; ms < 2000 && !got_click; ms += 10) {
      while (g_main_context_iteration(NULL, FALSE)) {}
      got_click = rx_contains("rx_clicked_on_spot:0,0,LZ2PP,14010840;") &&
                  rx_contains("clicked_on_spot:LZ2PP,14010840;");
      g_usleep(10 * 1000);
    }
    check("spot click broadcasts rx_clicked_on_spot (+legacy)", got_click);
  }

  /* A CLIENT-originated click (the skimmer's decode pane) relays to every
   * client both ways — log-for-linux prefills from the broadcast. Both the
   * legacy and the rx_ form must be accepted on the way in. */
  client_send("clicked_on_spot:9A1AA,7012340;"
              "rx_clicked_on_spot:0,0,OK2XYZ,7015670;");
  {
    int got_relay = 0;
    for (int ms = 0; ms < 2000 && !got_relay; ms += 10) {
      while (g_main_context_iteration(NULL, FALSE)) {}
      got_relay = rx_contains("rx_clicked_on_spot:0,0,9A1AA,7012340;") &&
                  rx_contains("clicked_on_spot:9A1AA,7012340;") &&
                  rx_contains("rx_clicked_on_spot:0,0,OK2XYZ,7015670;") &&
                  rx_contains("clicked_on_spot:OK2XYZ,7015670;");
      g_usleep(10 * 1000);
    }
    check("client-sent click relays to every client (both forms)", got_relay);
  }

  /* ---- TX audio over TCI (F6d-2c): key with source tci, get the chrono
   * clock, answer with a TX_AUDIO block, unkey reverts to mic. Runs LAST so
   * its binary frames don't pollute the RX-audio header checks above. */
  client_send("trx:0,true,tci;");
  check("trx source 'tci' keys with the TCI TX source", wait_for(cond_tci_keyed, 2000));
  g_mutex_lock(&c_lock);
  g_byte_array_set_size(c_bin, 0);
  g_mutex_unlock(&c_lock);
  tci_server_tx_chrono(512);                    /* the TX feed thread's clock */
  check("TX_CHRONO frame reaches the TX owner", wait_for(cond_chrono, 2000));
  /* TCI 2.1 count (issue #43): word 8 of the TX_CHRONO frames counts from 0
   * when the client takes TX, +1 per frame, and starts over with the next over */
  {
    guint32 h1[16] = { 0 }; int have1 = 0;
    g_mutex_lock(&c_lock);
    if (c_bin->len >= 64) { memcpy(h1, c_bin->data, 64); have1 = 1; }
    g_mutex_unlock(&c_lock);
    check("count: the first TX_CHRONO of an over carries 0 in word 8 (9–15 zero)",
          have1 && h1[8] == 0 && h1[9] == 0 && h1[15] == 0);
    tci_server_tx_chrono(512);
    int have2 = wait_for(cond_chrono2, 2000);
    guint32 h2[16] = { 0 };
    g_mutex_lock(&c_lock);
    if (c_bin->len >= 128) { memcpy(h2, c_bin->data + 64, 64); }
    g_mutex_unlock(&c_lock);
    check("count: the second TX_CHRONO carries 1", have2 && h2[6] == 3 && h2[5] == 512 && h2[8] == 1);
  }
  {
    uint32_t hdr[16];
    float pay[512];
    uint8_t frame[64 + sizeof(pay)];
    memset(hdr, 0, sizeof(hdr));
    hdr[1] = 48000; hdr[2] = 3; hdr[5] = 512; hdr[6] = 2; hdr[7] = 1;
    for (int i = 0; i < 512; i++) { pay[i] = 0.25f; }
    memcpy(frame, hdr, 64);
    memcpy(frame + 64, pay, sizeof(pay));
    client_send_bin(frame, sizeof(frame));
  }
  check("TX_AUDIO block lands in the exciter ring", wait_for(cond_txa, 3000));
  client_send("trx:0,false;");
  check("unkey reverts the TX source to mic", wait_for(cond_tci_unkeyed, 2000));
  /* the next over: the TX_CHRONO count starts over */
  client_send("trx:0,true,tci;");
  check("count: a second over keys with source tci", wait_for(cond_tci_keyed, 2000));
  g_mutex_lock(&c_lock);
  g_byte_array_set_size(c_bin, 0);
  g_mutex_unlock(&c_lock);
  tci_server_tx_chrono(512);
  {
    int got = wait_for(cond_chrono, 2000);
    guint32 h3[16] = { 0 };
    g_mutex_lock(&c_lock);
    if (c_bin->len >= 64) { memcpy(h3, c_bin->data, 64); }
    g_mutex_unlock(&c_lock);
    check("count: the next over's first TX_CHRONO carries 0 again", got && h3[8] == 0);
  }
  client_send("trx:0,false;");
  check("count: the second over unkeys", wait_for(cond_tci_unkeyed, 2000));

  (void)ct; (void)cctx;
  client_stop();
  tci_server_stop();
  if (l->unix_on) {
    check("socket file is removed on stop", !g_file_test(l->unix_path, G_FILE_TEST_EXISTS));
  }
  return 0;
}

int main(void) {
  printf("=== TCI server gate (offline) ===\n");
  c_rx = g_string_new(NULL);
  c_bin = g_byte_array_new();
  c2_rx = g_string_new(NULL);
  /* ⛔ Scratch socket path: lws unlinks whatever sits at the path before it
   * binds, so the DEFAULT path would steal a running app's socket — the
   * socket-path counterpart of using port 40123 instead of 40001. */
  char *dir = g_dir_make_tmp("sdrfl-tci-XXXXXX", NULL);
  if (!dir) { printf("FAIL — no scratch directory\n"); return 1; }
  char *sock = g_build_filename(dir, "tci.sock", NULL);
  char *busy = g_build_filename(dir, "busy.sock", NULL);
  char  uaddr[256];
  snprintf(uaddr, sizeof(uaddr), "+%s", sock);

  /* 1. the whole suite over TCP (localhost scope), socket off */
  TciListen tcp = { .unix_on = 0, .unix_path = sock, .tcp_on = 1, .tcp_local = 1, .tcp_port = 40123 };
  run_suite("suite over TCP 127.0.0.1:40123 (socket off)", &tcp, "127.0.0.1", 40123);
  check("after stop nothing accepts on 127.0.0.1:40123", !tcp_accepts("127.0.0.1", 40123));

  /* 2. the whole suite over the Unix socket, TCP off */
  TciListen ux = { .unix_on = 1, .unix_path = sock, .tcp_on = 0, .tcp_local = 0, .tcp_port = 40123 };
  run_suite("suite over the Unix socket (TCP off)", &ux, uaddr, 0);

  /* 3. TCP scope: all interfaces vs localhost only, by raw connects */
  printf("\n--- TCP scope ---\n");
  char lan[64] = "";
  int have_lan = first_nonloopback_ipv4(lan, sizeof(lan));
  if (!have_lan) { printf("  skip  (no non-loopback IPv4 on this machine — LAN-side checks skipped)\n"); }
  char lst[256];
  TciListen all = { .unix_on = 0, .unix_path = NULL, .tcp_on = 1, .tcp_local = 0, .tcp_port = 40123 };
  check("all interfaces: server starts", tci_server_start(&all, &STUB_OPS) == 0);
  tci_server_listeners(lst, sizeof(lst));
  check("all interfaces: listeners read \"tcp 0.0.0.0:40123\"", strcmp(lst, "tcp 0.0.0.0:40123") == 0);
  check("all interfaces: 127.0.0.1 accepts", tcp_accepts("127.0.0.1", 40123));
  if (have_lan) { check("all interfaces: the LAN address accepts", tcp_accepts(lan, 40123)); }
  tci_server_stop();
  TciListen loc = { .unix_on = 0, .unix_path = NULL, .tcp_on = 1, .tcp_local = 1, .tcp_port = 40123 };
  check("localhost only: server starts", tci_server_start(&loc, &STUB_OPS) == 0);
  tci_server_listeners(lst, sizeof(lst));
  check("localhost only: listeners read \"tcp 127.0.0.1:40123\"", strcmp(lst, "tcp 127.0.0.1:40123") == 0);
  check("localhost only: 127.0.0.1 accepts", tcp_accepts("127.0.0.1", 40123));
  if (have_lan) { check("localhost only: the LAN address is refused", !tcp_accepts(lan, 40123)); }
  tci_server_stop();

  /* 4. both listeners in one context: a client on each, one state tick */
  printf("\n--- both listeners ---\n");
  S = S_INIT;
  char *transient = g_strdup(sock);            /* the GUI's call pattern, see run_suite */
  TciListen both = { .unix_on = 1, .unix_path = transient, .tcp_on = 1, .tcp_local = 1, .tcp_port = 40123 };
  int both_started = tci_server_start(&both, &STUB_OPS);
  memset(transient, 'x', strlen(transient)); g_free(transient);
  check("both: server starts", both_started == 0);
  tci_server_listeners(lst, sizeof(lst));
  { char *want = g_strdup_printf("unix %s · tcp 127.0.0.1:40123", sock);
    check("both: listeners read \"unix <path> · tcp 127.0.0.1:40123\"", strcmp(lst, want) == 0);
    g_free(want); }
  client_start("127.0.0.1", 40123);          /* harness client over TCP        */
  client2_start(uaddr, 0);                    /* second client over the socket  */
  check("both: TCP client gets its handshake", wait_for(cond_ready, 3000));
  check("both: socket client gets its handshake", wait_for(cond_c2_ready, 3000));
  check("both: two clients counted", tci_server_clients() == 2);
  { char info[192]; int found = 0;
    for (int i = 0; i < TCI_SERVER_MAX_CLIENTS; i++) {
      if (tci_server_client_info(i, info, sizeof(info)) && strncmp(info, "unix ", 5) == 0) { found = 1; }
    }
    check("both: the socket client is listed as \"unix <process>[pid]\"", found); }
  client_send("vfo:0,0,7033000;");
  check("both: a set from the TCP client lands", wait_for(cond_freq_both, 2000));
  check("both: ...and is broadcast to the socket client", wait_for(cond_c2_vfo, 2000));
  check("both: ...and echoed to the TCP client", wait_for(cond_c1_vfo, 2000));
  /* sdrfl-tci-send -u (the dev tool's socket path, issue #46): run the real
   * binary next to this one against the live socket; its vfo must land. */
  { char *exe = g_file_read_link("/proc/self/exe", NULL);
    char *bindir = exe ? g_path_get_dirname(exe) : g_strdup(".");
    char *tool = g_build_filename(bindir, "sdrfl-tci-send", NULL);
    if (g_file_test(tool, G_FILE_TEST_IS_EXECUTABLE)) {
      char *argv[] = { tool, "-u", sock, "-w", "1", "vfo:0,0,7044000;", NULL };
      GPid pid = 0;
      int status = -1, exited = 0, landed = 0;
      /* async + pump: the server dispatches commands on OUR main context,
       * and a command from a client that has already gone is dropped — a
       * blocking spawn would let the tool finish before its vfo was run. */
      gboolean ran = g_spawn_async(NULL, argv, NULL,
                                   G_SPAWN_DO_NOT_REAP_CHILD | G_SPAWN_STDOUT_TO_DEV_NULL,
                                   NULL, NULL, &pid, NULL);
      for (int i = 0; ran && i < 8000 && !(exited && landed); i++) {
        while (g_main_context_iteration(NULL, FALSE)) {}
        if (!landed) { landed = S.freq == 7044000; }
        if (!exited && waitpid(pid, &status, WNOHANG) == pid) { exited = 1; }
        g_usleep(1000);
      }
      if (ran && !exited) { kill(pid, SIGKILL); waitpid(pid, &status, 0); }
      if (ran) { g_spawn_close_pid(pid); }
      int tool_ok = ran && exited && WIFEXITED(status) && WEXITSTATUS(status) == 0 && landed;
      check("both: sdrfl-tci-send -u <socket> connects and its vfo lands", tool_ok);
      if (!tool_ok) {
        printf("        (spawned %d, exited %d, status 0x%x, vfo landed %d; S.freq %lld)\n",
               ran, exited, status, landed, S.freq);
      }
    } else {
      printf("  skip  sdrfl-tci-send not next to the gate (%s) — -u check skipped\n", tool);
    }
    g_free(tool); g_free(bindir); g_free(exe); }
  /* SDRFL_TCI_TEST_HOLD=<s>: keep this stub server (socket + TCP) up for
   * manual poking — a TCI client under development (skimmer, log, the send
   * tool) gets a radio-less server over both transports. */
  { const char *hold = g_getenv("SDRFL_TCI_TEST_HOLD");
    int secs = hold ? atoi(hold) : 0;
    if (secs > 0) {
      printf("  hold  server up for %d s — unix %s · tcp 127.0.0.1:40123\n", secs, sock);
      fflush(stdout);
      for (int i = 0; i < secs * 1000; i++) {
        while (g_main_context_iteration(NULL, FALSE)) {}
        g_usleep(1000);
      }
    } }
  client2_stop();
  client_stop();
  tci_server_stop();
  check("both: socket file removed on stop", !g_file_test(sock, G_FILE_TEST_EXISTS));

  /* 5. a path another LIVE server answers on is left alone (lws would unlink
   * it): a raw listener plays the other instance. */
  printf("\n--- foreign live socket ---\n");
  { int raw = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    struct sockaddr_un sa;
    memset(&sa, 0, sizeof(sa));
    sa.sun_family = AF_UNIX;
    g_strlcpy(sa.sun_path, busy, sizeof(sa.sun_path));
    int bound = raw >= 0 && bind(raw, (struct sockaddr *)&sa, sizeof(sa)) == 0 && listen(raw, 4) == 0;
    check("raw listener up at the foreign path", bound);
    TciListen f = { .unix_on = 1, .unix_path = busy, .tcp_on = 1, .tcp_local = 1, .tcp_port = 40123 };
    check("foreign: server starts on TCP alone", tci_server_start(&f, &STUB_OPS) == 0);
    tci_server_listeners(lst, sizeof(lst));
    check("foreign: the socket listener was NOT bound", strstr(lst, "unix ") == NULL &&
          strcmp(lst, "tcp 127.0.0.1:40123") == 0);
    check("foreign: the other server still answers on its socket", unix_accepts(busy));
    tci_server_stop();
    check("foreign: its socket file survived our stop", g_file_test(busy, G_FILE_TEST_EXISTS));
    if (raw >= 0) { close(raw); }
    g_unlink(busy); }

  g_unlink(sock);
  g_rmdir(dir);
  g_free(busy); g_free(sock); g_free(dir);

  printf("\n=== %d checks, %d failures ===\n", checks, fails);
  if (fails) {
    g_mutex_lock(&c_lock);
    printf("client received:\n%s\n", c_rx->str);
    g_mutex_unlock(&c_lock);
    printf("FAIL\n");
    return 1;
  }
  printf("PASS — TCI handshake, control round-trips and CW queueing behave over TCP and over the Unix socket.\n");
  return 0;
}
