#include "backend.hpp"
#include <cuda_runtime.h>
#include <stdexcept>
#include <string>
namespace dr {
inline void check(cudaError_t e){if(e!=cudaSuccess)throw std::runtime_error(cudaGetErrorString(e));}
__global__ void kernel(const Scene* scene,Config c,const Task* tasks,const int* offsets,int n,Pixel* out){
 int task=blockIdx.x;if(task>=n)return;Task t=tasks[task];
 for(int i=threadIdx.x;i<t.w*t.h;i+=blockDim.x)out[offsets[task]+i]=renderPixel(*scene,c,t,i);
}
struct CudaGPU:GPU {
 Scene *scene=nullptr;Task *tasks=nullptr,*hostTasks=nullptr;int *offsets=nullptr,*hostOffsets=nullptr;
 void* coastalBuffers[4]{};
 Pixel *pixels=nullptr,*hostPixels=nullptr;cudaStream_t stream=nullptr;cudaEvent_t a=nullptr,b=nullptr,c=nullptr,d=nullptr;
 Config config;int capacity,taskCapacity;std::string deviceName;
 void release(){if(stream)cudaStreamSynchronize(stream);cudaFree(scene);cudaFree(tasks);cudaFree(offsets);cudaFree(pixels);
  for(auto* buffer:coastalBuffers)if(buffer)cudaFree(buffer);
  cudaFreeHost(hostTasks);cudaFreeHost(hostOffsets);cudaFreeHost(hostPixels);
  if(a)cudaEventDestroy(a);if(b)cudaEventDestroy(b);if(c)cudaEventDestroy(c);if(d)cudaEventDestroy(d);if(stream)cudaStreamDestroy(stream);}
 CudaGPU(const Scene& s,Config cfg,int cap,int tc):config(cfg),capacity(cap),taskCapacity(tc){try{
  check(cudaSetDevice(config.device));cudaDeviceProp prop;check(cudaGetDeviceProperties(&prop,config.device));deviceName=prop.name;
  check(cudaStreamCreateWithFlags(&stream,cudaStreamNonBlocking));
  check(cudaEventCreate(&a));check(cudaEventCreate(&b));check(cudaEventCreate(&c));check(cudaEventCreate(&d));
  Scene deviceScene=s;
  auto& mesh=deviceScene.coastal;
  const auto upload=[&](int slot,auto*& data,uint32_t count){
   if(!count)return;
   const size_t bytes=count*sizeof(*data);
   check(cudaMalloc(&coastalBuffers[slot],bytes));
   check(cudaMemcpy(coastalBuffers[slot],data,bytes,cudaMemcpyHostToDevice));
   data=static_cast<decltype(data+0)>(coastalBuffers[slot]);
  };
  upload(0,mesh.vertices,mesh.vertexCount);
  upload(1,mesh.triangles,mesh.triangleCount);
  upload(2,mesh.nodes,mesh.nodeCount);
  upload(3,mesh.texels,mesh.texelCount);
  check(cudaMalloc((void**)&scene,sizeof(Scene)));check(cudaMemcpy(scene,&deviceScene,sizeof(Scene),cudaMemcpyHostToDevice));
  check(cudaMalloc((void**)&tasks,tc*sizeof(Task)));check(cudaMalloc((void**)&offsets,tc*sizeof(int)));
  check(cudaMalloc((void**)&pixels,cap*sizeof(Pixel)));check(cudaMallocHost((void**)&hostTasks,tc*sizeof(Task)));
  check(cudaMallocHost((void**)&hostOffsets,tc*sizeof(int)));check(cudaMallocHost((void**)&hostPixels,cap*sizeof(Pixel)));
 }catch(...){release();throw;}}
 ~CudaGPU(){release();}
 const char* backend()const override{return "cuda";}
 const char* name()const override{return deviceName.c_str();}
 Batch run(const std::vector<Task>& ts)override{
  check(cudaSetDevice(config.device));Batch out;if(ts.empty())return out;
  int total=0;if(int(ts.size())>taskCapacity)throw std::runtime_error("GPU task capacity exceeded");
  for(size_t i=0;i<ts.size();i++){hostTasks[i]=ts[i];hostOffsets[i]=total;total+=ts[i].w*ts[i].h;}
  if(total>capacity)throw std::runtime_error("GPU pixel capacity exceeded");
  check(cudaEventRecord(a,stream));
  check(cudaMemcpyAsync(tasks,hostTasks,ts.size()*sizeof(Task),cudaMemcpyHostToDevice,stream));
  check(cudaMemcpyAsync(offsets,hostOffsets,ts.size()*sizeof(int),cudaMemcpyHostToDevice,stream));
  check(cudaEventRecord(b,stream));kernel<<<int(ts.size()),256,0,stream>>>(scene,config,tasks,offsets,int(ts.size()),pixels);
  check(cudaGetLastError());check(cudaEventRecord(c,stream));
  check(cudaMemcpyAsync(hostPixels,pixels,total*sizeof(Pixel),cudaMemcpyDeviceToHost,stream));check(cudaEventRecord(d,stream));check(cudaEventSynchronize(d));
  float h2d,kernelTime,d2h;check(cudaEventElapsedTime(&h2d,a,b));check(cudaEventElapsedTime(&kernelTime,b,c));check(cudaEventElapsedTime(&d2h,c,d));
  out.kernelMs=kernelTime;out.transferMs=h2d+d2h;out.bytes=ts.size()*(sizeof(Task)+sizeof(int))+total*sizeof(Pixel);
  out.pixels.assign(hostPixels,hostPixels+total);return out;
 }
};
void listGPUs(){int count=0;check(cudaGetDeviceCount(&count));
 if(!count)throw std::runtime_error("CUDA found no GPU.");
 for(int i=0;i<count;i++){cudaDeviceProp p{};check(cudaGetDeviceProperties(&p,i));std::cout<<i<<": "<<p.name<<"\n";}
}
std::unique_ptr<GPU> makeGPU(const Scene& s,Config c,int p,int t){return std::make_unique<CudaGPU>(s,c,p,t);}
}
