#include <math.h>
#include <stdio.h>
#include <string.h>
#include "game.h"
#include "level.h"

#define C 3.0f
#define MAXN 32
#define LV (&LEVELS[G.level])
#define HEIGHT 3.6f
#define PI 3.14159265f
Game G;
const float STATION_AT[STATIONS][2] = { {13.5f, 7.5f}, {7.5f, 13.5f}, {13.5f, 13.5f}, {4.5f, 13.5f} };   /* zombies, hardcore, day or night, DMZ */

static float clampf(float v, float a, float b) { return v < a ? a : v > b ? b : v; }
static float lerpf(float a, float b, float t) { return a + (b - a)*t; }
static float smooth(float v) { v = clampf(v, 0, 1); return v*v*(3 - 2*v); }
static unsigned seed = 7;
static float frand(float a, float b) { seed = seed*1103515245u + 12345u; return a + (b - a)*((seed >> 8) & 0xffff)/65535.0f; }
static int irand(int n) { seed = seed*1103515245u + 12345u; return n > 0 ? (int)((seed >> 8) % (unsigned)n) : 0; }

Mat mmul(Mat a, Mat b) { Mat o; for (int c = 0; c < 4; c++) for (int r = 0; r < 4; r++) o.m[c*4+r] = a.m[r]*b.m[c*4] + a.m[r+4]*b.m[c*4+1] + a.m[r+8]*b.m[c*4+2] + a.m[r+12]*b.m[c*4+3]; return o; }
Mat mT(float x, float y, float z) { Mat o = {{1,0,0,0, 0,1,0,0, 0,0,1,0, x,y,z,1}}; return o; }
Mat mS(float s) { Mat o = {{s,0,0,0, 0,s,0,0, 0,0,s,0, 0,0,0,1}}; return o; }
Mat mRX(float a) { float c = cosf(a), s = sinf(a); Mat o = {{1,0,0,0, 0,c,s,0, 0,-s,c,0, 0,0,0,1}}; return o; }
Mat mRY(float a) { float c = cosf(a), s = sinf(a); Mat o = {{c,0,-s,0, 0,1,0,0, s,0,c,0, 0,0,0,1}}; return o; }
Mat mRZ(float a) { float c = cosf(a), s = sinf(a); Mat o = {{c,s,0,0, -s,c,0,0, 0,0,1,0, 0,0,0,1}}; return o; }
Mat mpersp(float fov, float a, float n, float f) { float t = 1/tanf(fov/2); Mat o = {{t/a,0,0,0, 0,t,0,0, 0,0,(f+n)/(n-f),-1, 0,0,2*f*n/(n-f),0}}; return o; }
void mxp(const Mat *m, const float *p, float *o) { for (int r = 0; r < 3; r++) o[r] = m->m[r]*p[0] + m->m[r+4]*p[1] + m->m[r+8]*p[2] + m->m[r+12]; }
#define CHAIN(a,b) a = mmul(a, b)

/* ---------------- the body and the gun ---------------- */
static float pendX, pendY, ax, ay, strafe, jolt, gz, gzv, gr, grv, msx, msvx, msy, msvy, msz, msvz, side, slideT, slideCd, slideK, slideDX, slideDZ, aimV, aimHold, cvy, cvp, tired, cool, offX[6], offV[6];
static int wasAim, wasSlide, wasReload, fired;
static struct { int on, empty; float t, dur; } act;
static struct { float p[3], v[3], r[3], s[3], life; } loose;
static float spawnT, gap, ambT, lastHp;
static int field[MAXN*MAXN], fieldGoal; static float fieldT, smokeT;

static void say(const char *s, float t) { snprintf(G.msg, sizeof G.msg, "%s", s); G.msgT = t; }
static void sfx(int first, int n, float vol, float rate, const float *at, float wait) { plat_sound(first + irand(n), vol, rate*frand(.96f, 1.04f), at, wait); }
#define SFX(name, vol, rate, at, wait) sfx(SND_##name, N_##name, vol, rate, at, wait)
static void shake(float x, float y, float z) { msvx += x; msvy += y; msvz += z; }
static void knock(float z, float roll, float head) {
  gzv += z; grv += roll; jolt = fmaxf(jolt, head); int big = fabsf(z) > .5f;
  shake(frand(-1,1)*(.05f + fabsf(z)*(big ? .16f : .1f)), fabsf(z)*(big ? .3f : .1f) + head*.08f, roll*.05f + frand(-.03f,.03f));
}

/* ---------------- the warehouse ---------------- */
static int wall(int i, int j) { return i < 0 || j < 0 || i >= LV->n || j >= LV->n || LV->map[j][i] == '#'; }
static int solid(float x, float z) { return wall((int)floorf(x/C), (int)floorf(z/C)); }
static float sgn(float v) { return v > 0 ? 1.0f : v < 0 ? -1.0f : 0.0f; }
int sees(float x0, float z0, float x1, float z1) {
  int i = (int)floorf(x0/C), j = (int)floorf(z0/C), ei = (int)floorf(x1/C), ej = (int)floorf(z1/C); float dx = x1 - x0, dz = z1 - z0;
  float tx = dx ? ((i + (dx > 0))*C - x0)/dx : 1e9f, tz = dz ? ((j + (dz > 0))*C - z0)/dz : 1e9f, ux = dx ? C/fabsf(dx) : 1e9f, uz = dz ? C/fabsf(dz) : 1e9f;
  for (int k = 0; k < 40; k++) { if (wall(i, j)) return 0; if (i == ei && j == ej) return 1; if (tx < tz) { tx += ux; i += dx > 0 ? 1 : -1; } else { tz += uz; j += dz > 0 ? 1 : -1; } }
  return 1;
}
static void move(float *ox, float *oz, float dx, float dz, float r) {
  if (!solid(*ox + dx + sgn(dx)*r, *oz - r*.7f) && !solid(*ox + dx + sgn(dx)*r, *oz + r*.7f)) *ox += dx;
  if (!solid(*ox - r*.7f, *oz + dz + sgn(dz)*r) && !solid(*ox + r*.7f, *oz + dz + sgn(dz)*r)) *oz += dz;
  for (int i = 0; i < LV->nprops; i++) {
    const float (*PROPS)[3] = LV->props; float ex = *ox - PROPS[i][0], ez = *oz - PROPS[i][1], d = hypotf(ex, ez), m = PROPS[i][2] + r;
    if (d < m && d > .001f) { float x = PROPS[i][0] + ex/d*m, z = PROPS[i][1] + ez/d*m; if (!solid(x, z)) { *ox = x; *oz = z; } }
  }
}

static void reset(int level) {
  int night = G.night, hard = G.hard, chest = G.chest, stash = G.stash, banked = G.banked;
  memset(&G, 0, sizeof G);
  G.night = night; G.hard = hard; G.chest = chest; G.stash = stash; G.banked = banked; G.level = level; G.station = G.crate = -1; smokeT = 0;
  pendX = pendY = ax = ay = strafe = jolt = gz = gzv = gr = grv = msx = msvx = msy = msvy = msz = msvz = slideT = slideCd = slideK = aimV = aimHold = cvy = cvp = tired = cool = 0;
  side = 1; wasAim = wasSlide = wasReload = fired = 0; memset(offX, 0, sizeof offX); memset(offV, 0, sizeof offV); memset(&act, 0, sizeof act); memset(&loose, 0, sizeof loose);
  spawnT = gap = fieldT = 0; ambT = 2; fieldGoal = -1;
  G.x = G.z = 4.5f; G.yaw = G.cy = 3.93f; G.ammo = GUN_MAG; G.res = GUN_RES; G.hp = lastHp = 100;
}
static void start_round(void) {
  G.round++; G.toSpawn = 4 + G.round*3; spawnT = 2.2f; gap = 0;
  char s[32]; snprintf(s, sizeof s, "ROUND %d", G.round); say(s, 3); SFX(BELL, .7f, 1, NULL, 0);
  if (G.round > 1 && G.res < (int)ceilf(GUN_RES*.6f)) G.res = (int)ceilf(GUN_RES*.6f);
}
void game_hub(void) { reset(0); G.scene = SC_HUB; say("WALK UP TO A LIGHT AND PRESS X", 5); }
void game_zombies(void) { reset(0); G.scene = SC_PLAY; start_round(); }

static void aim_angles(float *dy, float *dp) {
  float lagY = G.yaw - G.cy, lagP = G.pitch - G.cp, u = clampf(G.aimK, 0, 1), k = 1 - u*.5f;
  float f = u*(1 + tired*2.5f)*.7f, walk = fminf(1, hypotf(G.velX, G.velZ)/1.45f), t = G.time;
  *dy = (ax + lagY*.8f)*k + (sinf(t*1.15f)*.0045f + sinf(t*2.7f)*.0016f + sinf(G.bob)*.007f*walk)*f;
  *dp = (ay + lagP*.8f)*k + (sinf(t*1.75f)*.0038f + sinf(t*3.9f)*.0011f + fabsf(cosf(G.bob))*.006f*walk)*f;
}

/* ---------------- bits that fly ---------------- */
static void puff(const float *p, const float *n, float cr, float cg, float cb, float ca, int count, float speed, float size, float life, int add) {
  for (int i = 0; i < count; i++) {
    if (G.nparts >= MAXP) { memmove(G.parts, G.parts + 1, (MAXP - 1)*sizeof(Part)); G.nparts = MAXP - 1; }
    Part *q = &G.parts[G.nparts++];
    for (int k = 0; k < 3; k++) { q->p[k] = p[k]; q->v[k] = n[k]*speed + frand(-speed, speed)*.6f; }
    q->c[0] = cr; q->c[1] = cg; q->c[2] = cb; q->c[3] = ca; q->s = size*frand(.7f, 1.4f); q->life = life*frand(.6f, 1.2f); q->max = life; q->add = add;
  }
}
static void decal(float x, float y, float z, const float *n, float s, int blood) {
  Decal *d = &G.decals[G.decalAt]; G.decalAt = (G.decalAt + 1) % MAXD; if (G.ndecals < MAXD) G.ndecals++;
  d->p[0] = x; d->p[1] = y; d->p[2] = z; memcpy(d->n, n, 12); d->s = s; d->blood = blood;
}

/* ---------------- shooting ---------------- */
typedef struct { float p[3], n[3], t; Zombie *a; int head, miss; } Hit;
static Hit trace(const float *o, const float *d) {
  Hit h; memset(&h, 0, sizeof h); float px = o[0], pz = o[2];
  for (float t = .2f; t < 45; t += .06f) {
    float x = o[0] + d[0]*t, y = o[1] + d[1]*t, z = o[2] + d[2]*t; h.t = t; h.p[0] = x; h.p[1] = y; h.p[2] = z;
    if (y <= 0) { h.p[1] = .004f; h.n[1] = 1; return h; }
    if (y >= HEIGHT) { h.p[1] = HEIGHT - .004f; h.n[1] = -1; return h; }
    if (solid(x, z)) {
      int cx = (int)floorf(x/C), cz = (int)floorf(z/C);
      if ((int)floorf(px/C) != cx && solid(x, pz)) { float s = d[0] > 0 ? 1 : -1; h.p[0] = (s > 0 ? cx : cx + 1)*C - s*.006f; h.n[0] = -s; return h; }
      float s = d[2] > 0 ? 1 : -1; h.p[2] = (s > 0 ? cz : cz + 1)*C - s*.006f; h.n[2] = -s; return h;
    }
    const float (*PROPS)[3] = LV->props; const float *PROP_H = LV->prop_h;
    for (int i = 0; i < LV->nprops; i++)
      if (y < PROP_H[i] && fabsf(x - PROPS[i][0]) < PROPS[i][2] && fabsf(z - PROPS[i][1]) < PROPS[i][2]) {
        if (fabsf(px - PROPS[i][0]) >= PROPS[i][2]) h.n[0] = sgn(px - PROPS[i][0]); else if (fabsf(pz - PROPS[i][1]) >= PROPS[i][2]) h.n[2] = sgn(pz - PROPS[i][1]); else h.n[1] = 1;
        for (int k = 0; k < 3; k++) h.p[k] += h.n[k]*.012f;
        return h;
      }
    for (int i = 0; i < MAXZ; i++) {
      Zombie *a = &G.zed[i]; if (!a->used || a->dead) continue;
      float hx = x - a->head[0], hy = y - a->head[1], hz = z - a->head[2];
      int head = hx*hx + hy*hy + hz*hz < a->hr*a->hr, body = y < a->h && y > 0 && (x - a->x)*(x - a->x) + (z - a->z)*(z - a->z) < a->r*a->r;
      if (head || body) { h.a = a; h.head = head; for (int k = 0; k < 3; k++) h.n[k] = -d[k]; return h; }
    }
    px = x; pz = z;
  }
  h.miss = 1; return h;
}
static void hurt_zombie(Zombie *a, const Hit *h, const float *dir) {
  float at[2] = { a->x, a->z }, back[3] = { -dir[0], -dir[1], -dir[2] };
  a->flinch = 1; a->alert = 1; SFX(HIT, .5f, 1, at, 0);
  puff(h->p, dir, .2f, .008f, .006f, .85f, h->head ? 9 : 4, .9f, h->head ? .045f : .032f, .4f, 0);
  puff(h->p, back, .26f, .012f, .008f, .7f, 2, .4f, .04f, .25f, 0);
  a->hp -= h->head ? 44*3.2f : 44; G.score += 10;
  if (a->hp > 0) return;
  a->dead = .001f; G.kills++;
  float up[3] = {0,1,0}; decal(a->x + frand(-.25f,.25f), .008f, a->z + frand(-.25f,.25f), up, frand(.2f,.34f), 1);
  SFX(STEP, .9f, .55f, at, .5f); SFX(GURGLE, .7f, 1, at, 0);
  G.score += (a->type == Z_BRUTE ? 200 : 60) + (h->head ? 40 : 0);
  if (G.mode == MODE_DMZ) G.loot += a->type == Z_BRUTE ? 150 : 25;
  G.res += (int)ceilf(GUN_MAG*.12f); if (G.res > GUN_RES) G.res = GUN_RES;
  int low = G.res < GUN_MAG; float r = frand(0, 1), pa = low ? .22f : .1f, ph = G.hp < 70 ? .09f : .03f;
  int kind = r < pa ? 0 : r < pa + ph ? 1 : -1;
  if (kind >= 0) for (int i = 0; i < MAXK; i++) if (G.pk[i].life <= 0) { G.pk[i].kind = kind; G.pk[i].x = a->x; G.pk[i].z = a->z; G.pk[i].life = 30; break; }
}
static void start_reload(void) {
  if (act.on || G.ammo >= (G.ammo > 0 ? GUN_MAG + 1 : GUN_MAG)) return;
  if (G.res <= 0) { say("OUT OF AMMO", 1.2f); return; }
  act.on = 1; act.empty = G.ammo == 0; act.t = 0; act.dur = (act.empty ? 3.0f : 2.3f) + .25f;
  SFX(CLOTH, .28f, 1, NULL, 0);
}
static void load_mag(void) { int keep = G.ammo > 0 ? 1 : 0, n = GUN_MAG + keep - G.ammo; if (n > G.res) n = G.res; G.ammo += n; G.res -= n; }
#define AT(k) (was < (k) && act.t >= (k))
static void update_act(float dt) {
  if (!act.on) return;
  float was = act.t; act.t += dt/act.dur;
  if (!act.empty) {
    if (AT(.135f)) { SFX(RELEASE, .45f, 1, NULL, 0); knock(.05f, -.15f, 0); }
    if (AT(.215f)) SFX(MAGOUT, .6f, 1, NULL, 0);
    if (AT(.42f)) SFX(CLOTH, .35f, 1, NULL, 0);
    if (AT(.665f)) SFX(MAGIN, .55f, 1, NULL, 0);
    if (AT(.74f)) { load_mag(); SFX(SEAT, .75f, 1, NULL, 0); knock(.2f, -.7f, .7f); }
    if (AT(.835f)) { SFX(TAP, .55f, 1, NULL, 0); knock(.16f, -.4f, .5f); }
  } else {
    if (AT(.065f)) { SFX(RELEASE, .5f, 1, NULL, 0); knock(.04f, .1f, 0); }
    if (AT(.075f)) {   /* the empty magazine falls away */
      float well[3] = { GUN_WELL[0], GUN_WELL[1], GUN_WELL[2] }; mxp(&G.gun, well, loose.p);
      for (int i = 0; i < 3; i++) { loose.v[i] = frand(-.25f, .25f); loose.s[i] = frand(-4, 4); }
      loose.v[1] = -.5f; loose.r[0] = 0; loose.r[1] = G.yaw; loose.r[2] = .3f; loose.life = 25; SFX(MAGOUT, .45f, 1, NULL, 0);
    }
    if (AT(.3f)) SFX(CLOTH, .35f, 1, NULL, 0);
    if (AT(.54f)) SFX(MAGIN, .55f, 1, NULL, 0);
    if (AT(.61f)) { load_mag(); SFX(SEAT, .75f, 1, NULL, 0); knock(.22f, -.8f, .8f); }
    if (BOLT_RACK) {
      if (AT(.79f)) SFX(BOLTBACK, .65f, 1, NULL, 0);
      if (AT(.853f)) { SFX(BOLTRELEASE, .7f, 1, NULL, 0); knock(-.3f, .5f, .6f); }
    } else if (AT(.79f)) { SFX(BOLTRELEASE, .75f, 1, NULL, 0); knock(-.28f, .9f, .7f); }
  }
  if (act.t >= 1) act.on = 0;
}
static void try_fire(void) {
  if (act.on || cool > 0 || G.scene == SC_DYING) return;
  if (G.ammo <= 0) { cool = .28f; SFX(DRY, .4f, 1, NULL, 0); start_reload(); return; }
  G.ammo--; cool = GUN_RATE; G.shots++; fired = 1;
  SFX(SHOT_CARBINE, 1, 1, NULL, 0);
  float dy, dp; aim_angles(&dy, &dp);
  float spread = .014f*(G.aimK > .6f ? .18f : 1) + hypotf(G.velX, G.velZ)*.0025f, yw = G.cy + dy + frand(-spread, spread), pt = G.cp + dp + frand(-spread, spread);
  float dir[3] = { -sinf(yw)*cosf(pt), sinf(pt), -cosf(yw)*cosf(pt) };
  Hit h = trace(G.eye, dir);
  if (h.a) { G.hits++; hurt_zombie(h.a, &h, dir); }
  else if (!h.miss) {
    decal(h.p[0], h.p[1], h.p[2], h.n, frand(.022f, .034f), 0);
    puff(h.p, h.n, .62f, .58f, .5f, .45f, 4, .5f, .06f, .7f, 0); puff(h.p, h.n, 1, .75f, .35f, 1, 2, 2.2f, .012f, .12f, 1);
    float at[2] = { h.p[0], h.p[2] }; SFX(HIT, .5f, 2.1f, at, 0);
  }
  float k = GUN_KICK*.72f*(G.aimK > .6f ? .75f : 1);
  G.flash = 1; gzv += fminf(k, 1.8f)*.8f; grv += fminf(k, 1.7f)*3.6f*(1 - G.aimK*.55f);
  G.pitch = clampf(G.pitch + k*.011f, -1.2f, 1.2f); G.yaw += frand(-.007f, .007f)*k; cvp += k*.45f; cvy += frand(-.25f, .25f)*k;
}

static void player(const Pad *pad, float dt) {
  float m = (pad->aim || aimHold > 0) ? .55f : 1;   /* sticks, with the same squared response as a controller in the browser */
  pendX += pad->lx*fabsf(pad->lx)*3.8f*dt*m; pendY += pad->ly*fabsf(pad->ly)*2.6f*dt*m;
  G.safeT += dt;
  if (pad->slide && !wasSlide && slideT <= 0 && slideCd <= 0) {
    float v = hypotf(G.velX, G.velZ);
    if (v >= 1.8f) { slideT = .9f; slideCd = 1.5f; slideDX = G.velX/v; slideDZ = G.velZ/v; SFX(SLIDE, .8f, 1, NULL, 0); SFX(CLOTH, .6f, 1, NULL, 0); shake(frand(-.4f,.4f), -.9f, .7f); }
  }
  wasSlide = pad->slide;
  if (pad->reload && !wasReload) start_reload();
  wasReload = pad->reload;
  float k = 1 - expf(-dt*24), dx = pendX*k, dy = pendY*k; pendX -= dx; pendY -= dy;
  aimHold = pad->fire ? .7f : fmaxf(0, aimHold - dt);
  int aiming = (pad->aim || aimHold > 0) && !act.on;
  float lx = aiming ? .05f : .11f, ly = aiming ? .036f : .08f, back = expf(-dt*(aiming ? 6.5f : 3.2f));
  G.yaw -= dx*.85f; G.pitch = clampf(G.pitch - dy*.85f, -1.2f, 1.2f); ax = clampf(ax*back - dx*.3f, -lx, lx); ay = clampf(ay*back - dy*.3f, -ly, ly);
  float mx = pad->mx, my = pad->my, l = hypotf(mx, my); if (l > 1) { mx /= l; my /= l; }
  int run = my < -.96f && !aiming && !pad->fire;
  float sp = aiming ? 1.45f : run ? 4.6f : 2.6f, go = 1 - expf(-dt*9), s = sinf(G.yaw), c = cosf(G.yaw);
  G.velX += ((mx*c + my*s)*sp - G.velX)*go; G.velZ += ((my*c - mx*s)*sp - G.velZ)*go; strafe += (mx - strafe)*go; slideCd -= dt;
  if (slideT > 0) { slideT -= dt; float v = lerpf(2.2f, 7, fmaxf(0, slideT/.9f)); G.velX = slideDX*v; G.velZ = slideDZ*v; shake(frand(-1,1)*dt*2.5f, frand(-1,1)*dt*2, frand(-1,1)*dt*2); }
  move(&G.x, &G.z, G.velX*dt, G.velZ*dt, .34f);
  float speed = hypotf(G.velX, G.velZ); int foot = (int)floorf((G.bob - 2.356f)/PI);
  G.bob += dt*(speed > .3f && slideT <= 0 ? (run ? 11 : 4 + speed*1.25f) : 0);
  if (speed > .6f && slideT <= 0 && (int)floorf((G.bob - 2.356f)/PI) != foot) {
    SFX(STEP, run ? .5f : .32f, 1, NULL, 0);
    jolt = fmaxf(jolt, run ? 1.7f : aiming ? .45f : 1); float f = run ? 1.8f : aiming ? .35f : 1; side = -side; shake(side*.12f*f, -.2f*f, side*.17f*f);
  }
  tired = clampf(tired + dt*(run ? .22f : -.1f), 0, 1);
  { float w = 13.5f, h = dt/4; for (int i = 0; i < 4; i++) { aimV += (((aiming?1:0) - G.aimK)*w*w - aimV*w*1.55f)*h; G.aimK = clampf(G.aimK + aimV*h, 0, 1.04f); } }
  if (aiming != wasAim) { wasAim = aiming; SFX(CLOTH, aiming ? .22f : .14f, 1, NULL, 0); shake(frand(-.1f,.1f), aiming ? -.09f : .06f, aiming ? .16f : -.1f); }
  G.runK += ((run && !act.on && slideT <= 0 ? 1 : 0) - G.runK)*fminf(1, dt*7);
  cool -= dt; if (pad->fire && G.runK < .5f) try_fire();
  update_act(dt);
}

/* ---------------- zombies ---------------- */
static void make_field(void) {
  int N = LV->n, goal = (int)floorf(G.x/C) + (int)floorf(G.z/C)*N, q[MAXN*MAXN], n = 0; const int dirs[4] = {1,-1,N,-N};
  for (int i = 0; i < N*N; i++) field[i] = 9999;
  field[goal] = 0; q[n++] = goal;
  for (int h = 0; h < n; h++) for (int d = 0; d < 4; d++) { int c = q[h] + dirs[d]; if (c >= 0 && c < N*N && field[c] == 9999 && !wall(c % N, c / N)) { field[c] = field[q[h]] + 1; q[n++] = c; } }
}
static void next_step(float x, float z, float *tx, float *tz) {
  int N = LV->n, s = (int)floorf(x/C) + (int)floorf(z/C)*N; const int dirs[4] = {1,-1,N,-N};
  if (field[s] == 0) { *tx = G.x; *tz = G.z; return; }
  int best = s; for (int d = 0; d < 4; d++) if (field[s + dirs[d]] < field[best]) best = s + dirs[d];
  *tx = (best % N + .5f)*C; *tz = (best / N + .5f)*C;
}
static void turn_to(Zombie *a, float x, float z, float rate, float dt) { float want = atan2f(x - a->x, z - a->z), diff = atan2f(sinf(want - a->yaw), cosf(want - a->yaw)); a->yaw += diff*fminf(1, dt*rate); }
static void head_at(Zombie *a) {
  float f = a->type == Z_RUNNER ? .34f : .23f, y = a->type == Z_RUNNER ? 1.5f : 1.6f, s = a->type == Z_BRUTE ? 1.2f : 1;
  a->head[0] = a->x + sinf(a->yaw)*f*s; a->head[1] = y*s; a->head[2] = a->z + cosf(a->yaw)*f*s;
}
static void hurt_player(float dmg) {
  G.hp -= dmg; G.safeT = 0; G.hurt = 1; jolt = 2.5f; cvp += frand(-.6f, .6f); cvy += frand(-.8f, .8f);
  SFX(HIT, .9f, .7f, NULL, 0);
  if (G.hp <= 0) { G.hp = 0; G.scene = SC_DYING; G.dieT = 0; act.on = 0; SFX(SEAT, .5f, .5f, NULL, .5f); }
}
static void update_zombie(Zombie *a, float dt) {
  if (a->dead) { a->dead = fminf(1, a->dead + dt*1.6f); if (a->dead >= 1) { a->gone += dt; if (a->gone > 9) a->used = 0; } return; }
  a->flinch *= powf(.015f, dt);
  float d = hypotf(G.x - a->x, G.z - a->z), reach = a->type == Z_BRUTE ? 1.55f : 1.25f, at[2] = { a->x, a->z };
  int vis = d < 16 && sees(a->x, a->z, G.x, G.z);
  if (!a->alert && (d < 5 || vis || (fired && d < 28))) { a->alert = 1; SFX(SNARL, .7f, 1, at, frand(0, .4f)); }
  else if (a->alert && G.mode == MODE_DMZ && d > 38 && G.exfil <= 0) a->alert = 0;
  float tx = G.x, tz = G.z; if (!vis) next_step(a->x, a->z, &tx, &tz);
  if (!a->alert) {
    a->wander -= dt; if (a->wander <= 0) { a->wander = frand(2, 6); a->yaw += frand(-2.5f, 2.5f); }
    float sp = a->speed > 1.2f ? .45f : a->speed*.4f, ox = a->x, oz = a->z;
    move(&a->x, &a->z, sinf(a->yaw)*sp*dt, cosf(a->yaw)*sp*dt, .28f);
    if (hypotf(a->x - ox, a->z - oz) < sp*dt*.5f) a->yaw += dt*4;
    a->move = sp; a->walk += dt*(2 + sp*2.6f); head_at(a);
    a->groan -= dt; if (a->groan <= 0) { a->groan = frand(4, 10); if (d < 22) SFX(GROAN, .45f, frand(.8f, 1.1f), at, 0); }
    return;
  }
  if (a->atk > 0) {
    a->atk += dt/(a->type == Z_RUNNER ? .85f : 1.15f); turn_to(a, G.x, G.z, 6, dt); a->move = 0;
    if (!a->struck && a->atk > .48f) { a->struck = 1; if (d < reach + .3f && G.scene == SC_PLAY) hurt_player(G.hard ? 100 : a->type == Z_BRUTE ? 60 : 34); }
    if (a->atk >= 1) a->atk = 0;
  } else if (d < reach && vis) { a->atk = .001f; a->struck = 0; a->move = 0; SFX(SNARL, .8f, 1, at, 0); }
  else {
    turn_to(a, tx, tz, a->type == Z_RUNNER ? 7 : 4, dt);
    float sp = a->speed*(a->type == Z_RUNNER ? 1 : .72f + .55f*fabsf(sinf(a->walk + (a->limp ? 0 : 1.2f))))*(1 - a->flinch*.75f);
    a->move = sp; float l = hypotf(tx - a->x, tz - a->z); if (l < .001f) l = 1; move(&a->x, &a->z, (tx - a->x)/l*sp*dt, (tz - a->z)/l*sp*dt, .28f);
    int was = (int)floorf(a->walk/PI); a->walk += dt*(a->type == Z_RUNNER ? sp*3.3f : 2 + sp*2.6f);
    if ((int)floorf(a->walk/PI) != was && d < 18) SFX(STEP, a->type == Z_BRUTE ? .8f : .34f, a->type == Z_BRUTE ? .6f : .85f, at, 0);
  }
  for (int i = 0; i < MAXZ; i++) {   /* keep out of each other */
    Zombie *b = &G.zed[i]; if (b == a || !b->used || b->dead) continue;
    float ex = a->x - b->x, ez = a->z - b->z, e = hypotf(ex, ez), m = a->r + b->r;
    if (e < m && e > .01f) move(&a->x, &a->z, ex/e*dt*(m - e)*4, ez/e*dt*(m - e)*4, .28f);
  }
  head_at(a);
  a->groan -= dt;
  if (a->groan <= 0) { a->groan = frand(2.5f, 7); if (d < 22) { if (a->type == Z_RUNNER) SFX(SNARL, .55f, frand(.85f,1.15f), at, 0); else SFX(GROAN, .55f, a->type == Z_BRUTE ? .7f : frand(.85f,1.15f), at, 0); } }
}
static int far_cell(float min, float max, int hidden, float *x, float *z) {
  int N = LV->n, list[MAXN*MAXN], n = 0;
  for (int j = 0; j < N; j++) for (int i = 0; i < N; i++) if (!wall(i, j)) { float cx = (i + .5f)*C, cz = (j + .5f)*C, d = hypotf(cx - G.x, cz - G.z); if (d > min && d < max && (!hidden || !sees(cx, cz, G.x, G.z))) list[n++] = j*N + i; }
  if (!n) return 0;
  int c = list[irand(n)]; *x = (c % N + .5f)*C; *z = (c / N + .5f)*C; return 1;
}
static Zombie *spawn(float x, float z, int type) {
  for (int i = 0; i < MAXZ; i++) {
    Zombie *a = &G.zed[i]; if (a->used) continue;
    memset(a, 0, sizeof *a); int r = G.round, brute = type == Z_BRUTE, run = type == Z_RUNNER;
    a->used = 1; a->type = type; a->model = brute ? 5 : irand(5); a->x = x + frand(-.5f,.5f); a->z = z + frand(-.5f,.5f); a->yaw = frand(0, 6.3f);
    a->hp = brute ? 330 + r*40 : run ? 65 + r*10 : 85 + r*15; a->speed = brute ? 1.05f : run ? frand(2.8f, 3.25f) : fminf(2, frand(.8f, 1.15f) + r*.07f);
    a->r = brute ? .4f : .3f; a->h = brute ? 1.75f : 1.5f; a->hr = brute ? .2f : .16f; a->limp = irand(2); a->headTilt = frand(-.35f, .35f); a->groan = frand(.5f, 4);
    a->fall = frand(0, 1) < .55f ? -1 : 1; a->seed = frand(0, 6); a->alert = G.mode == MODE_ROUNDS; head_at(a); return a;
  }
  return NULL;
}
static int roll_type(void) {
  int r = G.round; float roll = frand(0, 1);
  return r >= 4 && roll < .09f ? Z_BRUTE : r >= 3 && roll < .09f + fminf(.34f, (r - 2)*.09f) ? Z_RUNNER : Z_WALKER;
}
static void zombies_move(float dt) {
  fieldT -= dt; if (fieldT <= 0 || fieldGoal < 0) { make_field(); fieldGoal = 1; fieldT = .25f; }
  G.alive = 0;
  for (int i = 0; i < MAXZ; i++) if (G.zed[i].used) { update_zombie(&G.zed[i], dt); if (G.zed[i].used && !G.zed[i].dead) G.alive++; }
}
static void pickups(float dt) {
  if (!G.hard && G.safeT > 4 && G.hp < 100) G.hp = fminf(100, G.hp + dt*18);
  for (int i = 0; i < MAXK; i++) {
    Pickup *p = &G.pk[i]; if (p->life <= 0) continue;
    p->life -= dt;
    if (hypotf(p->x - G.x, p->z - G.z) < 1) {
      if (p->kind == 0) { G.res += (int)ceilf(GUN_RES*.4f); if (G.res > GUN_RES) G.res = GUN_RES; say("AMMO", 1.2f); }
      else { if (G.hp >= 100) continue; G.hp = fminf(100, G.hp + 50); say("MEDKIT", 1.2f); }
      p->life = 0; SFX(SEAT, .4f, 1.5f, NULL, 0); SFX(CLOTH, .6f, 1, NULL, 0);
    }
  }
}
static void rounds(float dt) {
  zombies_move(dt);
  if (G.scene != SC_PLAY) return;
  spawnT -= dt;
  int cap = 5 + G.round*2; if (cap > 12) cap = 12;   /* the Vita draws at most a dozen at once */
  if (G.toSpawn > 0 && spawnT <= 0 && G.alive < cap) {
    float x, z;
    if (far_cell(11, 999, 1, &x, &z) || far_cell(8, 999, 0, &x, &z)) { spawn(x, z, roll_type()); G.toSpawn--; }
    spawnT = fmaxf(.4f, 1.7f - G.round*.12f);
  }
  if (!G.toSpawn && !G.alive) { if (!gap) { char s[32]; snprintf(s, sizeof s, "ROUND %d CLEARED", G.round); say(s, 3); } gap += dt; if (gap > 6) start_round(); }
  pickups(dt);
}

/* ---------------- DMZ: search the crates, then hold the way out ---------------- */
static void place_crates(void) {
  int n = LV->n;
  for (int t = 0; t < 4000 && G.ncrates < MAXC; t++) {
    int i = 1 + irand(n - 2), j = 1 + irand(n - 2); if (wall(i, j)) continue;
    float x = (i + .5f)*C, z = (j + .5f)*C;
    if (wall(i - 1, j)) x -= .85f; else if (wall(i + 1, j)) x += .85f; else if (wall(i, j - 1)) z -= .85f; else if (wall(i, j + 1)) z += .85f;
    int ok = hypotf(x - G.x, z - G.z) > 14 && hypotf(x - G.exitX, z - G.exitZ) > 8;
    for (int k = 0; ok && k < G.ncrates; k++) if (hypotf(x - G.crates[k].x, z - G.crates[k].z) < (t < 2500 ? 11 : 6)) ok = 0;
    for (int k = 0; ok && k < LV->nprops; k++) if (hypotf(x - LV->props[k][0], z - LV->props[k][1]) < LV->props[k][2] + .7f) ok = 0;
    if (ok) { G.crates[G.ncrates].x = x; G.crates[G.ncrates].z = z; G.ncrates++; }
  }
}
static void roam(float min, float max) {   /* a new wanderer somewhere out of sight */
  float x, z; if (!far_cell(min, max, 1, &x, &z)) return;
  spawn(x, z, roll_type());
}
void game_dmz(void) {
  reset(1); G.scene = SC_PLAY; G.mode = MODE_DMZ; G.round = 1; seed += (unsigned)(G.stash*31 + 977);
  int n = LV->n; float best = 1e9f;
  for (int j = 1; j < n - 1; j++) for (int i = 1; i < n - 1; i++) if (!wall(i, j)) { float d = hypotf((float)(i - (n - 3)), (float)(j - (n - 3))); if (d < best) { best = d; G.exitX = (i + .5f)*C; G.exitZ = (j + .5f)*C; } }
  place_crates();
  for (int i = 0; i < 10; i++) roam(16, 60);
  spawnT = 6; say("SEARCH THE CRATES. REACH THE GREEN SMOKE.", 6); SFX(BELL, .5f, 1.2f, NULL, 0);
}
static void open_crate(Crate *c) {
  c->open = 1; int value = 50*(2 + irand(19)), med = frand(0, 1) < .25f; if (frand(0, 1) < .08f) value = 2500;
  G.loot += value; G.res += GUN_MAG; if (G.res > GUN_RES) G.res = GUN_RES;
  if (med) G.hp = fminf(100, G.hp + 50);
  char s[64]; snprintf(s, sizeof s, "+$%d  AMMO%s", value, med ? "  MEDKIT" : ""); say(s, 2.5f);
  SFX(SEAT, .7f, 1.4f, NULL, 0); SFX(CLOTH, .6f, 1, NULL, 0);
}
static void dmz(const Pad *pad, float dt) {
  zombies_move(dt);
  if (G.scene != SC_PLAY) return;
  G.crate = -1;
  for (int i = 0; i < G.ncrates; i++) if (!G.crates[i].open && hypotf(G.crates[i].x - G.x, G.crates[i].z - G.z) < 1.8f) G.crate = i;
  if (G.crate >= 0 && pad->use) { if (G.search <= 0) SFX(MAGOUT, .5f, .7f, NULL, 0); G.search += dt/2.2f; if (G.search >= 1) { open_crate(&G.crates[G.crate]); G.search = 0; G.crate = -1; } }
  else G.search = 0;
  /* the longer you stay, the worse it gets */
  int threat = 1 + (int)(G.time/75); if (threat > 8) threat = 8;
  if (threat > G.round) { G.round = threat; say("THE DEAD ARE GETTING STRONGER", 3); SFX(BELL, .45f, .7f, NULL, 0); }
  for (int i = 0; i < MAXZ; i++) { Zombie *a = &G.zed[i]; if (a->used && !a->alert && !a->dead && hypotf(a->x - G.x, a->z - G.z) > 45) { a->used = 0; G.alive--; } }
  float out = hypotf(G.exitX - G.x, G.exitZ - G.z); int calling = out < 5;
  int cap = 7 + G.round; if (calling) cap += 3; if (cap > 12) cap = 12;
  spawnT -= dt;
  if (spawnT <= 0 && G.alive < cap) {
    if (calling) { float x, z; if (far_cell(9, 30, 1, &x, &z) || far_cell(9, 30, 0, &x, &z)) { Zombie *a = spawn(x, z, roll_type()); if (a) a->alert = 1; } spawnT = 2.2f; }
    else { roam(18, 42); spawnT = fmaxf(1.5f, 6 - G.round*.5f); }
  }
  if (calling) {
    if (G.exfil <= 0) { say("PICKUP CALLED. STAY IN THE SMOKE.", 3); SFX(BELL, .8f, 1.4f, NULL, 0); for (int i = 0; i < MAXZ; i++) if (G.zed[i].used && hypotf(G.zed[i].x - G.x, G.zed[i].z - G.z) < 35) G.zed[i].alert = 1; }
    G.exfil += dt;
    if (G.exfil >= EXFIL_TIME) { G.scene = SC_OUT; G.stash += G.loot; G.banked = 1; act.on = 0; SFX(BELL, .9f, 1, NULL, 0); }
  }
  smokeT -= dt;
  if (smokeT <= 0 && out < 50) { smokeT = .09f; float p[3] = { G.exitX + frand(-.2f,.2f), .1f, G.exitZ + frand(-.2f,.2f) }, up[3] = { 0, 1, 0 }; puff(p, up, .2f, .95f, .25f, .4f, 1, 2.6f, .3f, 2.4f, 0); }
  pickups(dt);
}

/* ---------------- camera and weapon pose ---------------- */
typedef struct { float t, v[6]; int flat; } Key;
static void kf(const Key *K, int n, int dim, float t, float *out) {
  if (t <= K[0].t) { memcpy(out, K[0].v, dim*4); return; }
  if (t >= K[n-1].t) { memcpy(out, K[n-1].v, dim*4); return; }
  int i = 1; while (K[i].t < t) i++;
  const Key *a = &K[i-1], *b = &K[i]; float h = b->t - a->t; if (!h) h = 1; float u = (t - a->t)/h, u2 = u*u, u3 = u2*u;
  for (int q = 0; q < dim; q++) {
    float m[2];
    for (int e = 0; e < 2; e++) { int j = i - 1 + e; m[e] = (j <= 0 || j >= n-1 || K[j].flat) ? 0 : (K[j+1].v[q] - K[j-1].v[q])/(K[j+1].t - K[j-1].t); }
    out[q] = (2*u3 - 3*u2 + 1)*a->v[q] + (u3 - 2*u2 + u)*h*m[0] + (-2*u3 + 3*u2)*b->v[q] + (u3 - u2)*h*m[1];
  }
}
#define V3(p) {(p)[0], (p)[1], (p)[2]}
static void camera(float dt) {
  float T_ = G.time, oy = G.cy, op = G.cp;
  float dying = G.scene == SC_DYING || G.scene == SC_OVER ? smooth(G.dieT/.8f) : 0;
  cvy += ((G.yaw - G.cy)*170 - cvy*19)*dt; G.cy += cvy*dt; cvp += ((G.pitch - G.cp)*170 - cvp*19)*dt; G.cp += cvp*dt; jolt *= powf(.004f, dt);
  gzv += (-280*gz - 24*gzv)*dt; gz += gzv*dt; grv += (-240*gr - 22*grv)*dt; gr += grv*dt;
  float speed = fminf(1.3f, hypotf(G.velX, G.velZ)/2.6f);
  slideK += ((slideT > .12f && !dying ? 1 : 0) - slideK)*fminf(1, dt*(slideT > .12f ? 11 : 6));
  float breathe = 1 + tired*3.5f;
  G.eye[0] = G.x + cosf(G.cy)*sinf(G.bob)*.045f*speed; G.eye[2] = G.z - sinf(G.cy)*sinf(G.bob)*.045f*speed;
  G.eye[1] = lerpf(1.4f - slideK*.68f + (sinf(G.bob*2)*.062f*speed - jolt*.026f) + sinf(T_*1.7f)*.008f*breathe, .22f, dying);
  for (int i = 0; i < 3; i++) { float h = dt/3; msvx += (-150*msx - 11*msvx)*h; msx += msvx*h; msvy += (-170*msy - 12*msvy)*h; msy += msvy*h; msvz += (-120*msz - 9*msvz)*h; msz += msvz*h; }
  if (G.hp < lastHp - 4) { shake(frand(-1.4f,1.4f), -.9f, (frand(0,1) < .5f ? -1 : 1)*1.3f); G.hurt = fmaxf(G.hurt, .6f); }
  lastHp = G.hp;
  float aimK = G.aimK, lift = sinf(PI*clampf(aimK, 0, 1));
  static float dip; dip = lerpf(dip, act.on ? 1 : 0, fminf(1, dt*5));
  float cpitch = G.cp + (sinf(T_*1.3f)*.006f + sinf(T_*3.1f)*.0025f - jolt*.013f + msy + sinf(T_*1.9f)*.006f*breathe) - dying*.15f - dip*.035f*(1 - aimK) - lift*.012f + slideK*.05f;
  float cyaw = G.cy + (sinf(T_*.9f)*.006f + sinf(T_*2.3f)*.002f + sinf(G.bob)*.022f*speed + msx + sinf(T_*.7f)*.005f*breathe);
  float roll = msz + lift*.03f + slideK*.15f + sinf(G.bob)*.042f*speed + (G.yaw - G.cy)*.18f + clampf(cvy*.022f, -.08f, .08f) - strafe*.045f + sinf(T_*.6f)*.007f + dying*1.3f;
  G.roll = roll;
  G.cam = mT(G.eye[0], G.eye[1], G.eye[2]); CHAIN(G.cam, mRY(cyaw)); CHAIN(G.cam, mRX(cpitch)); CHAIN(G.cam, mRZ(roll));
  G.view = mRZ(-roll); CHAIN(G.view, mRX(-cpitch)); CHAIN(G.view, mRY(-cyaw)); CHAIN(G.view, mT(-G.eye[0], -G.eye[1], -G.eye[2]));
  G.blur[0] = clampf((G.cy - oy)*.22f, -.012f, .012f); G.blur[1] = clampf((G.cp - op)*-.22f, -.012f, .012f);

  /* the gun, the magazine and the free hand: where they should be right now */
  float off[6] = {0}, handP[3] = V3(GUN_LHAND), magPos[3] = V3(GUN_WELL), slideZ = 0; int style = HAND_WRAP, magVis = 1;
  if (act.on) {
    const float *R = GUN_LHAND, *W = GUN_WELL, *A = MAG_AXIS, *B = BOLT_P; float t = act.t, v[6];
    float pouch[3] = { R[0]-.15f, R[1]-.29f, R[2]+.11f };
#define ALONG(k, x, z) {W[0]+A[0]*(k)+(x), W[1]+A[1]*(k), W[2]+A[2]*(k)+(z)}
#define KF(keys, dim, out) kf(keys, sizeof keys/sizeof *keys, dim, t, out)
    if (!act.empty) {
      Key hk[] = { {0,V3(R),1}, {.14f,ALONG(0,0,0),1}, {.2f,ALONG(0,0,0),1}, {.29f,ALONG(.1f,0,0),0}, {.42f,V3(pouch),0}, {.51f,V3(pouch),1}, {.64f,ALONG(.13f,-.01f,.012f),0},
                   {.71f,ALONG(.035f,0,0),1}, {.745f,ALONG(0,0,0),1}, {.8f,ALONG(.035f,0,0),1}, {.835f,ALONG(-.004f,0,0),1}, {.9f,ALONG(.03f,-.03f,0),0}, {1,V3(R),1} };
      KF(hk, 3, handP);
      style = t < .1f || t > .89f ? HAND_WRAP : t < .775f ? HAND_MAG : t < .86f ? HAND_SLAP : HAND_WRAP;
      if (t >= .2f && t < .745f) memcpy(magPos, handP, 12);
      Key ok[] = { {0,{0},1}, {.13f,{-.055f,.085f,-.125f,.18f,.14f,-.6f},0}, {.42f,{-.055f,.07f,-.125f,.12f,.12f,-.5f},0}, {.66f,{-.055f,.09f,-.125f,.2f,.14f,-.62f},0},
                   {.745f,{-.055f,.108f,-.125f,.28f,.1f,-.54f},1}, {.835f,{-.05f,.104f,-.125f,.3f,.12f,-.5f},1}, {1,{0},1} };
      KF(ok, 6, off);
    } else {
      float ready[3] = { B[0]-.035f, B[1]-.015f, B[2]+.02f };
      if (BOLT_RACK) {
        Key hk[] = { {0,V3(R),1}, {.07f,V3(R),1}, {.19f,ALONG(.1f,-.06f,.03f),0}, {.3f,V3(pouch),1}, {.36f,V3(pouch),1}, {.48f,ALONG(.14f,-.012f,.014f),0}, {.56f,ALONG(.035f,0,0),1}, {.61f,ALONG(0,0,0),1}, {.66f,ALONG(.012f,0,0),1},
                     {.74f,V3(ready),0}, {.782f,V3(B),1}, {.812f,{B[0],B[1],B[2]+BOLT_PULL},1}, {.853f,{B[0],B[1],B[2]+BOLT_PULL},1}, {.9f,{B[0]-.05f,B[1]-.03f,B[2]+.07f},0}, {1,V3(R),1} };
        KF(hk, 3, handP);
        Key sk[] = { {0,{0},1}, {.782f,{0},1}, {.812f,{BOLT_PULL},1}, {.853f,{BOLT_PULL},1}, {.875f,{0},1}, {1,{0},1} };
        KF(sk, 1, v); slideZ = v[0];
      } else {
        Key hk[] = { {0,V3(R),1}, {.07f,V3(R),1}, {.19f,ALONG(.1f,-.06f,.03f),0}, {.3f,V3(pouch),1}, {.36f,V3(pouch),1}, {.48f,ALONG(.14f,-.012f,.014f),0}, {.56f,ALONG(.035f,0,0),1}, {.61f,ALONG(0,0,0),1}, {.66f,ALONG(.012f,0,0),1},
                     {.74f,V3(ready),0}, {.79f,V3(B),1}, {.82f,{B[0]+.012f,B[1],B[2]},1}, {.88f,{B[0]-.06f,B[1]-.04f,B[2]+.03f},0}, {1,V3(R),1} };
        KF(hk, 3, handP);
      }
      style = t < .16f || t > .9f ? HAND_WRAP : t < .68f ? HAND_MAG : BOLT_RACK ? HAND_PINCH : HAND_SLAP;
      if (t >= .075f && t < .3f) magVis = 0; else if (t >= .3f && t < .61f) memcpy(magPos, handP, 12);
      Key ok[] = { {0,{0},1}, {.1f,{-.045f,.075f,-.125f,.1f,.08f,-.3f},0}, {.3f,{-.055f,.082f,-.125f,.16f,.14f,-.62f},0}, {.55f,{-.055f,.092f,-.125f,.22f,.14f,-.62f},0}, {.61f,{-.055f,.115f,-.125f,.29f,.1f,-.55f},1},
                   {.74f,{-.05f,.092f,-.125f,.22f,.06f,-.42f},0}, {.81f,{-.048f,.088f,-.125f,.24f,.04f,-.36f},1}, {.9f,{-.02f,.034f,-.04f,.06f,.02f,-.12f},0}, {1,{0},1} };
      KF(ok, 6, off);
    }
  }
  /* the weapon has weight: it chases the pose on a spring */
  for (int step = 0; step < 3; step++) { float h = dt/3; for (int i = 0; i < 6; i++) { offV[i] += ((off[i] - offX[i])*520 - offV[i]*34)*h; offX[i] += offV[i]*h; } }
  float k = aimK, spd = fminf(1, hypotf(G.velX, G.velZ)/2.6f), sway = (1 - k*.8f)*.65f, asp = fminf(1, (960.0f/544.0f)/1.5f), runK = G.runK;
  float hip[3] = { GUN_HIP[0]*(.35f + asp*.65f), GUN_HIP[1], GUN_HIP[2] - (1 - asp)*.08f }, ads[3] = { 0, -GUN_SIGHT[0], -GUN_ADS - GUN_SIGHT[1] }, pos[3];
  for (int i = 0; i < 3; i++) pos[i] = lerpf(hip[i], ads[i], k) + offX[i];
  pos[0] += sinf(G.bob)*.013f*spd*sway + runK*-.035f - strafe*.006f*(1 - k) - ax*.06f*(1 - k);
  pos[1] += fabsf(cosf(G.bob))*.012f*spd*sway + sinf(T_*1.7f)*.0028f*sway - jolt*.006f*sway - runK*.035f + (G.pitch - G.cp)*.04f*(1 - k);
  pos[2] += gz + runK*.04f;
  float arc = sinf(PI*clampf(k, 0, 1)); pos[0] += arc*.028f; pos[1] -= arc*.022f; pos[2] += arc*.025f;
  pos[0] -= slideK*.015f*(1 - k); pos[1] += slideK*.012f*(1 - k);
  float dy, dp; aim_angles(&dy, &dp);
  float rx = dp + gr + offX[3] - runK*.28f + sinf(T_*1.2f)*.006f*sway, ry = dy + offX[4] + runK*.75f + (1 - k)*.03f;
  float rz = offX[5] + runK*.25f + arc*.3f + slideK*.38f*(1 - k) - ax*(.5f - k*.25f) + cvy*.02f*(1 - k) + sinf(G.bob)*.02f*spd*sway;
  float u = clampf(k, 0, 1);
  Mat pose = mRY(dy*u); CHAIN(pose, mRX(dp*u)); CHAIN(pose, mT(pos[0], pos[1], pos[2])); CHAIN(pose, mRY(ry - dy*u)); CHAIN(pose, mRX(rx - dp*u)); CHAIN(pose, mRZ(rz));

  G.gun = mmul(G.cam, pose); G.mag = mmul(G.gun, mT(magPos[0], magPos[1], magPos[2])); G.magVis = magVis;
  G.slide = mmul(G.gun, mT(0, 0, slideZ));
  float p[3];
  G.handR = G.gun;
  mxp(&pose, GUN_WR, p); G.armR = mmul(G.cam, mT(p[0], p[1], p[2])); CHAIN(G.armR, mRY(ry*.3f)); CHAIN(G.armR, mRX(rx*.3f)); CHAIN(G.armR, mRZ(rz*.25f));
  Mat hm = mmul(pose, mT(handP[0], handP[1], handP[2]));
  G.handL = mmul(G.cam, hm); G.handStyle = style;
  mxp(&hm, WRISTS[style], p); G.armL = mmul(G.cam, mT(p[0], p[1], p[2])); CHAIN(G.armL, mRY(ry*.3f)); CHAIN(G.armL, mRX(rx*.3f)); CHAIN(G.armL, mRZ(rz*.25f));

  G.flash *= powf(.0000005f, dt); if (G.flash < .02f) G.flash = 0;
  float muzzle[3] = { 0, GUN_MUZZLE[0], GUN_MUZZLE[1] - .04f }; mxp(&G.gun, muzzle, G.flashPos);
  float aspect = 960.0f/544.0f, base = clampf(2*atanf(tanf(1)/aspect), 1.32f, 1.74f);
  G.fov = lerpf(base, base*.87f, G.aimK);

  G.looseOn = loose.life > 0;
  if (G.looseOn) {
    G.loose = mT(loose.p[0], loose.p[1], loose.p[2]); CHAIN(G.loose, mRY(loose.r[1])); CHAIN(G.loose, mRX(loose.r[0])); CHAIN(G.loose, mRZ(loose.r[2]));
  }
}
static void debris(float dt) {
  int n = 0;
  for (int i = 0; i < G.nparts; i++) {
    Part q = G.parts[i]; q.life -= dt; if (q.life <= 0) continue;
    if (!q.add) q.v[1] -= 1.2f*dt;
    for (int k = 0; k < 3; k++) { q.p[k] += q.v[k]*dt; q.v[k] *= powf(.08f, dt); }
    G.parts[n++] = q;
  }
  G.nparts = n;
  if (loose.life > 0) {
    loose.life -= dt; loose.v[1] -= 9.8f*dt;
    for (int k = 0; k < 3; k++) { loose.p[k] += loose.v[k]*dt; loose.r[k] += loose.s[k]*dt; }
    if (loose.p[1] < .03f) { loose.p[1] = .03f; for (int k = 0; k < 3; k++) { loose.v[k] = 0; loose.s[k] = 0; } loose.r[0] = 1.57f; loose.r[2] = 0; }
  }
}

void game_step(const Pad *pad, float dt) {
  if (G.scene == SC_OUT) { fired = 0; return; }
  G.time += dt; G.msgT -= dt; G.hurt *= powf(.12f, dt); G.station = -1;
  if (G.scene == SC_DYING || G.scene == SC_OVER) {
    G.dieT += dt; G.velX = G.velZ = 0; if (G.scene == SC_DYING && G.dieT > 2.3f) G.scene = SC_OVER;
    if (G.scene == SC_DYING) zombies_move(dt);
  } else {
    fired = 0; player(pad, dt);
    if (G.scene == SC_PLAY) { if (G.mode == MODE_DMZ) dmz(pad, dt); else rounds(dt); }
    else for (int i = 0; i < STATIONS; i++) if (hypotf(G.x - STATION_AT[i][0], G.z - STATION_AT[i][1]) < 1.6f) G.station = i;
  }
  camera(dt); debris(dt);
}

/* ---------------- a zombie's joints: negative pitch swings a limb forward ---------------- */
void zombie_pose(const Zombie *a, Mat out[PARTS]) {
  float t = G.time, fall = a->dead ? smooth(a->dead) : 0, w = a->walk; int moving = a->move > .05f && !a->dead, run = a->type == Z_RUNNER;
  float k = a->atk, sway = sinf(moving ? w : t*1.3f + a->seed), legA[2][2], arm[2][4] = {{0}};
  for (int s = 0; s < 2; s++) {
    int drag = !run && s == a->limp; float amp = run ? .85f : drag ? .19f : .46f, knee = run ? 1.4f : drag ? .18f : .8f, ph = s ? 0 : PI, f = moving ? sinf(w + ph)*amp : (s ? .07f : -.09f);
    legA[s][0] = -f; legA[s][1] = moving ? fmaxf(0, cosf(w + ph))*knee + .08f : .12f;
    if (drag) legA[s][1] += .12f;
    if (!moving) legA[s][0] *= 1.4f;
  }
  float lean = run ? .48f : .3f + sway*.05f;
  for (int s = 0; s < 2; s++) {
    if (run) { arm[s][0] = -.55f - sinf(w + (s ? PI : 0))*.95f; arm[s][1] = .22f; arm[s][2] = -1.15f; }
    else { arm[s][0] = (s == a->limp ? -.75f : -1.3f) + sinf(t*1.7f + a->seed + s*2)*.14f; arm[s][1] = .13f + s*.04f; arm[s][2] = -.28f - sinf(t*2.3f + a->seed + s)*.12f; }
  }
  if (k > 0) {
    float up = smooth(k/.38f), hit = smooth((k - .38f)/.16f), bk = smooth((k - .7f)/.3f), pitch = lerpf(lerpf(lerpf(arm[0][0], -2.35f, up), -.5f, hit), arm[0][0], bk);
    for (int s = 0; s < 2; s++) { arm[s][0] = pitch + (s ? .15f : 0); arm[s][1] = .12f; arm[s][2] = lerpf(-.3f, -.9f, up*(1 - hit)); }
    lean += hit*(1 - bk)*.32f - up*(1 - hit)*.2f;
  }
  if (a->flinch > .05f) { lean -= a->flinch*.34f; for (int s = 0; s < 2; s++) { arm[s][0] += a->flinch*.5f; arm[s][1] += a->flinch*.4f*(s ? 1 : .4f); } }
  float hipY = .91f + (moving ? fabsf(cosf(w))*.04f - .02f : 0) - (run ? .04f : 0), swayZ = run ? sway*.05f : sway*.085f, twist = sway*.1f + a->flinch*a->limp*.3f, tilt = sway*.05f;
  float headX = -lean*.75f + sinf(t*2.9f + a->seed)*.06f, headZ = a->headTilt + sinf(t*1.1f + a->seed)*.09f, headY = sinf(t*.7f + a->seed)*.18f;
  if (fall) {
    float buckle = sinf(fminf(1, a->dead*1.3f)*3.14159f); hipY -= buckle*.28f;
    for (int i = 0; i < 2; i++) { legA[i][0] = lerpf(legA[i][0], i ? -.25f : .12f, fall) - buckle*.6f; legA[i][1] = lerpf(legA[i][1], i ? .5f : .15f, fall) + buckle*1.1f;
      arm[i][0] = lerpf(arm[i][0], a->fall < 0 ? -2.7f + i*.5f : -.3f - i*.4f, fall); arm[i][1] = lerpf(arm[i][1], .5f + i*.5f, fall); arm[i][2] = lerpf(arm[i][2], -.5f, fall); }
    lean = lerpf(lean, .05f, fall); headZ = lerpf(headZ, .5f, fall); headX = lerpf(headX, -a->fall*.2f, fall);
  }
  float scale = ZSCALE[a->model];
  Mat base = mT(a->x, fall*.14f, a->z); CHAIN(base, mRY(a->yaw)); CHAIN(base, mRX(a->fall*1.51f*fall*fall)); CHAIN(base, mS(scale));
  Mat body = mmul(base, mT(0, hipY, 0)); CHAIN(body, mRY(0)); CHAIN(body, mRZ(swayZ)); out[PART_HIPS] = body;
  Mat chest = mmul(body, mRX(lean)); CHAIN(chest, mRY(twist)); CHAIN(chest, mRZ(tilt)); out[PART_TORSO] = chest;
  Mat head = mmul(chest, mT(0, .545f, 0)); CHAIN(head, mRY(headY)); CHAIN(head, mRX(headX)); CHAIN(head, mRZ(headZ)); out[PART_HEAD] = head;
  for (int s = 0; s < 2; s++) {
    float sd = s ? 1 : -1;
    Mat up = mmul(chest, mT(sd*.212f*(scale > 1 ? 1.12f : 1), .455f, 0)); CHAIN(up, mRZ(sd*arm[s][1])); CHAIN(up, mRX(arm[s][0]));
    Mat fore = mmul(up, mT(0, -.29f, 0)); CHAIN(fore, mRZ(sd*arm[s][3])); CHAIN(fore, mRX(arm[s][2]));
    Mat thigh = mmul(body, mT(sd*.092f, -.03f, 0)); CHAIN(thigh, mRZ(sd*.035f)); CHAIN(thigh, mRX(legA[s][0]));
    Mat shin = mmul(thigh, mT(0, -.43f, 0)); CHAIN(shin, mRX(legA[s][1]));
    out[s ? PART_UPPER_R : PART_UPPER_L] = up; out[s ? PART_FORE_R : PART_FORE_L] = fore; out[s ? PART_THIGH_R : PART_THIGH_L] = thigh; out[s ? PART_SHIN_R : PART_SHIN_L] = shin;
  }
}
