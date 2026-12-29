#!/usr/bin/env python3
"""Pulls the warehouse, carbine, hands, textures and baked lighting out of the browser game, so the Vita shows the same data."""
import re,sys,base64,json,struct,os
from playwright.sync_api import sync_playwright
src,out=sys.argv[1],sys.argv[2]
page=out+'/../_page.html'
text=open(src).read()
# the Vita draws far fewer triangles than a PC or phone, so small round things get fewer sides
for a,b in [('k<900;k++){const c=pick(open)','k<260;k++){const c=pick(open)'),("{r:[rand(-.3,.3),rand(0,6),rand(-.3,.3)],ch:.004}","{r:[rand(-.3,.3),rand(0,6),rand(-.3,.3)],ch:.001,flat:true}"),
  ('.13,.13,c,{s:.35,n:20}','.13,.13,c,{s:.35,n:10}'),('.142,.138,[.5,.4,.05],{s:.2,n:20}','.142,.138,[.5,.4,.05],{s:.2,n:10}'),
  ('return this.grid(24,10,(i,j)=>','return this.grid(14,5,(i,j)=>'),('{n:8});detailB','{n:6});detailB'),
  ('const n=o.n||14,m=Math.max(6,n*.6|0);','const n=Math.min(10,o.n||10),m=Math.max(5,n*.6|0);')]:
    assert text.count(a)>=1,a; text=text.replace(a,b)
open(page,'w').write('<!doctype html><meta charset="utf-8"><body>'+text+'</body>')
JS=r"""()=>{
const F={},b64=a=>{const u=new Uint8Array(a.buffer,a.byteOffset,a.byteLength);let s='';for(let i=0;i<u.length;i+=32768)s+=String.fromCharCode.apply(null,u.subarray(i,i+32768));return btoa(s)};
const read=(m,M)=>{if(!m||!m.n)return new Float32Array(0);const a=new Float32Array(m.n*15);gl.bindBuffer(gl.ARRAY_BUFFER,m.b);gl.getBufferSubData(gl.ARRAY_BUFFER,0,a);
  if(M)for(let i=0;i<a.length;i+=15){const p=xp(M,[a[i],a[i+1],a[i+2]]),n=xd(M,[a[i+3],a[i+4],a[i+5]]);a.set(p,i);a.set(n,i+3)}return a};
const tex=(name,t,S)=>{const f=gl.createFramebuffer();gl.bindFramebuffer(gl.FRAMEBUFFER,f);gl.framebufferTexture2D(gl.FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.TEXTURE_2D,t,0);const d=new Uint8Array(S*S*4);gl.readPixels(0,0,S,S,gl.RGBA,gl.UNSIGNED_BYTE,d);gl.bindFramebuffer(gl.FRAMEBUFFER,null);gl.deleteFramebuffer(f);F[name+'.rgba']=b64(d)};
const mesh=(n,m,M)=>F[n+'.mesh']=b64(read(m,M));
mesh('wall',M_wall);mesh('floor',M_floor);mesh('ceil',M_ceil);mesh('detail',M_detail);mesh('column',M_column);
tex('t_floor',TX.floor,512);tex('t_wall',TX.wall,512);tex('t_ceil',TX.ceil,512);tex('t_wood',TX.wood,512);tex('t_grain',TX.grain,256);
const G0=64,info={};
for(const night of[0,1]){const k=night?'night':'day';bakeStamp='';bake(!!night,true);
  tex('lm_floor_'+k,lmFloor,384);tex('lm_wall_'+k,lmWall,1024);mesh('glow_'+k,M_glow);
  const g=new Float32Array(G0*G0*9);for(let j=0;j<G0;j++)for(let i=0;i<G0;i++){const l=probe((i+.5)/G0*SIZE,(j+.5)/G0*SIZE,1.35);g.set([...l.amb,...l.dirCol,...l.dir],(j*G0+i)*9)}
  F['probe_'+k+'.bin']=b64(g);info[k]={amb:ambient.slice(),fog:fogColor.slice()}}
const wood=[],other=[];for(const p of props){(p.kind==='crate'?wood:other).push(read(p.mesh,p.m))}
for(const[n,l]of[['props_wood',wood],['props_other',other]]){const a=new Float32Array(l.reduce((s,x)=>s+x.length,0));let o=0;for(const x of l){a.set(x,o);o+=x.length}F[n+'.mesh']=b64(a)}
const g=makeGun('carbine'),w=g.m;
mesh('pk_ammo',PICKUP.ammo);mesh('pk_health',PICKUP.health);
/* zombies with fewer sides, so a dozen of them fit on the Vita */
const L0=Build.prototype.loft,G0_=Build.prototype.grid;let inLoft=false;
Build.prototype.loft=function(sec,c,o={}){inLoft=true;const r=L0.call(this,sec,c,{...o,n:Math.max(5,Math.round((o.n||12)*.5)),sub:o.sub?1:0});inLoft=false;return r};
Build.prototype.grid=function(rows,cols,fn,c,o){if(!inLoft&&rows*cols>50){const r=Math.max(5,Math.round(rows*.5)),k=Math.max(8,Math.round(cols*.5));return G0_.call(this,r,k,(i,j)=>fn(i*rows/r,j*cols/k),c,o)}return G0_.call(this,rows,cols,fn,c,o)};
const PARTS=['hips','torso','head','upper','fore','thigh','shin'],scales=[];
for(let z=0;z<6;z++){const m=model('z'+z);scales.push(m.scale);for(const n of PARTS)mesh('z'+z+'_'+n,m[n])}
Build.prototype.loft=L0;Build.prototype.grid=G0_;
for(const k of['wrap','mag','slap','pinch']){mesh('h_'+k,HANDS[k].hand);mesh('a_'+k,HANDS[k].arm)}
info.scales=scales;info.wrists=['wrap','mag','slap','pinch'].map(k=>HANDS[k].w);
info.bolt={rack:w.bolt.kind==='rack'?1:0,p:w.bolt.p,pull:w.bolt.pull||0,axis:w.axis};
/* every sound the zombie mode uses, rendered from the same synthesiser */
ac=new OfflineAudioContext(1,1,22050);const sounds=makeSounds(),snd=[],chunks=[];
for(const n of['shot_carbine','step','groan','snarl','gurgle','hit','release','magOut','magIn','seat','tap','boltBack','boltRelease','dry','slide','bell','cloth']){
  const l=Array.isArray(sounds[n])?sounds[n]:[sounds[n]];snd.push([n,chunks.length,l.length]);
  for(const b of l){const d=b.getChannelData(0),a=new Int16Array(d.length);for(let i=0;i<d.length;i++)a[i]=Math.max(-1,Math.min(1,d[i]))*32000;chunks.push(a)}}
const all=new Int16Array(chunks.reduce((t,c)=>t+c.length,0)),offs=[];let o2=0;for(const c of chunks){offs.push([o2,c.length]);all.set(c,o2);o2+=c.length}
F['sounds.pcm']=b64(all);info.snd=snd;info.offs=offs;
mesh('gun_body',w.body);mesh('gun_slide',w.slide);mesh('gun_mag',w.mag);
mesh('hand_r',HAND_R.hand);mesh('arm_r',HAND_R.arm);const L=HANDS[w.style];
F['font.rgba']=(()=>{const c=document.createElement('canvas');c.width=256;c.height=128;const x=c.getContext('2d');x.font='bold 16px monospace';x.textBaseline='top';x.fillStyle='#fff';
  for(let i=0;i<95;i++)x.fillText(String.fromCharCode(32+i),(i%16)*16+2,(i/16|0)*21+2);return b64(x.getImageData(0,0,256,128).data)})();
info.gun={hip:w.hip,sight:w.sight,ads:w.ads,muzzle:w.muzzle,lhand:w.lhand,well:w.well,wr:HAND_R.w,wl:L.w,under:g.att.under,sight_type:g.att.sight,rate:g.d.rate,mag:g.cap,res:g.res,kick:g.d.kick};
info.props=props.map(p=>[p.x,p.z,p.hw]);info.prop_h=props.map(p=>p.h);info.map=MAP;info.sky=SKY;info.windows=WINDOWS;
return{F,info}}"""
with sync_playwright() as p:
    b=p.chromium.launch(args=['--use-angle=swiftshader','--enable-unsafe-swiftshader','--ignore-gpu-blocklist'])
    pg=b.new_page();pg.set_default_timeout(300000)
    pg.route(re.compile(r'https://fonts\..*'),lambda r:r.abort())
    pg.goto('file://'+os.path.abspath(page));pg.wait_for_timeout(1500)
    r=pg.evaluate(JS);b.close()
os.remove(page)
for n,d in r['F'].items():
    data=base64.b64decode(d);open(out+'/'+n,'wb').write(data)
    print(n,len(data)//180 if n.endswith('.mesh') else len(data))
I=r['info'];G=I['gun']
f=lambda v:'{'+','.join(f'{x:.6f}f' for x in v)+'}' if isinstance(v,list) else f'{v:.6f}f'
h=['/* written by tools/export.py from the browser game; do not edit */']
for k in ('hip','muzzle','lhand','well','wr','wl'):h.append(f'static const float GUN_{k.upper()}[]={f(G[k])};')
h.append(f'static const float GUN_SIGHT[]={f(G["sight"])};')
for k in ('ads','rate','kick'):h.append(f'#define GUN_{k.upper()} {f(float(G[k]))}')
h.append(f'#define GUN_MAG {int(G["mag"])}\n#define GUN_RES {int(G["res"])}')
for k in ('day','night'):
    h.append(f'static const float AMB_{k.upper()}[]={f(I[k]["amb"])};\nstatic const float FOG_{k.upper()}[]={f(I[k]["fog"])};')
h.append('static const float PROP_H[]={'+','.join(f(float(v)) for v in I['prop_h'])+'};')
h.append('static const float ZSCALE[]='+f([float(v) for v in I['scales']])+';')
h.append('static const float WRISTS[4][3]={'+','.join(f(q) for q in I['wrists'])+'};')
B=I['bolt'];h.append(f'#define BOLT_RACK {B["rack"]}\n#define BOLT_PULL {f(float(B["pull"]))}\nstatic const float BOLT_P[]={f(B["p"])};\nstatic const float MAG_AXIS[]={f(B["axis"])};')
sh=['/* written by tools/export.py; do not edit */']
for n,first,count in I['snd']: sh.append(f'#define SND_{n.upper()} {first}\n#define N_{n.upper()} {count}')
sh.append(f'#define SND_TOTAL {len(I["offs"])}')
sh.append('static const int SND_OFF[][2]={'+','.join('{%d,%d}'%tuple(q) for q in I['offs'])+'};')
open(out+'/../src/sounds.h','w').write('\n'.join(sh)+'\n')
h.append('static const float PROPS[][3]={'+','.join(f(q) for q in I['props'])+'};')
h.append('static const char *MAP[]={'+','.join(f'"{q}"' for q in I['map'])+'};')
h.append('static const float SKY[][2]={'+','.join(f([q['x'],q['z']]) for q in I['sky'])+'};')
h.append('static const float WINDOWS[][4]={'+','.join(f([q['x'],q['z'],float(q['a']),float(q['b'])]) for q in I['windows'])+'};')
open(out+'/../src/level.h','w').write('\n'.join(h)+'\n')
print(G)
