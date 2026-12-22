#pragma once
#include "engine.hpp"

namespace sw {

// A signed, single-carrier limit of the four-port field. Coefficients are
// in half-units, so the axial contribution is 2. No global pattern state.
struct PhaseRule {
  int diagonal = -1;
  int self = 0;
  int low = 3;
  int high = 3;
  int hysteresis = 1;
  int8_t response(int here,int axial,int corners) const {
    const int q=self*here+2*axial+diagonal*corners;
    const int floor=here?low-hysteresis:low;
    if (!q || std::abs(q)<floor || std::abs(q)>high) return 0;
    return q>0 ? 1 : -1;
  }
};

struct PhaseCell { int x, y, sign; };

class PhaseSheet {
public:
  PhaseSheet(PhaseRule rule, const std::vector<PhaseCell>& initial, uint32_t seed=0);
  static std::vector<PhaseCell> scatter(uint32_t seed);
  void step();
  void remove(int x,int y);
  void invert(int x,int y);
  const World& state() const { return world_; }
  const PhaseRule& rule() const { return rule_; }
private:
  PhaseRule rule_;
  World world_;
  Device* add(const PhaseCell& p);
  void attach();
  void commitRemoval(const std::vector<Device*>& out);
};
} // namespace sw
