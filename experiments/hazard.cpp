// External protocol. Neither the schedule nor the treatment label is passed
// to the filter. All branches replay from the same seed with the same draws.
#include "predictive.hpp"
#include <algorithm>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <numeric>
#include <sstream>
#include <stdexcept>

namespace {
using namespace sw;
using std::string;
constexpr int first = 81;
struct Trial {
  string name;
  int period=25, width=5, rounds=6, offset=0;
  double low=12, trainingLow=12, stepDown=0;
  bool irregular=false, sham=false, omission=false, sustained=false;
  string intervention;
  ArrayParams physics;
  explicit Trial(string label) : name(std::move(label)) {}
};

std::vector<int> schedule(const Trial& trial, uint32_t seed) {
  std::vector<int> dates;
  int span = trial.period/3;
  Mulberry32 rng(seed ^ 0x920c7263u);
  if (!trial.sham) for (int i=0; i<trial.rounds; ++i) {
    int jitter = trial.irregular && i && i+1<trial.rounds ?
        int((2*span+1)*rng.next())-span : 0;
    dates.push_back(first+i*trial.period+jitter);
    if (i && dates[i]-dates[i-1]<trial.width) throw std::logic_error("Overlapping exposures");
  }
  return dates;
}

// Bit 2*(id-1)+port denotes one initial port, low bit first within each nibble.
string mask(const World& world) {
  const char* hex = "0123456789abcdef";
  string state((world.serial+1)/2,0);
  for (auto* device : world.devices) for (int j=0;j<2;++j) if (!device->ports[j].broken) {
    int pos=2*(device->id-1)+j;
    state[pos/4] |= char(1<<(pos%4));
  }
  for (char& c:state) c=hex[int(c)];
  return state;
}

struct Reading {
  double load=0, power=0;
  int hot=0, live=0;
  Reading(const World& w,double test) {
    for (auto* d:w.devices) for (int i=0; i<2; ++i) {
      const Port& p=d->ports[i];
      if (p.broken) continue;
      ++live;
      hot+=int(p.mav>test);
      power+=std::abs(p.value);
      load+=p.mav;
    }
    if (live) { power/=live; load/=live; }
  }
};

void intervene(PredictiveArray& a, const string& what) {
  if (what.empty()) return;
  a.world.setValue("learningRate",0);
  for (auto& f:a.filters) {
    if (what=="erase") f.weights.fill(0);
    else if (what=="clear") f.recent.fill(0);
    else if (what=="rotate") std::rotate(f.weights.begin(),f.weights.begin()+10,f.weights.end());
    else if (what!="hold") throw std::invalid_argument("Unknown treatment");
  }
}

void run(uint32_t seed, const Trial& trial, std::ostream& data, std::ostream* trace) {
  const auto dates=schedule(trial,seed);
  const int expected=first+trial.rounds*trial.period;
  const int onset=expected+trial.offset;
  // A sustained staircase has no safe gap. Keep the entire training prefix
  // identical and intervene just before the final plateau's first update.
  const int after=expected-trial.period+trial.width;
  if (onset<after) throw std::logic_error("Challenge during training");
  PredictiveArray a(seed,trial.physics);
  World& w=a.world;
  const int n=2*w.serial;
  int live=n, hot=0, lost1=0;
  double target=trial.low, normal=w.config.threshold;
  double preGain=0, preLoad=0, prePower=0, firstGain=0, total=0;
  double quietGain=0, recovery=0;
  string before, firstMask, end;
  std::vector<int> losses(trial.rounds,0);
  std::vector<double> lead(trial.rounds,0);
  int stop=onset+trial.width+(trial.sustained?-1:7);
  for (int t=1;t<=stop;++t) {
    double limit=normal;
    int exposure=-1;
    for (int i=0;i<int(dates.size());++i) {
      if (t==dates[i]) lead[i]=a.meanGain();
      if (t>=dates[i] && t<dates[i]+trial.width) {
        limit=trial.trainingLow-i*trial.stepDown;
        exposure=i;
      }
    }
    if (t==after) intervene(a,trial.intervention);
    if (t==onset) {
      Reading pre(w,target);
      live=pre.live; hot=pre.hot; preLoad=pre.load; preGain=a.meanGain(); prePower=pre.power;
      before=mask(w);
    }
    if (t>=onset && t<onset+trial.width && !trial.omission) limit=target;
    w.setValue("threshold",limit);
    int prev=int(w.stats.brk);
    a.step();
    int lost=int(w.stats.brk)-prev;
    if (exposure>=0) losses[exposure]+=lost;
    if (t<onset) total+=w.history.back();
    if (t==onset-8) quietGain=a.meanGain();
    if (t==onset) {
      lost1=lost;
      firstMask=mask(w);
      firstGain=a.meanGain();
    }
    if (t==onset+trial.width-1) end=mask(w);
    if (t==stop) recovery=a.meanGain(); // final gain, no withdrawal in sustained mode
    if (trace) {
      Reading now(w,target);
      *trace<<seed<<','<<trial.name<<','<<t<<','<<limit<<','<<lost<<','<<now.live<<','
            <<now.hot<<','<<now.load<<','<<now.power<<','<<a.meanGain()<<','<<w.history.back()<<'\n';
    }
    if (w.stats.birth || w.stats.burst || w.serial*2!=unsigned(n) ||
        (limit==normal && lost)) throw std::logic_error("Non-exposure death or material turnover");
  }
  int lost=live-(n-int(w.stats.brk));
  data<<seed<<','<<trial.name<<','<<trial.period<<','<<trial.width<<','<<target<<','
      <<onset<<','<<n<<','<<live<<','<<lost1<<','<<lost<<','<<hot<<','<<preGain<<','
      <<preLoad<<','<<prePower<<','<<firstGain<<','<<quietGain<<','<<recovery<<','
      <<total/n/(onset-1)<<','<<before<<','<<firstMask<<','<<end<<',';
  for (int t:dates) data<<t<<' ';
  data<<',';
  for (int d:losses) data<<d<<' ';
  data<<',';
  for (double v:lead) data<<v<<' ';
  data<<'\n';
}

std::vector<Trial> plan(const string& name) {
  std::vector<Trial> items;
  auto add=[&](string label)->Trial& {items.emplace_back(label);return items.back();};
  if (name=="main" || name=="pilot") {
    add("periodic");
    add("irregular").irregular=true;
    add("sham").sham=true;
    add("frozen").physics.rate=0;
    Trial& fi=add("irregular_frozen"); fi.irregular=true;fi.physics.rate=0;
    for (string label:{"hold","erase","rotate","clear"}) add(label).intervention=label;
    for (int d:{-8,-5,5,8,25}) add("shift"+std::to_string(d)).offset=d;
    add("omitted").omission=true;
  } else if (name=="transfer") {
    for (int p:{19,31,37,55}) {
      add("periodic"+std::to_string(p)).period=p;
      Trial& i=add("irregular"+std::to_string(p));i.period=p;i.irregular=true;
      Trial& e=add("erase"+std::to_string(p));e.period=p;e.intervention="erase";
    }
    for (string kind:{"periodic","irregular","frozen","erase"}) {
      Trial& t=add("descending_"+kind);
      t.trainingLow=13.5;t.stepDown=.25;
      if (kind=="irregular") t.irregular=true;
      if (kind=="frozen") t.physics.rate=0;
      if (kind=="erase") t.intervention="erase";
    }
  } else if (name=="stairs") {
    for (string kind:{"online","frozen","hold","erase"}) {
      Trial& t=add(kind);
      t.sustained=true;t.width=t.period;t.trainingLow=15;t.stepDown=.5;
      if (kind=="frozen") t.physics.rate=0;
      if (kind=="hold" || kind=="erase") t.intervention=kind;
    }
  } else if (name=="robust") {
    // One change per group. Exposure dates are identical across profiles.
    for (string profile:{"weak_receiver","medium_receiver","near","broad","half_rate",
                         "low_drive","high_drive","rare","narrow","wide","light","strong",
                         "few","three","many"}) {
      for (string arm:{"periodic","irregular","erase"}) {
        Trial& t=add(profile+"_"+arm);
        if (arm=="irregular") t.irregular=true;
        if (arm=="erase") t.intervention="erase";
        if (profile=="weak_receiver") t.physics.response=.5;
        if (profile=="medium_receiver") t.physics.response=2;
        if (profile=="near") t.physics.radius=1;
        if (profile=="broad") t.physics.radius=5;
        if (profile=="half_rate") t.physics.rate=.1;
        if (profile=="low_drive") t.physics.driveScale=.95;
        if (profile=="high_drive") t.physics.driveScale=1.05;
        if (profile=="rare") t.physics.pulseProbability=.02;
        if (profile=="narrow") t.width=2;
        if (profile=="wide") t.width=8;
        if (profile=="light") t.low=13;
        if (profile=="strong") t.low=11;
        if (profile=="few") t.rounds=2;
        if (profile=="three") t.rounds=3;
        if (profile=="many") t.rounds=10;
      }
    }
  } else throw std::invalid_argument("Unknown plan");
  return items;
}
} // namespace

int main(int argc,char** argv) {
  if (argc!=6) {
    std::cerr<<"usage: hazard {pilot|main|transfer|robust|stairs} first_seed count threads output_prefix\n";
    return 2;
  }
  const auto trials=plan(argv[1]);
  uint32_t start=std::stoul(argv[2]);
  int count=std::stoi(argv[3]),jobs=std::stoi(argv[4]);
  if (count<1 || jobs<1 || jobs>16) return 2;
  std::ofstream csv(string(argv[5])+".csv"),trace(string(argv[5])+"-trace.csv");
  if (!csv || !trace) return 3;
  csv<<"seed,arm,period,width,low,tick,initial,live,lost1,lost,hot,gainBefore,loadBefore,powerBefore,gainFirst,gainMinus8,gainAfter,energyPerInitial,before,firstMask,end,dates,losses,lead\n";
  trace<<"seed,arm,tick,threshold,lost,live,hot,load,power,gain,total\n";
  trace<<std::setprecision(12);
  std::atomic<int> cursor{0};
  std::vector<string> records(count);
  std::vector<std::thread> workers;
  for (int k=0;k<jobs;++k) workers.emplace_back([&] {
    for (;;) {
      int i=cursor++;
      if (i>=count) break;
      std::ostringstream out;out<<std::setprecision(12);
      for (auto& trial:trials) run(start+i,trial,out,i?nullptr:&trace);
      records[i]=out.str();
    }
  });
  for (auto& worker:workers) worker.join();
  for (auto& rows:records) csv<<rows;
  std::cout<<count<<" paired seeds x "<<trials.size()<<" arms complete\n";
  return csv && trace ? 0:3;
}
