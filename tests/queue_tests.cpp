// Reuse the actual queue implementation rather than a separate test imitation.
#define main dynamicray_entry_for_tests
#include "../src/main.cpp"
#undef main
#include <set>
static void require(bool ok){if(!ok)throw std::runtime_error("Queue test failed");}
int main(){
 std::vector<Tile> tiles;std::vector<Task> tasks;
 for(int i=0;i<1000;i++){Task t{0,0,1,1,0,1,1,i};tiles.push_back({t});tasks.push_back(t);}
 {
  WorkQueue q(tasks,tiles);auto a=q.takeGPU(100);require(a.size()==100);
  Task t;require(q.takeCPU(t,0,0,32));require(t.tile==999);
  q.cancel();require(q.takeGPU(100).empty());require(!q.takeCPU(t,0,0,0));
 }
 {
  std::vector<Task> last{tasks[0]};WorkQueue q(last,tiles);q.gpuRate=1000;
  Task t;require(!q.takeCPU(t,1,0,0)); // Slow CPU cannot take a last tile.
  q.gpuFinish=100;require(q.takeCPU(t,1,0,0)); // Enough work in flight to cover it.
 }
 {
  WorkQueue q(tasks,tiles);std::mutex mutex;std::set<int> seen;std::atomic<int> duplicates{0};
  auto record=[&](Task t){std::lock_guard<std::mutex> guard(mutex);if(!seen.insert(t.tile).second)++duplicates;};
  std::vector<std::thread> workers;
  for(int i=0;i<7;i++)workers.emplace_back([&](){Task t;while(q.takeCPU(t,0,0,0))record(t);});
  for(auto batch=q.takeGPU(17);!batch.empty();batch=q.takeGPU(17))for(auto t:batch)record(t);
  for(auto& w:workers)w.join();
  require(seen.size()==1000&&duplicates==0);
 }
 std::cout<<"Queue cancellation, deadline admission, concurrent exactly-once ownership passed\n";
}
