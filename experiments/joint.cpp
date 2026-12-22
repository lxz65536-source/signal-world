// Functional assay. The reference is computed separately; no trajectory
// or future threshold is passed to PredictiveArray::propagate.
#include "predictive.hpp"
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>

namespace {
using namespace sw;
constexpr int side=22;
constexpr PhaseRule rule{-1,4,3,4,1};
using Field=std::vector<int8_t>;
void check(bool ok) {
  if (!ok) throw std::runtime_error("Joint assay invariant failed");
}
struct Reference {
  uint32_t seed;
  int parent, endpoint;
  Field input=Field(side*side);
  std::vector<Field> frames;
  explicit Reference(uint32_t s):seed(s) {
    parent=(s==144||!s)?6:s==391?3:4;
    endpoint=!s?11:s==144?10:s==391?11:6;
    std::vector<PhaseCell> init;
    auto add=[&](uint32_t source,int ox,int oy) {
      for (auto c:PhaseSheet::scatter(source)) {
        c.x+=ox; c.y+=oy;
        check(!input[c.y*side+c.x]);
        input[c.y*side+c.x]=c.sign;
        init.push_back(c);
      }
    };
    // All initial impulses are random scatters, with placement fixed to
    // keep the reference and its halo inside the array. 0 denotes both.
    if (s) add(s,s==391?15:10,s==144?4:8);
    else {add(144,10,7);add(391,15,1);}
    PhaseSheet ref(rule,init,s);
    for (int t=0;t<=endpoint;++t) {
      if (t) ref.step();
      Field q(side*side);
      for (auto* d:ref.state().devices) {
        int x=int(d->col-GRID_SIDE/2),y=int(d->row-GRID_SIDE/2);
        check(x>=1 && x<side-1 && y>=1 && y<side-1);
        q[y*side+x]=d->level;
      }
      frames.push_back(q);
    }
  }
};
struct Result {
  bool formed=false, matched=false, exact=true;
  int live=0,lost=0,first=0,mismatch=0;
  int firstSite=-1,firstTick=0;
  double gain=0;
  Field roster;
};
struct Assay {
  double probability,trainingLevel;
  const Reference* ref;
};

Result test(uint32_t seed, const Assay& task, const std::string& arm, std::ostream* log=nullptr, int focus=-1) {
  ArrayParams params;
  params.side=side;
  params.pulseProbability=task.probability;
  PredictiveArray a(seed,params);
  auto& w=a.world;
  const auto& ref=*task.ref;
  int begin=230-ref.parent;
  Result r;
  for(int t=1;t<=std::max(235,begin+ref.endpoint);++t) {
    bool shock=t>=81 && (t-81)%25<5;
    double level=shock?(t<231?task.trainingLevel:(arm=="no_shock"?30.:12.)):30.;
    w.setValue("threshold",level);
    if (t==211 && arm=="erase") {
      w.setValue("learningRate",0);
      for (auto& filter:a.filters) filter.weights.fill(0);
    }
    if (focus>=0 && t>=211) {
      // Suppress the chosen filter(s) before each emission. All other
      // devices keep their real inputs and continue learning normally.
      for (int i=0;i<side*side;++i) {
        if ((arm=="erase_one" && i==focus) || (arm=="keep_one" && i!=focus))
          a.filters[i].weights.fill(0);
      }
    }
    int relative=t-begin;
    if (relative<0 || arm=="no_tone") a.step();
    else if (relative==0) a.step(ref.input); // single external excitation
    else a.propagate(rule);
    if (t==230) {
      r.gain=a.meanGain();
      r.live=2*side*side-int(w.stats.brk);
      r.roster.resize(side*side);
      for (auto* d:w.devices)
        r.roster[d->id-1]=int(!d->ports[0].broken)+2*int(!d->ports[1].broken);
    }
    if (t==231) r.first=r.live-2*side*side+int(w.stats.brk);
    if (t==235) r.lost=r.live-2*side*side+int(w.stats.brk);
    if (relative>=0 && relative<=ref.endpoint) {
      auto got=a.readPhases();
      const auto& expected=ref.frames[relative];
      if (r.exact && got!=expected) {
        r.firstSite=int(std::mismatch(got.begin(),got.end(),expected.begin()).first-got.begin());
        r.firstTick=t;
      }
      r.exact=r.exact && got==expected;
      if (relative==ref.parent) r.formed=got==expected;
      if (relative==ref.endpoint) {
        r.matched=got==expected;
        for (size_t i=0;i<got.size();++i) r.mismatch+=int(got[i]!=expected[i]);
      }
      if (log) {
        Field ports(side*side);
        for (auto* d:w.devices)
          ports[d->id-1]=int(!d->ports[0].broken)+int(!d->ports[1].broken);
        for (int i=0;i<side*side;++i)
          *log<<seed<<','<<arm<<','<<t<<','<<i%side<<','<<i/side<<','<<int(ports[i])<<','
              <<int(got[i])<<','<<int(expected[i])<<','<<a.filters[i].gain<<'\n';
      }
    }
  }
  check(w.stats.birth==0&&w.stats.burst==0);
  return r;
}

std::string simulate(int seed,const Assay& task,bool pilot) {
  std::ostringstream rows;rows<<std::setprecision(12);
  const auto& ref=*task.ref;
  Result online;
  for (std::string arm:{"online","erase","no_shock","no_tone"}) {
    if (pilot && arm=="no_tone") continue;
    auto out=test(seed,task,arm);
    if (arm=="online") online=out;
    else {
      check(online.roster==out.roster);
      if (arm!="no_tone") check(online.formed==out.formed);
      if (arm=="no_shock") check(!out.lost && out.gain==online.gain);
    }
    rows<<seed<<','<<ref.seed<<','<<task.probability<<','<<task.trainingLevel<<','<<arm<<','
        <<out.live<<','<<out.gain<<','<<out.first<<','<<out.lost<<','<<out.formed<<','
        <<out.matched<<','<<out.exact<<','<<out.mismatch<<'\n';
  }
  return rows.str();
}
} // namespace

int main(int argc,char** argv) {
  if (argc!=6) {
    std::cerr<<"joint pilot|main|witness|combined|local firstSeed count threads output.csv\n";
    return 2;
  }
  std::string mode=argv[1];
  int seed=std::stoi(argv[2]),count=std::stoi(argv[3]),jobs=std::stoi(argv[4]);
  if (count<1 || jobs<1 || jobs>16) return 2;
  std::ofstream out(argv[5]);
  if (!out) return 3;
  Reference bridge(144),fold(12385805),glider(391);
  std::vector<Assay> assays;
  if (mode=="pilot") {
    assays={{.04,12,&bridge},{.02,12,&bridge},{.01,12,&bridge},{.04,13.5,&bridge}};
  } else if (mode=="witness" || mode=="combined") {
    out<<"seed,arm,tick,x,y,live_ports,actual,reference,gain\n";
    Reference both(0);
    out<<std::setprecision(12);
    const Assay task=mode=="witness"?Assay{.04,13.5,&bridge}:Assay{.01,12,&both};
    auto erased=test(seed,task,"erase",&out);
    test(seed,task,"online",&out);
    test(seed,task,"no_shock",&out);
    if (erased.firstSite>=0) {
      test(seed,task,"erase_one",&out,erased.firstSite);
      test(seed,task,"keep_one",&out,erased.firstSite);
    }
    return 0;
  } else if (mode=="local") {
    out<<"seed,probe,first_mismatch,x,y,erase_one_exact,keep_one_exact\n";
    int probe=0;
    while (std::cin>>seed>>probe) {
      check(probe==144 || probe==12385805);
      const Assay task{.04,13.5,probe==144?&bridge:&fold};
      auto erased=test(seed,task,"erase");
      int i=erased.firstSite;
      check(i>=0 && erased.firstTick>=231);
      auto cut=test(seed,task,"erase_one",nullptr,i);
      auto restored=test(seed,task,"keep_one",nullptr,i);
      check(cut.roster==erased.roster && restored.roster==erased.roster);
      out<<seed<<','<<probe<<','<<erased.firstTick<<','<<i%side<<','<<i/side<<','
         <<cut.exact<<','<<restored.exact<<'\n';
    }
    return 0;
  } else if (mode=="main") {
    static const Reference both(0);
    assays={{.04,13.5,&bridge},{.04,13.5,&fold},{.04,13.5,&glider},
            {.04,13.5,&both},{.01,12,&both}};
  } else return 2;
  out<<"seed,probe,pulse,training,arm,live,gainBefore,lost1,lost,formed,matched,exact,mismatches\n";
  std::vector<std::string> records(count*assays.size());
  std::atomic<int> cursor{0};
  std::vector<std::thread> workers;
  for(int i=0;i<jobs;++i) workers.emplace_back([&]() {
    for (;;) {
      size_t k=cursor++;
      if (k>=records.size()) break;
      records[k]=simulate(seed+int(k/assays.size()),assays[k%assays.size()],mode=="pilot");
    }
  });
  for(auto& worker:workers) worker.join();
  for(auto& row:records) out<<row;
  std::cout<<records.size()<<" paired assays complete\n";
  return out?0:3;
}
