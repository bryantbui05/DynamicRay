#include "backend.hpp"
#include "coastal_asset.hpp"
#include <omp.h>
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <atomic>
#include <exception>
#include <mutex>
#include <thread>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <stdexcept>
#include <string>
using namespace dr;
using Clock=std::chrono::steady_clock;
static double elapsed(Clock::time_point t){return std::chrono::duration<double>(Clock::now()-t).count();}
struct Options {
 Config c;int spp=64,pilot=4,tile=16,threads=8,scene=0,batch=512,quantum=8;
 float cpuFraction=.1f;std::string mode="cpu",sampling="adaptive",output="output";
};
static Options parse(int argc,char** argv){
 Options o;
 for(int i=1;i<argc;i++){
  std::string k=argv[i];if(k=="--help"){
   std::cout<<"DynamicRay\n--list-devices | --device 0\n--mode cpu|gpu|fixed|hybrid --sampling uniform|adaptive\n--scene 0|1|2|3 (3: Breakwater Basin) --width 1280 --height 720 --spp 64 --pilot 4\n--tile 16 --threads 8 --bounces 5 --seed 42 --batch 512\n--quantum 8 (legacy; ignored) --cpu-fraction 0.1 (fixed mode) --output DIRECTORY\n";std::exit(0);}
  if(i+1==argc)throw std::runtime_error("Missing value for "+k);
  std::string v=argv[++i];
  auto integer=[&](){size_t n;int x=std::stoi(v,&n);if(n!=v.size())throw std::runtime_error("Invalid integer: "+v);return x;};
  if(k=="--mode")o.mode=v;else if(k=="--sampling")o.sampling=v;else if(k=="--output")o.output=v;
  else if(k=="--width")o.c.width=integer();else if(k=="--height")o.c.height=integer();
  else if(k=="--spp")o.spp=integer();else if(k=="--pilot")o.pilot=integer();else if(k=="--tile")o.tile=integer();
  else if(k=="--threads")o.threads=integer();else if(k=="--scene")o.scene=integer();
  else if(k=="--batch")o.batch=integer();else if(k=="--quantum")o.quantum=integer();
  else if(k=="--bounces")o.c.bounces=integer();else if(k=="--seed")o.c.seed=uint32_t(integer());else if(k=="--device")o.c.device=integer();
  else if(k=="--cpu-fraction"){size_t n;o.cpuFraction=std::stof(v,&n);if(n!=v.size())throw std::runtime_error("Invalid fraction");}
  else throw std::runtime_error("Unknown option: "+k);
 }
 if(o.c.device<0||o.c.device>255)throw std::runtime_error("Invalid device index");
 if(o.mode!="cpu"&&o.mode!="gpu"&&o.mode!="fixed"&&o.mode!="hybrid")throw std::runtime_error("Invalid mode");
 if(o.sampling!="uniform"&&o.sampling!="adaptive")throw std::runtime_error("Invalid sampling policy");
 if(o.c.width<1||o.c.height<1||int64_t(o.c.width)*o.c.height>16777216||o.tile<1||o.tile>128||o.spp<1||o.spp>100000||o.pilot<0||o.pilot>=o.spp||o.threads<1||o.threads>1024||o.scene<0||o.scene>CoastalSceneId||o.batch<1||o.batch>4096||o.quantum<1||o.c.bounces<1||o.c.bounces>64||!std::isfinite(o.cpuFraction)||o.cpuFraction<0||o.cpuFraction>1)throw std::runtime_error("Option out of range (require 0 <= pilot < spp)");
 if(int64_t(o.c.width)*o.c.height*o.spp>2000000000LL)throw std::runtime_error("Total sample budget exceeds supported limit (2 billion)");
 if(o.sampling=="adaptive"&&o.pilot<2)throw std::runtime_error("Adaptive sampling needs at least 2 pilot samples");
 return o;
}
struct Acc {V sum{};uint32_t n=0,cpu=0,gpu=0;};
struct Tile {Task rect;double variance=0;int count=0,extra=0;double raysPerSample=1;};
struct Stats {
 uint64_t rays=0,samples=0,cpuSamples=0,gpuSamples=0,bytes=0,cpuTiles=0,gpuTiles=0,gpuBatches=0,cpuDeclined=0;
 double cpuSeconds=0,kernelMs=0,transferMs=0,analysisSeconds=0,gpuWallSeconds=0,cpuTailSeconds=0;
 void add(const Stats& b){
  rays+=b.rays;samples+=b.samples;cpuSamples+=b.cpuSamples;gpuSamples+=b.gpuSamples;bytes+=b.bytes;
  cpuTiles+=b.cpuTiles;gpuTiles+=b.gpuTiles;gpuBatches+=b.gpuBatches;cpuDeclined+=b.cpuDeclined;
  cpuSeconds+=b.cpuSeconds;kernelMs+=b.kernelMs;transferMs+=b.transferMs;analysisSeconds+=b.analysisSeconds;
  gpuWallSeconds+=b.gpuWallSeconds;cpuTailSeconds+=b.cpuTailSeconds;
 }
};
// Only one worker owns a tile in a phase. Different workers can therefore merge
// disjoint image rectangles without locks or float atomics.
static void mergeTask(Task t,const Pixel* pixels,bool gpu,const Options& o,
                      std::vector<Acc>& image,std::vector<Tile>& tiles,Stats& st){
 auto start=Clock::now();uint64_t tileRays=0;
 for(int j=0;j<t.w*t.h;j++){
  const auto& p=pixels[j];int n=sampleCount(t,j);
  int index=(t.y+j/t.w)*o.c.width+t.x+j%t.w;auto& a=image[index];
  if(t.phase==1){a.sum=a.sum+p.sum;a.n+=n;}
  else if(n>1){double v=std::max(0.,(p.sumLum2-p.sumLum*p.sumLum/n)/(n-1));tiles[t.tile].variance+=v;}
  if(gpu)a.gpu+=n;else a.cpu+=n;
  tileRays+=p.rays;
 }
 const uint64_t n=sampleWork(t);st.rays+=tileRays;st.samples+=n;
 if(gpu){st.gpuSamples+=n;++st.gpuTiles;}else{st.cpuSamples+=n;++st.cpuTiles;}
 if(t.phase==0)tiles[t.tile].raysPerSample=std::max(1.,double(tileRays)/n);
 st.analysisSeconds+=elapsed(start);
}
static void mergeBatch(const std::vector<Task>& tasks,const Batch& batch,const Options& o,
                       std::vector<Acc>& image,std::vector<Tile>& tiles,Stats& st){
 size_t offset=0;
 for(auto t:tasks){mergeTask(t,batch.pixels.data()+offset,true,o,image,tiles,st);offset+=t.w*t.h;}
 st.kernelMs+=batch.kernelMs;st.transferMs+=batch.transferMs;st.bytes+=batch.bytes;++st.gpuBatches;
}

// One shared deque per phase. GPU takes substantial batches from the front;
// CPU workers steal one inexpensive tile at a time from the back. No per-batch
// rendezvous, and no host thread is created for individual GPU submissions.
class WorkQueue {
 const std::vector<Task>& tasks;
 const std::vector<Tile>& tiles;
 size_t front=0,back;double remaining=0;
 std::mutex lock;bool cancelled=false;
 public:
 std::atomic<double> gpuRate{0},gpuFinish{0}; // predicted rays/sec, phase-relative seconds
 std::atomic<uint64_t> declined{0};
 WorkQueue(const std::vector<Task>& ts,const std::vector<Tile>& tt):tasks(ts),tiles(tt),back(ts.size()){
  for(auto t:ts)remaining+=cost(t);
 }
 double cost(Task t)const{return double(sampleWork(t))*tiles[t.tile].raysPerSample;}
 void cancel(){std::lock_guard<std::mutex> guard(lock);cancelled=true;}
 std::vector<Task> takeGPU(int maximum){
  std::lock_guard<std::mutex> guard(lock);std::vector<Task> out;
  if(cancelled)return out;
  size_t last=std::min(back,front+size_t(maximum));out.reserve(last-front);
  while(front<last){auto t=tasks[front++];remaining-=cost(t);out.push_back(t);}return out;
 }
 bool takeCPU(Task& t,double workerRate,double now,int reserve){
  std::lock_guard<std::mutex> guard(lock);
  if(cancelled||front==back)return false;
  double rate=gpuRate.load(std::memory_order_relaxed);
  t=tasks[back-1];double predicted=cost(t);
  // Keep a viable next GPU batch in the queue until its first timing is known.
  if(rate<=0){if(back-front<=size_t(reserve))return false;}
  else{
   double horizon=std::max(0.,gpuFinish.load(std::memory_order_relaxed)-now)+remaining/rate;
   // A worker's first tile is a probe, allowed only when plenty of work remains.
   // Later claims must finish well before the predicted GPU drain time.
   if((workerRate<=0&&back-front<=size_t(reserve))||
      (workerRate>0&&predicted/workerRate>.65*horizon)){
    declined.fetch_add(1,std::memory_order_relaxed);return false;
   }
  }
  --back;remaining-=predicted;return true;
 }
};

static void dispatch(const std::vector<Task>& input,Options o,const Scene& scene,GPU* gpu,
                     std::vector<Acc>& image,std::vector<Tile>& tiles,Stats& stats,double& share){
 if(input.empty())return;
 // Every input tile occurs exactly once. GPU gets the expensive work first;
 // variable-size CPU tail tasks are cheap, bounded, and independently finishable.
 std::vector<Task> tasks=input;
 std::stable_sort(tasks.begin(),tasks.end(),[&](Task a,Task b){
  return double(sampleWork(a))*tiles[a.tile].raysPerSample>
         double(sampleWork(b))*tiles[b.tile].raysPerSample;
 });
 auto phaseStart=Clock::now();
 std::vector<Stats> local(o.threads);std::exception_ptr failure;std::mutex errorLock;
 auto saveFailure=[&](){std::lock_guard<std::mutex> guard(errorLock);if(!failure)failure=std::current_exception();};
 auto renderCPU=[&](Task t,std::vector<Pixel>& buffer,Stats& st){
  auto start=Clock::now();buffer.resize(t.w*t.h);
  for(int j=0;j<t.w*t.h;j++)buffer[j]=renderPixel(scene,o.c,t,j);
  mergeTask(t,buffer.data(),false,o,image,tiles,st);
  st.cpuSeconds+=elapsed(start);
 };
 if(o.mode=="cpu"){
  #pragma omp parallel num_threads(o.threads)
  {
   int worker=omp_get_thread_num();std::vector<Pixel> buffer;
   #pragma omp for schedule(dynamic,1)
   for(int i=0;i<int(tasks.size());i++){
    try{renderCPU(tasks[i],buffer,local[worker]);}catch(...){saveFailure();}
   }
  }
 }else if(o.mode=="gpu"){
  for(size_t first=0;first<tasks.size();first+=o.batch){
   std::vector<Task> batch(tasks.begin()+first,tasks.begin()+std::min(tasks.size(),first+o.batch));
   auto start=Clock::now();auto output=gpu->run(batch);mergeBatch(batch,output,o,image,tiles,stats);
   stats.gpuWallSeconds+=elapsed(start);
  }
 }else{
  std::vector<Task> cpuFixed,gpuTasks;
  if(o.mode=="fixed"){
   uint64_t total=0,assigned=0;for(auto t:tasks)total+=sampleWork(t);
   // Assign the smallest tiles to CPU, retaining the requested static sample split.
   for(auto it=tasks.rbegin();it!=tasks.rend();++it){
    uint64_t n=sampleWork(*it);
    if(o.cpuFraction>=1||(o.cpuFraction>0&&double(assigned)+n*.5<=total*o.cpuFraction)){
     cpuFixed.push_back(*it);assigned+=n;
    }else gpuTasks.push_back(*it);
   }
   std::reverse(gpuTasks.begin(),gpuTasks.end());
  }else gpuTasks=tasks;
  WorkQueue queue(gpuTasks,tiles);
  // Reserve a first batch before starting workers; launch cannot be starved.
  auto next=queue.takeGPU(o.batch);
  int reserve=std::min(o.batch,32);
  bool enableCPU=o.mode=="fixed"?!cpuFixed.empty():gpuTasks.size()>size_t(o.batch+reserve);
  std::atomic<size_t> fixedNext{0};
  std::thread cpuPool;
  if(enableCPU)cpuPool=std::thread([&](){
   #pragma omp parallel num_threads(o.threads)
   {
    int worker=omp_get_thread_num();std::vector<Pixel> buffer;
    try{
     if(o.mode=="fixed"){
      // Dynamically balance the fixed CPU assignment across the persistent team.
      for(size_t i=fixedNext.fetch_add(1);i<cpuFixed.size();i=fixedNext.fetch_add(1))
       renderCPU(cpuFixed[i],buffer,local[worker]);
     }else{
      double rate=0;Task t;
      while(queue.takeCPU(t,rate,elapsed(phaseStart),reserve)){
       auto start=Clock::now();double cost=queue.cost(t);renderCPU(t,buffer,local[worker]);
       double measured=cost/std::max(elapsed(start),1e-9);
       rate=rate>0?.6*rate+.4*measured:measured;
      }
     }
    }catch(...){saveFailure();queue.cancel();}
   }
  });
  try{
   while(!next.empty()){
    double cost=0;for(auto t:next)cost+=queue.cost(t);
    double rate=queue.gpuRate.load(std::memory_order_relaxed);
    if(rate>0)queue.gpuFinish.store(elapsed(phaseStart)+cost/rate,std::memory_order_relaxed);
    auto start=Clock::now();auto output=gpu->run(next);mergeBatch(next,output,o,image,tiles,stats);
    double duration=elapsed(start);stats.gpuWallSeconds+=duration;
    double measured=cost/std::max(duration,1e-9);
    queue.gpuRate.store(rate>0?.5*rate+.5*measured:measured,std::memory_order_relaxed);
    queue.gpuFinish.store(elapsed(phaseStart),std::memory_order_relaxed);
    next=queue.takeGPU(o.batch);
   }
  }catch(...){saveFailure();queue.cancel();}
  auto gpuDone=Clock::now();if(cpuPool.joinable())cpuPool.join();stats.cpuTailSeconds+=elapsed(gpuDone);stats.cpuDeclined+=queue.declined.load();
 }
 for(const auto& st:local)stats.add(st);
 if(failure)std::rethrow_exception(failure);
 share=stats.samples?double(stats.cpuSamples)/stats.samples:0;
}
static void ppm(const std::filesystem::path& path,const std::vector<V>& pixels,int w,int h,bool tone){
 std::ofstream f(path,std::ios::binary);if(!f)throw std::runtime_error("Cannot write "+path.string());f<<"P6\n"<<w<<" "<<h<<"\n255\n";
 for(auto p:pixels){float vals[]={p.x,p.y,p.z};for(float v:vals){if(tone)v=std::pow(std::max(0.f,v)/(1+std::max(0.f,v)),1/2.2f);unsigned char b=static_cast<unsigned char>(std::clamp(v,0.f,1.f)*255+.5f);f.write(reinterpret_cast<char*>(&b),1);}}
 if(!f)throw std::runtime_error("Image write failed");
}
int main(int argc,char** argv){try{
 if(argc==2&&std::string(argv[1])=="--list-devices"){listGPUs();return 0;}
 Options o=parse(argc,argv);auto wall=Clock::now();CoastalAsset coastal;
 Scene scene=o.scene==CoastalSceneId?Scene{}:makeScene(o.scene);
 if(o.scene==CoastalSceneId)coastal.load(scene,argv[0]);
 std::vector<Tile> tiles;
 for(int y=0;y<o.c.height;y+=o.tile)for(int x=0;x<o.c.width;x+=o.tile){int id=int(tiles.size());tiles.push_back({{x,y,std::min(o.tile,o.c.width-x),std::min(o.tile,o.c.height-y),0,o.pilot,0,id}});}
 std::unique_ptr<GPU> gpu;if(o.mode!="cpu")gpu=makeGPU(scene,o.c,o.batch*o.tile*o.tile,o.batch);
 std::vector<Acc> image(size_t(o.c.width)*o.c.height);Stats stats;double share=o.cpuFraction;
 double setupSeconds=elapsed(wall);
 auto renderStart=Clock::now();std::vector<Task> pilot;for(auto t:tiles)if(o.pilot)pilot.push_back(t.rect);
 dispatch(pilot,o,scene,gpu.get(),image,tiles,stats,share);
 auto allocationStart=Clock::now();int available=o.spp-o.pilot;uint64_t remaining=uint64_t(image.size())*(available-1);
 std::vector<double> weights(tiles.size());double sum=0;
 for(size_t i=0;i<tiles.size();i++){
  auto& t=tiles[i];double area=t.rect.w*t.rect.h;
  // Fixed exploration floor protects tiles whose small pilot misses rare paths.
  weights[i]=o.sampling=="uniform"?1:std::sqrt(t.variance/area)+.05;sum+=weights[i]*area;
 }
 uint64_t used=0;std::vector<size_t> order(tiles.size());std::iota(order.begin(),order.end(),0);
 std::vector<double> fraction(tiles.size());
 for(size_t i=0;i<tiles.size();i++){
  double exact=remaining*weights[i]/sum;int whole=int(std::floor(exact));tiles[i].count=1+whole;
  used+=uint64_t(whole)*tiles[i].rect.w*tiles[i].rect.h;fraction[i]=exact-whole;
 }
 std::stable_sort(order.begin(),order.end(),[&](size_t a,size_t b){return fraction[a]>fraction[b];});
 uint64_t left=remaining-used;
 for(auto i:order){auto& t=tiles[i];t.extra=int(std::min<uint64_t>(left,t.rect.w*t.rect.h));left-=t.extra;}
 if(left)throw std::runtime_error("Allocation failed");
 std::stable_sort(order.begin(),order.end(),[&](size_t a,size_t b){return weights[a]>weights[b];});
 std::vector<Task> jobs;
 for(auto i:order){
  auto t=tiles[i];Task task=t.rect;task.phase=1;task.begin=0;task.count=t.count;task.extra=t.extra;
  jobs.push_back(task);
 }
 stats.analysisSeconds+=elapsed(allocationStart);dispatch(jobs,o,scene,gpu.get(),image,tiles,stats,share);
 double renderSeconds=elapsed(renderStart);
 if(stats.samples!=uint64_t(image.size())*o.spp)throw std::runtime_error("Sample budget mismatch");
 std::filesystem::create_directories(o.output);std::filesystem::path dir=o.output;
 std::vector<V> final,heat,device;uint32_t maxSamples=0;for(auto a:image)maxSamples=std::max(maxSamples,a.n+uint32_t(o.pilot));
 std::ofstream raw(dir/"linear.bin",std::ios::binary),counts(dir/"samples.csv");counts<<"x,y,production_samples,pilot_samples,cpu_samples,gpu_samples\n";
 if(!raw||!counts)throw std::runtime_error("Cannot open data outputs");
 for(size_t i=0;i<image.size();i++){
  auto a=image[i];if(a.n==0)throw std::runtime_error("Unsampled pixel");V p=a.sum/float(a.n);
  if(!std::isfinite(p.x)||!std::isfinite(p.y)||!std::isfinite(p.z))throw std::runtime_error("Nonfinite radiance");
  final.push_back(p);float rgb[]={p.x,p.y,p.z};raw.write(reinterpret_cast<char*>(rgb),sizeof(rgb));
  float t=float(a.n+o.pilot)/maxSamples;heat.push_back({t,t*t,1-t});float f=float(a.gpu)/(a.cpu+a.gpu);device.push_back({1-f,.2f,f});
  counts<<i%o.c.width<<","<<i/o.c.width<<","<<a.n<<","<<o.pilot<<","<<a.cpu<<","<<a.gpu<<"\n";
 }
 raw.close();counts.close();if(!raw||!counts)throw std::runtime_error("Data output failed");
 ppm(dir/"image.ppm",final,o.c.width,o.c.height,true);ppm(dir/"samples.ppm",heat,o.c.width,o.c.height,false);ppm(dir/"devices.ppm",device,o.c.width,o.c.height,false);
 std::ofstream metadata(dir/"metrics.json");metadata<<std::setprecision(12)
 <<"{\n\"implementation\":\"dynamicray-2-amd\",\"backend\":\""<<(gpu?gpu->backend():"cpu")<<"\",\"device_index\":"<<o.c.device<<",\"mode\":\""<<o.mode<<"\",\"sampling\":\""<<o.sampling<<"\",\"scene\":"<<o.scene<<",\"width\":"<<o.c.width<<",\"height\":"<<o.c.height
 <<",\"spp\":"<<o.spp<<",\"pilot\":"<<o.pilot<<",\"seed\":"<<o.c.seed<<",\"bounces\":"<<o.c.bounces<<",\"threads\":"<<o.threads<<",\"tile\":"<<o.tile<<",\"batch\":"<<o.batch<<",\"quantum\":"<<o.quantum
 <<",\"cpu_fraction_initial\":"<<o.cpuFraction<<",\"cpu_fraction_final\":"<<share<<",\"setup_seconds\":"<<setupSeconds<<",\"render_seconds\":"<<renderSeconds<<",\"setup_plus_render_seconds\":"<<setupSeconds+renderSeconds
 <<",\"samples\":"<<stats.samples<<",\"cpu_samples\":"<<stats.cpuSamples<<",\"gpu_samples\":"<<stats.gpuSamples<<",\"rays\":"<<stats.rays<<",\"rays_per_second\":"<<stats.rays/renderSeconds
 <<",\"cpu_batch_seconds\":"<<stats.cpuSeconds<<",\"gpu_kernel_ms\":"<<stats.kernelMs<<",\"transfer_ms\":"<<stats.transferMs<<",\"transfer_bytes\":"<<stats.bytes<<",\"analysis_merge_seconds\":"<<stats.analysisSeconds
 <<",\"scheduler\":\"independent-tile-queues\",\"cpu_worker_seconds\":"<<stats.cpuSeconds<<",\"gpu_wall_seconds\":"<<stats.gpuWallSeconds<<",\"cpu_tail_seconds\":"<<stats.cpuTailSeconds
 <<",\"cpu_claims_declined\":"<<stats.cpuDeclined<<",\"cpu_fraction_actual\":"<<share
 <<",\"cpu_tiles\":"<<stats.cpuTiles<<",\"gpu_tiles\":"<<stats.gpuTiles<<",\"gpu_batches\":"<<stats.gpuBatches
 <<",\"device\":\""<<(gpu?gpu->name():"CPU")<<"\"}\n";
 metadata.close();if(!metadata)throw std::runtime_error("Metrics output failed");
 std::cout<<o.mode<<" scene="<<o.scene<<" "<<stats.samples<<" samples, "<<renderSeconds<<" s, "<<stats.rays/renderSeconds<<" rays/s -> "<<o.output<<"\n";
 return 0;
 }catch(const std::exception& e){std::cerr<<"DynamicRay: "<<e.what()<<"\n";return 1;}}
