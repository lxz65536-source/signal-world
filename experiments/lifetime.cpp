// Long exposure test. Stop on actual extinction; never drop extinct runs
// from the denominator. Deliberately no birth, repair or replacement.
#include "predictive.hpp"
#include <atomic>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <thread>

namespace {
using namespace sw;
void run(uint32_t seed,bool irregular,bool learning,std::ostream& summary,std::ostream& rounds) {
  ArrayParams params;
  if (!learning) params.rate=0;
  PredictiveArray a(seed,params);
  Mulberry32 dates(seed ^ 0x920c7263u);
  auto& w=a.world;
  const int n=2*int(w.serial);
  int half=0,decile=0,r=0;
  double totalOutput=0;
  auto advance=[&](double threshold) {
    w.setValue("threshold",threshold);
    a.step();
    totalOutput+=w.history.back();
  };
  while (!w.devices.empty()) {
    // Keep endpoints of every six-event block fixed; jitter the four
    // internal dates independently, exactly as in the primary experiment.
    int jitter=irregular && r%6!=0 && r%6!=5 ? int(17*dates.next())-8 : 0;
    int start=81+25*r+jitter;
    while (w.tick<start-1) advance(30);
    int before=n-int(w.stats.brk);
    double gain=a.meanGain();
    while (w.tick<start+4 && !w.devices.empty()) advance(12);
    int after=n-int(w.stats.brk);
    ++r;
    if (!half && after*2<=n) half=r;
    if (!decile && after*10<=n) decile=r;
    rounds<<seed<<','<<irregular<<','<<learning<<','<<r<<','<<start<<','<<before<<','<<after<<','<<gain<<'\n';
  }
  if (int(w.stats.brk)!=n || w.stats.birth || w.stats.burst)
    throw std::runtime_error("Unexpected turnover");
  summary<<seed<<','<<irregular<<','<<learning<<','<<half<<','<<decile<<','<<r<<','
         <<w.tick<<','<<totalOutput/n<<'\n';
}
} // namespace
int main(int argc,char** argv) {
  if (argc!=3) return 2;
  int jobs=std::stoi(argv[1]);
  if (jobs<1 || jobs>16) return 2;
  const int count=128;
  std::ofstream output(std::string(argv[2])+".csv"),traces(std::string(argv[2])+"-rounds.csv");
  output<<"seed,irregular,learning,half,decile,extinct,tick,signal_per_initial\n";
  traces<<"seed,irregular,learning,round,onset,before,after,gainBefore\n";
  std::vector<std::string> a(count),b(count);
  std::atomic<int> next{0};
  std::vector<std::thread> team;
  for (int j=0;j<jobs;++j) team.emplace_back([&] {
    for(;;) {
      int i=next++;
      if (i>=count)break;
      std::ostringstream s,t;
      s<<std::setprecision(12);t<<std::setprecision(12);
      for (bool irregular:{false,true}) for (bool learning:{false,true})
        run(19000001+i,irregular,learning,s,t);
      a[i]=s.str();b[i]=t.str();
    }
  });
  for (auto& worker:team) worker.join();
  for (int i=0;i<count;++i) {output<<a[i]; traces<<b[i];}
  std::cout<<count*4<<" worlds reached extinction\n";
  return output && traces ? 0 : 3;
}
