#include "phase.hpp"
#include <algorithm>
#include <stdexcept>

namespace sw {
namespace {
constexpr int center = int(GRID_SIDE/2);
constexpr int dx[] = {1,0,-1,0};
constexpr int dy[] = {0,1,0,-1};
constexpr int tone = 13; // project latch carrier
Config emptySheet(uint32_t seed) {
  Config c;
  c.seed=seed;
  c.count = 0;
  c.interval = c.burstSeconds = c.motion = c.attraction = c.learningRate = 0;
  c.jitterPercent = c.noise = 0;
  return c;
}
void radiate(Device* d, int sign) {
  d->phase = sign>0 ? 0 : PI;
  d->memory = d->level = d->readLevel = int8_t(sign);
  for (auto& p:d->ports) {
    p.awake = true;
    p.spectrum.clear();
    p.spectrum.put(tone,1,d->phase);
    p.spectrum.axis = int8_t(sign);
    p.value = sign; // signed envelope, not an instantaneous AC sample
  }
}
} // namespace

std::vector<PhaseCell> PhaseSheet::scatter(uint32_t seed) {
  Mulberry32 rng(seed);
  std::vector<PhaseCell> initial;
  int side = 3+int(4*rng.next());
  double density = .2+.6*rng.next();
  for (int y=0;y<side;++y) for (int x=0;x<side;++x) {
    if (rng.next()<density) initial.push_back({x,y,rng.next()<.5?1:-1});
  }
  return initial;
}

PhaseSheet::PhaseSheet(PhaseRule rule, const std::vector<PhaseCell>& initial, uint32_t seed)
    : rule_(rule), world_(emptySheet(seed),1) {
  if (rule.low<1 || rule.high<rule.low || rule.hysteresis<0)
    throw std::invalid_argument("Invalid response band");
  for (auto p:initial) add(p);
  world_.initial.count=world_.base.count=world_.raw.count=world_.config.count=int(initial.size());
  attach();
}

Device* PhaseSheet::add(const PhaseCell& p) {
  if (p.sign!=1 && p.sign!=-1) throw std::invalid_argument("Expected nonzero polarity");
  Device* d = world_.make(KIND_LATCH,(center+.5+p.x)*STEP,(center+.5+p.y)*STEP,
                          true,p.sign>0?0:PI,false,0);
  d->frequency=tone;
  d->a=d->b=0;
  d->pinned=true;
  radiate(d,p.sign);
  return d;
}

void PhaseSheet::attach() {
  for (auto* d:world_.devices) for (int k=0;k<2;++k) {
    if (d->ports[k].peer) continue;
    Device* neighbor=world_.grid.neighbor(d,dx[k],dy[k]);
    if (neighbor) world_.connect(&d->ports[k],&neighbor->ports[k+2]);
  }
}

void PhaseSheet::commitRemoval(const std::vector<Device*>& out) {
  if (out.empty()) return;
  for (Device* d:out) {
    for (auto& p:d->ports) if (p.peer) {
      p.peer->peer=nullptr;
      p.peer=nullptr;
      ++world_.topologyVersion;
    }
    world_.grid.remove(d);
    world_.emit("gone",&d->ports[0]);
    world_.destroyDevice(d);
  }
  auto& items=world_.devices;
  items.erase(std::remove_if(items.begin(),items.end(),
                             [](Device* d){return !d->page;}),items.end());
}

void PhaseSheet::remove(int x,int y) {
  auto* d=world_.grid.atCell(center+x,center+y);
  if (!d) throw std::invalid_argument("No device to remove");
  commitRemoval({d});
}

void PhaseSheet::invert(int x,int y) {
  auto* d=world_.grid.atCell(center+x,center+y);
  if (!d) throw std::invalid_argument("No device to invert");
  radiate(d,-d->level);
}

void PhaseSheet::step() {
  // Read the old contacts and the diagonal field before changing any
  // material. Outside the one-cell halo the field is identically zero.
  ++world_.tick;
  std::vector<int64_t> sites;
  sites.reserve(9*world_.devices.size());
  for (auto* d:world_.devices) for (int j=-1;j<=1;++j) for (int i=-1;i<=1;++i) {
    int64_t x=d->col+i,y=d->row+j;
    if (x<0 || y<0 || x>=GRID_SIDE || y>=GRID_SIDE) continue;
    sites.push_back(y*GRID_SIDE+x);
  }
  std::sort(sites.begin(),sites.end());
  sites.erase(std::unique(sites.begin(),sites.end()),sites.end());
  std::vector<Device*> out;
  std::vector<PhaseCell> in;
  std::vector<std::pair<Device*,int>> changes;
  for (int64_t key:sites) {
    int x=int(key%GRID_SIDE),y=int(key/GRID_SIDE);
    auto* d=world_.grid.atCell(x,y);
    int axial=0, corners=0;
    for (int k=0;k<4;++k) {
      // A contact carries the axial signal. At an empty site sample the
      // facing emitter directly. The diagonal lobe travels through space.
      if (d) {
        if (auto* peer=d->ports[k].peer) axial+=peer->spectrum.axis;
      } else if (auto* src=world_.grid.atCell(x+dx[k],y+dy[k])) {
        axial+=src->ports[k^2].spectrum.axis;
      }
      if (auto* src=world_.grid.atCell(x+dx[k]+dy[k],y+dy[k]-dx[k]))
        corners+=src->level;
    }
    const int sign=rule_.response(d?d->level:0,axial,corners);
    if (sign) {
      if (!d) in.push_back({x-center,y-center,sign});
      else if (sign!=d->level) changes.emplace_back(d,sign);
    } else if (d) out.push_back(d);
  }
  commitRemoval(out);
  for (auto& change:changes) radiate(change.first,change.second);
  for (auto cell:in) {
    Device* d=add(cell);
    Event e;
    e.child=d->id; e.kind=d->kind; e.frequency=tone; e.x=d->x; e.y=d->y;
    // Superposition has no single source. Do not label a newborn as its own parent.
    world_.emit("birth",nullptr,&e);
  }
  attach();
  world_.finishStep(double(world_.devices.size())*4);
}
} // namespace sw
