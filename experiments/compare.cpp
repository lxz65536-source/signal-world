// Serialize only value fields. Compare with the documented legacy run,
// built with the same compiler and target architecture on this machine.
#include "engine.hpp"
#include <fstream>
#include <iostream>
using namespace sw;
int main(int argc,char**argv) {
  if(argc!=2)return 2;
  std::ofstream out(argv[1],std::ios::binary);
  auto put=[&](auto v){out.write(reinterpret_cast<const char*>(&v),sizeof(v));};
  if(!out)return 3;
  int total=0;
  for(uint32_t seed:{173,176,1018,2177})for(int scenario=0;scenario<2;++scenario){
    Config c;c.seed=seed;c.demo=scenario;
    World w(c,1);PackResult p;
    for(int t=1;t<=180;++t) {
      if(t==60)w.setValue("motion",1.25);
      if(t==120)w.setValue("threshold",12);
      if(t==125)w.setValue("threshold",30);
      w.step();
      put(w.tick);put(w.history.back());put(w.stats.birth);put(w.stats.brk);
      put(w.stats.pulse);put(w.stats.gone);put(w.stats.burst);put(w.stats.shared);
      for(auto mode:{"frequency","wear"}) {
        w.pack(mode,0,p);
        put(p.count);
        out.write(reinterpret_cast<char*>(p.data.data()),p.data.size()*4);
      }
      for(auto d:w.devices) {
        put(d->a);put(d->b);put(d->memory);put(d->limit);
        for(int j=0;j<d->arity;++j) {
          auto& port=d->ports[j];put(port.mav);put(port.value);put(port.broken);
          auto& s=port.spectrum;put(s.mask);
          for(int k=0;k<s.size;++k){int f=s.order[k];put(f);put(s.amp[f]);put(s.phase[f]);}
        }
      }
      total++;
    }
  }
  std::cout<<total<<" frames\n";
  return out?0:3;
}
