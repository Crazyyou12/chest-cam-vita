/* The game itself: movement, camera, weapon, zombies. Ported from the browser game. No PS Vita code in here. */
#ifndef GAME_H
#define GAME_H
#include "sounds.h"
typedef struct { float m[16]; } Mat;                 /* column major, like the browser game */
typedef struct { float mx, my, lx, ly; int fire, aim, slide, reload, use, swap, light; } Pad;
enum { SC_HUB, SC_PLAY, SC_DYING, SC_OVER, SC_OUT };   /* SC_OUT: extracted from DMZ */
enum { MODE_ROUNDS, MODE_DMZ };
enum { Z_WALKER, Z_RUNNER, Z_BRUTE };
enum { HAND_WRAP, HAND_MAG, HAND_SLAP, HAND_PINCH, HAND_UNDER };
enum { GUN_CARBINE, GUN_SMG, GUN_SHOTGUN, GUN_MARKSMAN, GUN_PISTOL, GUN_REVOLVER };
#define NPRIMARY 4            /* the first four are primaries, the last two sidearms */
enum { ATT_SIGHT, ATT_MUZZLE, ATT_UNDER, ATT_MAG };
enum { MAG_OWN, MAG_SHELL, MAG_LOADER };   /* what is in the free hand */
enum { LOOSE_MAG, LOOSE_CASE, LOOSE_SHELL, LOOSE_LOADER };
#define MAXL 24
typedef struct { int prim, side, att[6][4]; } Loadout;
typedef struct { int id, ammo, res, light; } Weapon;
typedef struct { Mat m; int kind, gun; } Drop;
enum { PART_HIPS, PART_TORSO, PART_HEAD, PART_UPPER_L, PART_FORE_L, PART_UPPER_R, PART_FORE_R, PART_THIGH_L, PART_SHIN_L, PART_THIGH_R, PART_SHIN_R, PARTS };
#define MAXZ 40
#define MAXP 160
#define MAXD 60
#define MAXK 16
#define STATIONS 5   /* rounds, hardcore, day or night, DMZ, gun bench */
#define MAXC 18
#define EXFIL_TIME 30.0f
typedef struct { int used, type, model, limp, struck, alert; float x, z, yaw, hp, speed, r, h, hr, dead, walk, move, flinch, atk, headTilt, groan, gone, seed, fall, wander, head[3]; } Zombie;
typedef struct { float x, z; int open; } Crate;
typedef struct { float p[3], v[3], c[4], s, life, max; int add; } Part;
typedef struct { float p[3], n[3], s; int blood; } Decal;
typedef struct { int kind; float x, z, life; } Pickup;   /* kind 0 ammo, 1 medkit */

typedef struct {
  float x, z, yaw, pitch, cy, cp, velX, velZ, bob, aimK, runK, flash, hurt, time, fov, roll, blur[2], hp, dieT, safeT;
  float eye[3], flashPos[3], flashSize, scoped, torch, laser[3];
  int laserOn, slot, nloose, magKind;
  Weapon w[2]; Loadout load; float sens, shakeAmt; Drop drop[MAXL];
  int scene, night, chest, hard, round, toSpawn, score, kills, shots, hits, alive;
  Mat cam, view, gun, slide, mag, cyl, pump, handR, armR, handL, armL;
  int handStyle, magVis, station;             /* station: the hub choice you are standing at, or -1 */
  char msg[64]; float msgT;
  int mode, level, loot, stash, banked, ncrates, crate;   /* crate: the one in reach, or -1. banked: the stash needs saving */
  Crate crates[MAXC]; float search, exfil, exitX, exitZ;
  Zombie zed[MAXZ]; Part parts[MAXP]; int nparts; Decal decals[MAXD]; int ndecals, decalAt; Pickup pk[MAXK];
} Game;
extern Game G;
extern const float STATION_AT[STATIONS][2];

/* supplied by the platform */
void plat_sound(int id, float vol, float rate, const float *at, float wait);   /* at: x,z in the world, or NULL */

Mat mmul(Mat a, Mat b);
Mat mT(float x, float y, float z);
Mat mRX(float a); Mat mRY(float a); Mat mRZ(float a); Mat mS(float s);
Mat mpersp(float fov, float aspect, float n, float f);
void mxp(const Mat *m, const float *p, float *out);  /* transform a point */
int sees(float ax, float az, float bx, float bz);
void game_defaults(void);                            /* first start: settings and guns */
void game_rearm(void);                               /* after changing guns: take the new ones, fully loaded */
int gun_cap(int id);
void game_hub(void);                                 /* the safe room where you choose */
void game_zombies(void);                             /* start a run of rounds */
void game_dmz(void);                                 /* go in, loot, get out */
void game_step(const Pad *pad, float dt);
void zombie_pose(const Zombie *a, Mat out[PARTS]);
#endif
