#include "predictive.hpp"
#include <algorithm>
#include <stdexcept>

namespace sw {
namespace {
Config arrayConfig(uint32_t seed, const ArrayParams& p) {
  if (p.side < 2 || p.side > 256 || p.radius < 1 || p.radius >= p.side ||
      !(p.pulseProbability >= 0 && p.pulseProbability <= 1) ||
      !(p.rate >= 0 && p.rate <= 1) || !(p.response > 0) ||
      !(p.driveScale > 0) || !(p.slope >= 0))
    throw std::invalid_argument("Invalid array parameters");
  Config c;
  c.count = 0;
  c.seed = seed;
  c.learningRate = p.rate;
  c.mavRetention = p.retention;
  // Fixed material and no lifetime transfers. No hidden replacement pool.
  c.interval = c.burstSeconds = c.motion = c.attraction = c.jitterPercent = 0;
  return c;
}
constexpr double carrier = 120.0; // 120/30/(1-.5) = 8 MAV at steady state
} // namespace

void LocalFilter::observe(double signal, double rate) {
  if (!primed) { reference = signal; primed = true; }
  // AC-coupled input. The 1% floor prevents division by a vanishing field.
  double x = (signal-reference) / std::max(.01,reference);
  reference += .30 * (signal-reference);
  std::move_backward(recent.begin(), recent.end()-1, recent.end());
  recent[0] = x;
  if (rate == 0) return;

  // Normalized LMS on past field samples only. The oldest training feature
  // is at lag delay+taps-1. No load, phase clock or failure flag is read.
  double fit = 0, norm = .004;
  for (int i=0; i<taps; ++i) {
    const double v = recent[i+delay];
    fit += weights[i]*v;
    norm += v*v;
  }
  const double delta = rate*(x-fit)/norm;
  for (int i=0; i<taps; ++i) weights[i] += delta*recent[i+delay];
}

void LocalFilter::apply(double slope) {
  prediction = 0;
  for (int i=0; i<taps; ++i) prediction += weights[i]*recent[i];
  // Symmetric finite gain around the unconditioned drive. Even the minimum
  // gain still delivers 75% of the input.
  gain = 1.0 + .25*std::tanh(4*slope*prediction);
}

PredictiveArray::PredictiveArray(uint32_t seed, ArrayParams settings)
    : world(arrayConfig(seed,settings),1), params(settings),
      filters(params.side*params.side), drive_(seed ^ 0x478dd2afu),
      flux_(filters.size()), neighbors_(filters.size()) {
  int n=params.side, r=params.radius;
  world.initial.count=world.base.count=world.raw.count=world.config.count=n*n;
  for (int y=0; y<n; ++y) for (int x=0; x<n; ++x) {
    auto* d=world.make(KIND_LINEAR, world.width/2+(x-n/2+.5)*STEP,
                                   world.height/2+(y-n/2+.5)*STEP);
    d->pinned = true;
    auto& list = neighbors_[d->id-1];
    for (int j=std::max(0,y-r); j<=std::min(n-1,y+r); ++j)
      for (int i=std::max(0,x-r); i<=std::min(n-1,x+r); ++i)
        if (i!=x || j!=y) list.push_back(j*n+i);
  }
}

void PredictiveArray::step(const std::vector<int8_t>& phases) {
  if (!phases.empty() && phases.size()!=filters.size())
    throw std::invalid_argument("Expected one polarity per site");
  // Always draw two numbers per original port, including lost ports. Matched
  // runs therefore receive the same drive at the same (id,port,tick).
  size_t live=0;
  for (size_t i=0; i<filters.size(); ++i) {
    Device* d=live<world.devices.size() && world.devices[live]->id==i+1 ?
              world.devices[live++] : nullptr;
    auto& f=filters[i];
    if (d) f.apply(params.slope);
    for (int j=0; j<2; ++j) {
      double u=drive_.next(), v=drive_.next();
      if (!d || d->ports[j].broken) continue;
      double drive=carrier * params.driveScale * (u<params.pulseProbability ? 2+.5*v : 1);
      Port& port=d->ports[j];
      port.proposal.clear();
      port.proposal.put(0,drive*f.gain,0);
      // Optional coherent tone shares the physical port and is sampled in
      // the same MAV integral as the DC drive, before the terminal can fail.
      if (!phases.empty() && phases[i])
        port.proposal.put(13,.25*carrier*f.gain,phases[i]>0?0:PI);
      port.predicted=f.prediction;
    }
  }
  world.step(FieldInput::Supplied);
  // Read *emitted* signals after ordinary load integration and destruction.
  // Saturation is per receiver channel. An empty cell emits zero.
  std::fill(flux_.begin(),flux_.end(),0.0);
  const double scale = params.response/carrier;
  for (Device* d:world.devices)
    flux_[d->id-1] = .5*(std::tanh(scale*d->ports[0].value)+std::tanh(scale*d->ports[1].value));
  for (Device* d:world.devices) {
    const auto& list=neighbors_[d->id-1];
    double sum=0;
    for (int j:list) sum+=flux_[j];
    filters[d->id-1].observe(sum/list.size(),world.config.learningRate);
  }
}

std::vector<int8_t> PredictiveArray::readPhases() const {
  std::vector<int8_t> signal(filters.size());
  for (auto* d:world.devices) for (int j=0;j<2;++j) {
    const auto& s=d->ports[j].spectrum;
    if (s.has(13) && s.amp[13]>=ACTIVITY_FLOOR) {
      signal[d->id-1]=s.phase[13]==0?1:-1;
      break;
    }
  }
  return signal;
}

void PredictiveArray::propagate(const PhaseRule& rule) {
  const auto last=readPhases();
  std::vector<int8_t> field(filters.size());
  const int n=params.side;
  auto v=[&](int x,int y) { return x<0||x>=n||y<0||y>=n?0:int(last[y*n+x]); };
  for (int y=0;y<n;++y) for (int x=0;x<n;++x) {
    int axial=v(x-1,y)+v(x+1,y)+v(x,y-1)+v(x,y+1);
    int corners=v(x-1,y-1)+v(x-1,y+1)+v(x+1,y-1)+v(x+1,y+1);
    field[y*n+x]=rule.response(v(x,y),axial,corners);
  }
  step(field);
}

double PredictiveArray::meanGain() const {
  double total=0;
  int n=0;
  for (auto* d:world.devices) for (int j=0;j<2;++j) if (!d->ports[j].broken) {
    total+=filters[d->id-1].gain;
    ++n;
  }
  return n ? total/n : 0.0;
}
} // namespace sw
