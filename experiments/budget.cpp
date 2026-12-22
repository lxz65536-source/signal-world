// Matched total signal, different timing. A post hoc counterfactual replay.
// No fitting uses outcomes of the seventh shock.
#include "predictive.hpp"
#include <algorithm>
#include <array>
#include <iomanip>
#include <iostream>
#include <stdexcept>

using namespace sw;
namespace {
constexpr int duration=25;
struct DeviceRecord {
  double source[duration][2]{}, output[duration][2]{};
  double numerator=0,denominator=0;
  double flat() const {return numerator/denominator;}
};
struct Loss {
  int first=0,all=0;
  double preGain=0;
};

void require(bool ok) {
  if (!ok) throw std::runtime_error("Signal-matching invariant failed");
}

void train(PredictiveArray& a) {
  for (int t=1;t<=210;++t) {
    bool shock=t>=81 && (t-81)%25<5;
    a.world.setValue("threshold",shock?12:30);
    a.step();
  }
  a.world.setValue("threshold",30);
}

void compare(uint32_t seed) {
  PredictiveArray free(seed), replay(seed), flat(seed), feedback(seed);
  for (auto* a:{&free,&replay,&flat,&feedback}) train(*a);
  const int gone=int(free.world.stats.brk);
  const int live=2*int(free.world.serial)-gone;
  const auto& baseline=free.world.devices;
  for (auto* a:{&replay,&flat,&feedback}) {
    require(baseline.size()==a->world.devices.size());
    for (size_t i=0;i<baseline.size();++i) {
      auto d=baseline[i], f=a->world.devices[i];
      require(d->id==f->id);
      for (int j=0;j<2;++j)
        require(d->ports[j].broken==f->ports[j].broken && d->ports[j].mav==f->ports[j].mav);
    }
  }
  std::vector<DeviceRecord> devices(free.world.serial);
  for (int k=0;k<duration;++k) {
    free.step();
    require(free.world.stats.brk==gone);
    for (auto* d:baseline) {
      auto& r=devices[d->id-1];
      double gain=free.filters[d->id-1].gain;
      for (int j=0;j<2;++j) if (!d->ports[j].broken) {
        r.output[k][j]=d->ports[j].value;
        r.source[k][j]=r.output[k][j]/gain;
        r.numerator+=r.output[k][j];
        r.denominator+=r.source[k][j];
      }
    }
  }
  double maxError=0;
  for (auto* d:baseline) {
    auto& r=devices[d->id-1];
    double sum=0;
    for (auto& pair:r.source) for (double v:pair) sum+=v*r.flat();
    maxError=std::max(maxError,std::abs(sum/r.numerator-1));
  }
  require(maxError<1e-12);
  auto challenge=[&](PredictiveArray& a,int arm) {
    auto& w=a.world;
    Loss loss;
    for (int k=0;k<duration;++k) {
      if (k==20) {
        require(w.stats.brk==gone);
        w.setValue("threshold",12);
      }
      if (arm==2) {
        a.step();
        if (k==19) loss.preGain=a.meanGain();
      } else {
        for (auto* d:w.devices) {
          auto& r=devices[d->id-1];
          for (int j=0;j<2;++j) if (!d->ports[j].broken) {
            double drive=arm?r.source[k][j]*r.flat():r.output[k][j];
            auto& ps=d->ports[j].proposal;
            ps.clear();ps.put(0,drive,0);
            if (k==19) loss.preGain+=drive/r.source[k][j]/live;
          }
        }
        w.step(FieldInput::Supplied);
      }
      if (k==20) loss.first=int(w.stats.brk)-gone;
    }
    loss.all=int(w.stats.brk)-gone;
    return loss;
  };
  auto s=challenge(replay,0), f=challenge(flat,1), c=challenge(feedback,2);
  require(s.first==c.first && std::abs(s.preGain-c.preGain)<1e-12);
  std::cout<<seed<<','<<live<<','<<maxError;
  for (auto a:{s,f,c}) std::cout<<','<<a.first<<','<<a.all<<','<<a.preGain;
  std::cout<<'\n';
}
} // namespace

int main() {
  std::cout<<"seed,live,max_relative_error,timed_first,timed_loss,timed_gain,flat_first,flat_loss,flat_gain,feedback_first,feedback_loss,feedback_gain\n"<<std::setprecision(15);
  for (uint32_t seed=17000001;seed<=17000256;seed++) compare(seed);
}
