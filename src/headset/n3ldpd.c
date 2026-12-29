// n3ldpd - headset side helper for the PICO Neo 3 Link DisplayPort mode.
//
// PICO's own service never forwards the controllers' touch sensors to the PC, and samples head
// poses on one 5 ms loop while sending them on another. This helper reads both from PICO's client
// libraries (which also work without root) and sends them together, sampled immediately before each
// write. It also plays the vibration commands from the PC, because PICO's service ignores them unless
// its own stream runs. Other PC to headset commands stay with PICO's service.
#include <android/looper.h>
#include <android/sensor.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <linux/input.h>
#include <poll.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/socket.h>
#include <sys/system_properties.h>
#include <sys/un.h>
#include <time.h>
#include <unistd.h>
#include "../common/n3ldp_protocol.h"

#define LOG(...)                                                                                                       \
  do {                                                                                                                 \
    fprintf(stderr, "n3ldpd: " __VA_ARGS__);                                                                           \
    fputc('\n', stderr);                                                                                               \
  } while (0)

// Output of PICO's tracking client (0x170 bytes, all doubles in metres / rad, quaternion w first).
typedef struct {
  int64_t t;
  double p[3], q[4];
  uint8_t type, confidence, pad[2];
  int32_t error;
  uint8_t rest[0xE0 - 0x48];
  double v[3], a[3], w[3];
  uint8_t tail[0x170 - 0x128];
} pico_pose;

_Static_assert(offsetof(pico_pose, v) == 0xE0 && sizeof(pico_pose) == 0x170, "pico_pose layout");

typedef struct {
  int32_t side, home, app, ax, by, grip, rocker, trigger, t_ax, t_by, t_rocker, t_trigger, t_thumbrest;
  uint8_t trigger_value, grip_value, rocker_v, rocker_h, battery, pad[0x50 - 0x39];
} pico_keys;

_Static_assert(offsetof(pico_keys, trigger_value) == 0x34 && sizeof(pico_keys) == 0x50, "pico_keys layout");

static void *g_track, *g_ctrl, *g_stream;
static int (*p_head)(void *, int64_t, pico_pose *, pico_pose *);
static int (*p_ctrl)(void *, int64_t, pico_pose *, pico_pose *, pico_pose *, pico_pose *);
static int (*p_keys)(void *, void *);
static int (*p_status)(void *, void *);
static int (*p_motor)(int, int, int); // hand 1 left, 2 right; strength 0..255; milliseconds
static int (*p_write)(void *, uint8_t *, uint32_t);

static int64_t now_ns(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec * 1000000000LL + t.tv_nsec;
}

static double prop(const char *name, double def) {
  char v[PROP_VALUE_MAX] = "", *e;
  if (__system_property_get(name, v) <= 0) return def;
  double d = strtod(v, &e);
  return e == v ? def : d;
}

static int load_clients(void) {
  void *t = dlopen("libtrackingclient.pxr.so", RTLD_NOW), *c = dlopen("libpxrcontrollerclient.pxr.so", RTLD_NOW);
  if (!t || !c) {
    LOG("cannot load PICO client libraries: %s", dlerror());
    return -1;
  }
  void *(*mk_t)(void) = (void *(*)(void))dlsym(t, "CreateClient"),
       *(*mk_c)(void) = (void *(*)(void))dlsym(c, "createControllerClient");
  *(void **)&p_head = dlsym(t, "GetHeadData");
  *(void **)&p_ctrl = dlsym(t, "GetControllerData1");
  *(void **)&p_keys = dlsym(c, "GetControllerKeyData");
  *(void **)&p_status = dlsym(c, "getControllerStatus");
  *(void **)&p_motor = dlsym(c, "setMotor");
  if (!mk_t || !mk_c || !p_head || !p_ctrl || !p_keys || !p_status) {
    LOG("PICO client library lacks an expected function");
    return -1;
  }
  g_track = mk_t();
  g_ctrl = mk_c();
  if (!g_track || !g_ctrl) {
    LOG("PICO tracking or controller service is not available");
    return -1;
  }
  return 0;
}

static double g_floor;
static int g_raw_space;
static volatile int g_worn;
static int g_worn_sent; // 0 unknown, 1 no, 2 yes

// Is the headset on a head? From the sensor between the lenses itself: PICO's property sys.pxr.psensor.status goes to
// "off" but not back when the sensor is covered again. The wakeup sensor, which PICO's software also has on all the
// time; the other variant never reports anything.
static void *worn_loop(void *arg) {
  (void)arg;
  ALooper *l = ALooper_prepare(ALOOPER_PREPARE_ALLOW_NON_CALLBACKS);
  ASensorManager *m = ASensorManager_getInstanceForPackage("n3ldpd");
  const ASensor *s = m ? ASensorManager_getDefaultSensorEx(m, ASENSOR_TYPE_PROXIMITY, true) : NULL;
  ASensorEventQueue *q = s ? ASensorManager_createEventQueue(m, l, 1, NULL, NULL) : NULL;
  if (!q || ASensorEventQueue_enableSensor(q, s) < 0) {
    LOG("no wear sensor");
    return NULL;
  }
  const float far = 5; // this sensor only reports 0 (near) or 5 (far)
  for (;;) {
    ALooper_pollOnce(-1, NULL, NULL, NULL);
    ASensorEvent e;
    while (ASensorEventQueue_getEvents(q, &e, 1) > 0)
      if (e.type == ASENSOR_TYPE_PROXIMITY) g_worn = e.distance < far ? 2 : 1;
  }
}

// The PICO and select buttons on the headset's right side, from the kernel's button device, which only root (and adb)
// may read. In DisplayPort mode PICO's system ignores both. It would report them to other programs too, but only to its
// own, not to ordinary apps.
static volatile int g_keys; // N3L_F_SYSTEM and N3L_F_SELECT while held

static void *keys_loop(void *arg) {
  (void)arg;
  for (;; sleep(3)) {
    int f = -1;
    char path[32], name[64];
    for (int i = 0; i < 32; i++) {
      snprintf(path, sizeof path, "/dev/input/event%d", i);
      f = open(path, O_RDONLY | O_CLOEXEC);
      if (f < 0) continue;
      memset(name, 0, sizeof name);
      if (ioctl(f, EVIOCGNAME(sizeof name - 1), name) >= 0 && !strcmp(name, "gpio-keys")) break;
      close(f);
      f = -1;
    }
    static int told;
    if (f < 0) {
      if (!told++) LOG("the headset's own buttons cannot be read");
      continue;
    }
    if (told < 2) {
      told = 2;
      LOG("the headset's own buttons: %s", path);
    }
    struct input_event e;
    while (
        read(f, &e, sizeof e) ==
        sizeof e) { // two of them: PICO is reported as KEY_HOME, select as KEY_ENTER. value 1 down, 2 still down, 0 up
      int k = e.type != EV_KEY ? 0 : e.code == KEY_HOME ? N3L_F_SYSTEM : e.code == KEY_ENTER ? N3L_F_SELECT : 0;
      if (k) g_keys = e.value ? g_keys | k : g_keys & ~k;
    }
    g_keys = 0;
    close(f);
  }
  return NULL;
}

static volatile int g_buzz;
static volatile uint8_t g_buzz_no;
static volatile uint16_t g_buzzed; // vibration: listening, pulses played. Written by buzz_loop

static void to_wire(const pico_pose *s, double scale, n3l_pose *d) {
  for (int i = 0; i < 4; i++) d->q[i] = (float)s->q[i];
  for (int i = 0; i < 3; i++) {
    d->p[i] = (float)(s->p[i] * scale);
    d->v[i] = (float)(s->v[i] * scale);
    d->w[i] = (float)s->w[i];
  }
  d->p[1] -= (float)g_floor;
}

static int unit_quat(const pico_pose *s) {
  double n = s->q[0] * s->q[0] + s->q[1] * s->q[1] + s->q[2] * s->q[2] + s->q[3] * s->q[3];
  return n > 0.98 && n < 1.02;
}

static int g_connected[2];
static uint8_t g_seq;

static void poll_status(void) {
  int32_t st[256] = {0}; // PICO writes two 0x30 byte entries; word 0 of each is the connection state
  if (p_status(g_ctrl, st) >= 0) {
    g_connected[0] = st[0] == 1;
    g_connected[1] = st[12] == 1;
  }
}

static void sample_head(uint8_t *b) {
  pico_pose raw, reset;
  n3l_xhead x;
  memset(&x, 0, sizeof x);
  memset(&raw, 0, sizeof raw);
  memset(&reset, 0, sizeof reset);
  pico_keys k[2];
  for (int h = 0; h < 2; h++) {
    struct {
      pico_keys k;
      uint8_t guard[128];
    } r;

    memset(&r, 0, sizeof r);
    r.k.side = h + 1; // in: 1 left, 2 right
    x.keys[h].stick_v = x.keys[h].stick_h = 128;
    if (!g_connected[h] || p_keys(g_ctrl, &r) < 0) continue;
    k[h] = r.k;
    x.flags |= h ? N3L_F_RIGHT : N3L_F_LEFT;
    n3l_keys *o = &x.keys[h];
    const pico_keys *s = &k[h];
    o->buttons = (uint8_t)((s->home == 1) * N3L_BTN_HOME | (s->app == 1) * N3L_BTN_APP | (s->ax == 1) * N3L_BTN_AX |
                           (s->by == 1) * N3L_BTN_BY | (s->grip == 1) * N3L_BTN_GRIP |
                           (s->rocker == 1) * N3L_BTN_STICK | (s->trigger == 1) * N3L_BTN_TRIGGER);
    o->touch = (uint8_t)((s->t_ax > 0) * N3L_TCH_AX | (s->t_by > 0) * N3L_TCH_BY | (s->t_rocker > 0) * N3L_TCH_STICK |
                         (s->t_trigger > 0) * N3L_TCH_TRIGGER | (s->t_thumbrest > 0) * N3L_TCH_THUMBREST);
    o->stick_v = s->rocker_v;
    o->stick_h = s->rocker_h;
    o->trigger = s->trigger_value;
    o->grip = s->grip_value;
    x.battery[h] = s->battery;
  }
  int64_t t = now_ns(); // last, so the pose is as fresh as possible
  int r = p_head(g_track, t, &raw, &reset);
  const pico_pose *s = g_raw_space ? &raw : &reset;
  if (r >= 0 && unit_quat(s)) x.flags |= N3L_F_HEAD_VALID;
  x.t_us = (uint64_t)(s->t > 0 ? s->t : t) / 1000;
  x.seq = g_seq++;
  x.flags |= g_keys;
  to_wire(s, 1.0, &x.head);
  x.buzz_no = g_buzz_no;
  n3l_pack_xhead(b, &x);
}

static void sample_ctrl(uint8_t *b) {
  pico_pose p[4];
  memset(p, 0, sizeof p);
  n3l_xctrl x;
  memset(&x, 0, sizeof x);
  int64_t t = now_ns();
  int r = p_ctrl(g_track, t, &p[0], &p[1], &p[2], &p[3]); // left, right in the recentred space, then both raw
  for (int h = 0; h < 2; h++) {
    const pico_pose *s = &p[(g_raw_space ? 2 : 0) + h];
    if (r >= 0 && g_connected[h] && unit_quat(s)) x.flags |= h ? N3L_F_RIGHT : N3L_F_LEFT;
    to_wire(s, 1e-3, &x.c[h]); // the service reports controllers in millimetres
  }
  x.t_us = (uint64_t)t / 1000;
  x.seq = g_seq++;
  n3l_pack_xctrl(b, &x);
}

static void sample_info(uint8_t *b) {
  n3l_xinfo x;
  memset(&x, 0, sizeof x);
  x.seq = g_seq++;
  x.ipd_m = (float)(prop("sys.pxr.ipd.distance.value", 0) / 1000.0);
  x.axis_mm[0] = (float)prop("sys.pxr.ipd.offset.leftx", 0);
  x.axis_mm[1] = (float)prop("sys.pxr.ipd.offset.lefty", 0);
  x.axis_mm[2] = (float)prop("sys.pxr.ipd.offset.rightx", 0);
  x.axis_mm[3] = (float)prop("sys.pxr.ipd.offset.righty", 0);
  x.buzz = (uint8_t)g_buzz;
  x.buzzed = g_buzzed;
  x.worn = (uint8_t)(g_worn_sent = g_worn);
  n3l_pack_xinfo(b, &x);
}

// ---- vibration: see n3l_buzz about sharing the device with PICO's service
static void *buzz_loop(void *arg) {
  struct sched_param sp = {.sched_priority = 1};
  sched_setscheduler(0, SCHED_FIFO, &sp); // or PICO's realtime thread is always first; not possible without root
  int fd = -1, last = -1;
  int64_t at = 0;
  uint8_t r[N3L_REPORT_SIZE];
  n3l_buzz b;
  (void)arg;
  for (;;) {
    if (fd < 0 && (fd = open("/dev/hidg0", O_RDONLY | O_CLOEXEC)) < 0) {
      g_buzz = 0;
      sleep(5);
      continue;
    }
    g_buzz = 2;
    ssize_t n = read(fd, r, sizeof r);
    if (n <= 0) {
      if (n < 0 && errno == EINTR) continue;
      close(fd);
      fd = -1;
      usleep(500000);
      continue;
    }
    if (n < 18 || r[0] != N3L_REPORT_ID || !n3l_unpack_buzz(r + 1, &b)) continue;
    int64_t t = now_ns();
    if (b.no == last && t - at < 500000000) continue; // a repeat
    last = b.no;
    at = t;
    g_buzz_no = b.no;
    p_motor(b.hand + 1, (int)(b.strength * 255.f + 0.5f), (int)(b.seconds * 1000.f + 0.5f));
    g_buzzed++;
  }
  return NULL;
}

// ---- transports: return 1 sent, 0 busy (skip this packet), -1 link down
enum { TX_HIDG, TX_BINDER, TX_SOCKET };

static int g_tx, g_fd = -1, g_listen = -1;

static int tx_open(void) {
  if (g_tx == TX_HIDG) {
    if (g_fd < 0) g_fd = open("/dev/hidg0", O_WRONLY | O_NONBLOCK | O_CLOEXEC);
    return g_fd < 0 ? -1 : 0;
  }
  if (g_tx == TX_BINDER) {
    if (!g_stream) {
      void *l = dlopen("libpxrstreamingserviceclient.so", RTLD_NOW),
           *(*get)(void) = l ? (void *(*)(void))dlsym(l, "getPXRModule") : NULL;
      if (l) *(void **)&p_write = dlsym(l, "_ZN3PXR25PxrStreamingServiceClient12writeHIDDataEPhj");
      if (!get || !p_write) {
        LOG("PICO streaming client library is not usable");
        return -1;
      }
      g_stream = get();
      usleep(300000);
    }
    return g_stream && prop("sys.pxr.usbconnection", 0) > 0
               ? 0
               : -1; // a write with the cable out blocks PICO's service for a second
  }
  if (g_listen < 0) {
    struct sockaddr_un a = {.sun_family = AF_UNIX};
    memcpy(a.sun_path + 1, "n3ldp", 5);
    g_listen = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (bind(g_listen, (struct sockaddr *)&a, offsetof(struct sockaddr_un, sun_path) + 6) || listen(g_listen, 1)) {
      LOG("socket: %s", strerror(errno));
      close(g_listen);
      g_listen = -1;
      return -1;
    }
  }
  if (g_fd < 0) {
    struct pollfd p = {g_listen, POLLIN, 0};
    if (poll(&p, 1, 400) > 0) g_fd = accept4(g_listen, NULL, NULL, SOCK_CLOEXEC);
  }
  return g_fd < 0 ? -1 : 0;
}

static int tx_ready(int ms) {
  if (g_tx != TX_HIDG) return 1;
  struct pollfd p = {g_fd, POLLOUT, 0};
  return poll(&p, 1, ms) > 0 && (p.revents & POLLOUT);
}

static int tx_send(uint8_t r[N3L_REPORT_SIZE]) {
  if (g_tx == TX_BINDER) return p_write(g_stream, r + 1, N3L_PAYLOAD) >= 0 ? 1 : -1; // the service adds the report id
  ssize_t n = g_tx == TX_SOCKET ? send(g_fd, r, N3L_REPORT_SIZE, MSG_NOSIGNAL) : write(g_fd, r, N3L_REPORT_SIZE);
  if (n == N3L_REPORT_SIZE) return 1;
  return n < 0 && (errno == EAGAIN || errno == EINTR) ? 0 : -1;
}

static void tx_close(void) {
  if (g_fd >= 0) close(g_fd);
  g_fd = -1;
}

int main(int argc, char **argv) {
  const char *tx = "auto";
  int rate = 200, test = 0, every = 1;
  for (int i = 1; i < argc; i++) {
    if (!strncmp(argv[i], "--transport=", 12))
      tx = argv[i] + 12;
    else if (!strncmp(argv[i], "--rate=", 7))
      rate = atoi(argv[i] + 7);
    else if (!strncmp(argv[i], "--ctrl-every=", 13))
      every = atoi(argv[i] + 13) > 1 ? atoi(argv[i] + 13) : 1;
    else if (!strcmp(argv[i], "--raw-space"))
      g_raw_space = 1;
    else if (!strcmp(argv[i], "--buzz"))
      test = 1;
    else if (!strcmp(argv[i], "--worn"))
      test = 2;
    else if (!strcmp(argv[i], "--keys"))
      test = 3;
    else {
      fprintf(
          stderr,
          "usage: n3ldpd [--transport=auto|hidg|binder|socket] [--rate=50..500] [--raw-space] [--buzz] [--worn] [--keys]\n");
      return 2;
    }
  }
  if (rate < 50 || rate > 500) {
    LOG("rate must be 50..500");
    return 2;
  }
  if (test == 3) { // the headset's own buttons, 60 seconds
    pthread_t th;
    pthread_create(&th, NULL, keys_loop, NULL);
    int was = 0;
    for (int i = 0; i < 6000; i++) {
      int k = g_keys;
      if (k != was)
        LOG("%5.2f s: PICO %s, select %s", i / 100.0, k & N3L_F_SYSTEM ? "down" : "up",
            k & N3L_F_SELECT ? "down" : "up");
      was = k;
      usleep(10000);
    }
    return 0;
  }
  if (test == 2) { // wear sensor test, 30 seconds
    pthread_t th;
    pthread_create(&th, NULL, worn_loop, NULL);
    int was = -1;
    for (int i = 0; i < 300; i++) {
      if (g_worn != was) {
        was = g_worn;
        LOG("%4.1f s: %s", i / 10.0, (const char *[]){"unknown", "not worn", "worn"}[was]);
      }
      usleep(100000);
    }
    return 0;
  }
  if (test) { // motor test: two pulses left, then three right
    if (load_clients() || !p_motor) return 1;
    sleep(1);
    poll_status();
    LOG("controllers connected: left %d right %d", g_connected[0], g_connected[1]);
    for (int i = 0; i < 5; i++) {
      int h = i >= 2;
      if (i == 2) sleep(1);
      int e = p_motor(h + 1, 255, 200);
      LOG("%s pulse, result %d", h ? "right" : "left", e);
      usleep(500000);
    }
    return 0;
  }
  signal(SIGPIPE, SIG_IGN);
  // One instance only: a second one would interleave packets with this one's.
  struct sockaddr_un a = {.sun_family = AF_UNIX};
  memcpy(a.sun_path + 1, "n3ldp.lock", 10);
  int lock = socket(AF_UNIX, SOCK_DGRAM | SOCK_CLOEXEC, 0);
  if (bind(lock, (struct sockaddr *)&a, offsetof(struct sockaddr_un, sun_path) + 11)) {
    LOG("already running");
    return 3;
  }

  if (!strcmp(tx, "hidg"))
    g_tx = TX_HIDG;
  else if (!strcmp(tx, "binder"))
    g_tx = TX_BINDER;
  else if (!strcmp(tx, "socket"))
    g_tx = TX_SOCKET;
  else if (!strcmp(tx, "auto")) {
    int f = open("/dev/hidg0", O_WRONLY | O_NONBLOCK);
    g_tx = f < 0 ? TX_BINDER : TX_HIDG;
    if (f >= 0) close(f);
  } else {
    LOG("unknown transport %s", tx);
    return 2;
  }
  while (load_clients()) sleep(3); // at boot PICO's services come up after us
  {
    pthread_t th;
    if (!pthread_create(&th, NULL, worn_loop, NULL)) pthread_detach(th);
    if (!pthread_create(&th, NULL, keys_loop, NULL)) pthread_detach(th);
  }
  // before the realtime priority, which it would inherit
  if (g_tx != TX_SOCKET && p_motor) {
    pthread_t th;
    if (!pthread_create(&th, NULL, buzz_loop, NULL)) pthread_detach(th);
  }
  struct sched_param sp = {.sched_priority = 2};
  if (sched_setscheduler(0, SCHED_FIFO, &sp)) LOG("no realtime priority (not root), continuing");
  LOG("running, transport %s, %d Hz", (const char *[]){"hidg", "binder", "socket"}[g_tx], rate);

  const int64_t period = 1000000000LL / rate;
  int64_t next = now_ns();
  int up = 0, owed = 0;
  unsigned tick = 0, busy = 0;
  uint8_t r[N3L_REPORT_SIZE];
  r[0] = N3L_REPORT_ID;
  for (;;) {
    if (tx_open()) {
      if (up) LOG("link down");
      up = 0;
      usleep(500000);
      next = now_ns();
      continue;
    }
    if (tick % (unsigned)rate == 0) { // once a second: things that change rarely
      g_floor = prop("sys.pvr.floorheight", -1.67);
      poll_status();
    } else if (tick % 25 == 0)
      poll_status();
    int what = tick % (unsigned)rate == 1 || g_worn != g_worn_sent ? 2 : 0,
        ok = 1; // head and controllers every tick, as PICO does; --ctrl-every=2 halves the controllers
    if (tick % (unsigned)every == 0)
      owed = 1; // stays set until sent, so a busy link delays controllers by one tick, never drops them
    int n = owed;
    for (int i = 0; i <= n + (what ? 1 : 0) && ok >= 0; i++) {
      // wait for the endpoint first, then sample
      if (!tx_ready(3)) {
        ok = 0;
        break;
      }
      if (i == 0)
        sample_head(r + 1);
      else if (i == 1 && n)
        sample_ctrl(r + 1);
      else
        sample_info(r + 1);
      ok = tx_send(r);
      if (i == 1 && n && ok > 0) owed = 0;
    }
    tick++;
    busy = ok ? 0 : busy + 1;
    if (ok < 0 || busy > (unsigned)rate / 4) { // unplugged, or the PC has stopped reading
      if (up) LOG("link down (%s)", ok < 0 ? strerror(errno) : "PC not reading");
      up = 0;
      busy = 0;
      tx_close();
      usleep(500000);
      next = now_ns();
      continue;
    }
    if (!up && ok > 0) {
      up = 1;
      LOG("link up");
    }
    next += period;
    int64_t t = now_ns();
    if (t > next + period) next = t; // fell behind: do not send a burst
    struct timespec ts = {next / 1000000000LL, next % 1000000000LL};
    clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &ts, NULL);
  }
}
