// Text protocol for independent replay/perturbation checks. The observer has
// no access to the update while a tick is being computed.
#include "phase.hpp"
#include <iostream>
#include <stdexcept>
using namespace sw;

int main(int argc,char** argv) {
  if (argc!=6) {
    std::cerr<<"usage: phase_run diagonal self low high hysteresis < jobs\n";
    return 2;
  }
  std::ios::sync_with_stdio(false);
  std::cin.tie(nullptr);
  PhaseRule rule{std::stoi(argv[1]),std::stoi(argv[2]),std::stoi(argv[3]),
                 std::stoi(argv[4]),std::stoi(argv[5])};
  uint32_t seed;
  int steps,count,when,n;
  // One job: seed, steps, number of custom starting triples (negative for
  // scatter), intervention tick, number of edits, triples, then edits.
  while (std::cin>>seed>>steps>>count>>when>>n) {
    if (steps<0 || n<0 || count>1000000) return 2;
    std::vector<PhaseCell> init;
    if (count<0) init=PhaseSheet::scatter(seed);
    else for (int i=0;i<count;++i) {
      PhaseCell c;
      if (!(std::cin>>c.x>>c.y>>c.sign)) return 3;
      init.push_back(c);
    }
    std::vector<PhaseCell> edits(n);
    for (auto& e:edits) if (!(std::cin>>e.x>>e.y>>e.sign)) return 3;
    PhaseSheet sheet(rule,init,seed);
    for (int t=0;t<=steps;++t) {
      if (t) sheet.step();
      if (t==when) for (auto e:edits) {
        if (!e.sign) sheet.remove(e.x,e.y);
        else sheet.invert(e.x,e.y);
      }
      auto& w=sheet.state();
      auto size=w.devices.size();
      if (size!=init.size()+w.stats.birth-w.stats.gone || w.tick!=t) return 4;
      int links=0;
      for (auto* d:w.devices) {
        if (!d->pinned || d->kind!=KIND_LATCH || d->heading || d->level==0 ||
            d->frequency!=13 || d->memory!=d->level || w.grid.atCell(d->col,d->row)!=d) return 5;
        for (auto& p:d->ports) {
          auto* other=w.grid.neighbor(d,int(p.nx),int(p.ny));
          if (p.peer!=(other?&other->ports[p.index^2]:nullptr) ||
              p.spectrum.axis!=d->level || !p.spectrum.has(13) ||
              p.spectrum.amp[13]!=1 || p.spectrum.phase[13]!=(d->level==1?0:PI)) return 6;
          if (p.peer && p.index<2) ++links;
        }
      }
      std::cout<<t<<' '<<w.stats.birth<<' '<<w.stats.gone<<' '<<links<<' '<<size;
      for (auto* d:w.devices) {
        std::cout<<' '<<d->col-GRID_SIDE/2<<' '<<d->row-GRID_SIDE/2<<' '<<int(d->level)
                 <<' '<<d->id<<' '<<d->born;
      }
      std::cout<<'\n';
    }
  }
  return std::cin.eof()?0:1;
}
