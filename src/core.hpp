#pragma once
#include <cmath>
#include <cstdint>
#if defined(__HIPCC__) || defined(__HIP__)
#include <hip/hip_runtime.h>
#endif
#if defined(__CUDACC__) || defined(__HIPCC__) || defined(__HIP__)
#define HD __host__ __device__
#else
#define HD
#endif
namespace dr {
constexpr float PI=3.14159265358979323846f;
struct V {
 float x=0,y=0,z=0;
 HD V()=default; HD V(float a,float b,float c):x(a),y(b),z(c){}
 HD V operator+(V b)const{return {x+b.x,y+b.y,z+b.z};}
 HD V operator-(V b)const{return {x-b.x,y-b.y,z-b.z};}
 HD V operator*(float b)const{return {x*b,y*b,z*b};}
 HD V operator*(V b)const{return {x*b.x,y*b.y,z*b.z};}
 HD V operator/(float b)const{return *this*(1/b);}
 HD float dot(V b)const{return x*b.x+y*b.y+z*b.z;}
 HD V cross(V b)const{return {y*b.z-z*b.y,z*b.x-x*b.z,x*b.y-y*b.x};}
 HD V unit()const{return *this/sqrtf(dot(*this));}
};
HD inline float lum(V v){return .2126f*v.x+.7152f*v.y+.0722f*v.z;}
HD inline uint32_t mix(uint32_t x){x^=x>>16;x*=0x7feb352du;x^=x>>15;x*=0x846ca68bu;x^=x>>16;return x;}
struct RNG {
 uint32_t s;
 HD RNG(uint32_t seed,int pixel,int sample,int phase):s(mix(seed^mix(uint32_t(pixel))^mix(uint32_t(sample)+0x9e3779b9u)^mix(uint32_t(phase)+17u))){}
 HD float next(){s+=0x9e3779b9u;return float(mix(s)>>8)*(1.0f/16777216.0f);}
};
struct Ray {V o,d;};
}
#include "coastal.hpp"
namespace dr {
struct Material {V color,emit;int mirror=0;};
struct Sphere {V c;float r;int mat;};
struct Triangle {V a,b,c;int mat;};
struct Scene {
 Sphere spheres[32]{};Triangle triangles[32]{};Material mats[12]{};
 int ns=0,nt=0; V camera{0,1.4f,6},target{0,1,0},sky{.02f,.025f,.04f};
 CoastalMesh coastal;
 float cameraScale=.41421356f;
 // One downward-facing rectangular area emitter, also represented by triangles.
 V lightCenter{0,4,0};float lightHalf=1;int lightMat=4;
};
struct Hit {float t=1e30f;V n;int mat=-1;};
HD inline bool intersect(const Scene& s,Ray r,Hit& h){
 for(int i=0;i<s.ns;i++){
  auto q=s.spheres[i];V oc=r.o-q.c;float b=oc.dot(r.d),c=oc.dot(oc)-q.r*q.r,d=b*b-c;
  if(d<0)continue;
  float root=sqrtf(d),t=-b-root;if(t<=.0001f)t=-b+root;
  if(t>.0001f&&t<h.t){h.t=t;h.n=(r.o+r.d*t-q.c)/q.r;h.mat=q.mat;}
 }
 for(int i=0;i<s.nt;i++){
  auto q=s.triangles[i];V e=q.b-q.a,f=q.c-q.a,p=r.d.cross(f);float det=e.dot(p);
  if(fabsf(det)<1e-7f)continue;
  float inv=1/det;V d=r.o-q.a;float u=d.dot(p)*inv;
  if(u<0||u>1)continue;
  V v=d.cross(e);float w=r.d.dot(v)*inv;if(w<0||u+w>1)continue;
  float t=f.dot(v)*inv;if(t>.0001f&&t<h.t){h.t=t;h.n=e.cross(f).unit();h.mat=q.mat;}
 }
 if(h.mat<0)return false;
 if(h.n.dot(r.d)>0)h.n=h.n*(-1);
 return true;
}
HD inline V trace(const Scene& s,Ray r,RNG& rng,int bounces,uint64_t& rays){
 if(s.coastal.nodeCount)return traceCoastal(s.coastal,r,rng,bounces,rays);
 V beta{1,1,1},out{};bool specular=true;
 for(int b=0;b<bounces;b++){
  ++rays;Hit h;if(!intersect(s,r,h)){out=out+beta*s.sky;break;}
  Material m=s.mats[h.mat];V p=r.o+r.d*h.t;
  if(lum(m.emit)>0){if(specular)out=out+beta*m.emit;break;}
  if(m.mirror){r={p+h.n*.0005f,(r.d-h.n*(2*r.d.dot(h.n))).unit()};beta=beta*m.color;specular=true;}
  else{
   // Explicit light sampling. Diffuse hits on this emitter are excluded above
   // to avoid counting the same light paths twice (no MIS needed for one emitter).
   V lp=s.lightCenter+V{(2*rng.next()-1)*s.lightHalf,0,(2*rng.next()-1)*s.lightHalf};
   V delta=lp-p;float d2=delta.dot(delta),dist=sqrtf(d2);V wi=delta/dist;
   float cosS=fmaxf(0,h.n.dot(wi)),cosL=fmaxf(0,wi.y);
   if(cosS>0&&cosL>0){++rays;Hit sh;sh.t=dist-.001f;
    if(!intersect(s,{p+h.n*.0005f,wi},sh))out=out+beta*m.color*s.mats[s.lightMat].emit*(cosS*cosL*4*s.lightHalf*s.lightHalf/(PI*d2));
   }
   float u=rng.next(),phi=2*PI*rng.next();V a=fabsf(h.n.x)>.8f?V{0,1,0}:V{1,0,0};
   V t=a.cross(h.n).unit(),v=h.n.cross(t);
   V dir=t*(sqrtf(u)*cosf(phi))+v*(sqrtf(u)*sinf(phi))+h.n*sqrtf(1-u);
   r={p+h.n*.0005f,dir.unit()};beta=beta*m.color;specular=false;
  }
 }
 return out;
}
struct Config {int width=1280,height=720,bounces=5;uint32_t seed=42;int device=0;};
// A tile is owned by one device for an entire phase. The prefix receives one
// additional sample so integer allocation can meet an exact global budget.
struct Task {int x,y,w,h,begin,count,phase,tile;int extra=0;};
HD inline int sampleCount(Task t,int local){return t.count+(local<t.extra?1:0);}
HD inline uint64_t sampleWork(Task t){return uint64_t(t.w)*t.h*t.count+t.extra;}
struct Pixel {V sum{};double sumLum=0,sumLum2=0;uint64_t rays=0;};
HD inline Pixel renderPixel(const Scene& scene,Config c,Task task,int local){
 int x=task.x+local%task.w,y=task.y+local/task.w;Pixel out;
 V forward=(scene.target-scene.camera).unit(),right=forward.cross({0,1,0}).unit(),up=right.cross(forward);
 for(int k=0;k<sampleCount(task,local);k++){
  RNG rng(c.seed,y*c.width+x,task.begin+k,task.phase);
  float sx=(2*(x+rng.next())/c.width-1)*float(c.width)/c.height*scene.cameraScale;
  float sy=(1-2*(y+rng.next())/c.height)*scene.cameraScale;
  V value=trace(scene,{scene.camera,(forward+right*sx+up*sy).unit()},rng,c.bounces,out.rays);
  out.sum=out.sum+value;
  if(task.phase==0){double l=lum(value);out.sumLum+=l;out.sumLum2+=l*l;}
 }return out;
}
inline Scene makeScene(int id){
 Scene s;
 s.mats[0]={{.72f,.72f,.72f},{},0};s.mats[1]={{.75f,.15f,.1f},{},0};
 s.mats[2]={{.12f,.3f,.8f},{},0};s.mats[3]={{.93f,.93f,.93f},{},1};s.mats[4]={{},{10,9,7},0};
 auto tri=[&](V a,V b,V c,int m){s.triangles[s.nt++]={a,b,c,m};};
 auto quad=[&](V a,V b,V c,V d,int m){tri(a,b,c,m);tri(a,c,d,m);};
 quad({-6,0,-6},{6,0,-6},{6,0,6},{-6,0,6},0);
 quad({-6,0,-3},{-6,6,-3},{6,6,-3},{6,0,-3},0);
 if(id==0){s.spheres[s.ns++]={{-1,1,0},1,1};s.spheres[s.ns++]={{1.15f,.8f,-.4f},.8f,3};}
 if(id==1){s.lightHalf=.35f;s.mats[4].emit={65,58,45};s.spheres[s.ns++]={{0,1,0},1,3};
  s.spheres[s.ns++]={{-1.5f,.55f,.5f},.55f,2};s.spheres[s.ns++]={{1.5f,.65f,-1},.65f,1};}
 if(id==2){s.lightCenter={-1.5f,4,0};s.lightHalf=.5f;s.mats[4].emit={24,22,18};
  for(int z=0;z<3;z++)for(int x=0;x<4;x++)s.spheres[s.ns++]={{(x-1.5f)*.95f,.45f,-float(z)*.9f},.45f,(x+z)%4};
  quad({.4f,0,.6f},{.4f,2.4f,.6f},{.65f,2.4f,-1.8f},{.65f,0,-1.8f},1);
 }
 V p=s.lightCenter;float a=s.lightHalf;
 quad(p+V{-a,0,-a},p+V{a,0,-a},p+V{a,0,a},p+V{-a,0,a},4);
 return s;
}
}
