#include <hip/hip_runtime.h>
#include "backend.hpp"
#include <stdexcept>
#include <string>

namespace dr {
namespace {
void checkHIP(hipError_t status,const char* operation){
    if(status!=hipSuccess)
        throw std::runtime_error(std::string(operation)+": "+hipGetErrorString(status));
}
__global__ void renderKernel(const Scene* scene,Config config,const Task* tasks,
                             const int* offsets,int count,Pixel* output){
    int taskIndex=blockIdx.x;
    if(taskIndex>=count)return;
    Task task=tasks[taskIndex];
    for(int pixel=threadIdx.x;pixel<task.w*task.h;pixel+=blockDim.x)
        output[offsets[taskIndex]+pixel]=renderPixel(*scene,config,task,pixel);
}

class HIPGPU final:public GPU {
    Scene* scene=nullptr;
    void* coastalBuffers[4]{};
    Task *tasks=nullptr,*hostTasks=nullptr;
    int *offsets=nullptr,*hostOffsets=nullptr;
    Pixel *pixels=nullptr,*hostPixels=nullptr;
    hipStream_t stream=nullptr;
    hipEvent_t start=nullptr,uploaded=nullptr,rendered=nullptr,downloaded=nullptr;
    Config config;
    int capacity,taskCapacity;
    std::string deviceName;
    void release() noexcept {
        // Cleanup must not throw while handling a runtime/initialization error.
        hipSetDevice(config.device);
        if(stream)hipStreamSynchronize(stream);
        if(scene)hipFree(scene);
        for(auto* buffer:coastalBuffers)if(buffer)hipFree(buffer);
        if(tasks)hipFree(tasks);
        if(offsets)hipFree(offsets);
        if(pixels)hipFree(pixels);
        if(hostTasks)hipHostFree(hostTasks);
        if(hostOffsets)hipHostFree(hostOffsets);
        if(hostPixels)hipHostFree(hostPixels);
        if(start)hipEventDestroy(start);
        if(uploaded)hipEventDestroy(uploaded);
        if(rendered)hipEventDestroy(rendered);
        if(downloaded)hipEventDestroy(downloaded);
        if(stream)hipStreamDestroy(stream);
    }
public:
    HIPGPU(const Scene& source,Config cfg,int pixelCapacity,int maxTasks)
        :config(cfg),capacity(pixelCapacity),taskCapacity(maxTasks){
        try{
            int devices=0;
            checkHIP(hipGetDeviceCount(&devices),"HIP device discovery");
            if(devices==0)throw std::runtime_error("HIP found no supported GPU. Check the GPU, OS and driver against AMD's support matrix.");
            if(config.device>=devices)throw std::runtime_error("Requested --device is not present; use --list-devices.");
            checkHIP(hipSetDevice(config.device),"Select HIP GPU");
            hipDeviceProp_t prop{};
            checkHIP(hipGetDeviceProperties(&prop,config.device),"Read HIP GPU properties");
            deviceName=prop.name;
            checkHIP(hipStreamCreateWithFlags(&stream,hipStreamNonBlocking),"Create HIP stream");
            checkHIP(hipEventCreate(&start),"Create start event");
            checkHIP(hipEventCreate(&uploaded),"Create upload event");
            checkHIP(hipEventCreate(&rendered),"Create kernel event");
            checkHIP(hipEventCreate(&downloaded),"Create download event");
            Scene deviceScene=source;
            auto& mesh=deviceScene.coastal;
            const auto upload=[&](int slot,auto*& data,uint32_t count){
                if(!count)return;
                const size_t bytes=count*sizeof(*data);
                checkHIP(hipMalloc(&coastalBuffers[slot],bytes),"Allocate coastal scene buffer");
                checkHIP(hipMemcpy(coastalBuffers[slot],data,bytes,hipMemcpyHostToDevice),"Upload coastal scene buffer");
                data=static_cast<decltype(data+0)>(coastalBuffers[slot]);
            };
            upload(0,mesh.vertices,mesh.vertexCount);
            upload(1,mesh.triangles,mesh.triangleCount);
            upload(2,mesh.nodes,mesh.nodeCount);
            upload(3,mesh.texels,mesh.texelCount);
            checkHIP(hipMalloc(reinterpret_cast<void**>(&scene),sizeof(Scene)),"Allocate scene");
            checkHIP(hipMemcpy(scene,&deviceScene,sizeof(Scene),hipMemcpyHostToDevice),"Upload scene");
            checkHIP(hipMalloc(reinterpret_cast<void**>(&tasks),maxTasks*sizeof(Task)),"Allocate GPU tasks");
            checkHIP(hipMalloc(reinterpret_cast<void**>(&offsets),maxTasks*sizeof(int)),"Allocate GPU offsets");
            checkHIP(hipMalloc(reinterpret_cast<void**>(&pixels),pixelCapacity*sizeof(Pixel)),"Allocate GPU results");
            checkHIP(hipHostMalloc(reinterpret_cast<void**>(&hostTasks),maxTasks*sizeof(Task)),"Allocate pinned tasks");
            checkHIP(hipHostMalloc(reinterpret_cast<void**>(&hostOffsets),maxTasks*sizeof(int)),"Allocate pinned offsets");
            checkHIP(hipHostMalloc(reinterpret_cast<void**>(&hostPixels),pixelCapacity*sizeof(Pixel)),"Allocate pinned results");
        }catch(...){release();throw;}
    }
    ~HIPGPU() override {release();}
    const char* name()const override{return deviceName.c_str();}
    const char* backend()const override{return "hip";}
    Batch run(const std::vector<Task>& input)override{
        Batch result;
        if(input.empty())return result;
        if(input.size()>static_cast<size_t>(taskCapacity))throw std::runtime_error("HIP task capacity exceeded");
        checkHIP(hipSetDevice(config.device),"Select HIP GPU");
        int total=0;
        for(size_t i=0;i<input.size();++i){
            hostTasks[i]=input[i];hostOffsets[i]=total;total+=input[i].w*input[i].h;
        }
        if(total>capacity)throw std::runtime_error("HIP pixel capacity exceeded");
        checkHIP(hipEventRecord(start,stream),"Record batch start");
        checkHIP(hipMemcpyAsync(tasks,hostTasks,input.size()*sizeof(Task),hipMemcpyHostToDevice,stream),"Upload tasks");
        checkHIP(hipMemcpyAsync(offsets,hostOffsets,input.size()*sizeof(int),hipMemcpyHostToDevice,stream),"Upload offsets");
        checkHIP(hipEventRecord(uploaded,stream),"Record upload completion");
        hipLaunchKernelGGL(renderKernel,dim3(static_cast<unsigned>(input.size())),dim3(256),0,stream,
                           scene,config,tasks,offsets,static_cast<int>(input.size()),pixels);
        checkHIP(hipGetLastError(),"Launch rendering kernel");
        checkHIP(hipEventRecord(rendered,stream),"Record kernel completion");
        checkHIP(hipMemcpyAsync(hostPixels,pixels,total*sizeof(Pixel),hipMemcpyDeviceToHost,stream),"Download results");
        checkHIP(hipEventRecord(downloaded,stream),"Record download completion");
        checkHIP(hipEventSynchronize(downloaded),"Wait for rendering and download");
        float uploadMs=0,kernelMs=0,downloadMs=0;
        checkHIP(hipEventElapsedTime(&uploadMs,start,uploaded),"Time upload");
        checkHIP(hipEventElapsedTime(&kernelMs,uploaded,rendered),"Time kernel");
        checkHIP(hipEventElapsedTime(&downloadMs,rendered,downloaded),"Time download");
        result.kernelMs=kernelMs;result.transferMs=uploadMs+downloadMs;
        result.bytes=input.size()*(sizeof(Task)+sizeof(int))+total*sizeof(Pixel);
        result.pixels.assign(hostPixels,hostPixels+total);
        return result;
    }
};
}
std::unique_ptr<GPU> makeGPU(const Scene& s,Config c,int p,int t){return std::make_unique<HIPGPU>(s,c,p,t);}
void listGPUs(){
    int count=0;checkHIP(hipGetDeviceCount(&count),"HIP device discovery");
    if(!count)throw std::runtime_error("HIP found no supported GPU.");
    for(int i=0;i<count;i++){
        hipDeviceProp_t p{};checkHIP(hipGetDeviceProperties(&p,i),"Read HIP GPU properties");
        std::cout<<i<<": "<<p.name<<" ("<<p.gcnArchName<<", "
                 <<p.totalGlobalMem/(1024*1024)<<" MiB)\n";
    }
}
}
