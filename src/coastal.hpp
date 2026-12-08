#pragma once

namespace dr {
constexpr int CoastalSceneId=3;
enum CoastalSurface : uint32_t {CoastalSolid,CoastalWater,CoastalFoam,CoastalTerrain,CoastalBasalt};

struct CoastalVertex {V position,normal;float u,v;uint32_t color;};
struct CoastalTriangle {uint32_t a,b,c,material;};
struct CoastalNode {V lo,hi;uint32_t first,count,skip;};
struct CoastalMaterial {V color,emission;float metallic,roughness;uint32_t texture,kind;};
struct CoastalTexture {uint32_t offset,width,height,repeat;};
struct CoastalMesh {
 const CoastalVertex* vertices=nullptr;
 const CoastalTriangle* triangles=nullptr;
 const CoastalNode* nodes=nullptr;
 const uint32_t* texels=nullptr;
 uint32_t vertexCount=0,triangleCount=0,nodeCount=0,texelCount=0;
 CoastalMaterial materials[24]{};
 CoastalTexture textures[8]{};
};

struct CoastalHit {float t=1e30f,u=0,v=0;uint32_t triangle=0;};

HD inline V coastalReciprocal(V v){
 return {copysignf(1/fmaxf(fabsf(v.x),1e-20f),v.x),
         copysignf(1/fmaxf(fabsf(v.y),1e-20f),v.y),
         copysignf(1/fmaxf(fabsf(v.z),1e-20f),v.z)};
}

HD inline bool coastalBounds(const CoastalNode& node,V origin,V inv,float limit){
 auto a=(node.lo-origin)*inv,b=(node.hi-origin)*inv;
 float lo=fmaxf(.0002f,fmaxf(fminf(a.x,b.x),fmaxf(fminf(a.y,b.y),fminf(a.z,b.z))));
 float hi=fminf(limit,fminf(fmaxf(a.x,b.x),fminf(fmaxf(a.y,b.y),fmaxf(a.z,b.z))));
 return lo<=hi;
}

HD inline bool intersectCoastal(const CoastalMesh& mesh,Ray ray,CoastalHit& hit,bool occlusion=false){
 const V inv=coastalReciprocal(ray.d);
 bool found=false;
 for(uint32_t i=0;i<mesh.nodeCount;){
  const auto& node=mesh.nodes[i];
  if(!coastalBounds(node,ray.o,inv,hit.t)){i=node.skip;continue;}
  ++i;
  for(uint32_t j=node.first;j<node.first+node.count;j++){
   const auto& tri=mesh.triangles[j];
   if(occlusion&&mesh.materials[tri.material].kind==CoastalFoam)continue;
   const V a=mesh.vertices[tri.a].position,e=mesh.vertices[tri.b].position-a,f=mesh.vertices[tri.c].position-a;
   const V p=ray.d.cross(f);const float det=e.dot(p);
   if(fabsf(det)<1e-8f)continue;
   const V d=ray.o-a;const float invDet=1/det,u=d.dot(p)*invDet;
   if(u<0||u>1)continue;
   const V q=d.cross(e);const float v=ray.d.dot(q)*invDet;
   if(v<0||u+v>1)continue;
   const float t=f.dot(q)*invDet;
   if(t>.0002f&&t<hit.t){
    if(occlusion)return true;
    hit={t,u,v,j};found=true;
   }
  }
 }
 return found;
}

HD inline float coastUnit(float t){return fminf(1.f,fmaxf(0.f,t));}
HD inline float coastalFade(float a,float b,float x){
 const float t=coastUnit((x-a)/(b-a));return t*t*(3-2*t);
}
HD inline V coastalBlend(V a,V b,float t){return a+(b-a)*t;}
HD inline V coastalRGB(uint32_t rgb){
 return V{float(rgb&255),float((rgb>>8)&255),float((rgb>>16)&255)}*(1.f/255);
}
HD inline float coastalNoise(int x,int y){
 return float(mix(uint32_t(x)*0x9e3779b9u^uint32_t(y)*0x85ebca6bu)>>8)*(1.f/16777216);
}
HD inline float coastalNoise(float x,float y){
 const int i=int(floorf(x)),j=int(floorf(y));
 const float u=coastalFade(0,1,x-i),v=coastalFade(0,1,y-j);
 const float a=coastalNoise(i,j)*(1-u)+coastalNoise(i+1,j)*u;
 const float b=coastalNoise(i,j+1)*(1-u)+coastalNoise(i+1,j+1)*u;
 return a+(b-a)*v;
}
HD inline int coastalTexel(int i,int size,bool repeat){
 if(repeat){i%=size;return i<0?i+size:i;}
 return i<0?0:(i>=size?size-1:i);
}
HD inline V coastalSample(const CoastalMesh& mesh,CoastalTexture tex,float u,float v,float& roughnessScale){
 const float x=u*tex.width-.5f,y=v*tex.height-.5f;
 const int i=int(floorf(x)),j=int(floorf(y));
 const int x0=coastalTexel(i,tex.width,tex.repeat),x1=coastalTexel(i+1,tex.width,tex.repeat);
 const int y0=coastalTexel(j,tex.height,tex.repeat),y1=coastalTexel(j+1,tex.height,tex.repeat);
 const auto* row0=mesh.texels+tex.offset+y0*tex.width;
 const auto* row1=mesh.texels+tex.offset+y1*tex.width;
 const uint32_t a=row0[x0],b=row0[x1],c=row1[x0],d=row1[x1];
 const float fx=x-i,fy=y-j;
 const float lo=float(a>>24)*(1-fx)+float(b>>24)*fx;
 const float hi=float(c>>24)*(1-fx)+float(d>>24)*fx;
 roughnessScale=(lo+(hi-lo)*fy)*(1.f/255);
 return coastalBlend(coastalBlend(coastalRGB(a),coastalRGB(b),fx),
                     coastalBlend(coastalRGB(c),coastalRGB(d),fx),fy);
}

HD inline V coastalSun(){return V{-.64f,.68f,.29f}.unit();}

HD inline float coastalBoltX(float t,float center,float sway,int seed,int segments){
 const float step=coastUnit(t)*segments;
 const int i=int(step);
 const float a=coastalNoise(i,seed),b=coastalNoise(i+1,seed);
 return center+sway*t+.052f*(a+(b-a)*(step-i)-.5f);
}

HD inline float coastalBolt(float x,float y,float center,float sway,int seed){
 if(fabsf(x-center)>.14f||y<-.117f||y>.084f)return 0;
 const float t=(.084f-y)/.201f;
 const float trunk=coastalBoltX(t,center,sway,seed,12);
 const float d=fabsf(x-trunk);
 const float fade=coastalFade(1,.79f,t)*coastalFade(0,.16f,t);
 float light=fade*(1.52f*(1-coastalFade(.00025f,.00115f,d))
                 +.27f*(1-coastalFade(.001f,.013f,d)));

 const float split=.38f,branchEnd=.83f;
 if(t>split&&t<branchEnd){
  const float b=(t-split)/(branchEnd-split);
  const float fork=coastalBoltX(split,center,sway,seed,12)+sway*b*2.2f
                  +b*.028f*(coastalNoise(b*7,15.f+seed)-.5f);
  const float width=1-.63f*b;
  const float gap=fabsf(x-fork);
  light+=(1-b)*(.96f*(1-coastalFade(.00011f,.00090f*width,gap))
                    +.09f*(1-coastalFade(.0007f,.007f,gap)));
 }
 return light;
}

HD inline V coastalStorm(V clear,V direction,float lightningVisibility){
 // The bank sits offshore on the far side of the island. Its coordinates
 // stay fixed in the world as the camera and reflected rays change direction.
 const float offshore=-.61f*direction.x-.7924f*direction.z;
 const float strength=coastalFade(.30f,.76f,offshore)*coastalFade(-.49f,-.077f,direction.y);
 if(strength<=0)return clear;
 const float x=(.7924f*direction.x-.61f*direction.z)/fmaxf(.42f,offshore),y=direction.y;
 const float roll=coastalNoise(x*3.6f+y*4,6+y*12);
 const float warpedX=x+(roll-.5f)*.23f;
 const float billows=.55f*coastalNoise(warpedX*7+y*8,y*30+4)
                    +.30f*coastalNoise(warpedX*18,y*66+13)
                    +.15f*coastalNoise(warpedX*38+y*18,y*108+41);
 const float banks=coastalFade(.23f,.77f,.44f*roll+.56f*billows);
 const float crowns=coastalFade(.45f,.84f,billows+.08f*coastalNoise(x*9,y*25));
 const float canopy=coastalFade(-.19f,.06f,y+(roll-.5f)*.12f);
 const V rainHaze{.29f,.127f,.44f},rainViolet{.43f,.182f,.65f};
 const V underside{.068f,.033f,.164f},purple{.40f,.14f,.65f};
 V color=coastalBlend(coastalBlend(rainHaze,rainViolet,banks),
                      coastalBlend(underside,purple,banks),canopy);
 color=color+V{.20f,.068f,.25f}*(crowns*canopy);
 if(lightningVisibility>0){
  const float bolts=coastalBolt(x,y,-.395f,.065f,31)
                   +coastalBolt(x,y,.455f,-.052f,74);
  color=color+V{.85f,.52f,1.28f}*(bolts*lightningVisibility);
 }
 return coastalBlend(clear,color,strength);
}

HD inline V coastalSky(V direction,float lightningVisibility=1){
 const V haze{.61f,.80f,.95f},zenith{.08f,.32f,.75f};
 const float elevation=coastalFade(-.055f,.76f,direction.y);
 V color=coastalBlend(haze,zenith,sqrtf(elevation));
 const float cloudNoise=.68f*coastalNoise(direction.x*8+direction.y*13,direction.z*10)
                        +.32f*coastalNoise(direction.x*31,direction.z*29+15);
 const float cloud=coastalFade(.55f,.78f,cloudNoise)*coastalFade(-.02f,.19f,direction.y)*.63f;
 color=coastalBlend(color,{1.17f,1.19f,1.19f},cloud);
 color=color+V{.28f,.17f,.07f}*powf(fmaxf(0,direction.dot(coastalSun())),12);
 return coastalStorm(color,direction,lightningVisibility);
}
HD inline V coastalReflection(V direction,V normal){return direction-normal*(2*direction.dot(normal));}
HD inline V coastalGlossy(V mirror,V normal,float roughness,RNG& rng){
 const V reference=fabsf(mirror.y)>.9f?V{1,0,0}:V{0,1,0};
 const V u=mirror.cross(reference).unit(),v=u.cross(mirror);
 const float radius=.9f*roughness*roughness*sqrtf(rng.next()),phi=2*PI*rng.next();
 const V sampled=(mirror+u*(radius*cosf(phi))+v*(radius*sinf(phi))).unit();
 return sampled.dot(normal)>.0001f?sampled:mirror;
}
HD inline V coastalSunSample(RNG& rng){
 const V sun=coastalSun(),x=sun.cross({0,1,0}).unit(),y=x.cross(sun);
 const float radius=.014f*sqrtf(rng.next()),angle=2*PI*rng.next();
 return (sun+x*(radius*cosf(angle))+y*(radius*sinf(angle))).unit();
}

HD inline V traceCoastal(const CoastalMesh& mesh,Ray ray,RNG& rng,int bounces,uint64_t& rays){
 V out{},throughput{1,1,1};
 for(int bounce=0;bounce<bounces;bounce++){
  CoastalHit hit;++rays;
  if(!intersectCoastal(mesh,ray,hit)){out=out+throughput*coastalSky(ray.d);break;}
  const auto& tri=mesh.triangles[hit.triangle];
  const auto& a=mesh.vertices[tri.a];const auto& b=mesh.vertices[tri.b];const auto& c=mesh.vertices[tri.c];
  const auto& mat=mesh.materials[tri.material];
  const float w=1-hit.u-hit.v;
  V n=(a.normal*w+b.normal*hit.u+c.normal*hit.v).unit();
  const V p=ray.o+ray.d*hit.t;
  if(n.dot(ray.d)>0)n=n*(-1);
  const float u=a.u*w+b.u*hit.u+c.u*hit.v,v=a.v*w+b.v*hit.u+c.v*hit.v;
  V color=mat.color*(coastalRGB(a.color)*w+coastalRGB(b.color)*hit.u+coastalRGB(c.color)*hit.v);
  float roughnessScale=1;
  if(mat.texture)color=color*coastalSample(mesh,mesh.textures[mat.texture-1],u,v,roughnessScale);
  float roughness=fmaxf(.065f,mat.roughness*roughnessScale),wet=0;
  if(hit.t>67){
   const float fog=1-expf(-(hit.t-67)*.0028f);
   out=out+throughput*coastalSky(ray.d,coastalFade(230,630,hit.t))*fog;
   throughput=throughput*(1-fog);
  }

  const bool water=mat.kind==CoastalWater||mat.kind==CoastalFoam;
  if(water){
   const float x=p.x*(2*PI/7),z=p.z*(2*PI/7);
   const float ripple=(1-coastalFade(20,150,hit.t))*.64f;
   n=(n+V{-ripple*(.16f*sinf(3*x+7*z)+.08f*cosf(11*x-3*z)),0,
           -ripple*(.16f*cosf(3*x+7*z)+.08f*sinf(5*x-13*z))}).unit();
   if(mat.kind==CoastalFoam){
    const float foam=(float(a.color>>24)*w+float(b.color>>24)*hit.u+float(c.color>>24)*hit.v)*(1.f/255);
    color=coastalBlend({.046f,.39f,.30f},{.72f,.9f,.88f},foam);
    n=coastalBlend(n,{0,1,0},foam).unit();
   }
  }else if(mat.kind==CoastalTerrain){
   // Add close-up granular detail beneath the broad terrain color map.
   const float grain=coastalNoise(p.x*11,p.z*11);
   wet=(1-coastalFade(.20f,.93f,p.y+(grain-.5f)*.19f))*coastalFade(.65f,.96f,n.y);
   roughness=roughness+(.21f-roughness)*wet;
   color=color*(1-.14f*wet);
   const float detail=1-coastalFade(32,125,hit.t);
   color=color*(1+(grain-.5f)*.36f*detail);
   const float grainX=coastalNoise(p.x*11+.67f,p.z*11);
   const float grainZ=coastalNoise(p.x*11,p.z*11+.67f);
   n=(n+V{grain-grainX,0,grain-grainZ}*(.19f*detail*(1-.48f*wet))).unit();
  }else if(mat.kind==CoastalBasalt){
   const float chips=coastalNoise(p.x*7,p.z*7+p.y*5);
   wet=(1-coastalFade(.11f,1.05f,p.y))*coastalFade(.05f,.84f,chips);
   roughness=roughness+(.24f-roughness)*wet;
   const float layers=sinf(p.y*34+p.x*.95f+p.z*.75f+chips*.6f);
   const float strata=.8f+.24f*coastalFade(-.5f,.55f,layers)+.19f*chips;
   const V warm{1.22f,1.10f,.91f},cool{.9f,1.0f,1.13f};
   color=color*coastalBlend(warm,cool,coastalFade(.22f,.72f,chips))*strata;
  }

  const V toLight=coastalSunSample(rng);
  const V sunColor{2.36f,1.96f,1.55f};
  const float direct=fmaxf(0,n.dot(toLight));
  float visible=0;
  if(direct>0){
   CoastalHit occlusion;++rays;
   if(!intersectCoastal(mesh,{p+n*.0015f,toLight},occlusion,true))visible=direct;
  }
  const V reflection=coastalReflection(ray.d,n).unit();
  const float grazing=1-fmaxf(0,-ray.d.dot(n));
  const float edge=grazing*grazing*grazing*grazing*grazing;
  const float focus=water?360.f:20/(roughness*roughness+.065f);
  const float highlight=powf(fmaxf(0,reflection.dot(toLight)),focus);
  if(water){
   const float fresnel=.052f+.74f*edge;
   out=out+throughput*(color*((.63f+.34f*visible)*(1-fresnel))+sunColor*(highlight*visible*.72f));
   const V weight=throughput*fresnel;
   if(bounce+1==bounces){out=out+weight*coastalSky(reflection);break;}
   throughput=weight;ray={p+n*.003f,reflection};
   continue;
  }
  const float ambient=.38f+.22f*fmaxf(0,n.y);
  const V irradiance=V{.82f,.85f,1.11f}*ambient+sunColor*(visible*.72f);
  const float gloss=1-coastalFade(.18f,.69f,roughness);
  const float reflectivity=gloss*fminf(.91f,.045f+.62f*mat.metallic+.32f*edge+.22f*wet);
  const V shaded=color*irradiance*(1-reflectivity*(.68f+.23f*mat.metallic));
  out=out+throughput*(shaded+sunColor*(highlight*visible*(.047f+.38f*mat.metallic+.23f*wet))+mat.emission*.65f);
  if(reflectivity<=.001f)break;

  const V tint=coastalBlend({1,1,1},V{.47f,.47f,.47f}+color*.53f,mat.metallic);
  const V weight=throughput*tint*reflectivity;
  if(bounce+1==bounces||reflectivity<.065f||roughness>.47f||lum(weight)<.0025f){
   out=out+weight*coastalSky(coastalBlend(reflection,n,.47f*roughness).unit());
   break;
  }
  // Use the actual triangle plane for the offset and outgoing hemisphere,
  // even where interpolated normals bend the visible reflection.
  V geometric=(b.position-a.position).cross(c.position-a.position).unit();
  if(geometric.dot(ray.d)>0)geometric=geometric*(-1);
  const V mirror=reflection.dot(geometric)>.0001f?reflection:coastalReflection(ray.d,geometric);
  throughput=weight;
  ray={p+geometric*.002f,coastalGlossy(mirror,geometric,roughness,rng)};
 }
 return out;
}
}
