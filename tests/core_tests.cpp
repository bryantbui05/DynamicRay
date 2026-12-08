#include "core.hpp"
#include <iostream>
#include <stdexcept>
using namespace dr;
void require(bool b){if(!b)throw std::runtime_error("Core test failed");}
int main(){
 Scene s;s.spheres[s.ns++]={{0,0,0},1,0};Hit h;require(intersect(s,{{0,0,3},{0,0,-1}},h));require(fabs(h.t-2)<1e-6);
 h={};require(!intersect(s,{{0,0,3},{0,1,0}},h));h={};require(intersect(s,{{0,0,0},{1,0,0}},h));require(fabs(h.t-1)<1e-6);
 Scene t;t.triangles[t.nt++]={{-1,-1,0},{1,-1,0},{0,1,0},0};h={};require(intersect(t,{{0,0,2},{0,0,-1}},h));require(fabs(h.t-2)<1e-6);
 h={};require(!intersect(t,{{3,0,2},{0,0,-1}},h));
 RNG a(42,1,2,0),b(42,1,2,0);for(int i=0;i<1000;i++){float x=a.next();require(x==b.next()&&x>=0&&x<1);}
 Scene empty;empty.sky={.1f,.2f,.3f};uint64_t rays=0;RNG r(0,0,0,0);V v=trace(empty,{{0,0,0},{0,0,-1}},r,3,rays);require(rays==1&&fabs(v.y-.2f)<1e-6);
 for(int id=0;id<3;id++){Scene scene=makeScene(id);require(scene.ns<=32&&scene.nt<=32);Pixel p=renderPixel(scene,{8,8,5,42},{0,0,8,8,0,8,1,0},32);require(std::isfinite(p.sum.x)&&p.rays>=8);}
 Task prefix{0,0,2,2,0,2,1,0,2};require(sampleWork(prefix)==10);
 require(sampleCount(prefix,0)==3&&sampleCount(prefix,2)==2);
 Pixel extra=renderPixel(empty,{2,2,1,42},prefix,0);require(extra.rays==3);
 std::cout<<"Core geometry, RNG, environment, scene tests passed\n";
}
