// Wire format shared by the headset helper (C) and the SteamVR driver (C++).
//
// Every report of the Neo 3 Link's USB HID device (2D40:0016) on the DisplayPort cable is 64 bytes: a fixed 0xAA report
// id followed by a 63 byte payload. payload[1] >> 5 is the packet type. PICO's own service uses types 0..4; its PC
// driver ignores 5..7, so the packets below can share the link with it.
#pragma once
#include <math.h>
#include <stdint.h>
#include <string.h>

#define N3L_REPORT_ID 0xAA
#define N3L_REPORT_SIZE 64
#define N3L_PAYLOAD 63
#define N3L_MAGIC 0xB1 /* payload[0] of helper packets; low nibble is the protocol version */

enum {
  N3L_T_HEAD = 0,
  N3L_T_LEFT = 1,
  N3L_T_RIGHT = 2,
  N3L_T_AXIS = 3,
  N3L_T_BOUNDARY = 4, /* PICO */
  N3L_T_X_HEAD = 5,
  N3L_T_X_CTRL = 6,
  N3L_T_X_INFO = 7
}; /* helper */

enum {
  N3L_BTN_HOME = 1,
  N3L_BTN_APP = 2,
  N3L_BTN_AX = 4,
  N3L_BTN_BY = 8,
  N3L_BTN_GRIP = 16,
  N3L_BTN_STICK = 32,
  N3L_BTN_TRIGGER = 64
};

enum { N3L_TCH_AX = 1, N3L_TCH_BY = 2, N3L_TCH_STICK = 4, N3L_TCH_TRIGGER = 8, N3L_TCH_THUMBREST = 16 };

enum {
  N3L_F_HEAD_VALID = 1,
  N3L_F_LEFT = 2,
  N3L_F_RIGHT = 4, /* low bits of payload[1], X_HEAD and X_CTRL */
  N3L_F_SYSTEM = 8,
  N3L_F_SELECT = 16
}; /* X_HEAD: the headset's own PICO and select buttons are held */

typedef struct {
  float q[4]; /* w x y z */
  float p[3];
  float v[3];
  float w[3];
} n3l_pose;

// The headset reports the stick's up/down axis first (up = 255), then left/right (right = 255).
typedef struct {
  uint8_t buttons, touch, stick_v, stick_h, trigger, grip;
} n3l_keys;

typedef struct {
  uint8_t flags, seq;
  uint64_t t_us;
  n3l_pose head;
  n3l_keys keys[2];
  uint8_t battery[2];
  uint8_t buzz_no; /* number of the last vibration pulse played, 0 none */
} n3l_xhead;

typedef struct {
  uint8_t flags, seq;
  uint64_t t_us;
  n3l_pose c[2];
} n3l_xctrl;

typedef struct {
  uint8_t seq;
  float ipd_m;
  float axis_mm[4]; /* left xy, right xy */
  uint8_t buzz;     /* 1: the helper plays vibration, 2: and confirms it in buzz_no */
  uint16_t buzzed;  /* pulses played */
  uint8_t worn;     /* 0 unknown, 1 no, 2 yes */
} n3l_xinfo;

// PC to headset, vibration: PICO's layout (type 1, seconds, Hz, strength 0..1, hand) plus a pulse number in byte 1,
// which PICO ignores. PICO's service only plays it while its own stream runs (request 1), which must stay off. The
// helper listens on the same device, and the kernel hands every packet to just one of the readers, often PICO's
// service. So a pulse is repeated until the helper confirms its number (1..255) in the next head packet; repeats of a
// number already played are ignored. Requests to PICO's service go out twice.
enum { N3L_CMD_REQUEST = 0, N3L_CMD_BUZZ = 1 };

typedef struct {
  uint8_t no, hand;
  float seconds, hz, strength;
} n3l_buzz;

static inline void n3l_put16(uint8_t *b, float v) {
  float r = v < 0 ? v - 0.5f : v + 0.5f;
  int32_t i = r != r ? 0 : r > 32767.f ? 32767 : r < -32767.f ? -32767 : (int32_t)r;
  b[0] = (uint8_t)i;
  b[1] = (uint8_t)(i >> 8);
}

static inline float n3l_get16(const uint8_t *b) { return (float)(int16_t)(b[0] | b[1] << 8); }

static inline void n3l_put24(uint8_t *b, float v) {
  float r = v < 0 ? v - 0.5f : v + 0.5f;
  int32_t i = r != r ? 0 : r > 8388607.f ? 8388607 : r < -8388607.f ? -8388607 : (int32_t)r;
  b[0] = (uint8_t)i;
  b[1] = (uint8_t)(i >> 8);
  b[2] = (uint8_t)(i >> 16);
}

static inline float n3l_get24(const uint8_t *b) {
  int32_t i = b[0] | b[1] << 8 | b[2] << 16;
  if (i & 0x800000) i -= 0x1000000;
  return (float)i;
}

static inline void n3l_put_t(uint8_t *b, uint64_t t) {
  for (int i = 0; i < 6; i++) b[i] = (uint8_t)(t >> (8 * i));
}

static inline uint64_t n3l_get_t(const uint8_t *b) {
  uint64_t t = 0;
  for (int i = 0; i < 6; i++) t |= (uint64_t)b[i] << (8 * i);
  return t;
}

/* Unit quaternion in 6 bytes: index of the largest component plus the other three at 15 bits. */
static inline void n3l_put_quat(uint8_t *b, const float q[4]) {
  int m = 0;
  for (int i = 1; i < 4; i++)
    if (fabsf(q[i]) > fabsf(q[m])) m = i;
  float s = q[m] < 0 ? -1.f : 1.f;
  uint64_t bits = (uint64_t)m;
  for (int i = 0, k = 0; i < 4; i++) {
    if (i == m) continue;
    float n = (s * q[i] * 1.41421356f + 1.f) * 16383.f + 0.5f;
    uint32_t u = n != n || n < 0 ? 0 : n > 32766.f ? 32766u : (uint32_t)n;
    bits |= (uint64_t)u << (2 + 15 * k++);
  }
  for (int i = 0; i < 6; i++) b[i] = (uint8_t)(bits >> (8 * i));
}

static inline void n3l_get_quat(const uint8_t *b, float q[4]) {
  uint64_t bits = 0;
  for (int i = 0; i < 6; i++) bits |= (uint64_t)b[i] << (8 * i);
  int m = (int)(bits & 3);
  float sum = 0;
  for (int i = 0, k = 0; i < 4; i++) {
    if (i == m) continue;
    q[i] = ((float)(bits >> (2 + 15 * k++) & 0x7FFF) / 16383.f - 1.f) * 0.70710678f;
    sum += q[i] * q[i];
  }
  q[m] = sqrtf(sum < 1.f ? 1.f - sum : 0.f);
}

static inline void n3l_put_keys(uint8_t *b, const n3l_keys *k) { memcpy(b, k, 6); }

static inline void n3l_pack_xhead(uint8_t b[N3L_PAYLOAD], const n3l_xhead *s) {
  memset(b, 0, N3L_PAYLOAD);
  b[0] = N3L_MAGIC;
  b[1] = (uint8_t)(N3L_T_X_HEAD << 5 | (s->flags & 31));
  b[2] = s->seq;
  n3l_put_t(b + 3, s->t_us);
  memcpy(b + 9, s->head.q, 16);
  memcpy(b + 25, s->head.p, 12);
  for (int i = 0; i < 3; i++) {
    n3l_put16(b + 37 + 2 * i, s->head.v[i] * 1000.f);
    n3l_put16(b + 43 + 2 * i, s->head.w[i] * 1000.f);
  }
  n3l_put_keys(b + 49, &s->keys[0]);
  n3l_put_keys(b + 55, &s->keys[1]);
  b[61] = (uint8_t)((s->battery[0] & 15) | s->battery[1] << 4);
  b[62] = s->buzz_no;
}

static inline void n3l_unpack_xhead(const uint8_t b[N3L_PAYLOAD], n3l_xhead *s) {
  s->flags = b[1] & 31;
  s->seq = b[2];
  s->t_us = n3l_get_t(b + 3);
  memcpy(s->head.q, b + 9, 16);
  memcpy(s->head.p, b + 25, 12);
  for (int i = 0; i < 3; i++) {
    s->head.v[i] = n3l_get16(b + 37 + 2 * i) / 1000.f;
    s->head.w[i] = n3l_get16(b + 43 + 2 * i) / 1000.f;
  }
  memcpy(&s->keys[0], b + 49, 6);
  memcpy(&s->keys[1], b + 55, 6);
  s->battery[0] = b[61] & 15;
  s->battery[1] = b[61] >> 4;
  s->buzz_no = b[62];
}

static inline void n3l_pack_xctrl(uint8_t b[N3L_PAYLOAD], const n3l_xctrl *s) {
  memset(b, 0, N3L_PAYLOAD);
  b[0] = N3L_MAGIC;
  b[1] = (uint8_t)(N3L_T_X_CTRL << 5 | (s->flags & 31));
  b[2] = s->seq;
  n3l_put_t(b + 3, s->t_us);
  for (int h = 0; h < 2; h++) {
    uint8_t *o = b + 9 + 27 * h;
    const n3l_pose *c = &s->c[h];
    n3l_put_quat(o, c->q);
    for (int i = 0; i < 3; i++) {
      n3l_put24(o + 6 + 3 * i, c->p[i] * 1e5f);
      n3l_put16(o + 15 + 2 * i, c->v[i] * 1000.f);
      n3l_put16(o + 21 + 2 * i, c->w[i] * 500.f);
    }
  }
}

static inline void n3l_unpack_xctrl(const uint8_t b[N3L_PAYLOAD], n3l_xctrl *s) {
  s->flags = b[1] & 31;
  s->seq = b[2];
  s->t_us = n3l_get_t(b + 3);
  for (int h = 0; h < 2; h++) {
    const uint8_t *o = b + 9 + 27 * h;
    n3l_pose *c = &s->c[h];
    n3l_get_quat(o, c->q);
    for (int i = 0; i < 3; i++) {
      c->p[i] = n3l_get24(o + 6 + 3 * i) / 1e5f;
      c->v[i] = n3l_get16(o + 15 + 2 * i) / 1000.f;
      c->w[i] = n3l_get16(o + 21 + 2 * i) / 500.f;
    }
  }
}

static inline void n3l_pack_xinfo(uint8_t b[N3L_PAYLOAD], const n3l_xinfo *s) {
  memset(b, 0, N3L_PAYLOAD);
  b[0] = N3L_MAGIC;
  b[1] = N3L_T_X_INFO << 5;
  b[2] = s->seq;
  memcpy(b + 3, &s->ipd_m, 4);
  memcpy(b + 7, s->axis_mm, 16);
  b[23] = s->buzz;
  b[24] = (uint8_t)s->buzzed;
  b[25] = (uint8_t)(s->buzzed >> 8);
  b[26] = s->worn;
}

static inline void n3l_unpack_xinfo(const uint8_t b[N3L_PAYLOAD], n3l_xinfo *s) {
  s->seq = b[2];
  memcpy(&s->ipd_m, b + 3, 4);
  memcpy(s->axis_mm, b + 7, 16);
  s->buzz = b[23];
  s->buzzed = (uint16_t)(b[24] | b[25] << 8);
  s->worn = b[26];
}

static inline void n3l_pack_buzz(uint8_t b[20], const n3l_buzz *s) {
  memset(b, 0, 20);
  b[0] = N3L_CMD_BUZZ;
  b[1] = s->no;
  b[16] = s->hand;
  memcpy(b + 4, &s->seconds, 4);
  memcpy(b + 8, &s->hz, 4);
  memcpy(b + 12, &s->strength, 4);
}

static inline int n3l_unpack_buzz(const uint8_t *b, n3l_buzz *s) {
  if (b[0] != N3L_CMD_BUZZ || b[16] > 1) return 0;
  s->no = b[1];
  s->hand = b[16];
  memcpy(&s->seconds, b + 4, 4);
  memcpy(&s->hz, b + 8, 4);
  memcpy(&s->strength, b + 12, 4);
  return s->seconds > 0 && s->seconds <= 10 && s->strength >= 0 && s->strength <= 1;
}
