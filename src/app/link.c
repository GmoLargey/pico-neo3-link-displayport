// Headset app for the PICO Neo 3 Link in DisplayPort mode, for headsets without root.
//
// PICO's service never sends the controllers' touch sensors to the PC. An ordinary app may read them, and the motion
// trackers' body tracking, through PICO's client libraries, but may not use the cable. So this sends them over the home
// network, see n3ldp_wifi.h.
#include <arpa/inet.h>
#include <dlfcn.h>
#include <errno.h>
#include <jni.h>
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/system_properties.h>
#include <time.h>
#include <unistd.h>
#include "../common/n3ldp_wifi.h"

// PICO's records. Poses are doubles in metres.
typedef struct {
  int64_t t;
  double p[3], q[4]; /* w x y z */
  uint8_t rest[0x170 - 0x40];
} pico_pose;

typedef struct {
  int32_t side, home, app, ax, by, grip, rocker, trigger, t_ax, t_by, t_rocker, t_trigger, t_thumbrest;
  uint8_t trigger_value, grip_value, rocker_v, rocker_h, battery, pad[0x50 - 0x39];
} pico_keys;

typedef struct {
  int32_t online, id;
  uint8_t version[10];
  char serial[0x12];
  uint8_t address[6], pad, battery /* 0..10 */, charging, rest[0x44 - 0x2D];
  int32_t bound; /* paired */
} pico_tracker;

typedef struct {
  int64_t t;
  double p[3] /* millimetres */, q[4]; /* w x y z */
  uint8_t confidence, status;
  uint8_t rest[0x188 - 0x42];
} pico_object; // one Motion Tracker by itself

typedef struct {
  uint8_t twice;
  char text[23];
} cpp_string; // libc++'s std::string for up to 22 letters

typedef struct {
  int64_t t;
  double p[3], q[4]; /* x y z w */
} pico_joint_pose;

typedef struct {
  int32_t role, pad;
  pico_joint_pose local, global;
  uint8_t rest[0xF8 - 0x88];
} pico_joint;

_Static_assert(sizeof(pico_pose) == 0x170 && sizeof(pico_keys) == 0x50 && sizeof(pico_tracker) == 0x48 &&
                   __builtin_offsetof(pico_tracker, serial) == 0x12 &&
                   __builtin_offsetof(pico_tracker, battery) == 0x2B &&
                   __builtin_offsetof(pico_tracker, bound) == 0x44 && __builtin_offsetof(pico_object, status) == 0x41 &&
                   sizeof(pico_object) == 0x188 && sizeof(pico_joint) == 0xF8,
               "PICO's layouts");

enum { OFF, BODY, OBJECTS };

static volatile int g_stop, g_trackers = BODY; /* what the wearer wants the Motion Trackers for */
static pthread_mutex_t g_lock = PTHREAD_MUTEX_INITIALIZER;
static char g_problem[200];
static int32_t g_state[17]; // for the status window, see state()

static int64_t ns(void) {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return t.tv_sec * 1000000000LL + t.tv_nsec;
}

// the cable, already before DisplayPort mode starts. Unknown counts as yes
static int in_dp(void) {
  char v[PROP_VALUE_MAX] = "";
  __system_property_get("sys.pxr.dpconnection", v);
  return strcmp(v, "0") != 0;
}

// PICO Link's "Auto-Start PICO Link"
static int auto_start(void) {
  char v[PROP_VALUE_MAX] = "";
  __system_property_get("persist.streamassistant.dp_autostart", v);
  return !strcmp(v, "1");
}

// never answer the internet
static int home_network(uint32_t a) {
  a = ntohl(a);
  return a >> 24 == 10 || a >> 20 == 0xAC1 || a >> 16 == 0xC0A8 || a >> 16 == 0xA9FE || a >> 24 == 127;
}

static void say(const char *s) {
  pthread_mutex_lock(&g_lock);
  snprintf(g_problem, sizeof g_problem, "%s", s);
  pthread_mutex_unlock(&g_lock);
}

static void *T, *C;
static int (*p_head)(void *, int64_t, pico_pose *, pico_pose *), (*p_keys)(void *, void *), (*p_status)(void *, void *);
static int (*p_trackers)(void *, void *), (*p_state)(void *, void *), (*p_body)(void *, int64_t, void *),
    (*p_start)(void *, int, int), (*p_one)(void *, const cpp_string *, int64_t, pico_object *, pico_object *);

typedef struct {
  int64_t t;
  int32_t hand, frame; /* 1: the headset's fixed room, as the head over the cable. 2: moved by the last recentring,
                          which is what plain GetHandState gives */
  uint8_t rest[64];
} pico_hand_ask;

static int (*p_hand)(void *, const void *, void *);
static int g_hands; // PICO's hand tracking, which runs by itself while the controllers are put away
static int (*p_set)(void *, int),
    (*p_version)(void *); // which Motion Trackers PICO's service works with: 1 the old DK ones, 2 the new ones

static const char *load(void) {
  void *t = dlopen("libtrackingclient.pxr.so", RTLD_NOW), *c = dlopen("libpxrcontrollerclient.pxr.so", RTLD_NOW);
  if (!t || !c) return "This headset's system does not have PICO's Neo 3 libraries, so this app cannot work here.";
  void *(*mt)(void), *(*mc)(void);
  *(void **)&mt = dlsym(t, "CreateClient");
  *(void **)&mc = dlsym(c, "createControllerClient");
  *(void **)&p_head = dlsym(t, "GetHeadData");
  *(void **)&p_keys = dlsym(c, "GetControllerKeyData");
  *(void **)&p_status = dlsym(c, "getControllerStatus");
  *(void **)&p_trackers = dlsym(t, "getSwiftTrackerInfo");
  *(void **)&p_state = dlsym(t, "GetSwiftState");
  *(void **)&p_body = dlsym(t, "GetBodyTrackingData");
  *(void **)&p_start = dlsym(t, "SetBodyTrackingMode");
  *(void **)&p_hand = dlsym(t, "GetHandStateWithParam");
  *(void **)&p_one = dlsym(t, "getBodyTrackerData");
  *(void **)&p_set = dlsym(t, "setSwiftVersion");
  *(void **)&p_version = dlsym(t, "getSwiftVersion");
  if (!mt || !mc || !p_head || !p_keys || !p_status)
    return "This headset's system is too different from the one this app was made for (5.13.7).";
  if (!T) T = mt();
  if (!C) C = mc();
  return T && C ? NULL : "PICO's tracking service does not answer. Restart the headset.";
}

static int read_keys(int hand, n3l_keys *o, int *battery) {
  struct {
    pico_keys k;
    uint8_t guard[128];
  } r;

  memset(&r, 0, sizeof r);
  r.k.side = hand + 1;
  memset(o, 0, sizeof *o);
  o->stick_v = o->stick_h = 128;
  if (p_keys(C, &r) < 0) return 0;
  const pico_keys *s = &r.k;
  o->buttons = (uint8_t)((s->home == 1) * N3L_BTN_HOME | (s->app == 1) * N3L_BTN_APP | (s->ax == 1) * N3L_BTN_AX |
                         (s->by == 1) * N3L_BTN_BY | (s->grip == 1) * N3L_BTN_GRIP | (s->rocker == 1) * N3L_BTN_STICK |
                         (s->trigger == 1) * N3L_BTN_TRIGGER);
  o->touch = (uint8_t)((s->t_ax > 0) * N3L_TCH_AX | (s->t_by > 0) * N3L_TCH_BY | (s->t_rocker > 0) * N3L_TCH_STICK |
                       (s->t_trigger > 0) * N3L_TCH_TRIGGER | (s->t_thumbrest > 0) * N3L_TCH_THUMBREST);
  o->stick_v = s->rocker_v;
  o->stick_h = s->rocker_h;
  o->trigger = s->trigger_value;
  o->grip = s->grip_value;
  *battery = s->battery;
  return 1;
}

static int unit(const double *q) {
  double n = q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3];
  return n > 0.98 && n < 1.02;
}

// PICO's record of one hand: state (0 not seen) at 0, 26 joints of 40 bytes from 0x20 (flags, turn, place, radius), the
// pointing ray's turn and start at 0x44C, two times in seconds at 0x488: what the hand is predicted for, and the camera
// picture it comes from.
static void send_hands(int s, const struct sockaddr_in *pc, const n3w_data *d, int64_t now) {
  static union {
    uint8_t b[0x498];
    uint8_t room[0x800];
  } r;

  static double picture;
  static int64_t picture_at;
  static uint16_t seq;
  n3w_hands o;
  memset(&o, 0, sizeof o);
  double when = 0, from = 0;
  for (int h = 0; h < 2; h++) {
    memset(&r, 0, sizeof r);
    const pico_hand_ask ask = {.hand = h, .frame = 1};
    if (p_hand(T, &ask, &r)) return;
    double t[2];
    memcpy(t, r.b + 0x488, 16);
    if (t[1] > from) from = t[1];
    when = t[0];
    n3w_hand *k = &o.hand[h];
    memcpy(&k->state, r.b, 2);
    if (!(k->state & 1)) continue;
    float w[3];
    memcpy(w, r.b + 0x20 + 40 + 24, 12);
    int good = 1;
    for (int j = 0; j < 26; j++) {
      float p[3];
      memcpy(p, r.b + 0x20 + 40 * j + 24, 12);
      for (int i = 0; i < 3; i++) {
        float m = (p[i] - w[i]) * 10000;
        if (!(fabsf(m) < 5000)) {
          good = 0;
          m = 0;
        }
        k->joint[j][i] = (int16_t)lrintf(m);
      }
    }
    for (int j = 0; j < 26; j++) {
      float q[4];
      memcpy(q, r.b + 0x20 + 40 * j + 8, 16);
      double n = sqrt((double)q[0] * q[0] + q[1] * q[1] + q[2] * q[2] + q[3] * q[3]);
      if (!(n > 0.9 && n < 1.1))
        good = 0;
      else
        for (int i = 0; i < 4; i++) k->turn[j][i] = (int16_t)lrint(q[i] / n * 32767);
    }
    float a[7];
    memcpy(a, r.b + 0x44C, 28);
    double n = sqrt((double)a[0] * a[0] + a[1] * a[1] + a[2] * a[2] + a[3] * a[3]);
    int ray = n > 0.9 && n < 1.1;
    for (int i = 0; i < 3; i++)
      if (!(fabsf(a[4 + i] - w[i]) < 1)) ray = 0;
    if (ray) {
      for (int i = 0; i < 3; i++) k->aim[i] = (int16_t)lrintf((a[4 + i] - w[i]) * 10000);
      for (int i = 0; i < 4; i++) k->aim_turn[i] = (int16_t)lrint(a[i] / n * 32767);
    }
    memcpy(k->wrist, w, 12);
    k->seen = (uint8_t)good;
  }
  if (from != picture) {
    picture = from;
    picture_at = now;
  }
  if (from <= 0 || now - picture_at > 250000000LL)
    return; // no new camera pictures: hand tracking rests, the controllers are in use
  double ahead = when - now * 1e-9;
  o.ahead_us = fabs(ahead) < 0.2 ? (int32_t)(ahead * 1e6) : 0;
  o.h = d->h;
  o.h.type = N3W_HANDS;
  o.h.zero = 0;
  o.seq = ++seq;
  o.t_us = d->t_us;
  o.head = d->head;
  sendto(s, &o, sizeof o, 0, (const struct sockaddr *)pc, sizeof *pc);
}

// Motion Trackers fixed to objects. PICO's service gives their places only in its Object Tracking Mode, which the
// wearer turns on in PICO's tracker app. In the body mode the same call gives metres close to 0, in the object mode
// millimetres. Its first answer is in the headset's fixed room, as the head we send; the second one moves with every
// recentring.
static int g_ask_objects;

// how many have a place
static int send_objects(int s, const struct sockaddr_in *pc, const n3w_data *d, const pico_tracker *list, int64_t now) {
  static uint16_t seq;
  static int64_t far_at[N3W_MAX_OBJECTS];
  n3w_objects o;
  memset(&o, 0, sizeof o);
  int any = 0, placed = 0;
  for (int k = 0; k < N3W_MAX_OBJECTS; k++) {
    size_t l = strnlen(list[k].serial, sizeof list[k].serial);
    if (list[k].online != 1 || !l) {
      far_at[k] = 0;
      continue;
    }
    n3w_object *x = &o.o[k];
    uint32_t id = 2166136261u;
    for (size_t i = 0; i < l; i++)
      id = (id ^ (uint8_t)list[k].serial[i]) * 16777619u; // no serial numbers over the network and into logs
    x->id = id ? id : 1;
    x->battery = (uint8_t)(list[k].battery > 10 ? 100 : list[k].battery * 10);
    any = 1;
    cpp_string n;
    memset(&n, 0, sizeof n);
    memcpy(n.text, list[k].serial, l);
    n.twice = (uint8_t)(l * 2);

    union {
      pico_object o;
      uint8_t room[2048];
    } a, b;

    memset(&a, 0, sizeof a);
    memset(&b, 0, sizeof b);
    if (p_one(T, &n, now, &a.o, &b.o) || !unit(a.o.q)) continue;
    double far = fmax(fabs(a.o.p[0]), fmax(fabs(a.o.p[1]), fabs(a.o.p[2])));
    if (!(far < 50000)) continue;
    if (far >= 10) far_at[k] = now;
    if (!far_at[k] || now - far_at[k] > 1000000000LL) continue; // not in the object mode
    for (int i = 0; i < 3; i++) x->pose.p[i] = (float)(a.o.p[i] / 1000);
    for (int i = 0; i < 4; i++) x->pose.q[i] = (float)a.o.q[i];
    x->status = a.o.status;
    x->confidence = a.o.confidence;
    x->seen = a.o.status == 2 ? 2 : 1;
    placed++;
  }
  if (any && pc) {
    o.h = d->h;
    o.h.type = N3W_OBJECTS;
    o.h.zero = 0;
    o.seq = ++seq;
    o.t_us = d->t_us;
    sendto(s, &o, sizeof o, 0, (const struct sockaddr *)pc, sizeof *pc);
  }
  return placed;
}

static volatile int g_dp, g_window;

JNIEXPORT jboolean JNICALL Java_io_github_gmolargey_n3ldp_Link_dp(JNIEnv *e, jclass c) {
  (void)e;
  (void)c;
  return g_dp != 0;
}

JNIEXPORT void JNICALL Java_io_github_gmolargey_n3ldp_Link_window(JNIEnv *e, jclass c, jboolean on) {
  (void)e;
  (void)c;
  g_window = on;
}

JNIEXPORT void JNICALL Java_io_github_gmolargey_n3ldp_Link_end(JNIEnv *e, jclass c) {
  (void)e;
  (void)c;
  g_stop = 1;
}

JNIEXPORT void JNICALL Java_io_github_gmolargey_n3ldp_Link_trackers(JNIEnv *e, jclass c, jint what) {
  (void)e;
  (void)c;
  g_trackers = what;
}

JNIEXPORT jstring JNICALL Java_io_github_gmolargey_n3ldp_Link_problem(JNIEnv *e, jclass c) {
  (void)c;
  char s[sizeof g_problem];
  pthread_mutex_lock(&g_lock);
  strcpy(s, g_problem);
  pthread_mutex_unlock(&g_lock);
  return (*e)->NewStringUTF(e, s);
}

// 0 cable, 1 PICO Link's Auto-Start, 2 PC found, 3 its address, 4..6 left: on, touch bits, battery, 7..9 right, 10
// trackers, 11 calibrated, 12 body tracking arrives, 13 packets a second, 14 packets that failed, 15 trackers on
// objects that have a place, 16 PICO's tracker version: 1 old DK ones, 2 new ones, 0 unknown
JNIEXPORT jintArray JNICALL Java_io_github_gmolargey_n3ldp_Link_state(JNIEnv *e, jclass c) {
  (void)c;
  jint v[17];
  pthread_mutex_lock(&g_lock);
  memcpy(v, g_state, sizeof v);
  pthread_mutex_unlock(&g_lock);
  jintArray a = (*e)->NewIntArray(e, 17);
  if (a) (*e)->SetIntArrayRegion(e, a, 0, 17, v);
  return a;
}

// Changes between old DK trackers (1) and new ones (2). PICO's app has hidden this choice, its service still has it. 1
// done, 2 new trackers are still paired, 3 refused, 4 this system has no such choice
JNIEXPORT jint JNICALL Java_io_github_gmolargey_n3ldp_Link_version(JNIEnv *e, jclass c, jint want) {
  (void)e;
  (void)c;
  if (!T || !p_set || !p_version || (want != 1 && want != 2)) return 4;
  int was = p_version(T);
  if (was == want) return 1;

  union {
    pico_tracker t[3];
    uint8_t room[1024];
  } r;

  memset(&r, 0, sizeof r);
  if (was == 2 && p_trackers && !p_trackers(T, &r))
    for (int k = 0; k < 3; k++)
      if (r.t[k].bound == 1) return 2;
  p_set(T, want);
  return p_version(T) == want ? 1 : 3;
}

JNIEXPORT void JNICALL Java_io_github_gmolargey_n3ldp_Link_run(JNIEnv *env, jclass cls) {
  (void)env;
  (void)cls;
  g_stop = 0;
  const char *bad;
  while ((bad = load()) && !g_stop) {
    say(bad);
    for (int i = 0; i < 20 && !g_stop; i++) usleep(100000);
  }
  int s = socket(AF_INET, SOCK_DGRAM | SOCK_NONBLOCK | SOCK_CLOEXEC, 0);
  struct sockaddr_in me = {.sin_family = AF_INET, .sin_port = htons(N3W_PORT)}, pc = {0};
  int one = 1;
  setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
  int tos = 0xB8;
  setsockopt(s, IPPROTO_IP, IP_TOS, &tos, sizeof tos); // sent before downloads
  while (!g_stop && bind(s, (struct sockaddr *)&me, sizeof me)) {
    say("The network port is in use. Trying again.");
    sleep(1);
  }

  say("");

  static struct {
    pico_joint j[N3W_JOINTS];
    uint8_t guard[1024];
  } body;

  n3w_data d;
  memset(&d, 0, sizeof d);
  static pico_tracker list[N3W_MAX_OBJECTS];
  int placed = 0, version = 0;
  uint32_t number = 0;
  static n3w_pose still[N3W_JOINTS];
  int64_t still_at = 0, heard = 0, slow = 0, told = 0, dp_at = 0, next = ns();
  int dp = 0, autos = 0, on = 0, trackers = 0, calibrated = 0, has_body = 0, con[2] = {0}, battery[2] = {0}, sent = 0,
      rate = 0, failed = 0;
  int64_t rate_at = next;
  while (!g_stop) {
    int64_t now = ns();
    for (int k = 0; k < 16; k++) { // who asks?
      n3w_hello q;
      struct sockaddr_in a;
      socklen_t l = sizeof a;
      ssize_t n = recvfrom(s, &q, sizeof q, 0, (struct sockaddr *)&a, &l);
      if (n < 0) break;
      if (n != sizeof q || q.h.magic != N3W_MAGIC || q.h.version != N3W_VERSION || q.h.type != N3W_HELLO ||
          !home_network(a.sin_addr.s_addr))
        continue;
      int same = a.sin_addr.s_addr == pc.sin_addr.s_addr;
      if (!same && heard && now - heard < 3000000000LL) continue; // one PC at a time
      pc = a;
      number = q.h.number;
      heard = now;
      g_hands = q.hands == 1;
      g_ask_objects = q.objects == 1;
    }
    if (now - slow > 500000000LL) { // twice a second: what changes rarely
      slow = now;
      autos = auto_start();
      g_dp = dp = in_dp();
      if (dp) dp_at = now;
      int32_t st[256] = {0};
      // PICO writes two 0x30 byte entries
      if (p_status(C, st) >= 0) {
        con[0] = st[0] == 1;
        con[1] = st[12] == 1;
      }
      if (p_trackers && p_state && p_body && p_start) {
        union {
          pico_tracker t[3];
          uint8_t room[1024];
        } r;

        memset(&r, 0, sizeof r);
        int32_t w[64] = {0};
        version = p_version ? p_version(T) : 0;
        if (p_trackers(T, &r) == 0) {
          trackers = 0;
          for (int k = 0; k < 3; k++) trackers += r.t[k].online == 1;
          memcpy(list, r.t, sizeof list);
        } else if (version == 1) {
          // the old ones are in no list
          trackers = 0;
          memset(list, 0, sizeof list);
        }
        if (p_state(T, w) == 0) {
          calibrated = w[0] == 1;
          d.h.zero = (uint16_t)((w[0] & 15) | (w[1] & 15) << 4 | (w[2] & 15) << 8 | (w[3] & 15) << 12);
        }
        // Runs only while it can be used, as it takes the trackers' battery. PICO's service ends it by itself if this
        // app dies.
        int want = g_trackers == BODY && (trackers > 0 || (version == 1 && calibrated)) && dp_at &&
                   now - dp_at < 60000000000LL;
        if (want != on) {
          p_start(T, getpid(), want);
          on = want;
          if (!on) has_body = 0;
        }
      }
    }
    int peer = heard && now - heard < 3000000000LL, busy = peer && dp;
    d.h.magic = N3W_MAGIC;
    d.h.version = N3W_VERSION;
    d.h.type = N3W_DATA;
    d.h.number = number;
    d.flags = 0;
    d.trackers = (uint8_t)trackers;
    d.t_us = (uint64_t)now / 1000;
    for (int h = 0; h < 2; h++)
      if (con[h] && read_keys(h, &d.keys[h], &battery[h]))
        d.flags |= h ? N3W_F_RIGHT : N3W_F_LEFT;
      else
        memset(&d.keys[h], 0, sizeof d.keys[h]);
    if (busy) {
      pico_pose raw, room;
      memset(&raw, 0, sizeof raw);
      memset(&room, 0, sizeof room);
      if (p_head(T, now, &raw, &room) >= 0 && unit(room.q)) {
        d.flags |= N3W_F_HEAD;
        for (int i = 0; i < 3; i++) d.head.p[i] = (float)room.p[i];
        for (int i = 0; i < 4; i++) d.head.q[i] = (float)room.q[i];
      }
      if (g_hands && p_hand && d.flags & N3W_F_HEAD) send_hands(s, &pc, &d, now);
      if (calibrated) d.flags |= N3W_F_CALIBRATED;
      if (on) {
        has_body = p_body(T, now, &body) == 0;
        int moved = 0;
        for (int k = 0; has_body && k < N3W_JOINTS; k++) {
          const pico_joint_pose *g = &body.j[k].global;
          if (!unit(g->q)) {
            has_body = 0;
            break;
          }
          for (int i = 0; i < 3; i++) {
            d.joint[k].p[i] = (float)g->p[i];
            if (fabs(g->p[i]) > 1e-6) moved = 1;
          }
          d.joint[k].q[0] = (float)g->q[3];
          for (int i = 0; i < 3; i++) d.joint[k].q[i + 1] = (float)g->q[i];
        }
        if (!moved) has_body = 0;
        // measured poses always tremble a little: exactly the same for a second means PICO has stopped measuring
        if (has_body) {
          if (memcmp(still, d.joint, sizeof still)) {
            memcpy(still, d.joint, sizeof still);
            still_at = now;
          } else if (now - still_at > 1000000000LL)
            has_body = 0;
        }
        if (has_body) d.flags |= N3W_F_BODY;
      }
      d.seq++;
      if (sendto(s, &d, d.flags & N3W_F_BODY ? sizeof d : (size_t)N3W_SHORT, 0, (struct sockaddr *)&pc, sizeof pc) > 0)
        sent++;
      else
        failed++;
    }
    placed = g_trackers == OBJECTS && p_one && trackers
                 ? busy || g_window ? send_objects(s, busy && g_ask_objects ? &pc : NULL, &d, list, now) : placed
                 : 0;
    if (now - rate_at > 1000000000LL) {
      rate = (int)(sent * 1000000000LL / (now - rate_at));
      sent = 0;
      rate_at = now;
    }
    if (now - told > 100000000LL) {
      told = now;
      int32_t v[17] = {dp,
                       autos,
                       peer,
                       (int32_t)pc.sin_addr.s_addr,
                       con[0],
                       d.keys[0].touch,
                       battery[0],
                       con[1],
                       d.keys[1].touch,
                       battery[1],
                       trackers,
                       calibrated,
                       has_body,
                       rate,
                       failed,
                       placed,
                       version};
      pthread_mutex_lock(&g_lock);
      memcpy(g_state, v, sizeof v);
      pthread_mutex_unlock(&g_lock);
    }
    next += busy ? 10000000 : dp || g_window ? 50000000 : 1000000000;
    int64_t left = next - ns(); // 100 times a second, hardly ever when there is nothing to do
    if (left > 0)
      usleep((useconds_t)(left / 1000));
    else
      next = ns();
  }
  if (on && p_start) p_start(T, getpid(), 0);
  close(s);
  g_dp = 0;
}
