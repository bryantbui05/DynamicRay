// Test-only CPU implementation of the GPU interface. Never linked into the app.
// Exercises scheduling, concurrency, merging and accounting without CUDA hardware.
#include "backend.hpp"
#include <chrono>
#include <cstdlib>
#include <stdexcept>
namespace dr {
struct MockGPU:GPU {
 Scene scene;Config config;int calls=0;
 MockGPU(Scene s,Config c):scene(s),config(c){}
 const char* name()const override{return "TEST ONLY CPU mock";}
 Batch run(const std::vector<Task>& ts)override{
  ++calls;
  const char* fail=std::getenv("DR_MOCK_FAIL_AFTER");
  if(fail&&calls>std::atoi(fail))throw std::runtime_error("Injected mock GPU failure");
  auto start=std::chrono::steady_clock::now();Batch b;
  for(auto t:ts)for(int i=0;i<t.w*t.h;i++)b.pixels.push_back(renderPixel(scene,config,t,i));
  b.kernelMs=std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count();return b;
 }
};
void listGPUs(){std::cout<<"TEST ONLY CPU stand-in\n";}
std::unique_ptr<GPU> makeGPU(const Scene& s,Config c,int,int){return std::make_unique<MockGPU>(s,c);}
}
