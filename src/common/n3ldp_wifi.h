// Format between the headset app (no root needed) and the SteamVR driver, over the home network.
//
// The driver asks: a hello every second, to every network the PC is on until a headset answers, then only to that
// headset. The app sends its data to whoever asked last, at most 3 seconds after the last hello, and only while its
// headset is in DisplayPort mode. The driver takes only packets that repeat the number from its own hello. Little
// endian, packed.
#pragma once
#include <stdint.h>
#include "n3ldp_protocol.h"

#define N3W_PORT 27990
#define N3W_MAGIC 0x57334C4Eu /* "NL3W" */
#define N3W_VERSION 1
#define N3W_JOINTS 24

enum {
  N3W_HELLO = 1,
  N3W_DATA = 2,
  N3W_HANDS = 3 /* only if the hello asks for it, and only while PICO tracks bare hands */,
  N3W_OBJECTS = 4 /* only if the hello asks for it, and only in PICO's Object Tracking Mode */
};

enum {
  N3W_F_LEFT = 1,
  N3W_F_RIGHT = 2,
  N3W_F_HEAD = 4,
  N3W_F_BODY = 8,
  N3W_F_CALIBRATED = 16,
  N3W_F_SYSTEM = 32,
  N3W_F_SELECT = 64 /* the headset's own PICO and select buttons are held */
};

// Joint numbers as in PICO's SDK. All poses in metres in the headset's own room, the head in the same one, so the
// driver can line them up.
enum {
  N3W_J_HIPS = 0,
  N3W_J_KNEE_L = 4,
  N3W_J_KNEE_R = 5,
  N3W_J_ANKLE_L = 7,
  N3W_J_ANKLE_R = 8,
  N3W_J_CHEST = 9,
  N3W_J_ELBOW_L = 18,
  N3W_J_ELBOW_R = 19
};

#pragma pack(push, 1)

typedef struct {
  uint32_t magic;
  uint8_t version, type;
  // in data packets PICO's calibration state, reason, body state, reason (4 bits each, only for the log)
  uint16_t zero;
  uint32_t number;
} n3w_head;

typedef struct {
  n3w_head h;
  uint8_t hands /* 1: send bare hands too */, objects /* 1: and Motion Trackers on objects */, pad[18];
} n3w_hello;

typedef struct {
  float p[3];
  float q[4]; /* w x y z */
} n3w_pose;

typedef struct {
  n3w_head h;
  uint8_t flags, trackers;
  uint16_t seq;
  uint64_t t_us;
  n3l_keys keys[2];
  n3w_pose head;
  n3w_pose joint[N3W_JOINTS]; /* only with N3W_F_BODY */
} n3w_data;

// joint: OpenXR's 26, tenths of a millimetre from the wrist, turn: x y z w times 32767. aim: PICO's own pointing ray
// (from the shoulder through the hand), place as the joints, all zero if there is none. t_us is when it was sent,
// ahead_us how much later the hands are meant for (PICO predicts them).
typedef struct {
  uint8_t seen, pad;
  uint16_t state;
  float wrist[3];
  int16_t joint[26][3], turn[26][4], aim[3], aim_turn[4];
} n3w_hand;

typedef struct {
  n3w_head h;
  uint16_t seq, zero;
  uint64_t t_us;
  int32_t ahead_us;
  n3w_pose head;
  n3w_hand hand[2];
} n3w_hands;

// A Motion Tracker on an object. id: made from its serial number, always the same for the same tracker. seen: 0 no
// place, 1 yes, 2 the cameras do not see it: PICO holds its place and only turns it. battery in percent. Same room as
// the head in n3w_data.
typedef struct {
  uint32_t id;
  uint8_t seen, status, confidence, battery;
  n3w_pose pose;
} n3w_object;

#define N3W_MAX_OBJECTS 3

typedef struct {
  n3w_head h;
  uint16_t seq, zero;
  uint64_t t_us;
  n3w_object o[N3W_MAX_OBJECTS];
} n3w_objects;

#pragma pack(pop)
#define N3W_SHORT ((int)(sizeof(n3w_data) - sizeof(n3w_pose) * N3W_JOINTS)) /* size without the joints */
