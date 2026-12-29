#include <math.h>
#include <string.h>
#include "game.h"
#include "level.h"

#define C 3.0f
#define N 16
Game G;

static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float lerpf(float a, float b, float t) { return a + (b - a)*t; }
static float smooth(float v) { v = clampf(v, 0, 1); return v*v*(3 - 2*v); }
static unsigned seed = 7;
static float frand(float a, float b) { seed = seed*1103515245u + 12345u; return a + (b - a)*((seed >> 8) & 0xffff)/65535.0f; }

Mat mmul(Mat a, Mat b) { Mat o; for (int c = 0; c < 4; c++) for (int r = 0; r < 4; r++) o.m[c*4+r] = a.m[r]*b.m[c*4] + a.m[r+4]*b.m[c*4+1] + a.m[r+8]*b.m[c*4+2] + a.m[r+12]*b.m[c*4+3]; return o; }
Mat mT(float x, float y, float z) { Mat o = {{1,0,0,0, 0,1,0,0, 0,0,1,0, x,y,z,1}}; return o; }
Mat mRX(float a) { float c = cosf(a), s = sinf(a); Mat o = {{1,0,0,0, 0,c,s,0, 0,-s,c,0, 0,0,0,1}}; return o; }
Mat mRY(float a) { float c = cosf(a), s = sinf(a); Mat o = {{c,0,-s,0, 0,1,0,0, s,0,c,0, 0,0,0,1}}; return o; }
Mat mRZ(float a) { float c = cosf(a), s = sinf(a); Mat o = {{c,s,0,0, -s,c,0,0, 0,0,1,0, 0,0,0,1}}; return o; }
Mat mpersp(float fov, float a, float n, float f) { float t = 1/tanf(fov/2); Mat o = {{t/a,0,0,0, 0,t,0,0, 0,0,(f+n)/(n-f),-1, 0,0,2*f*n/(n-f),0}}; return o; }
void mxp(const Mat *m, const float *p, float *o) { for (int r = 0; r < 3; r++) o[r] = m->m[r]*p[0] + m->m[r+4]*p[1] + m->m[r+8]*p[2] + m->m[r+12]; }
#define CHAIN(a,b) a = mmul(a, b)

static float pendX, pendY, ax, ay, strafe, jolt, gz, gzv, gr, grv, msx, msvx, msy, msvy, msz, msvz, side, slideT, slideCd, slideK, slideDX, slideDZ, aimV, aimHold, cvy, cvp, tired, cool, offX[6], offV[6];
static int wasAim, wasSlide;

static void shake(float x, float y, float z) { msvx += x; msvy += y; msvz += z; }
static int wall(int i, int j) { return i < 0 || j < 0 || i >= N || j >= N || MAP[j][i] == '#'; }
static int solid(float x, float z) { return wall((int)floorf(x/C), (int)floorf(z/C)); }
static float sgn(float v) { return v > 0 ? 1.0f : v < 0 ? -1.0f : 0.0f; }
static void move(float dx, float dz, float r) {
  if (!solid(G.x + dx + sgn(dx)*r, G.z - r*.7f) && !solid(G.x + dx + sgn(dx)*r, G.z + r*.7f)) G.x += dx;
  if (!solid(G.x - r*.7f, G.z + dz + sgn(dz)*r) && !solid(G.x + r*.7f, G.z + dz + sgn(dz)*r)) G.z += dz;
  for (unsigned i = 0; i < sizeof PROPS/sizeof *PROPS; i++) {
    float ex = G.x - PROPS[i][0], ez = G.z - PROPS[i][1], d = hypotf(ex, ez), m = PROPS[i][2] + r;
    if (d < m && d > .001f) { float x = PROPS[i][0] + ex/d*m, z = PROPS[i][1] + ez/d*m; if (!solid(x, z)) { G.x = x; G.z = z; } }
  }
}

void game_reset(void) {
  memset(&G, 0, sizeof G);
  pendX = pendY = ax = ay = strafe = jolt = gz = gzv = gr = grv = msx = msvx = msy = msvy = msz = msvz = slideT = slideCd = slideK = aimV = aimHold = cvy = cvp = tired = cool = 0;
  side = 1; wasAim = wasSlide = 0; memset(offX, 0, sizeof offX); memset(offV, 0, sizeof offV);
  G.x = G.z = 4.5f; G.yaw = G.cy = 3.93f; G.ammo = GUN_MAG; G.res = GUN_RES; G.night = 1; G.chest = 1;
}

static void aim_angles(float *dy, float *dp) {
  float lagY = G.yaw - G.cy, lagP = G.pitch - G.cp, u = clampf(G.aimK, 0, 1), k = 1 - u*.5f;
  float f = u*(1 + tired*2.5f)*.7f, walk = fminf(1, hypotf(G.velX, G.velZ)/1.45f), t = G.time;
  *dy = (ax + lagY*.8f)*k + (sinf(t*1.15f)*.0045f + sinf(t*2.7f)*.0016f + sinf(G.bob)*.007f*walk)*f;
  *dp = (ay + lagP*.8f)*k + (sinf(t*1.75f)*.0038f + sinf(t*3.9f)*.0011f + fabsf(cosf(G.bob))*.006f*walk)*f;
}

static void try_fire(void) {
  if (cool > 0) return;
  if (G.ammo <= 0) { int take = G.res < GUN_MAG ? G.res : GUN_MAG; G.ammo = take; G.res -= take; if (!G.res) G.res = GUN_RES; cool = 2.3f; return; }
  G.ammo--; cool = GUN_RATE;
  float k = GUN_KICK*.72f*(G.aimK > .6f ? .75f : 1);
  G.flash = 1; gzv += fminf(k, 1.8f)*.8f; grv += fminf(k, 1.7f)*3.6f*(1 - G.aimK*.55f);
  G.pitch = clampf(G.pitch + k*.011f, -1.2f, 1.2f); G.yaw += frand(-.007f, .007f)*k; cvp += k*.45f; cvy += frand(-.25f, .25f)*k;
}

static void player(const Pad *pad, float dt) {
  int scoped = 0; (void)scoped;
  if (G.pitch > -9) { /* sticks, with the same squared response as a controller in the browser */
    float m = (pad->aim || aimHold > 0) ? .55f : 1;
    pendX += pad->lx*fabsf(pad->lx)*3.8f*dt*m; pendY += pad->ly*fabsf(pad->ly)*2.6f*dt*m;
  }
  if (pad->slide && !wasSlide && slideT <= 0 && slideCd <= 0) {
    float v = hypotf(G.velX, G.velZ);
    if (v >= 1.8f) { slideT = .9f; slideCd = 1.5f; slideDX = G.velX/v; slideDZ = G.velZ/v; shake(frand(-.4f,.4f), -.9f, .7f); }
  }
  wasSlide = pad->slide;
  float k = 1 - expf(-dt*24), dx = pendX*k, dy = pendY*k; pendX -= dx; pendY -= dy;
  aimHold = pad->fire ? .7f : fmaxf(0, aimHold - dt);
  int aiming = pad->aim || aimHold > 0;
  float lx = aiming ? .05f : .11f, ly = aiming ? .036f : .08f, back = expf(-dt*(aiming ? 6.5f : 3.2f));
  G.yaw -= dx*.85f; G.pitch = clampf(G.pitch - dy*.85f, -1.2f, 1.2f); ax = clampf(ax*back - dx*.3f, -lx, lx); ay = clampf(ay*back - dy*.3f, -ly, ly);
  float mx = pad->mx, my = pad->my, l = hypotf(mx, my); if (l > 1) { mx /= l; my /= l; }
  int run = my < -.96f && !aiming && !pad->fire;
  float sp = aiming ? 1.45f : run ? 4.6f : 2.6f, go = 1 - expf(-dt*9), s = sinf(G.yaw), c = cosf(G.yaw);
  G.velX += ((mx*c + my*s)*sp - G.velX)*go; G.velZ += ((my*c - mx*s)*sp - G.velZ)*go; strafe += (mx - strafe)*go; slideCd -= dt;
  if (slideT > 0) { slideT -= dt; float v = lerpf(2.2f, 7, fmaxf(0, slideT/.9f)); G.velX = slideDX*v; G.velZ = slideDZ*v; shake(frand(-1,1)*dt*2.5f, frand(-1,1)*dt*2, frand(-1,1)*dt*2); }
  move(G.velX*dt, G.velZ*dt, .34f);
  float speed = hypotf(G.velX, G.velZ); int foot = (int)floorf((G.bob - 2.356f)/3.14159265f);
  G.bob += dt*(speed > .3f && slideT <= 0 ? (run ? 11 : 4 + speed*1.25f) : 0);
  if (speed > .6f && slideT <= 0 && (int)floorf((G.bob - 2.356f)/3.14159265f) != foot) {
    jolt = fmaxf(jolt, run ? 1.7f : aiming ? .45f : 1); float f = run ? 1.8f : aiming ? .35f : 1; side = -side; shake(side*.12f*f, -.2f*f, side*.17f*f);
  }
  tired = clampf(tired + dt*(run ? .22f : -.1f), 0, 1);
  { float w = 13.5f, h = dt/4; for (int i = 0; i < 4; i++) { aimV += (((aiming?1:0) - G.aimK)*w*w - aimV*w*1.55f)*h; G.aimK = clampf(G.aimK + aimV*h, 0, 1.04f); } }
  if (aiming != wasAim) { wasAim = aiming; shake(frand(-.1f,.1f), aiming ? -.09f : .06f, aiming ? .16f : -.1f); }
  G.runK += ((run && slideT <= 0 ? 1 : 0) - G.runK)*fminf(1, dt*7);
  cool -= dt; if (pad->fire && G.runK < .5f) try_fire();
}

static void camera(float dt) {
  float T_ = G.time, oy = G.cy, op = G.cp;
  cvy += ((G.yaw - G.cy)*170 - cvy*19)*dt; G.cy += cvy*dt; cvp += ((G.pitch - G.cp)*170 - cvp*19)*dt; G.cp += cvp*dt; jolt *= powf(.004f, dt);
  gzv += (-280*gz - 24*gzv)*dt; gz += gzv*dt; grv += (-240*gr - 22*grv)*dt; gr += grv*dt;
  float speed = fminf(1.3f, hypotf(G.velX, G.velZ)/2.6f);
  slideK += ((slideT > .12f ? 1 : 0) - slideK)*fminf(1, dt*(slideT > .12f ? 11 : 6));
  float breathe = 1 + tired*3.5f;
  G.eye[0] = G.x + cosf(G.cy)*sinf(G.bob)*.045f*speed; G.eye[2] = G.z - sinf(G.cy)*sinf(G.bob)*.045f*speed;
  G.eye[1] = 1.4f - slideK*.68f + (sinf(G.bob*2)*.062f*speed - jolt*.026f) + sinf(T_*1.7f)*.008f*breathe;
  for (int i = 0; i < 3; i++) { float h = dt/3; msvx += (-150*msx - 11*msvx)*h; msx += msvx*h; msvy += (-170*msy - 12*msvy)*h; msy += msvy*h; msvz += (-120*msz - 9*msvz)*h; msz += msvz*h; }
  float aimK = G.aimK, lift = sinf(3.14159265f*clampf(aimK, 0, 1));
  float cpitch = G.cp + (sinf(T_*1.3f)*.006f + sinf(T_*3.1f)*.0025f - jolt*.013f + msy + sinf(T_*1.9f)*.006f*breathe) - lift*.012f + slideK*.05f;
  float cyaw = G.cy + (sinf(T_*.9f)*.006f + sinf(T_*2.3f)*.002f + sinf(G.bob)*.022f*speed + msx + sinf(T_*.7f)*.005f*breathe);
  float roll = msz + lift*.03f + slideK*.15f + sinf(G.bob)*.042f*speed + (G.yaw - G.cy)*.18f + clampf(cvy*.022f, -.08f, .08f) - strafe*.045f + sinf(T_*.6f)*.007f;
  G.roll = roll;
  G.cam = mT(G.eye[0], G.eye[1], G.eye[2]); CHAIN(G.cam, mRY(cyaw)); CHAIN(G.cam, mRX(cpitch)); CHAIN(G.cam, mRZ(roll));
  G.view = mRZ(-roll); CHAIN(G.view, mRX(-cpitch)); CHAIN(G.view, mRY(-cyaw)); CHAIN(G.view, mT(-G.eye[0], -G.eye[1], -G.eye[2]));
  G.blur[0] = clampf((G.cy - oy)*.22f, -.012f, .012f); G.blur[1] = clampf((G.cp - op)*-.22f, -.012f, .012f);

  /* the weapon has weight: it chases the pose on a spring */
  for (int step = 0; step < 3; step++) { float h = dt/3; for (int i = 0; i < 6; i++) { offV[i] += ((0 - offX[i])*520 - offV[i]*34)*h; offX[i] += offV[i]*h; } }
  float k = aimK, spd = fminf(1, hypotf(G.velX, G.velZ)/2.6f), sway = (1 - k*.8f)*.65f, asp = fminf(1, (960.0f/544.0f)/1.5f), runK = G.runK;
  float hip[3] = { GUN_HIP[0]*(.35f + asp*.65f), GUN_HIP[1], GUN_HIP[2] - (1 - asp)*.08f }, ads[3] = { 0, -GUN_SIGHT[0], -GUN_ADS - GUN_SIGHT[1] }, pos[3];
  for (int i = 0; i < 3; i++) pos[i] = lerpf(hip[i], ads[i], k) + offX[i];
  pos[0] += sinf(G.bob)*.013f*spd*sway + runK*-.035f - strafe*.006f*(1 - k) - ax*.06f*(1 - k);
  pos[1] += fabsf(cosf(G.bob))*.012f*spd*sway + sinf(T_*1.7f)*.0028f*sway - jolt*.006f*sway - runK*.035f + (G.pitch - G.cp)*.04f*(1 - k);
  pos[2] += gz + runK*.04f;
  float arc = sinf(3.14159265f*clampf(k, 0, 1)); pos[0] += arc*.028f; pos[1] -= arc*.022f; pos[2] += arc*.025f;
  pos[0] -= slideK*.015f*(1 - k); pos[1] += slideK*.012f*(1 - k);
  float dy, dp; aim_angles(&dy, &dp);
  float rx = dp + gr + offX[3] - runK*.28f + sinf(T_*1.2f)*.006f*sway, ry = dy + offX[4] + runK*.75f + (1 - k)*.03f;
  float rz = offX[5] + runK*.25f + arc*.3f + slideK*.38f*(1 - k) - ax*(.5f - k*.25f) + cvy*.02f*(1 - k) + sinf(G.bob)*.02f*spd*sway;
  float u = clampf(k, 0, 1);
  Mat pose = mRY(dy*u); CHAIN(pose, mRX(dp*u)); CHAIN(pose, mT(pos[0], pos[1], pos[2])); CHAIN(pose, mRY(ry - dy*u)); CHAIN(pose, mRX(rx - dp*u)); CHAIN(pose, mRZ(rz));

  G.gun = mmul(G.cam, pose); G.slide = G.gun; G.mag = mmul(G.gun, mT(GUN_WELL[0], GUN_WELL[1], GUN_WELL[2]));
  /* hands stay on the gun; each forearm pivots at its wrist */
  float p[3];
  G.handR = G.gun;
  mxp(&pose, GUN_WR, p); G.armR = mmul(G.cam, mT(p[0], p[1], p[2])); CHAIN(G.armR, mRY(ry*.3f)); CHAIN(G.armR, mRX(rx*.3f)); CHAIN(G.armR, mRZ(rz*.25f));
  Mat hm = mmul(pose, mT(GUN_LHAND[0], GUN_LHAND[1], GUN_LHAND[2]));
  G.handL = mmul(G.cam, hm);
  mxp(&hm, GUN_WL, p); G.armL = mmul(G.cam, mT(p[0], p[1], p[2])); CHAIN(G.armL, mRY(ry*.3f)); CHAIN(G.armL, mRX(rx*.3f)); CHAIN(G.armL, mRZ(rz*.25f));

  G.flash *= powf(.0000005f, dt); if (G.flash < .02f) G.flash = 0;
  float muzzle[3] = { 0, GUN_MUZZLE[0], GUN_MUZZLE[1] - .04f }; mxp(&G.gun, muzzle, G.flashPos);
  /* lens width, as in the browser on a 16:9 screen */
  float aspect = 960.0f/544.0f, base = clampf(2*atanf(tanf(1)/aspect), 1.32f, 1.74f);
  G.fov = lerpf(base, base*.87f, G.aimK);
}

void game_step(const Pad *pad, float dt) { G.time += dt; player(pad, dt); camera(dt); }
