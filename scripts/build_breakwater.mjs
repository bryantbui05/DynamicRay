import { mkdirSync, writeFileSync } from "node:fs";
import { dirname } from "node:path";
import { fileURLToPath } from "node:url";
import { addBreakwaterCharacters } from "./breakwater_characters.mjs";
import { addBreakwaterProps } from "./breakwater_props.mjs";
import { districtSites } from "./breakwater_district.mjs";

// Breakwater Basin is an original, deterministic coastal environment.
// Run this script to rebuild the renderer's mesh and texture asset.

const sin=Math.sin,cos=Math.cos, PI=Math.PI, clamp=(x,a=0,b=1)=>Math.max(a,Math.min(b,x)), mix=(a,b,t)=>a+(b-a)*t;
const smooth=(a,b,x)=>{let t=clamp((x-a)/(b-a));return t*t*(3-2*t)};
const fract=x=>x-Math.floor(x);
const hash=(x,z)=>fract(sin(x*127.1+z*311.7+44.1)*43758.5453123);
function noise(x,z){
  const i=Math.floor(x),j=Math.floor(z),s=smooth(0,1,x-i),t=smooth(0,1,z-j);
  return mix(mix(hash(i,j),hash(i+1,j),s),mix(hash(i,j+1),hash(i+1,j+1),s),t);
}
const fb=(x,z)=>.58*noise(x,z)+.27*noise(x*2.13+4,z*2.13)+.15*noise(x*4.37,z*4.37+8);
const bell=(x,z,cx,cz,sx,sz)=>Math.exp(-(((x-cx)/sx)**2+((z-cz)/sz)**2));
const nearBuilding=(x,z,buffer)=>districtSites.some(site=>
 Math.abs(x-site.x)<site.width/2+buffer&&Math.abs(z-site.z)<site.depth/2+buffer);
function h(x,z){
  const main=bell(x,z,-15,-7,39,29), cape=bell(x,z,27,-13,29,15), tail=bell(x,z,-24,20,16,19);
  const f=fb(x*.075,z*.075)-.5;
  const elevation=-5+9*main+5.5*cape+3.8*tail+10*bell(x,z,-22,-24,20,14)+5*bell(x,z,15,-21,16,12)+f*7*clamp(main+cape+tail);
  const pad=(1-smooth(5.8,8.5,Math.abs(x-22)))*(1-smooth(3.9,6.1,Math.abs(z+13.7)));
  let ground=mix(elevation,Math.min(elevation,5.56),pad);
  for(const site of districtSites){
    const edgeX=site.width/2+.92,edgeZ=site.depth/2+.92;
    const level=(1-smooth(edgeX,edgeX+2.2,Math.abs(x-site.x)))
               *(1-smooth(edgeZ,edgeZ+2.2,Math.abs(z-site.z)));
    ground=mix(ground,site.grade,level);
  }
  return ground;
}
function path(x,z){
  let t=clamp((z+18)/37);
  const coastTrail=(1-smooth(1.3,2.9,Math.abs(x-(15-24*t+3*sin(t*5))))) * smooth(-20,-15,z) * (1-smooth(15,20,z));
  const districtTrail=(1-smooth(.69,1.62,Math.abs(z+3.8+.15*x)))*smooth(-19,-16,x)*(1-smooth(10,12,x));
  const stairsTrail=(1-smooth(.59,1.4,Math.abs(x+6)))*smooth(-11,-10,z)*(1-smooth(-4,-2.7,z));
  return Math.max(coastTrail,districtTrail,stairsTrail);
}
const u8=x=>Math.round(clamp(x)*255);
const textures=[], materials=[];
function tex(name,size,pixel,sampler=0){
 const index=textures.length;
 textures.push({name,size,pixel,repeat:sampler===0});
 return index;
}
const groundMap=tex("Island terrain color — wet sand, grass, dirt and exposed basalt",512,(i,j)=>{
 const x=mix(-68,61,(i+.5)/512),z=mix(-58,49,(j+.5)/512), y=h(x,z);
 const n=fb(x*.30,z*.30), grain=hash(i,j);
 const slope=Math.hypot(h(x+.3,z)-h(x-.3,z),h(x,z+.3)-h(x,z-.3))/.6;
 const grass=smooth(1.3,2.55,y+n*1.28), wet=smooth(-.25,1.0,y+grain*.1);
 const dirt=path(x,z)*smooth(.34,.53,n+.16) + .5*smooth(.57,.75,n);
 const stone=smooth(.49,.94,slope+(.55-n)*.35)*smooth(1.0,2.7,y);
 const dune=[.86,.74,.54], tidal=[.44,.43,.36], green=[.25,.42,.11], loam=[.48,.33,.19], basalt=[.33,.35,.33];
 const ripple=(1-grass)*sin(z*11+x*1.7+fb(x*.7,z*.45)*6)*.035;
 return dune.map((v,c)=>u8(mix(mix(mix(tidal[c],v,wet),mix(green[c],loam[c],clamp(dirt)),grass),basalt[c],stone)*(.8+.26*n+.17*grain+ripple)));
},1);
const brushed=tex("Brushed titanium and chipped marine paint",128,(i,j)=>{
 const seam=i<4||j<3||i>124||j>124, abrasion=hash(i,j), lines=hash(5,j), oxid=fb(i*.047,j*.047);
 const tarnish=smooth(.57,.8,oxid),v=(seam?.43:.74)+.14*lines+.055*abrasion;
 const roughness=seam?1:clamp(.50+.42*tarnish+.13*lines);
 return [u8(v+.16*tarnish),u8(v-.07*tarnish),u8(v-.13*tarnish),u8(roughness)];
});
const timber=tex("Salt-weathered timber grain",128,(i,j)=>{
 const n=noise(i*.045,j*.76), gap=j%32<2, v=gap?.29:.66+.21*n+.08*hash(i,j);
 return [u8(v),u8(v*.79),u8(v*.58)];
});
const canvas=tex("Utility canvas weave",64,(x,y)=>{
 const tone=.91+.05*((x^y)&1)+.04*hash(x,y);
 return [u8(tone),u8(tone),u8(tone)];
});
const slate=tex("Rain-darkened slate and exposed grain",128,(x,y)=>{
 const aggregate=fb(x*.14,y*.18),wet=smooth(.25,.68,fb(x*.05+12,y*.041));
 const v=.43+.18*aggregate-.09*wet+.12*hash(x,y);
 return [u8(v*.94),u8(v),u8(v*1.07),u8(1-.55*wet)];
});
function mat(name,color,metallicFactor,roughnessFactor,extra={},colorTex){
 materials.push({name,color,metallicFactor,roughnessFactor,emission:extra.emissiveFactor||[0,0,0],texture:colorTex??-1});
 return materials.length-1;
}
const m={
 land:mat("Coastal terrain",[1,1,1,1],0,.94,{},groundMap),
 sea:mat("Wind-rippled tidal water",[1,1,1,1],.04,.19),
 foam:mat("Shore break and foam",[.78,.94,.91,1],0,.55),
 basalt:mat("Layered coastal basalt",[1,1,1,1],0,.91),
 grass:mat("Dune grass and wildflowers",[1,1,1,1],0,.96),
 bark:mat("Pine bark",[.29,.19,.105,1],0,.94),
 crown:mat("Wind-shaped pine needles",[1,1,1,1],0,.92),
 steel:mat("Galvanized structural steel",[.57,.65,.73,1],.73,.35,{},brushed),
 dark:mat("Graphite coated steel",[.15,.21,.245,1],.68,.41,{},brushed),
 blue:mat("Lagoon blue marine enamel",[.08,.43,.56,1],.39,.36,{},brushed),
 amber:mat("Amber safety enamel",[.95,.39,.065,1],.32,.38,{},brushed),
 concrete:mat("Warm precast concrete",[.52,.50,.43,1],0,.9),
 windows:mat("Blue observation glazing",[.10,.26,.37,1],.64,.095),
 wood:mat("Weathered jetty boards",[.76,.61,.42,1],0,.86,{},timber),
 beacon:mat("Navigation beacons",[1,.46,.13,1],0,.3,{emissiveFactor:[1,.28,.05]}),
 white:mat("Ivory service panels",[.78,.8,.72,1],.22,.46,{},brushed),
 canvas:mat("Character utility canvas",[1,1,1,1],0,.86,{},canvas),
 armor:mat("Character impact armor",[1,1,1,1],.18,.44),
 visor:mat("Tinted reflective glazing",[1,1,1,1],.61,.13),
 skin:mat("Character skin and hair",[1,1,1,1],0,.74),
 polished:mat("Polished stainless steel and milled trim",[.93,.95,.98,1],.88,.17,{},brushed),
 brass:mat("Polished brass",[1,.91,.64,1],.76,.23,{},brushed),
 wetStone:mat("Rain-darkened sealed slate",[.74,.77,.82,1],.24,.27,{},slate)
};
const groups=new Map();
const sub=(a,b)=>a.map((v,i)=>v-b[i]);
const cross=(a,b)=>[a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0]];
const norm=a=>{const l=Math.hypot(...a)||1;return a.map(v=>v/l)};
const white=[1,1,1,1];
function mesh(name,material,color=false){
 if(!groups.has(name))groups.set(name,new Map());
 const g=groups.get(name);
 if(!g.has(material))g.set(material,{material,v:[],n:[],uv:[],c:color?[]:null,i:[]});
 return g.get(material);
}
function vertex(g,p,n,uv=[0,0],c=white){
 const i=g.v.length/3;g.v.push(...p);g.n.push(...n);g.uv.push(...uv);if(g.c)g.c.push(...c);return i;
}
function tri(g,a,b,c,colors,uv=[[0,0],[1,0],[0,1]]){
 const n=norm(cross(sub(b,a),sub(c,a)));
 g.i.push(vertex(g,a,n,uv[0],colors?.[0]),vertex(g,b,n,uv[1],colors?.[1]),vertex(g,c,n,uv[2],colors?.[2]));
}
function quad(g,a,b,c,d){
 const n=norm(cross(sub(b,a),sub(c,a)));let i=vertex(g,a,n,[0,0]);
 vertex(g,b,n,[1,0]);vertex(g,c,n,[1,1]);vertex(g,d,n,[0,1]);g.i.push(i,i+1,i+2,i,i+2,i+3);
}
function grid(g,nx,nz,fn){
 for(let j=0;j<=nz;j++)for(let i=0;i<=nx;i++)vertex(g,...fn(i/nx,j/nz));
 for(let j=0;j<nz;j++)for(let i=0;i<nx;i++){
   const a=j*(nx+1)+i,b=a+nx+1;
   if((i+j)%2)g.i.push(a,b,a+1,b,b+1,a+1);else g.i.push(a,b,b+1,a,b+1,a+1);
 }
}
function box(g,x,y,z,w,h,d,yaw=0){
 const p=[[-1,-1,-1],[1,-1,-1],[1,1,-1],[-1,1,-1],[-1,-1,1],[1,-1,1],[1,1,1],[-1,1,1]].map(([a,b,c])=>[x+a*w/2*cos(yaw)+c*d/2*sin(yaw),y+b*h/2,z-a*w/2*sin(yaw)+c*d/2*cos(yaw)]);
 for(const [a,b,c,d] of [[0,3,2,1],[4,5,6,7],[0,4,7,3],[1,2,6,5],[3,7,6,2],[0,1,5,4]])quad(g,p[a],p[b],p[c],p[d]);
}
function tube(g,a,b,r0,r1,n=8){
 const axis=norm(sub(b,a)),p=norm(cross(axis,Math.abs(axis[1])>.85?[1,0,0]:[0,1,0])),q=cross(axis,p);
 const ring=(at,r,i)=>at.map((v,j)=>v+r*(p[j]*cos(2*PI*i/n)+q[j]*sin(2*PI*i/n)));
 for(let i=0;i<n;i++){
  const a0=ring(a,r0,i),a1=ring(a,r0,i+1),b0=ring(b,r1,i),b1=ring(b,r1,i+1);
  quad(g,a0,a1,b1,b0);
  if(r0>0)tri(g,a,a1,a0);
  if(r1>0)tri(g,b,b0,b1);
 }
}
const landGrid={columns:122,rows:100,left:-68,right:61,back:-58,front:49};
const terrain=mesh("Breakwater Basin • island terrain",m.land);
grid(terrain,landGrid.columns,landGrid.rows,(u,v)=>{
 const x=mix(landGrid.left,landGrid.right,u),z=mix(landGrid.back,landGrid.front,v), y=h(x,z),dx=.18;
 return [[x,y,z],norm([h(x-dx,z)-h(x+dx,z),2*dx,h(x,z-dx)-h(x,z+dx)]),[u,v]];
});
function wv(x,z){
 const t=smooth(.82,1,Math.max(Math.abs(x)/97,Math.abs(z)/88));
 return mix(.038*sin(.43*x+.86*z)+.026*cos(.72*x-.53*z)+.012*sin(1.8*x+1.2*z),-.04,t);
}
const water=mesh("Tidal water • ocean and lagoon",m.sea,true);
grid(water,124,112,(u,v)=>{
 const spread=t=>t*.71+t**5*.29;
 const x=spread(u*2-1)*97,z=spread(v*2-1)*88, y=wv(x,z),d=.13;
 const depth=1-smooth(-4.7,.3,h(x,z)), L=.91+.09*noise(x*.25,z*.18);
 const shallow=[.033,.53,.41],deep=[.014,.12,.24];
 return [[x,y,z],norm([wv(x-d,z)-wv(x+d,z),2*d,wv(x,z-d)-wv(x,z+d)]),[x/7,z/7],[...deep.map((a,i)=>mix(shallow[i],a,depth)*L),1]];
});
const surf=mesh("Shore foam",m.foam,true);
for(let j=0;j<190;j++)for(let i=0;i<210;i++){
 const x=-63+i*.59,z=-52+j*.51,y=h(x,z);
 if(y>-.7&&y<-.11&&hash(i,j)>.26){
  const dx=h(x+.25,z)-h(x-.25,z),dz=h(x,z+.25)-h(x,z-.25),t=norm([dz,0,-dx]);
  const a=.18+.44*hash(j,i),b=.05+.13*hash(i+4,j),alpha=(.26+.5*hash(j+2,i))*(1-smooth(.07,.36,Math.abs(y+.34)));
  const point=(s,o)=>{const xx=x+t[0]*s-t[2]*o,zz=z+t[2]*s+t[0]*o;return [xx,wv(xx,zz)+.041,zz]};
  const c=[.92,.98,.96,alpha],fade=[.92,.98,.96,0];
  tri(surf,point(-a,0),point(a,0),point(0,b),[fade,c,fade]);
  tri(surf,point(-a,0),point(0,-b),point(a,0),[fade,fade,c]);
 }
}

const cliffs=mesh("Shoreline basalt outcrops",m.basalt,true);
function rock(x,y,z,w,H,d,seed){
 const N=7,L=[-.31,.02,.57, .83], S=[.59,.94,.76,.39],rs=[];
 for(let k=0;k<L.length;k++){
  rs.push(Array.from({length:N},(_,i)=>{
    const a=i*2*PI/N+seed,t=S[k]*(.78+.37*hash(seed+i,k));
    return [x+w*(t*cos(a)+.05*k),y+H*(L[k]+.15*(hash(i,k+seed)-.5)),z+d*(t*sin(a)-.06*k)];
  }));
 }
 const color=(k,i)=>{const v=.10+.045*k+.09*hash(seed+k,i);return [v*1.02,v*1.045,v,1];};
 for(let k=0;k<rs.length-1;k++)for(let i=0;i<N;i++){
  const j=(i+1)%N,a=rs[k][i],b=rs[k+1][i],c=rs[k+1][j],d=rs[k][j],ca=color(k,i),cb=color(k+1,i);
  tri(cliffs,a,b,c,[ca,cb,cb]);tri(cliffs,a,c,d,[ca,cb,ca]);
 }
 const peak=[x+w*.18,y+H*.87,z-d*.18];
 for(let i=0;i<N;i++){const c=color(4,i);tri(cliffs,rs[3][i],peak,rs[3][(i+1)%N],[c,c,c]);}
}
for(let i=0;i<2100;i++){
 const x=mix(-48,42,hash(i,23)),z=mix(-35,31,hash(i,87)),y=h(x,z);
 const bank=(y>-.65&&y<.95&&hash(i,19)>.78), upland=(x<-8&&z<-10&&y>6&&hash(i,19)>.975);
 if((bank||upland)&&!nearBuilding(x,z,1.2)){
   const s=.16+1.65*hash(i,129)**2;
   rock(x,y-.13,z,s,s*(.55+.65*hash(i,99)),s*.77,i);
 }
}
for(const [x,z,w,t,d] of [[-38,-18,3.4,3.2,2.5],[-43,-15,3.5,2,2],[-36,-20,3.7,3.6,2.7],[-38,-23,2.9,3.6,2.1],[33,-9,3.8,2.4,2.5],[36,-10,2.7,2.2,1.8],[28,-5,1.8,1.3,1.4],[-22,28,2.8,1.9,1.6],[-25,26,2.9,1.8,1.6],[9,8,1.8,.9,1.25]])rock(x,h(x,z)-.15,z,w,t,d,x+80);
const brush=mesh("Dune grasses and wildflowers",m.grass,true);
for(let i=0;i<5600;i++){
 const x=mix(-44,38,hash(i,8)),z=mix(-34,30,hash(i,9)),y=h(x,z), n=fb(x*.49,z*.49);
 if(y<.52||(y<1.35&&hash(i,61)>.25)||y>10.5||n<.36||path(x,z)>.4||nearBuilding(x,z,.97)||(x>12&&x<31&&z>-22&&z<-7))continue;
 const dune=1-smooth(.6,2.5,y), s=.55+.82*hash(i,4), flowers=y>1.7&&hash(i,88)>.93;
 const root=[.05+.055*dune,.105+.036*dune,.019,1];
 for(let k=0;k<5;k++){
   const a=2*PI*hash(i,k+71),u=cos(a),v=sin(a),r=.17*hash(i,k+10),w=s*(.019+.023*hash(i,k+25));
   const xx=x+u*r,zz=z+v*r,Y=h(xx,zz)-.035,H=s*(.15+.25*hash(i,k+33));
   const b=[xx+v*w,Y,zz-u*w],c=[xx-v*w,Y,zz+u*w],t=[xx+u*H*.52+.06,Y+H,zz+v*H*.52];
   const tip=[.16+.32*dune,.35+.036*dune,.046+.071*dune,1];
   tri(brush,b,c,t,[root,root,tip]);
   if(flowers&&k<2){
    const petal=hash(i,85)>.42?[.94,.66,.105,1]:[.65,.49,.77,1];
    const [tx,ty,tz]=t, rr=.055;
    tri(brush,[tx-rr,ty,tz],[tx+rr,ty,tz],[tx,ty+.075,tz],[petal,petal,petal]);
    tri(brush,[tx,ty,tz-rr],[tx,ty,tz+rr],[tx,ty+.075,tz],[petal,petal,petal]);
   }
 }
}
const forest="Wind-shaped coastal pines";
const trunks=mesh(forest,m.bark), needles=mesh(forest,m.crown,true);
function pine(x,z,H,seed){
 const y=h(x,z)-.13, lean=.13*H, N=10;
 tube(trunks,[x,y,z],[x+lean,y+H,z-.07*H],H*.037,H*.006,7);
 for(let k=0;k<6;k++){
  const t=.32+k*.105, R=H*(.29-k*.038),cy=y+H*t,cx=x+lean*t,cz=z-.07*H*t;
  const rim=Array.from({length:N},(_,j)=>{
   const a=(j+.67*k)*2*PI/N, r=R*(.65+.52*hash(seed+k,j))*(j%2?.74:1);
   return [cx+r*cos(a),cy+H*(.035*hash(j,seed+k)-.04),cz+r*sin(a)];
  });
  const top=[cx+.052*H,cy+H*.31,cz-.025*H], unders=[cx,cy+H*.035,cz];
  for(let j=0;j<N;j++){
   const f=hash(seed+k,j),v=(1+.19*k/5)*(.71+.32*f), c=[.043*v,.18*v,.088*v,1],tip=[.10*v,.28*v,.12*v,1],sh=[.027*v,.09*v,.039*v,1];
   tri(needles,rim[j],top,rim[(j+1)%N],[c,tip,c]);
   tri(needles,rim[(j+1)%N],unders,rim[j],[c,sh,c]);
  }
 }
}
const trees=[];
for(let i=0;i<290;i++){
 const x=mix(-40,29,hash(i,64)),z=mix(-31,27,hash(i,70)),y=h(x,z),n=fb(x*.15,z*.15);
 if(y<2.3||n<.37||path(x,z)>.15||nearBuilding(x,z,2.7)||(x>8&&z>-24)||(x>-23&&x<-14&&z>-23&&z<-15)||trees.some(([xx,zz])=>Math.hypot(xx-x,zz-z)<3.15))continue;
 pine(x,z,2.2+3.8*hash(i,17)**1.5,i);trees.push([x,z]);
}
pine(-15,15,4.3,306);pine(-26,21,3.9,307);
function part(name,id,x,y,z,w,H,d,yaw=0){box(mesh(name,m[id]),x,y,z,w,H,d,yaw);}
function beam(name,id,a,b,R){tube(mesh(name,m[id]),a,b,R,R,6);}
const station="Stormwatch marine station";
const sx=22, sz=-13.7, floor=6.05;
part(station,"concrete",sx,5.78,sz,13.1,.55,9.7);
for(const ax of [-5.6,-1.9,1.9,5.6])for(const az of [-3.8,3.8]){
 const xx=sx+ax,zz=sz+az, bottom=h(xx,zz)-.36;
 part(station,"concrete",xx,(floor+bottom)/2,zz,.9,floor-bottom,.9);
}
part(station,"blue",sx,7.65,sz,11.1,3.3,7.1);
part(station,"dark",sx,6.25,sz,11.35,.29,7.28);
part(station,"white",sx,9.41,sz,11.6,.35,7.65);
part(station,"dark",sx,9.67,sz,11.96,.19,7.98);
for(const f of [-1,1]){
 for(let i=-4;i<=4;i++){
  const x=sx+i*1.16;
  part(station,"dark",x,8.04,sz+f*3.57,1.055,1.47,.12);
  part(station,"windows",x,8.11,sz+f*3.65,.925,1.21,.08);
  part(station,"polished",x,7.44,sz+f*3.72,1.04,.075,.12);
  part(station,i%3===0?"amber":"steel",x,6.94,sz+f*3.64,.95,.32,.07);
 }
 for(let i=-2;i<=2;i++){
  const z=sz+i*1.25;
  part(station,"dark",sx+f*5.56,8.04,z,.13,1.47,1.12);
  part(station,"windows",sx+f*5.65,8.11,z,.07,1.21,1);
 }
}
part(station,"amber",sx-3.85,8.95,sz+3.65,2.8,.29,.1);
part(station,"amber",sx+5.66,8.95,sz,.1,.29,6.2);
part(station,"dark",sx+4.35,10.13,sz-1.45,2.25,.8,2.65);
for(let i=0;i<7;i++)part(station,"steel",sx+3.46+i*.29,10.58,sz-1.45,.094,.1,2.52);
for(let i=0;i<3;i++){
 const x=sx-4.5+i*2.25;
 part(station,"steel",x,10.0,sz-1.0,.09,.68,.08);
 part(station,"windows",x,10.32,sz-.9,1.94,.11,2.05,-.17);
 for(let j=-2;j<3;j++)part(station,"steel",x+j*.34,10.384,sz-.9,.025,.02,1.75,-.17);
}
for(const z of [sz-4.63,sz+4.63]){
 const xEnd=z>sz?-1.25:6.2;
 for(let x=-6.2;x<=xEnd;x+=1.24)part(station,"dark",sx+x,6.59,z,.083,1.08,.084);
 beam(station,"steel",[sx-6.2,7.1,z],[sx+xEnd,7.1,z],.047);
 beam(station,"dark",[sx-6.2,6.66,z],[sx+xEnd,6.66,z],.027);
}
for(let j=0;j<8;j++){
 const z=sz+4.9+j*.35,y=floor-.29-j*.21;
 part(station,"polished",sx+1.5,y,z,2.12,.15,.365);
}
for(const x of [sx+.42,sx+2.58]){
 beam(station,"amber",[x,6.96,sz+4.76],[x,5.43,sz+7.52],.056);
}
const dock="Tidal jetty, gantry and cargo";
for(let i=0;i<86;i++){
 const z=-2+i*.25;
 part(dock,"wood",11.8,1.28,z,i>67?5.8:3.18,.17,.237);
}
for(let i=0;i<8;i++){
 const z=-1.7+i*2.85;
 for(const x of [10.49,13.11]){
  const bottom=h(x,z)-.33;
  if(bottom<1.25)part(dock,"dark",x,(1.28+bottom)/2,z,.3,1.28-bottom,.3);
 }
}
for(const x of [10.2,13.4]){
 for(let i=0;i<13;i++){
  const z=-1.7+i*1.3;
  part(dock,"dark",x,1.79,z,.09,1.01,.09);
 }
 beam(dock,"polished",[x,2.26,-1.75],[x,2.26,13.9],.05);
 beam(dock,"dark",[x,1.8,-1.75],[x,1.8,13.9],.029);
}
for(const x of [9.1,14.5]){
 part(dock,"amber",x,3.07,16.94,.32,3.45,.34);
 part(dock,"dark",x,1.52,16.94,.48,.25,.55);
 part(dock,"beacon",x,4.86,16.94,.28,.13,.27);
}
part(dock,"amber",11.8,4.59,16.94,5.58,.35,.36);
part(dock,"dark",12.73,4.27,16.94,.91,.34,.49);
beam(dock,"dark",[12.73,4.14,16.94],[12.73,3.22,16.94],.022);
part(dock,"dark",12.73,3.16,16.94,.15,.16,.13);
for(const [x,z,id] of [[12.35,18.15,"blue"],[10.5,17.36,"amber"],[12,18.11,"dark"]]){
 const y=id==="dark"?2.53:1.74;
 part(dock,id,x,y,z,1.05,.77,1.33);
 for(const a of [-.46,.46])part(dock,"steel",x+a,y,z,.085,.81,1.37);
}
const tower="Ridge weather tower";
const tx=-18.6,tz=-20.2,ty=h(tx,tz)-.65, top=ty+8.15;
for(const a of [-1,1])for(const b of [-1,1]){
 beam(tower,"dark",[tx+a*2,ty,tz+b*2],[tx+a*1.21,top,tz+b*1.21],.115);
 for(let k=0;k<3;k++){
  const t=k/3,T=(k+1)/3,r=mix(2,1.21,t),R=mix(2,1.21,T);
  if(b===1)beam(tower,"steel",[tx+a*r,mix(ty,top,t),tz+r],[tx-a*R,mix(ty,top,T),tz+R],.073);
  if(a===1)beam(tower,"steel",[tx+r,mix(ty,top,t),tz+b*r],[tx+R,mix(ty,top,T),tz-b*R],.073);
 }
}
part(tower,"dark",tx,top,tz,3.65,.41,3.65);
part(tower,"white",tx,top+.83,tz,2.57,1.38,2.57);
for(const a of [-1,1]){
 part(tower,"windows",tx,top+.99,tz+a*1.304,2.15,.68,.11);
 part(tower,"windows",tx+a*1.304,top+.99,tz,.11,.68,2.15);
}
part(tower,"amber",tx,top+1.6,tz,3.04,.24,3.04);
beam(tower,"steel",[tx,top+1.6,tz],[tx,top+5.1,tz],.075);
beam(tower,"steel",[tx-1.24,top+4.32,tz],[tx+1.24,top+4.32,tz],.037);
part(tower,"beacon",tx,top+5.11,tz,.17,.18,.17);
for(const [x,z] of [[20,17],[30,9],[33,-2]]){
 const buoy="Lagoon navigation buoys";
 tube(mesh(buoy,m.amber),[x,.04,z],[x,.42,z],.5,.36,10);
 tube(mesh(buoy,m.dark),[x,.4,z],[x,1.12,z],.19,.13,8);
 part(buoy,"beacon",x,1.17,z,.16,.16,.16);
}

// Match the terrain's alternating diagonals so boots rest on the mesh.
function renderedGround(x,z){
 const {columns,rows,left,right,back,front}=landGrid;
 const u=(x-left)/(right-left)*columns,v=(z-back)/(front-back)*rows;
 const i=Math.floor(u),j=Math.floor(v),s=u-i,t=v-j;
 const height=(dx,dz)=>h(mix(left,right,(i+dx)/columns),mix(back,front,(j+dz)/rows));
 const a=height(0,0),b=height(0,1),c=height(1,0),d=height(1,1);
 if((i+j)%2)return s+t<1?a+(c-a)*s+(b-a)*t:d+(b-d)*(1-s)+(c-d)*(1-t);
 return t>s?a+(b-a)*t+(d-b)*s:a+(c-a)*s+(d-c)*t;
}
addBreakwaterCharacters({mesh,vertex,box,sub,cross,norm,mix,renderedGround,materials:m});
addBreakwaterProps({mesh,vertex,box,tube,tri,norm,renderedGround,materials:m});

const farWater=mesh("Open ocean",m.sea,true);
const oceanExtent=4096;
for(const [x0,x1,z0,z1] of [
 [-oceanExtent,oceanExtent,-oceanExtent,-88],[-oceanExtent,oceanExtent,88,oceanExtent],
 [-oceanExtent,-97,-88,88],[97,oceanExtent,-88,88]
]){
 const offset=farWater.v.length/3, nx=40,nz=22;
 const view={...farWater,i:[]};
 grid(view,nx,nz,(u,v)=>{
  const x=mix(x0,x1,u),z=mix(z0,z1,v);
  return [[x,-.04,z],[0,1,0],[x/7,z/7],[.014,.12,.24,1]];
 });
 for(const i of view.i)farWater.i.push(i+offset);
}

const eye=[49,29,63], target=[-6,6,-7];
const output=process.argv[2] ?? fileURLToPath(new URL("../assets/breakwater.drc",import.meta.url));
const vertices=[], triangles=[];
for(const group of groups.values())for(const g of group.values()){
 const base=vertices.length;
 for(let i=0;i<g.v.length/3;i++){
   vertices.push({
     position:g.v.slice(i*3,i*3+3),normal:g.n.slice(i*3,i*3+3),uv:g.uv.slice(i*2,i*2+2),
     color:g.c?g.c.slice(i*4,i*4+4):white,
   });
 }
 for(let i=0;i<g.i.length;i+=3){
   const indices=g.i.slice(i,i+3).map(j=>base+j), p=indices.map(j=>vertices[j].position);
   if(Math.hypot(...cross(sub(p[1],p[0]),sub(p[2],p[0])))<1e-7)continue;
   const min=[0,1,2].map(k=>Math.min(...p.map(v=>v[k])));
   const max=[0,1,2].map(k=>Math.max(...p.map(v=>v[k])));
   triangles.push({indices,material:g.material,min,max,center:min.map((v,k)=>(v+max[k])*.5)});
 }
}

// Preorder nodes carry the index immediately after their subtree so the
// renderer can traverse the BVH without a per-ray stack on the GPU.
const nodes=[], ordered=[];
function buildBVH(items){
 const min=[Infinity,Infinity,Infinity],max=[-Infinity,-Infinity,-Infinity];
 const centerMin=[...min],centerMax=[...max];
 for(const tri of items)for(let k=0;k<3;k++){
   min[k]=Math.min(min[k],tri.min[k]);max[k]=Math.max(max[k],tri.max[k]);
   centerMin[k]=Math.min(centerMin[k],tri.center[k]);centerMax[k]=Math.max(centerMax[k],tri.center[k]);
 }
 const node={min:min.map(v=>v-.0002),max:max.map(v=>v+.0002),first:0,count:0,skip:0};
 nodes.push(node);
 if(items.length<=6){
   node.first=ordered.length;node.count=items.length;ordered.push(...items);
 }else{
   const span=centerMax.map((v,k)=>v-centerMin[k]), axis=span.indexOf(Math.max(...span));
   items.sort((a,b)=>a.center[axis]-b.center[axis]);
   const mid=items.length>>1;
   buildBVH(items.slice(0,mid));buildBVH(items.slice(mid));
 }
 node.skip=nodes.length;
}
buildBVH(triangles);
const texels=textures.reduce((n,t)=>n+t.size*t.size,0);
const buffer=Buffer.alloc(8+6*4+6*4+vertices.length*36+ordered.length*16+nodes.length*36
  +materials.length*40+textures.length*16+texels*4);
let position=0;
const emitF=values=>{for(const v of values){buffer.writeFloatLE(v,position);position+=4;}};
const emitI=values=>{for(const v of values){buffer.writeUInt32LE(v,position);position+=4;}};
const pack=([r,g,b,a])=>(r|g<<8|b<<16|a<<24)>>>0;
buffer.write("DRCOAST1",position,"ascii");position+=8;
emitI([vertices.length,ordered.length,nodes.length,texels,materials.length,textures.length]);
emitF([...eye,...target]);
for(const v of vertices){emitF([...v.position,...v.normal,...v.uv]);emitI([pack(v.color.map(u8))]);}
for(const t of ordered)emitI([...t.indices,t.material]);
for(const node of nodes){emitF([...node.min,...node.max]);emitI([node.first,node.count,node.skip]);}
for(let i=0;i<materials.length;i++){
 const mat=materials[i],kind=i===m.sea?1:i===m.foam?2:i===m.land?3:i===m.basalt?4:0;
 emitF([...mat.color.slice(0,3),...mat.emission,mat.metallicFactor,mat.roughnessFactor]);
 emitI([mat.texture+1,kind]);
}
let offset=0;
for(const t of textures){emitI([offset,t.size,t.size,Number(t.repeat)]);offset+=t.size*t.size;}
const linear=v=>u8(v<=.04045?v/12.92:((v+.055)/1.055)**2.4);
for(const t of textures)for(let y=0;y<t.size;y++)for(let x=0;x<t.size;x++){
 // Keep roughness linear. Older assets store 255, which leaves it unchanged.
 const [r,g,b,roughness=255]=t.pixel(x,y);
 emitI([pack([linear(r/255),linear(g/255),linear(b/255),roughness])]);
}
if(position!==buffer.length)throw Error("Scene byte count does not match format.");
mkdirSync(dirname(output),{recursive:true});
writeFileSync(output,buffer);
console.log(`Wrote ${output} (${ordered.length} triangles, ${nodes.length} BVH nodes)`);
