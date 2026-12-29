/* Movement, camera and weapon handling, ported line for line from the browser game. No PS Vita code in here. */
#ifndef GAME_H
#define GAME_H
typedef struct { float m[16]; } Mat;                 /* column major, like the browser game */
typedef struct { float mx, my, lx, ly; int fire, aim, slide; } Pad;
typedef struct {
  float x, z, yaw, pitch, cy, cp, velX, velZ, bob, aimK, runK, flash, hurt, time, fov, roll, blur[2];
  float eye[3];
  int ammo, res, night, chest;
  Mat cam, view, gun, slide, mag, handR, armR, handL, armL;
  float flashPos[3];
} Game;
extern Game G;
Mat mmul(Mat a, Mat b);
Mat mT(float x, float y, float z);
Mat mRX(float a); Mat mRY(float a); Mat mRZ(float a);
Mat mpersp(float fov, float aspect, float n, float f);
void mxp(const Mat *m, const float *p, float *out);  /* transform a point */
void game_reset(void);
void game_step(const Pad *pad, float dt);            /* player movement, then camera and gun */
#endif
