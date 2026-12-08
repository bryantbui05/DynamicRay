#pragma once
#include "core.hpp"
#include <vector>
#include <memory>
#include <iostream>
namespace dr {
struct Batch {std::vector<Pixel> pixels;double kernelMs=0,transferMs=0;uint64_t bytes=0;};
struct GPU {
 virtual ~GPU()=default;
 virtual Batch run(const std::vector<Task>&)=0;
 virtual const char* name()const=0;
 virtual const char* backend()const{return "test";}
};
void listGPUs();
std::unique_ptr<GPU> makeGPU(const Scene&,Config,int maxPixels,int maxTasks);
}
