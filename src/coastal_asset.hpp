#pragma once
#include "core.hpp"
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <vector>

namespace dr {
// Matches the little-endian asset written by scripts/build_breakwater.mjs.
static_assert(sizeof(V)==12&&sizeof(CoastalVertex)==36&&sizeof(CoastalTriangle)==16
              &&sizeof(CoastalNode)==36&&sizeof(CoastalMaterial)==40&&sizeof(CoastalTexture)==16);

class CoastalAsset {
 CoastalMesh mesh;
 std::vector<CoastalVertex> vertices;
 std::vector<CoastalTriangle> triangles;
 std::vector<CoastalNode> nodes;
 std::vector<uint32_t> texels;
 V camera,target;

public:
 void load(Scene& scene,const std::filesystem::path& executable){
  namespace fs=std::filesystem;
  const fs::path relative="assets/breakwater.drc";
  const fs::path exeDir=fs::absolute(executable).parent_path();
  std::ifstream file;
  fs::path path;
  for(const auto& candidate:{relative,exeDir/relative,exeDir.parent_path()/relative}){
   file.open(candidate,std::ios::binary|std::ios::ate);
   if(file){path=candidate;break;}
   file.clear();
  }
  if(!file.is_open())throw std::runtime_error("Cannot find assets/breakwater.drc. Run from the project folder.");
  const std::streamoff bytes=file.tellg();
  file.seekg(0);
  const auto read=[&](auto* data,size_t count=1){
   file.read(reinterpret_cast<char*>(data),static_cast<std::streamsize>(sizeof(*data)*count));
   if(!file)throw std::runtime_error("Truncated coastal asset: "+path.string());
  };
  const auto require=[&](bool valid){
   if(!valid)throw std::runtime_error("Invalid coastal asset: "+path.string());
  };
  char magic[8];
  uint32_t counts[6];
  read(magic,8);read(counts,6);
  require(std::memcmp(magic,"DRCOAST1",8)==0);
  const auto [nv,nt,nn,np,nm,nx]=counts;
  require(nv&&nt&&nn&&nm&&nm<=24&&nx<=8&&nv<=1000000&&nt<=1000000&&nn<=2000000&&np<=16777216);
  const uint64_t expected=56ULL+uint64_t(nv)*sizeof(CoastalVertex)+uint64_t(nt)*sizeof(CoastalTriangle)
    +uint64_t(nn)*sizeof(CoastalNode)+uint64_t(np)*sizeof(uint32_t)
    +uint64_t(nm)*sizeof(CoastalMaterial)+uint64_t(nx)*sizeof(CoastalTexture);
  require(bytes>=0&&uint64_t(bytes)==expected);
  read(&camera);read(&target);
  vertices.resize(nv);triangles.resize(nt);nodes.resize(nn);texels.resize(np);
  read(vertices.data(),nv);read(triangles.data(),nt);read(nodes.data(),nn);
  read(mesh.materials,nm);read(mesh.textures,nx);
  if(np)read(texels.data(),np);
  const auto finite=[](V v){return std::isfinite(v.x)&&std::isfinite(v.y)&&std::isfinite(v.z);};
  const V forward=target-camera;
  require(finite(camera)&&finite(target)&&forward.x*forward.x+forward.z*forward.z>0);
  for(const auto& v:vertices)require(finite(v.position)&&finite(v.normal)&&v.normal.dot(v.normal)>.5f
    &&std::isfinite(v.u)&&std::isfinite(v.v)&&fabsf(v.u)<1024&&fabsf(v.v)<1024);
  for(const auto& t:triangles)require(t.a<nv&&t.b<nv&&t.c<nv&&t.material<nm);
  require(nodes.front().skip==nn);
  for(uint32_t i=0;i<nn;i++){
   const auto& n=nodes[i];
   require(finite(n.lo)&&finite(n.hi)&&n.lo.x<=n.hi.x&&n.lo.y<=n.hi.y&&n.lo.z<=n.hi.z
     &&n.skip>i&&n.skip<=nn&&uint64_t(n.first)+n.count<=nt
     &&(n.count?n.skip==i+1:n.skip>i+1));
  }
  for(uint32_t i=0;i<nm;i++){
   const auto& m=mesh.materials[i];
   require(m.texture<=nx&&m.kind<=CoastalBasalt&&finite(m.color)&&finite(m.emission)
     &&m.metallic>=0&&m.metallic<=1&&m.roughness>=0&&m.roughness<=1);
  }
  for(uint32_t i=0;i<nx;i++){
   const auto& t=mesh.textures[i];
   require(t.width&&t.height&&t.width<=4096&&t.height<=4096&&t.repeat<=1
     &&uint64_t(t.offset)+uint64_t(t.width)*t.height<=np);
  }
  mesh.vertices=vertices.data();mesh.vertexCount=nv;
  mesh.triangles=triangles.data();mesh.triangleCount=nt;
  mesh.nodes=nodes.data();mesh.nodeCount=nn;
  mesh.texels=texels.data();mesh.texelCount=np;
  scene.camera=camera;scene.target=target;scene.cameraScale=.314823f;
  scene.coastal=mesh;
 }
};
}
