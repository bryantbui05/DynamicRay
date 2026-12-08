#include "backend.hpp"
#include <stdexcept>
namespace dr {
void listGPUs(){throw std::runtime_error("This is a CPU-only build. Build with scripts/build_amd.py or -DDR_BACKEND=HIP for AMD GPU execution.");}
std::unique_ptr<GPU> makeGPU(const Scene&,Config,int,int){
 throw std::runtime_error("GPU backend unavailable in this CPU-only build. Build HIP for AMD; GPU modes never silently fall back to CPU.");
}
}
