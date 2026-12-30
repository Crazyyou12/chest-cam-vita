#!/usr/bin/env python3
"""Pulls the warehouse, carbine, hands, textures and baked lighting out of the browser game, so the Vita shows the same data."""
import re,sys,base64,json,struct,os,random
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
assert text.count("if(att.sight==='iron')iron();")==1
text=text.replace("if(att.sight==='iron')iron();","if(att.sight==='none'){}else if(att.sight==='iron')iron();")
def big_map(n=32,seed=5):
    """A 96 m square yard of containers and buildings; every open square can be reached."""
    R=random.Random(seed);g=[['#' if i in(0,n-1) or j in(0,n-1) else '.' for i in range(n)] for j in range(n)]
    def clear(x0,y0,w,h): return all(g[j][i]=='.' for j in range(y0,y0+h) for i in range(x0,x0+w))
    def keep(i,j): return (i<5 and j<5) or (i>n-7 and j>n-7)        # the way in and the way out stay open
    made=0
    for _ in range(4000):                                           # buildings with two doorways
        if made>=6: break
        w,h=R.randint(5,7),R.randint(5,6);x,y=R.randint(2,n-2-w),R.randint(2,n-2-h)
        if not clear(x-1,y-1,w+2,h+2) or any(keep(i,j) for i in(x,x+w-1) for j in(y,y+h-1)): continue
        for i in range(x,x+w): g[y][i]=g[y+h-1][i]='#'
        for j in range(y,y+h): g[j][x]=g[j][x+w-1]='#'
        a,b=R.sample(range(4),2)
        for d in(a,b):
            if d<2: g[y if d==0 else y+h-1][R.randint(x+1,x+w-2)]='.'
            else: g[R.randint(y+1,y+h-2)][x if d==2 else x+w-1]='.'
        made+=1
    made=0
    for _ in range(4000):                                           # containers and cover
        if made>=34: break
        w,h=R.choice([(1,2),(2,1),(1,3),(3,1),(2,2),(1,1)]);x,y=R.randint(2,n-2-w),R.randint(2,n-2-h)
        if not clear(x-1,y-1,w+2,h+2) or keep(x,y) or keep(x+w-1,y+h-1): continue
        for j in range(y,y+h):
            for i in range(x,x+w): g[j][i]='#'
        made+=1
    seen={(1,1)};q=[(1,1)]
    for i,j in q:
        for c in((i+1,j),(i-1,j),(i,j+1),(i,j-1)):
            if c not in seen and g[c[1]][c[0]]=='.': seen.add(c);q.append(c)
    for j in range(n):
        for i in range(n):
            if g[j][i]=='.' and (i,j) not in seen: g[j][i]='#'
    return [''.join(r) for r in g]
def big_page(t):
    n=32;m=big_map(n)
    def cells(k,step,off): return [[i,j] for j in range(off,n-1,step) for i in range(off,n-1,step) if m[j][i]=='.']
    lamps=cells(m,5,3);sky=cells(m,9,5)
    wins=[[i,0,0,1] for i in range(3,n-2,4)]+[[i,n-1,0,-1] for i in range(5,n-2,4)]+[[0,j,1,0] for j in range(4,n-2,5)]+[[n-1,j,-1,0] for j in range(3,n-2,5)]
    def sub(a,b,c=1):
        nonlocal t
        assert t.count(a)==c,(a,t.count(a)); t=t.replace(a,b)
    a=t.index('const MAP=[');b=t.index('const N=16,');t=t[:a]+'const MAP='+json.dumps(m)+';\n'+t[b:]
    sub('const N=16,','const N=32,')
    a=t.index('const LAMPS=[');b=t.index('const SKY=',a);t=t[:a]+'const LAMPS='+json.dumps(lamps)+'.map(([i,j])=>({x:(i+.5)*C,z:(j+.5)*C}));\n'+t[b:]
    sub('const SKY=[[3,2],[11,10],[2,8]]','const SKY='+json.dumps(sky))
    sub('[[3,0,0,1],[9,0,0,1],[13,0,0,1],[0,4,1,0],[0,9,1,0],[0,13,1,0],[15,3,-1,0],[15,10,-1,0],[5,15,0,-1],[9,15,0,-1],[13,15,0,-1]]',json.dumps(wins))
    sub('sr()>.26)','sr()>.2)')
    sub('k<260;k++){const c=pick(open)','k<450;k++){const c=pick(open)')
    # sharper floor light over the larger ground, and smaller wall tiles so every wall fits in one picture
    sub('const R=384,f=cv(R)','const R=512,f=cv(R)')
    sub('const tx=k%30*34,ty=(k/30|0)*40;','const tx=k%60*17,ty=(k/60|0)*20;')
    sub('U=(u,v)=>[(tx+1+u*32)/1024,(ty+1+v*38)/1024]','U=(u,v)=>[(tx+1+u*15)/1024,(ty+1+v*18)/1024]')
    sub('for(let y=0;y<40;y++)for(let x=0;x<34;x++){','for(let y=0;y<20;y++)for(let x=0;x<17;x++){')
    sub('const u=clamp((x-.5)/32,.02,.98),v=clamp((y-.5)/38,0,1)','const u=clamp((x-.5)/15,.02,.98),v=clamp((y-.5)/18,0,1)')
    # far more of everything is in view, so each piece gets fewer triangles
    sub('for(const y of[.02,.95,H-.06])columnB.torus','for(const y of[.95])columnB.torus')
    sub('const n=Math.min(10,o.n||10),m=Math.max(5,n*.6|0);','const n=Math.min(7,o.n||7),m=Math.max(4,n*.6|0);')
    sub('return this.grid(14,5,(i,j)=>','return this.grid(9,4,(i,j)=>')
    sub('{n:24,cap:.04,s:.3}','{n:9,cap:.04,s:.3}')
    sub('{n:14,sub:2,s:.05}','{n:7,sub:1,s:.05}')
    for a in('{ch:.02});','{ch:.012});','{ch:.008});'):
        k=t.count(a); assert k; t=t.replace(a,a[:-3]+',flat:true});')
    faces=sum(1 for j in range(n) for i in range(n) if m[j][i]=='#' for a,b in((1,0),(-1,0),(0,1),(0,-1)) if 0<=i+a<n and 0<=j+b<n and m[j+b][i+a]=='.')
    assert faces<=60*51,faces; print('big map: wall faces',faces,'open squares',sum(r.count('.') for r in m)); print('\n'.join(m))
    return t
JS=r"""()=>{
const F={},b64=a=>{const u=new Uint8Array(a.buffer,a.byteOffset,a.byteLength);let s='';for(let i=0;i<u.length;i+=32768)s+=String.fromCharCode.apply(null,u.subarray(i,i+32768));return btoa(s)};
const read=(m,M)=>{if(!m||!m.n)return new Float32Array(0);const a=new Float32Array(m.n*15);gl.bindBuffer(gl.ARRAY_BUFFER,m.b);gl.getBufferSubData(gl.ARRAY_BUFFER,0,a);
  if(M)for(let i=0;i<a.length;i+=15){const p=xp(M,[a[i],a[i+1],a[i+2]]),n=xd(M,[a[i+3],a[i+4],a[i+5]]);a.set(p,i);a.set(n,i+3)}return a};
const tex=(name,t,S)=>{const f=gl.createFramebuffer();gl.bindFramebuffer(gl.FRAMEBUFFER,f);gl.framebufferTexture2D(gl.FRAMEBUFFER,gl.COLOR_ATTACHMENT0,gl.TEXTURE_2D,t,0);const d=new Uint8Array(S*S*4);gl.readPixels(0,0,S,S,gl.RGBA,gl.UNSIGNED_BYTE,d);gl.bindFramebuffer(gl.FRAMEBUFFER,null);gl.deleteFramebuffer(f);F[name+'.rgba']=b64(d)};
const mesh=(n,m,M)=>F[n+'.mesh']=b64(read(m,M));
mesh('wall',M_wall);mesh('floor',M_floor);mesh('ceil',M_ceil);mesh('detail',M_detail);mesh('column',M_column);
tex('t_floor',TX.floor,512);tex('t_wall',TX.wall,512);tex('t_ceil',TX.ceil,512);tex('t_wood',TX.wood,512);tex('t_grain',TX.grain,256);
const G0=SIZE>60?128:64,IDS_=0,info={};
if(SIZE>60){const B0=Build.prototype.box;Build.prototype.box=function(w,h,d,p,c,o={}){return B0.call(this,w,h,d,p,c,{...o,ch:.001,flat:true})}}
for(const night of[0,1]){const k=night?'night':'day';bakeStamp='';bake(!!night,true);
  tex('lm_floor_'+k,lmFloor,SIZE>60?512:384);tex('lm_wall_'+k,lmWall,1024);mesh('glow_'+k,M_glow);
  const g=new Float32Array(G0*G0*9);for(let j=0;j<G0;j++)for(let i=0;i<G0;i++){const l=probe((i+.5)/G0*SIZE,(j+.5)/G0*SIZE,1.35);g.set([...l.amb,...l.dirCol,...l.dir],(j*G0+i)*9)}
  F['probe_'+k+'.bin']=b64(g);info[k]={amb:ambient.slice(),fog:fogColor.slice()}}
const wood=[],other=[];for(const p of props){(p.kind==='crate'?wood:other).push(read(p.mesh,p.m))}
for(const[n,l]of[['props_wood',wood],['props_other',other]]){const a=new Float32Array(l.reduce((s,x)=>s+x.length,0));let o=0;for(const x of l){a.set(x,o);o+=x.length}F[n+'.mesh']=b64(a)}
info.props=props.map(p=>[p.x,p.z,p.hw]);info.prop_h=props.map(p=>p.h);info.map=MAP;info.sky=SKY;info.windows=WINDOWS;
if(SIZE!==48)return{F,info};
mesh('pk_ammo',PICKUP.ammo);mesh('pk_health',PICKUP.health);
/* zombies with fewer sides, so a dozen of them fit on the Vita */
const L0=Build.prototype.loft,G0_=Build.prototype.grid;let inLoft=false;
Build.prototype.loft=function(sec,c,o={}){inLoft=true;const r=L0.call(this,sec,c,{...o,n:Math.max(5,Math.round((o.n||12)*.5)),sub:o.sub?1:0});inLoft=false;return r};
Build.prototype.grid=function(rows,cols,fn,c,o){if(!inLoft&&rows*cols>50){const r=Math.max(5,Math.round(rows*.5)),k=Math.max(8,Math.round(cols*.5));return G0_.call(this,r,k,(i,j)=>fn(i*rows/r,j*cols/k),c,o)}return G0_.call(this,rows,cols,fn,c,o)};
const PARTS=['hips','torso','head','upper','fore','thigh','shin'],scales=[];
for(let z=0;z<6;z++){const m=model('z'+z);scales.push(m.scale);for(const n of PARTS)mesh('z'+z+'_'+n,m[n])}
Build.prototype.loft=L0;Build.prototype.grid=G0_;
for(const k of['wrap','mag','slap','pinch','under']){mesh('h_'+k,HANDS[k].hand);mesh('a_'+k,HANDS[k].arm)}
info.scales=scales;info.wr=HAND_R.w;info.wrists=['wrap','mag','slap','pinch','under'].map(k=>HANDS[k].w);
/* every sound the zombie mode uses, rendered from the same synthesiser */
ac=new OfflineAudioContext(1,1,22050);const sounds=makeSounds(),snd=[],chunks=[];
for(const n of['shot_carbine','shot_smg','shot_shotgun','shot_marksman','shot_pistol','shot_revolver','sup_carbine','sup_smg','sup_shotgun','sup_marksman','sup_pistol','step','groan','snarl','gurgle','hit','release','magOut','magIn','seat','tap','boltBack','boltRelease','dry','slide','bell','cloth','shellIn','pumpBack','pumpFwd','cylOpen','cylClose','brass','shellDrop','magFloor']){
  const l=Array.isArray(sounds[n])?sounds[n]:[sounds[n]];snd.push([n,chunks.length,l.length]);
  for(const b of l){const d=b.getChannelData(0),a=new Int16Array(d.length);for(let i=0;i<d.length;i++)a[i]=Math.max(-1,Math.min(1,d[i]))*32000;chunks.push(a)}}
const all=new Int16Array(chunks.reduce((t,c)=>t+c.length,0)),offs=[];let o2=0;for(const c of chunks){offs.push([o2,c.length]);all.set(c,o2);o2+=c.length}
F['sounds.pcm']=b64(all);info.snd=snd;info.offs=offs;
mesh('hand_r',HAND_R.hand);mesh('arm_r',HAND_R.arm);
const IDS=['carbine','smg','shotgun','marksman','pistol','revolver'],ORDER={sight:['iron','dot','holo','scope'],muzzle:['none','sup','comp'],under:['none','grip','light','laser'],mag:['std','ext']};
const bare={sight:'none',muzzle:'none',under:'none',mag:'std'},put=(n,a)=>{F[n+'.mesh']=b64(a)},guns=[];
for(const id of IDS){
  const d=GUNS[id],base=buildGun(id,{...bare}),B=read(base.body),S=read(base.slide),al=ALLOW[id];
  const tail=(a,from,what)=>{for(let i=0;i<from.length;i+=1)if(Math.abs(a[i]-from[i])>1e-6&&(i%15)<6)throw Error(id+' '+what+' moved the gun');return a.slice(from.length)};
  put('g_'+id+'_body',B);put('g_'+id+'_slide',S);mesh('g_'+id+'_mag',base.mag);mesh('g_'+id+'_cyl',base.cyl);mesh('g_'+id+'_pump',base.pump);
  const G_={name:d.name,dmg:d.dmg,rate:d.rate,kick:d.kick,spread:d.spread,tac:d.tac||0,empty:d.empty||0,pellets:d.pellets||1,auto:d.auto?1:0,mag:d.mag,ext:d.ext||d.mag,res:d.res,
    hip:base.hip,ads:base.ads,muzzle:base.muzzle,well:base.well,axis:base.axis,bolt:base.bolt.p,pull:base.bolt.pull||0,rack:base.bolt.kind==='rack'?1:0,cyl:base.cylPos,port:base.port,eject:base.eject,
    sight:[],muz:[],lhand:[],style:[],allow:['sight','muzzle','under','mag'].map(k=>ORDER[k].reduce((m,v,i)=>m|(al[k].includes(v)?1<<i:0),0))};
  ORDER.sight.forEach((v,i)=>{let w=base;if(al.sight.includes(v)){w=buildGun(id,{...bare,sight:v});put('g_'+id+'_s'+i,id==='pistol'?tail(read(w.slide),S,v):tail(read(w.body),B,v))}G_.sight.push(w.sight)});
  ORDER.muzzle.forEach((v,i)=>{let w=base;if(i&&al.muzzle.includes(v)){w=buildGun(id,{...bare,muzzle:v});put('g_'+id+'_m'+i,tail(read(w.body),B,v))}G_.muz.push(w.muzzle)});
  ORDER.under.forEach((v,i)=>{let w=base;if(i&&al.under.includes(v)){w=buildGun(id,{...bare,under:v});put('g_'+id+'_u'+i,tail(read(w.body),B,v))}
    G_.lhand.push(w.lhand);G_.style.push(['wrap','mag','slap','pinch','under'].indexOf(w.style))});
  if(al.mag.includes('ext')){const w=buildGun(id,{...bare,mag:'ext'});mesh('g_'+id+'_magx',w.mag);if(id==='shotgun')mesh('g_'+id+'_bodyx',w.body)}
  guns.push(G_);
}
info.guns=guns;
mesh('case',CASE);mesh('shell',SHELL);mesh('loader',LOADER);
F['font.rgba']=(()=>{const c=document.createElement('canvas');c.width=1024;c.height=512;const x=c.getContext('2d');x.font='bold 64px monospace';x.textBaseline='top';x.fillStyle='#fff';
  for(let i=0;i<95;i++)x.fillText(String.fromCharCode(32+i),(i%16)*64+8,(i/16|0)*84+8);return b64(x.getImageData(0,0,1024,512).data)})();
return{F,info}}"""
def run(html):
    open(page,'w').write('<!doctype html><meta charset="utf-8"><body>'+html+'</body>')
    with sync_playwright() as p:
        b=p.chromium.launch(args=['--use-angle=swiftshader','--enable-unsafe-swiftshader','--ignore-gpu-blocklist'])
        pg=b.new_page();pg.set_default_timeout(900000);errors=[]
        pg.on('pageerror',lambda e:errors.append(str(e)))
        pg.route(re.compile(r'https://fonts\..*'),lambda r:r.abort())
        pg.goto('file://'+os.path.abspath(page));pg.wait_for_timeout(1500)
        r=pg.evaluate(JS);b.close()
    os.remove(page);assert not errors,errors
    return r
def hub_page(t):
    n=9;m=['#'*n]+['#'+'.'*(n-2)+'#']*(n-2)+['#'*n]
    def sub(a,b):
        nonlocal t
        assert t.count(a)==1,(a,t.count(a)); t=t.replace(a,b)
    a=t.index('const MAP=[');b=t.index('const N=16,');t=t[:a]+'const MAP='+json.dumps(m)+';\n'+t[b:]
    sub('const N=16,','const N=9,')
    a=t.index('for(const c of open){\n  const sides');b=t.index('const LAMPS=[',a)
    P=[dict(x=3.7,z=z,kind='crate',barrel=False,hw=.47,h=.92,rot=0) for z in(11.3,13.5,15.7)]
    P+=[dict(x=x,z=z,kind='barrel',barrel=True,hw=.34,h=1.05,rot=0) for x,z in((3.6,3.6),(4.4,3.5),(23.4,3.6),(23.4,23.4))]
    P+=[dict(x=3.8,z=23.2,kind='sacks',barrel=False,hw=.47,h=.62,rot=0),dict(x=13.5,z=3.6,kind='crate',barrel=False,hw=.47,h=1.65,rot=.05)]
    t=t[:a]+'props.push(...'+json.dumps(P).replace('false','!1').replace('true','!0')+');\n'+t[b:]
    a=t.index('const LAMPS=[');b=t.index('const SKY=',a);t=t[:a]+'const LAMPS=[[2,2],[6,2],[4,4],[1,4],[7,4],[2,6],[6,6]].map(([i,j])=>({x:(i+.5)*C,z:(j+.5)*C}));\n'+t[b:]
    sub('const SKY=[[3,2],[11,10],[2,8]]','const SKY=[[4,3]]')
    sub('[[3,0,0,1],[9,0,0,1],[13,0,0,1],[0,4,1,0],[0,9,1,0],[0,13,1,0],[15,3,-1,0],[15,10,-1,0],[5,15,0,-1],[9,15,0,-1],[13,15,0,-1]]','[[4,0,0,1],[0,2,1,0],[0,6,1,0],[8,2,-1,0],[8,6,-1,0],[4,8,0,-1]]')
    sub('k<260;k++){const c=pick(open)','k<70;k++){const c=pick(open)')
    return t
SUBWAY=["####################"]+["#..................#"]*3+["#..######..######..#"]+["#..................#"]*3+["#...#...#..#...#...#"]+["#..................#"]*3+[
 "####..########..####","#.........#........#","#.........#..##....#","#..#..#............#","#...........##.....#","#.........#......#.#","#.........#........#","####################"]
def subway_page(t):
    """An underground station: two halves of a train on the platform, pillars, few lamps and no daylight."""
    n=20;m=SUBWAY
    def sub(a,b):
        nonlocal t
        assert t.count(a)==1,(a,t.count(a)); t=t.replace(a,b)
    a=t.index('const MAP=[');b=t.index('const N=16,');t=t[:a]+'const MAP='+json.dumps(m)+';\n'+t[b:]
    sub('const N=16,','const N=20,')
    a=t.index('for(const c of open){\n  const sides');b=t.index('const LAMPS=[',a)
    P=[dict(x=x,z=z,kind=k,barrel=k=='barrel',hw=.34 if k=='barrel' else .47,h=h,rot=r) for x,z,k,h,r in(
      (3.7,3.7,'crate',.92,.1),(56.3,23.0,'barrel',1.05,0),(30,3.7,'sacks',.62,0),(16.5,28.5,'crate',.92,.4),(43.5,28.5,'crate',1.65,0),
      (25.5,40,'barrel',1.05,0),(3.7,56,'sacks',.62,0),(45,45,'crate',.92,.2),(56.2,40,'barrel',1.05,0),(34,55.8,'crate',.92,0))]
    t=t[:a]+'props.push(...'+json.dumps(P).replace('false','!1').replace('true','!0')+');\n'+t[b:]
    a=t.index('const LAMPS=[');b=t.index('const SKY=',a);t=t[:a]+'const LAMPS=[[2,2],[9,2],[17,2],[5,6],[14,6],[2,10],[10,10],[17,10],[5,15],[14,14],[17,17]].map(([i,j])=>({x:(i+.5)*C,z:(j+.5)*C}));\n'+t[b:]
    sub('const SKY=[[3,2],[11,10],[2,8]]','const SKY=[[1,1]]')
    sub('[[3,0,0,1],[9,0,0,1],[13,0,0,1],[0,4,1,0],[0,9,1,0],[0,13,1,0],[15,3,-1,0],[15,10,-1,0],[5,15,0,-1],[9,15,0,-1],[13,15,0,-1]]','[[9,0,0,1]]')
    sub('k<260;k++){const c=pick(open)','k<200;k++){const c=pick(open)')
    return t
big=run(big_page(text));hub=run(hub_page(text));tube=run(subway_page(text));r=run(text)
for n,d in tube['F'].items():
    if '_day' not in n: r['F']['u_'+n]=d      # it is always dark underground
for n,d in hub['F'].items(): r['F']['s_'+n]=d
for n,d in big['F'].items(): r['F']['b_'+n]=d
for n,d in r['F'].items():
    data=base64.b64decode(d);open(out+'/'+n,'wb').write(data)
    print(n,len(data)//180 if n.endswith('.mesh') else len(data))
I=r['info']
f=lambda v:'{'+','.join(f(x) for x in v)+'}' if isinstance(v,list) else f'{float(v):.6f}f'
h=['/* written by tools/export.py from the browser game; do not edit */']
h.append('typedef struct { const char *name; float dmg, rate, kick, spread, tac, empty; int pellets, automatic, mag, ext, res; float hip[3], ads, muzzle[2], well[3], axis[3], bolt[3], pull; int rack; float cyl[3], port[3], eject[3], sight[4][2], muz[3][2], lhand[4][3]; int style[4]; unsigned char allow[4]; } GunDef;')
rows=[]
for q in I['guns']:
    ints=lambda k:str(int(q[k]))
    row=['"%s"'%q['name']]+[f(q[k]) for k in('dmg','rate','kick','spread','tac','empty')]+[ints(k) for k in('pellets','auto','mag','ext','res')]
    row+=[f(q[k]) for k in('hip','ads','muzzle','well','axis','bolt','pull')]+[ints('rack')]+[f(q[k]) for k in('cyl','port','eject','sight','muz','lhand')]
    row+=['{'+','.join(str(int(v)) for v in q[k])+'}' for k in('style','allow')]
    rows.append('{'+','.join(row)+'}')
h.append('#define GUNS 6\nstatic const GunDef GUN[GUNS]={\n'+',\n'.join(rows)+'};')
h.append('static const float GUN_WR[]='+f(I['wr'])+';')
for k in ('day','night'):
    h.append(f'static const float AMB_{k.upper()}[]={f(I[k]["amb"])};\nstatic const float FOG_{k.upper()}[]={f(I[k]["fog"])};')
h.append('static const float ZSCALE[]='+f([float(v) for v in I['scales']])+';')
h.append('static const float WRISTS[5][3]={'+','.join(f(q) for q in I['wrists'])+'};')
sh=['/* written by tools/export.py; do not edit */']
for n,first,count in I['snd']: sh.append(f'#define SND_{n.upper()} {first}\n#define N_{n.upper()} {count}')
sh.append(f'#define SND_TOTAL {len(I["offs"])}')
sh.append('static const int SND_OFF[][2]={'+','.join('{%d,%d}'%tuple(q) for q in I['offs'])+'};')
open(out+'/../src/sounds.h','w').write('\n'.join(sh)+'\n')
h.append('typedef struct { int n; const char *const *map; const float (*props)[3]; const float *prop_h; int nprops; const float (*sky)[2]; int nsky; const float (*windows)[4]; int nwindows; } Level;')
for i,L in enumerate((I,big['info'],hub['info'],tube['info'])):
    h.append(f'static const char *const MAP{i}[]={{'+','.join(f'"{q}"' for q in L['map'])+'};')
    h.append(f'static const float PROPS{i}[][3]={{'+','.join(f(q) for q in L['props'])+'};')
    h.append(f'static const float PROP_H{i}[]={{'+','.join(f(float(v)) for v in L['prop_h'])+'};')
    h.append(f'static const float SKY{i}[][2]={{'+','.join(f([q['x'],q['z']]) for q in L['sky'])+'};')
    h.append(f'static const float WINDOWS{i}[][4]={{'+','.join(f([q['x'],q['z'],float(q['a']),float(q['b'])]) for q in L['windows'])+'};')
h.append('static const Level LEVELS[4]={'+','.join('{%d,MAP%d,PROPS%d,PROP_H%d,%d,SKY%d,%d,WINDOWS%d,%d}'%(len(L['map']),i,i,i,len(L['props']),i,len(L['sky']),i,len(L['windows'])) for i,L in enumerate((I,big['info'],hub['info'],tube['info'])))+'};')
open(out+'/../src/level.h','w').write('\n'.join(h)+'\n')
print(len(I["guns"]),"guns")
