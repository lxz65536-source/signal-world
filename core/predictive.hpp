#pragma once
#include "engine.hpp"
#include "phase.hpp"
#include <array>

namespace sw {

// Fixed array of two-port linear devices. The load is dissipative, but a
// broken port stays broken. Only the experiment harness knows the schedule.
struct ArrayParams {
  int side = 14;
  int radius = 3;
  double rate = .20;
  double response = 3.0;
  double slope = 4.0;
  double pulseProbability = .04;
  double driveScale = 1.0;
  double retention = .5;
};

struct LocalFilter {
  // 40 taps span ~1.33 s at 30 Hz. No tap is singled out or pre-trained.
  // With samples through t-1, output at t estimates the signal at t+2.
  static constexpr int taps = 40, delay = 3;
  std::array<double, taps> weights{};
  std::array<double, taps + delay> recent{};
  double reference = 0;
  bool primed = false;
  double prediction = 0;
  double gain = 1;
  void observe(double signal, double rate);
  void apply(double slope);
};

class PredictiveArray {
public:
  PredictiveArray(uint32_t seed, ArrayParams settings = {});
  void step(const std::vector<int8_t>& phases = {});
  std::vector<int8_t> readPhases() const;
  void propagate(const PhaseRule& rule);
  World world;
  ArrayParams params;
  std::vector<LocalFilter> filters;
  double meanGain() const;
private:
  Mulberry32 drive_;
  std::vector<double> flux_;
  std::vector<std::vector<int>> neighbors_;
};
} // namespace sw
