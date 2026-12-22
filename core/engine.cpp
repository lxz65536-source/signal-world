#include "engine.hpp"
#include <algorithm>
#include <cstring>
#include <limits>
#include <stdexcept>

namespace sw {

namespace {

constexpr double SINE_PI = 1.2246467991473532e-16; // std::sin(PI) in IEEE 754
constexpr double EPS16 = 16.0 * 2.220446049250313e-16;
constexpr double MAG_CUTOFF = 9.313225746154785e-10; // 2^-30

const int AXIS_X[4] = {1, 0, -1, 0};
const int AXIS_Y[4] = {0, 1, 0, -1};

struct PortGeom {
  double nx[4][4][4]; // [arity][heading][index]
  double ny[4][4][4];
  double cosTab[SIGNAL_HZ][45];
  PortGeom() {
    std::memset(nx, 0, sizeof(nx));
    std::memset(ny, 0, sizeof(ny));
    int arities[3] = {2, 3, 4};
    for (int ar : arities) {
      int slot = ar - 2; // 0, 1, 2
      for (int h = 0; h < 4; h++) {
        for (int i = 0; i < ar; i++) {
          double a = h * TURN_UNIT + i * TAU / ar;
          double cx = std::cos(a), sy = std::sin(a);
          nx[slot][h][i] = std::abs(cx) < 1e-14 ? 0.0 : cx;
          ny[slot][h][i] = std::abs(sy) < 1e-14 ? 0.0 : sy;
        }
      }
    }
    for (int tick = 0; tick < SIGNAL_HZ; tick++) {
      double t = tick * TAU / SIGNAL_HZ;
      for (int i = 0; i < 45; i++) {
        double off = i < 15 ? 0.0 : (i < 30 ? PI : -PI);
        cosTab[tick][i] = std::cos((i % 15) * t + off);
      }
    }
  }
};
const PortGeom GEOM;

inline double cosine(double t) {
  if (t == 0.0) return 1.0;
  if (t == PI || t == -PI) return -1.0;
  return std::cos(t);
}
inline double sine(double t) {
  if (t == 0.0) return t;
  if (t == PI) return SINE_PI;
  if (t == -PI) return -SINE_PI;
  return std::sin(t);
}
inline double magnitude(double x, double y) {
  double ax = std::abs(x);
  if (std::abs(y) <= ax * MAG_CUTOFF) return ax;
  return x == 0.0 ? std::abs(y) : std::hypot(x, y);
}

inline void positionPorts(Device* d) {
  if (d->neighbors) d->neighbors->angle = -1e9;
  int slot = d->arity - 2;
  int h = d->heading & 3;
  for (int i = 0; i < d->arity; i++) {
    Port& p = d->ports[i];
    p.nx = GEOM.nx[slot][h][i];
    p.ny = GEOM.ny[slot][h][i];
    p.x = d->x + d->r * p.nx;
    p.y = d->y + d->r * p.ny;
  }
}

inline int toward(const Device* a, const Device* b) {
  int64_t x = b->col - a->col, y = b->row - a->row;
  return std::abs(x) >= std::abs(y) ? (x > 0 ? 0 : 2) : (y > 0 ? 1 : 3);
}

inline void recoil(Device* d, int dir, double kick) {
  if (d->pinned || kick <= 0.0) return;
  d->kickCredit += kick;
  if (d->kickCredit >= 140.0) {
    d->kickCredit -= 140.0;
    d->kickDir = static_cast<int8_t>(dir);
  }
}

inline double sampleSpectrum(const Spectrum& s, double time, const double* cosNow) {
  double val = 0.0;
  for (int i = 0; i < s.size; i++) {
    int f = s.order[i];
    double t = s.phase[f];
    double c = (t == 0.0) ? cosNow[f]
             : (t == PI)  ? cosNow[15 + f]
             : (t == -PI) ? cosNow[30 + f]
                          : std::cos(f * time + t);
    val += s.amp[f] * c;
  }
  return val;
}

inline void sigAdd(Spectrum& map, int f, double amplitude, double phase) {
  if (std::abs(f) >= SIGNAL_HZ / 2 || amplitude == 0.0) return;
  if (f < 0) { f = -f; phase = -phase; }
  if (f == 0) {
    amplitude *= cosine(phase);
    phase = 0.0;
  }
  if (amplitude < 0.0) { amplitude = -amplitude; phase += PI; }
  if (map.mask & (1u << f)) {
    double old = map.amp[f], prior = map.phase[f];
    double re = old * cosine(prior) + amplitude * cosine(phase);
    double im = old * sine(prior) + amplitude * sine(phase);
    double sum = magnitude(re, im);
    if (sum <= EPS16 * (old + amplitude)) {
      map.del(f);
      return;
    }
    amplitude = sum;
    phase = std::atan2(im, re);
  }
  if (amplitude > 0.0) {
    phase = std::atan2(sine(phase), cosine(phase));
    map.put(f, amplitude, phase);
  }
}

inline void calculate(Kind kind, double da, double db, const Spectrum& a, const Spectrum& b, Spectrum& out) {
  out.clear();
  if (kind == KIND_MIX && (!a.size || !b.size)) return;
  if (!a.size && !b.size) return;
  if (kind == KIND_MIX) {
    for (int i = 0; i < a.size; i++) {
      int f = a.order[i];
      double v = 0.5 * da * a.amp[f];
      double ph = a.phase[f];
      for (int j = 0; j < b.size; j++) {
        int g = b.order[j];
        double m = v * b.amp[g];
        double oth = b.phase[g];
        if (f + g < 15) sigAdd(out, f + g, m, ph + oth);
        sigAdd(out, f - g, m, ph - oth);
      }
    }
  } else if (kind == KIND_LINEAR) {
    double absA = std::abs(da);
    bool neg = da < 0.0;
    uint8_t sz = 0;
    uint16_t mask = 0;
    for (int i = 0; i < a.size; i++) {
      int f = a.order[i];
      double amp = a.amp[f] * absA;
      if (amp > 0.0) {
        double p = a.phase[f];
        out.order[sz++] = static_cast<uint8_t>(f);
        mask |= static_cast<uint16_t>(1u << f);
        out.amp[f] = amp > 1e6 ? 1e6 : amp;
        out.phase[f] = neg ? p + (p > 0.0 ? -PI : PI) : p;
      }
    }
    out.size = sz;
    out.mask = mask;
    if (a.axis) out.axis = neg ? -a.axis : a.axis;
    return;
  } else { // KIND_SUM
    double absA = std::abs(da);
    bool neg = da < 0.0;
    uint8_t sz = 0;
    uint16_t mask = 0;
    for (int i = 0; i < a.size; i++) {
      int f = a.order[i];
      double amp = a.amp[f] * absA;
      if (amp > 0.0) {
        double p = a.phase[f];
        out.order[sz++] = static_cast<uint8_t>(f);
        mask |= static_cast<uint16_t>(1u << f);
        out.amp[f] = amp;
        out.phase[f] = neg ? p + (p > 0.0 ? -PI : PI) : p;
      }
    }
    out.size = sz;
    out.mask = mask;
    out.axis = 0;
    for (int i = 0; i < b.size; i++) {
      int f = b.order[i];
      sigAdd(out, f, b.amp[f] * db, b.phase[f]);
    }
  }
  for (int i = 0; i < out.size; i++) {
    int f = out.order[i];
    if (out.amp[f] > 1e6) out.amp[f] = 1e6;
  }
}

inline double combineJoin(const Spectrum& x, const Spectrum& y, Spectrum& a, Spectrum& b,
                          const double* cosNow, double time) {
  int n = x.size, m = y.size;
  if (!(n || m)) {
    if (a.size) a.clear();
    if (b.size) b.clear();
    return 0.0;
  }
  int8_t ax = x.axis;
  if (ax && ax == y.axis && x.mask == y.mask) {
    double val = 0.0;
    bool ok = true;
    if (ax > 0) {
      for (int j = 0; j < n; j++) {
        int f = x.order[j];
        double l = x.amp[f] * 0.5, h = y.amp[f] * 0.5;
        if (!(l > 0.0 && h > 0.0)) { ok = false; break; }
        double sum = l + h;
        double imag = l * x.phase[f] + h * y.phase[f];
        a.order[j] = b.order[j] = static_cast<uint8_t>(f);
        a.amp[f] = b.amp[f] = sum;
        a.phase[f] = b.phase[f] = imag;
        val += sum * cosNow[f];
      }
    } else {
      for (int j = 0; j < n; j++) {
        int f = x.order[j];
        double l = x.amp[f] * 0.5, h = y.amp[f] * 0.5;
        if (!(l > 0.0 && h > 0.0)) { ok = false; break; }
        double sum = l + h;
        double imag = l * (x.phase[f] == PI ? SINE_PI : -SINE_PI)
                    + h * (y.phase[f] == PI ? SINE_PI : -SINE_PI);
        double ph = std::signbit(imag) ? -PI : PI;
        a.order[j] = b.order[j] = static_cast<uint8_t>(f);
        a.amp[f] = b.amp[f] = sum;
        a.phase[f] = b.phase[f] = ph;
        val += sum * (ph == PI ? cosNow[15 + f] : cosNow[30 + f]);
      }
    }
    if (ok) {
      a.mask = b.mask = x.mask;
      a.size = b.size = static_cast<uint8_t>(n);
      a.axis = b.axis = ax;
      a.nonpositive = b.nonpositive = false;
      return val;
    }
  }
  a.clear();
  uint16_t remaining = y.mask;
  for (int i = 0; i < n; i++) {
    int f = x.order[i];
    double amp = x.amp[f] * 0.5, ph = x.phase[f];
    if (!(amp > 0.0)) continue;
    if (remaining & (1u << f)) {
      remaining ^= static_cast<uint16_t>(1u << f);
      double mv = y.amp[f] * 0.5, t = y.phase[f];
      if (mv > 0.0) {
        double re = amp * cosine(ph) + mv * cosine(t);
        double im = amp * sine(ph) + mv * sine(t);
        double sum = magnitude(re, im);
        if (sum <= EPS16 * (amp + mv)) continue;
        amp = sum;
        ph = std::atan2(im, re);
      }
    }
    a.put(f, amp, ph);
  }
  if (remaining) {
    for (int i = 0; i < m; i++) {
      int f = y.order[i];
      if (!(remaining & (1u << f))) continue;
      double amp = y.amp[f] * 0.5;
      if (amp > 0.0) a.put(f, amp, y.phase[f]);
    }
  }
  b.copyFrom(a);
  return sampleSpectrum(a, time, cosNow);
}

inline void writeMemory(Device* d, int tick) {
  d->readLevel = d->held >= LATCH_HOLD ? d->level : 0;
  double primary = 0.0, total = 0.0;
  for (int k = 0; k < 4; k++) {
    const Port& p = d->ports[k];
    if (p.broken) continue;
    const Spectrum& s = p.spectrum;
    if (!s.size) continue;
    if (s.axis) {
      double ax = static_cast<double>(s.axis);
      for (int i = 0; i < s.size; i++) {
        double a = s.amp[s.order[i]];
        primary += a * ax;
        total += a;
      }
    } else {
      for (int i = 0; i < s.size; i++) {
        int f = s.order[i];
        double a = s.amp[f];
        primary += a * cosine(s.phase[f]);
        total += a;
      }
    }
  }
  d->excitation = primary / (1.0 + total);
  double x = d->memory;
  double restoring = x * (x * x - LATCH_BARRIER * LATCH_BARRIER) * (1.0 - x * x);
  x = std::min(1.0, std::max(-1.0, x + 0.5 * (restoring + LATCH_STRENGTH * d->excitation)));
  int8_t level = x >= LATCH_MATURE ? 1 : (x <= -LATCH_MATURE ? -1 : 0);
  d->held = level ? ((level == d->level ? d->held : 0) + 1) : 0;
  d->level = level;
  d->memory = x;
  if (d->held == LATCH_HOLD && !d->firstSign) {
    d->firstSign = level;
    d->firstAt = tick;
  }
}

inline void latchProposals(Device* d, double time, const double* cosNow) {
  static const Spectrum emptySpec{};
  int wired = 0;
  const Spectrum* src[4];
  for (int i = 0; i < 4; i++) {
    Port& p = d->ports[i];
    p.error = p.da = p.db = p.predicted = p.target = 0.0;
    if (!p.broken && p.peer) wired |= (1 << i);
    src[i] = p.broken ? &emptySpec : &p.spectrum;
  }
  if (!wired) return;

  double m = d->memory;
  if (m == 1.0 || m == -1.0) {
    int8_t commonAx = 0;
    uint16_t commonMask = 0;
    bool coherent = true;
    for (int i = 0; i < 4; i++) {
      if (!src[i]->size) continue;
      if (!src[i]->axis) { coherent = false; break; }
      if (!commonAx) { commonAx = src[i]->axis; commonMask = src[i]->mask; }
      else if (src[i]->axis != commonAx || src[i]->mask != commonMask) { coherent = false; break; }
    }
    if (coherent && commonAx) {
      double imBuf[4][15];
      if (commonAx < 0) {
        for (int i = 0; i < 4; i++) {
          if (!src[i]->size) continue;
          for (int j = 0; j < src[i]->size; j++) {
            int f = src[i]->order[j];
            imBuf[i][f] = f ? src[i]->amp[f] * (src[i]->phase[f] == PI ? SINE_PI : -SINE_PI) : 0.0;
          }
        }
      }
      double phasePos = m == 1.0 ? 0.0 : PI;
      int cosOff = m == 1.0 ? 0 : 15;
      for (int i = 0; i < 4; i++) {
        if (!(wired & (1 << i))) continue;
        Port& p = d->ports[i];
        Spectrum& out = p.proposal;
        out.clear();
        int l = (i + 3) & 3, r = (i + 1) & 3, o = (i + 2) & 3;
        const Spectrum* x = src[l];
        const Spectrum* y = src[r];
        const Spectrum* z = src[o];
        const Spectrum* first = x->size ? x : (y->size ? y : z);
        if (!first->size) continue;
        double pred = 0.0;
        uint8_t outSz = 0;
        uint16_t outMask = 0;
        if (commonAx > 0) {
          for (int h = 0; h < first->size; h++) {
            int f = first->order[h];
            double v = (x->size ? x->amp[f] : 0.0) + (y->size ? y->amp[f] : 0.0) + (z->size ? z->amp[f] : 0.0);
            double amp = v / 3.0;
            if (!(amp > 0.0)) continue;
            double capped = amp > 1e6 ? 1e6 : amp;
            out.order[outSz++] = static_cast<uint8_t>(f);
            outMask |= static_cast<uint16_t>(1u << f);
            out.amp[f] = capped;
            out.phase[f] = phasePos;
            pred += capped * cosNow[cosOff + f];
          }
        } else {
          for (int h = 0; h < first->size; h++) {
            int f = first->order[h];
            double v = (x->size ? x->amp[f] : 0.0) + (y->size ? y->amp[f] : 0.0) + (z->size ? z->amp[f] : 0.0);
            double imag = 0.0 + (x->size ? imBuf[l][f] : 0.0) + (y->size ? imBuf[r][f] : 0.0) + (z->size ? imBuf[o][f] : 0.0);
            double amp = v / 3.0;
            if (!(amp > 0.0)) continue;
            double capped = amp > 1e6 ? 1e6 : amp;
            double ph = (m == 1.0) ? (0.0 * imag) : (imag < 0.0 ? -PI : PI);
            out.order[outSz++] = static_cast<uint8_t>(f);
            outMask |= static_cast<uint16_t>(1u << f);
            out.amp[f] = capped;
            out.phase[f] = ph;
            pred += capped * (ph == 0.0 ? cosNow[f] : (ph == PI ? cosNow[15 + f] : cosNow[30 + f]));
          }
        }
        out.size = outSz;
        out.mask = outMask;
        out.axis = static_cast<int8_t>(m);
        p.predicted = pred;
      }
      return;
    }
  }

  // General latch projection (stack-allocated, 100% thread-safe!)
  double re[4][15];
  double im[4][15];
  for (int i = 0; i < 4; i++) {
    const Spectrum* s = src[i];
    if (!s->size) continue;
    if (s->axis) {
      double dir = static_cast<double>(s->axis);
      for (int j = 0; j < s->size; j++) {
        int f = s->order[j];
        double a = s->amp[f];
        re[i][f] = a * dir;
        im[i][f] = (f && dir < 0.0) ? a * sine(s->phase[f]) : 0.0;
      }
    } else {
      for (int j = 0; j < s->size; j++) {
        int f = s->order[j];
        double a = s->amp[f], ph = s->phase[f];
        re[i][f] = a * cosine(ph);
        im[i][f] = f ? a * sine(ph) : 0.0;
      }
    }
  }

  double pass = 1.0 - std::abs(m);
  for (int i = 0; i < 4; i++) {
    if (!(wired & (1 << i))) continue;
    Port& p = d->ports[i];
    Spectrum& out = p.proposal;
    out.clear();
    int idx[3] = { (i + 3) & 3, (i + 1) & 3, (i + 2) & 3 };
    double sr[15] = {}, si[15] = {}, norms[15] = {};
    uint8_t ord[15];
    int n = 0;
    uint16_t seen = 0;
    for (int k = 0; k < 3; k++) {
      int siIdx = idx[k];
      const Spectrum* s = src[siIdx];
      for (int j = 0; j < s->size; j++) {
        int f = s->order[j];
        if (!(seen & (1u << f))) ord[n++] = static_cast<uint8_t>(f);
        sr[f] += re[siIdx][f];
        si[f] += im[siIdx][f];
        norms[f] += s->amp[f];
      }
      seen |= s->mask;
    }
    if (n) {
      for (int h = 0; h < n; h++) {
        int f = ord[h];
        double real = sr[f], imag = si[f], norm = norms[f];
        double av = pass * real + m * magnitude(real, imag);
        double bv = pass * imag;
        double len = magnitude(av, bv);
        if (len <= EPS16 * norm || !(len / 3.0 > 0.0)) continue;
        out.put(f, std::min(1e6, len / 3.0), std::atan2(bv, av));
      }
      if (std::abs(m) == 1.0) out.axis = static_cast<int8_t>(m);
    }
    p.predicted = sampleSpectrum(out, time, cosNow);
  }
}

struct BVHNode {
  double x0, x1, y0, y1;
  int begin, end;
  int lo, hi; // -1 if leaf
};

int buildBVH(std::vector<Device*>& list, std::vector<BVHNode>& nodes, int begin, int end) {
  double x0 = std::numeric_limits<double>::infinity(), x1 = -x0;
  double y0 = x0, y1 = x1;
  for (int i = begin; i < end; i++) {
    double x = list[i]->x, y = list[i]->y;
    if (x < x0) x0 = x;
    if (x > x1) x1 = x;
    if (y < y0) y0 = y;
    if (y > y1) y1 = y;
  }
  int idx = static_cast<int>(nodes.size());
  nodes.push_back({x0, x1, y0, y1, begin, end, -1, -1});
  if (end - begin <= 8) return idx;
  bool horizontal = (x1 - x0) >= (y1 - y0);
  double mid = (horizontal ? (x0 + x1) : (y0 + y1)) * 0.5;
  int k = begin;
  for (int i = begin; i < end; i++) {
    Device* d = list[i];
    if ((horizontal ? d->x : d->y) < mid) {
      list[i] = list[k];
      list[k++] = d;
    }
  }
  if (k == begin || k == end) k = (begin + end) / 2;
  int lo = buildBVH(list, nodes, begin, k);
  int hi = buildBVH(list, nodes, k, end);
  nodes[idx].lo = lo;
  nodes[idx].hi = hi;
  return idx;
}

inline double boxLowerBound(const BVHNode& box, double px, double py) {
  double dx = std::max({box.x0 - px, 0.0, px - box.x1});
  double dy = std::max({box.y0 - py, 0.0, py - box.y1});
  return dx * dx + dy * dy;
}

void searchBVH(const std::vector<Device*>& list, const std::vector<BVHNode>& nodes,
               int nodeIdx, const Port* p, double& bestDs, Device*& bestSrc) {
  const BVHNode& box = nodes[nodeIdx];
  if (box.lo < 0) {
    for (int i = box.begin; i < box.end; i++) {
      Device* d = list[i];
      if (d == p->owner) continue;
      double dx = d->x - p->x, dy = d->y - p->y;
      double ds = dx * dx + dy * dy;
      if (ds < bestDs || (ds == bestDs && d->id < bestSrc->id)) {
        bestDs = ds;
        bestSrc = d;
      }
    }
    return;
  }
  double l = boxLowerBound(nodes[box.lo], p->x, p->y);
  double h = boxLowerBound(nodes[box.hi], p->x, p->y);
  if (l < h) {
    if (l <= bestDs) searchBVH(list, nodes, box.lo, p, bestDs, bestSrc);
    if (h <= bestDs) searchBVH(list, nodes, box.hi, p, bestDs, bestSrc);
  } else {
    if (h <= bestDs) searchBVH(list, nodes, box.hi, p, bestDs, bestSrc);
    if (l <= bestDs) searchBVH(list, nodes, box.lo, p, bestDs, bestSrc);
  }
}

struct RingOffsets {
  std::vector<int> rings[5];
  RingOffsets() {
    for (int i = 0; i < 5; i++) {
      int r = i + 1;
      for (int t = -r; t < r; t++) {
        rings[i].insert(rings[i].end(), {t, -r, r, t, -t, r, -r, -t});
      }
    }
  }
};
const RingOffsets RINGS;
const int RING0_CELL[8] = {-65, -64, -63, -1, 1, 63, 64, 65};

struct ParamSpec {
  const char* name;
  double minVal, maxVal, unit;
  bool isSeconds;
};
const ParamSpec PARAMS[11] = {
  {"learningRate", 0.0, 0.2, 0.001, false},
  {"burstSeconds", 0.0, 30.0, 0.01, true},
  {"quiet",        0.0, 30.0, 0.01, true},
  {"kick",         0.0, 140.0, 0.1, false},
  {"cooldown",     0.0, 10.0, 0.01, true},
  {"motion",       0.0, 4.0, 0.01, false},
  {"cutoff",       1.0, 11.0, 1.0, false},
  {"attraction",   0.0, 160.0, 0.1, false},
  {"interval",     1.0, 100.0, 0.1, false},
  {"minAmp",       0.0, 3.0, 0.001, false},
  {"threshold",    1.0, 300.0, 0.1, false}
};

double& configField(Config& c, const char* key) {
  if (std::strcmp(key, "learningRate") == 0) return c.learningRate;
  if (std::strcmp(key, "burstSeconds") == 0) return c.burstSeconds;
  if (std::strcmp(key, "quiet") == 0) return c.quiet;
  if (std::strcmp(key, "kick") == 0) return c.kick;
  if (std::strcmp(key, "cooldown") == 0) return c.cooldown;
  if (std::strcmp(key, "motion") == 0) return c.motion;
  if (std::strcmp(key, "cutoff") == 0) return c.cutoff;
  if (std::strcmp(key, "attraction") == 0) return c.attraction;
  if (std::strcmp(key, "interval") == 0) return c.interval;
  if (std::strcmp(key, "minAmp") == 0) return c.minAmp;
  if (std::strcmp(key, "threshold") == 0) return c.threshold;
  if (std::strcmp(key, "jitterSeconds") == 0) return c.jitterSeconds;
  if (std::strcmp(key, "jitterPercent") == 0) return c.jitterPercent;
  if (std::strcmp(key, "noise") == 0) return c.noise;
  static double dummy = 0.0;
  return dummy;
}

inline double driftValue(const ParamSpec& p, double prev, double fraction, double u) {
  if (prev == 0.0 || fraction == 0.0) return prev;
  double fl = p.isSeconds ? 0.02 : p.unit;
  double lo = std::max(p.minVal, std::min(prev, fl));
  double cand = prev * (1.0 + fraction * (2.0 * u - 1.0));
  if (cand > p.maxVal) return 2.0 * p.maxVal - cand;
  if (cand < lo) return 2.0 * lo - cand;
  return cand;
}
inline double quantize(const ParamSpec& p, double v) {
  double scale = std::round(1.0 / p.unit);
  return std::round(v * scale) / scale;
}

} // namespace

// ==================== ThreadPool ====================

ThreadPool::ThreadPool(int numThreads) {
  if (numThreads <= 0) {
    int hw = static_cast<int>(std::thread::hardware_concurrency());
    numThreads = std::max(1, std::min(8, hw));
  }
  int bg = numThreads - 1;
  workers_.reserve(bg);
  for (int i = 0; i < bg; i++) {
    workers_.emplace_back([this]() {
      uint64_t myGen = 0;
      for (;;) {
        {
          std::unique_lock<std::mutex> lk(mtx_);
          cvStart_.wait(lk, [&]() { return stop_ || generation_ != myGen; });
          if (stop_) return;
          myGen = generation_;
        }
        for (;;) {
          size_t start = nextIdx_.fetch_add(chunk_, std::memory_order_relaxed);
          if (start >= total_) break;
          size_t end = std::min(start + chunk_, total_);
          task_(start, end);
        }
        {
          std::lock_guard<std::mutex> lk(mtx_);
          if (--activeWorkers_ == 0) cvDone_.notify_one();
        }
      }
    });
  }
}

ThreadPool::~ThreadPool() {
  {
    std::lock_guard<std::mutex> lk(mtx_);
    stop_ = true;
  }
  cvStart_.notify_all();
  for (auto& t : workers_) t.join();
}

void ThreadPool::parallelFor(size_t count, size_t minChunk, const std::function<void(size_t, size_t)>& fn) {
  if (workers_.empty() || count < minChunk * 2) {
    if (count > 0) fn(0, count);
    return;
  }
  size_t threads = workers_.size() + 1;
  size_t c = std::max(minChunk, (count + threads * 4 - 1) / (threads * 4));
  {
    std::lock_guard<std::mutex> lk(mtx_);
    task_ = fn;
    total_ = count;
    chunk_ = c;
    nextIdx_.store(0, std::memory_order_relaxed);
    activeWorkers_ = static_cast<int>(workers_.size());
    generation_++;
  }
  cvStart_.notify_all();
  for (;;) {
    size_t start = nextIdx_.fetch_add(c, std::memory_order_relaxed);
    if (start >= count) break;
    size_t end = std::min(start + c, count);
    fn(start, end);
  }
  std::unique_lock<std::mutex> lk(mtx_);
  cvDone_.wait(lk, [&]() { return activeWorkers_ == 0; });
}

// ==================== Grid ====================

Grid::~Grid() {
  for (auto& kv : tiles_) delete kv.second;
}

uint8_t Grid::code(int64_t i, int64_t j) const {
  if (i < 0 || j < 0 || i >= GRID_SIDE || j >= GRID_SIDE) return 0;
  auto it = tiles_.find(tileKey(i, j));
  if (it == tiles_.end()) return 0;
  return it->second->cells[((j & 63) << 6) + (i & 63)];
}

Device* Grid::atCell(int64_t i, int64_t j) const {
  if (i < 0 || j < 0 || i >= GRID_SIDE || j >= GRID_SIDE) return nullptr;
  auto it = tiles_.find(tileKey(i, j));
  if (it == tiles_.end()) return nullptr;
  return it->second->near[((j & 63) << 6) + (i & 63)];
}

Device* Grid::at(double x, double y) const {
  int64_t i = static_cast<int64_t>(std::floor(x / STEP));
  int64_t j = static_cast<int64_t>(std::floor(y / STEP));
  return atCell(i, j);
}

bool Grid::free(double x, double y, double gap) const {
  if (!std::isfinite(x + y) || x < 0.0 || x >= GRID_SIDE * STEP || y < 0.0 || y >= GRID_SIDE * STEP) return false;
  int64_t i = static_cast<int64_t>(std::floor(x / STEP));
  int64_t j = static_cast<int64_t>(std::floor(y / STEP));
  if (gap <= STEP) return code(i, j) == 0;
  int n = static_cast<int>(std::ceil(gap / STEP)) - 1;
  double g2 = gap * gap;
  for (int dy = -n; dy <= n; dy++) {
    for (int dx = -n; dx <= n; dx++) {
      if ((dx * dx + dy * dy) * STEP * STEP < g2 && code(i + dx, j + dy)) return false;
    }
  }
  return true;
}

bool Grid::set(Device* d, double x, double y, double angle) {
  int64_t i = static_cast<int64_t>(std::floor(x / STEP));
  int64_t j = static_cast<int64_t>(std::floor(y / STEP));
  if (!std::isfinite(x + y + angle) || i < 0 || j < 0 || i >= GRID_SIDE || j >= GRID_SIDE) return false;
  int heading = static_cast<int>(std::llround(angle / TURN_UNIT)) & 3;
  uint8_t c = static_cast<uint8_t>((static_cast<int>(d->kind) + 1) | (heading << 3));
  int offset = static_cast<int>(((j & 63) << 6) + (i & 63));
  if (d->page && i == d->col && j == d->row) {
    d->page->cells[offset] = c;
  } else {
    uint64_t key = tileKey(i, j);
    auto it = tiles_.find(key);
    Tile* tile = it == tiles_.end() ? nullptr : it->second;
    if (tile && tile->cells[offset]) return false;
    if (!tile) {
      tile = new Tile();
      std::memset(tile->cells, 0, sizeof(tile->cells));
      std::memset(tile->near, 0, sizeof(tile->near));
      tile->size = 0;
      tile->key = key;
      tiles_[key] = tile;
    }
    tile->size++;
    if (d->page) remove(d);
    d->page = tile;
    d->col = i;
    d->row = j;
    d->x = (i + 0.5) * STEP;
    d->y = (j + 0.5) * STEP;
    tile->cells[offset] = c;
    tile->near[offset] = d;
  }
  d->heading = static_cast<uint8_t>(heading);
  d->angle = heading * TURN_UNIT;
  return true;
}

void Grid::remove(Device* d) {
  Tile* tile = d->page;
  if (!tile) return;
  int offset = static_cast<int>(((d->row & 63) << 6) + (d->col & 63));
  tile->cells[offset] = 0;
  tile->near[offset] = nullptr;
  if (--tile->size == 0) {
    tiles_.erase(tile->key);
    delete tile;
  }
  d->page = nullptr;
}

// ==================== World ====================

World::World(const Config& cfg, int threads)
  : initial(cfg), config(cfg), base(cfg), raw(cfg),
    rng_(cfg.seed), paramRng_(cfg.seed ^ 0x7e257a4bu), noiseRng_(cfg.seed ^ 0x4f1bbcdeu),
    pool_(threads) {
  if (!std::isfinite(config.noise) || config.noise < 0.0 || config.noise > 0.01) {
    throw std::out_of_range("Noise amplitude must be in [0, 0.01]");
  }
  if (!(config.mavRetention >= 0.0 && config.mavRetention <= 1.0)) {
    throw std::out_of_range("MAV retention must be in [0, 1]");
  }
  logBuf.resize(350);
  nextJitter = static_cast<int>(std::llround(30.0 * initial.jitterSeconds));
  double span = std::max(1.0, std::sqrt(config.count / 42.0));
  if (config.demo) circuits(std::min(4, config.count / 4));
  for (int i = static_cast<int>(devices.size()); i < config.count; i++) {
    for (int j = 0; ; j++) {
      double x = width * 0.5 + (frameWidth - 88.0) * span * (rng_.next() - 0.5);
      double y = height * 0.5 + (frameHeight - 84.0) * span * (rng_.next() - 0.5);
      double gap = j < 120 ? 94.0 : (j < 500 ? 65.0 : 45.0);
      if (grid.free(x, y, gap)) {
        Kind k = (config.latchMode != LATCH_OFF && i % 4 == 3) ? KIND_LATCH : static_cast<Kind>(i % 3);
        make(k, x, y);
        break;
      }
    }
  }
}

World::~World() {
  for (auto& d : storage_) {
    if (d.neighbors) delete d.neighbors;
    for (int i = 0; i < 4; i++) {
      if (d.ports[i].trace) delete[] d.ports[i].trace;
    }
  }
}

void World::destroyDevice(Device* d) {
  if (d->neighbors) { delete d->neighbors; d->neighbors = nullptr; }
  for (int i = 0; i < d->arity; i++) {
    if (d->ports[i].trace) { delete[] d->ports[i].trace; d->ports[i].trace = nullptr; }
    d->ports[i].cooldowns.clear();
  }
  freeList_.push_back(d);
}

Device* World::make(Kind kind, double x, double y, bool hasPhase, double phaseVal, bool pushToBirths, int heading) {
  double phase = hasPhase ? phaseVal : rng_.next() * TAU;
  double aBase = (0.86 + 0.32 * (1.0 + std::cos(phase)) * 0.5) * (std::sin(phase) < 0.0 ? -1.0 : 1.0);
  double angle = heading < 0 ? rng_.next() * TAU : (heading & 3) * TURN_UNIT;
  int freq = 1 + static_cast<int>(std::floor(rng_.next() * 12.0));

  Device* d;
  if (!freeList_.empty()) {
    d = freeList_.back();
    freeList_.pop_back();
    *d = Device{};
  } else {
    storage_.emplace_back();
    d = &storage_.back();
  }

  d->id = ++serial;
  d->x = x;
  d->y = y;
  d->kind = kind;
  d->arity = (kind == KIND_LATCH) ? 4 : (kind == KIND_LINEAR ? 2 : 3);
  d->r = 22.0;
  d->angle = angle;
  d->phase = phase;
  d->frequency = freq;
  d->a = (kind == KIND_MIX) ? 1.35 * aBase : aBase;
  d->b = 1.05 * std::sin(phase);
  d->limit = config.threshold;
  d->born = tick;
  d->lastActive = -1;
  d->rootId = d->id;
  d->generation = 0;

  for (int i = 0; i < d->arity; i++) {
    Port& p = d->ports[i];
    p.owner = d;
    p.deviceId = d->id;
    p.index = static_cast<uint8_t>(i);
    p.angle = i * TAU / d->arity;
    p.spectrum.clear();
    p.proposal.clear();
  }
  if (!grid.set(d, x, y, d->angle)) {
    throw std::out_of_range("Cell occupied or outside the grid");
  }
  positionPorts(d);
  if (pushToBirths) births.push_back(d);
  else devices.push_back(d);
  return d;
}

void World::circuits(int n) {
  const double arr[4][4] = {
    {245, 210, 0.2, 2}, {800, 220, 0.78, 6},
    {465, 565, 1.4, 10}, {950, 570, 2.7, 2}
  };
  for (int c = 0; c < n; c++) {
    double cx = width * 0.5 + arr[c][0] - frameWidth * 0.5;
    double cy = height * 0.5 + arr[c][1] - frameHeight * 0.5;
    double ang = arr[c][2];
    int f = static_cast<int>(arr[c][3]);
    Device* loop[3];
    for (int i = 0; i < 3; i++) {
      double t = ang + i * TAU / 3.0;
      Device* d = make(i == 1 ? KIND_SUM : KIND_LINEAR, cx + 62.0 * std::cos(t), cy + 62.0 * std::sin(t));
      d->angle = t + PI * 0.5;
      grid.set(d, d->x, d->y, d->angle);
      positionPorts(d);
      d->a = 1.0; d->b = 1.0; d->frequency = f; d->example = true;
      loop[i] = d;
    }
    for (int i = 0; i < 3; i++) {
      connect(&loop[i]->ports[loop[i]->arity - 1], &loop[(i + 1) % 3]->ports[0]);
    }
    Device* branch = make(KIND_MIX, cx + 157.0 * std::cos(ang), cy + 157.0 * std::sin(ang));
    branch->angle = ang;
    grid.set(branch, branch->x, branch->y, branch->angle);
    positionPorts(branch);
    branch->example = true;
    connect(&loop[1]->ports[1], &branch->ports[0]);
  }
}

void World::emit(const std::string& type, const Port* p, const Event* extra) {
  if (type == "birth") stats.birth++;
  else if (type == "break") stats.brk++;
  else if (type == "pulse") stats.pulse++;
  else if (type == "gone") stats.gone++;
  else if (type == "release") stats.release++;
  else if (type == "burst") stats.burst++;

  Event ev = extra ? *extra : Event{};
  ev.tick = tick;
  ev.type = type;
  if (p) {
    ev.id = p->deviceId;
    ev.port = p->index;
    if (!extra || (ev.x == 0.0 && ev.y == 0.0)) { ev.x = p->x; ev.y = p->y; }
  }

  logHead = (logHead == 0) ? (static_cast<int>(logBuf.size()) - 1) : (logHead - 1);
  logBuf[logHead] = ev;
  if (logSize < static_cast<int>(logBuf.size())) logSize++;

  if (type == "burst") {
    burstLog.push_front(ev);
    if (burstLog.size() > 350) burstLog.pop_back();
    bursts.push_front(ev);
    if (bursts.size() > 96) bursts.pop_back();
  } else if (type == "birth") {
    recentBirths.push_back({tick, static_cast<int64_t>(std::floor(ev.x / STEP)),
                                  static_cast<int64_t>(std::floor(ev.y / STEP))});
  }
}

std::vector<Event> World::recentEvents(int limit) const {
  int n = std::min(logSize, limit);
  std::vector<Event> out;
  out.reserve(n);
  int cap = static_cast<int>(logBuf.size());
  for (int i = 0; i < n; i++) out.push_back(logBuf[(logHead + i) % cap]);
  return out;
}

bool World::connect(Port* p, Port* q) {
  if (!p || !q || p->deviceId == q->deviceId || p->peer || q->peer || p->broken || q->broken) return false;
  if (p->getCooldown(q) > tick) return false;
  if (config.noise > 0.0 && !p->spectrum.size && !q->spectrum.size) {
    pendingNoise.push_back(p);
    pendingNoise.push_back(q);
  }
  p->peer = q;
  q->peer = p;
  p->quiet = q->quiet = 0;
  topologyVersion++;
  Event ex; ex.other = q->deviceId;
  emit("link", p, &ex);
  return true;
}

Device* World::get(uint32_t id) const {
  for (Device* d : devices) if (d->id == id) return d;
  return nullptr;
}

void World::setValue(const std::string& key, double value) {
  double& slot = configField(config, key.c_str());
  if (slot == value) return;
  slot = value;
  if (key == "threshold") {
    for (Device* d : devices) d->limit = value + d->bonus;
  } else if (key == "quiet" && value == 0.0) {
    for (Device* d : devices) for (int i = 0; i < d->arity; i++) d->ports[i].quiet = 0;
  }
}

void World::adjust() {
  double fraction = config.jitterPercent / 100.0;
  for (int i = 0; i < 11; i++) {
    const ParamSpec& ps = PARAMS[i];
    double u = paramRng_.next();
    double& rv = configField(raw, ps.name);
    if (rv > ps.maxVal) continue;
    rv = driftValue(ps, rv, fraction, u);
    setValue(ps.name, quantize(ps, rv));
  }
  jitterCount++;
  nextJitter = tick + static_cast<int>(std::llround(30.0 * config.jitterSeconds));
}

bool World::edit(const Action& act) {
  if (act.type == "add") {
    if (!grid.free(act.x, act.y, 44.0) || (act.kind == KIND_LATCH && config.latchMode == LATCH_OFF)) return false;
    Device* item = make(act.kind, act.x, act.y);
    item->manual = true;
    emit("add", &item->ports[0]);
  } else if (act.type == "config") {
    configField(base, act.key.c_str()) = act.value;
    configField(raw, act.key.c_str()) = act.value;
    setValue(act.key, act.value);
    if (act.key == "jitterSeconds" || act.key == "jitterPercent") {
      nextJitter = tick + static_cast<int>(std::llround(30.0 * config.jitterSeconds));
    }
  } else {
    Device* d = get(act.id);
    if (!d) return false;
    Port* p = act.port < d->arity ? &d->ports[act.port] : nullptr;
    if (act.type == "move") {
      if (!grid.set(d, act.x, act.y, d->angle)) return false;
      d->walk = d->spin = d->kickCredit = 0.0;
      d->pull = 0;
      d->kickDir = -1;
      d->pinned = act.pin;
      positionPorts(d);
    } else if (act.type == "device") {
      if (act.key == "a") { d->a = act.value; topologyVersion++; }
      else if (act.key == "b") { d->b = act.value; topologyVersion++; }
      else if (act.key == "pinned") d->pinned = act.value != 0.0;
    } else if (act.type == "wire") {
      Device* other = get(act.other);
      Port* q = (other && act.target < other->arity) ? &other->ports[act.target] : nullptr;
      if (!connect(p, q)) return false;
    } else if (act.type == "cut" && p && p->peer) {
      topologyVersion++;
      p->quiet = p->peer->quiet = 0;
      p->peer->peer = nullptr;
      p->peer = nullptr;
      emit("cut", p);
    } else if (act.type == "remove") {
      topologyVersion++;
      for (int i = 0; i < d->arity; i++) {
        Port& q = d->ports[i];
        if (q.peer) { q.peer->peer = nullptr; q.peer->quiet = 0; q.peer = nullptr; }
      }
      grid.remove(d);
      auto it = std::find(devices.begin(), devices.end(), d);
      if (it != devices.end()) devices.erase(it);
      emit("remove", &d->ports[0]);
      destroyDevice(d);
    } else {
      return false;
    }
  }
  Action rec = act;
  rec.tick = tick;
  actions.push_back(rec);
  return true;
}

// ==================== Physics ====================

void World::updateNeighbors(Device* d, uint8_t mask, bool allDirty) {
  if (!d->neighbors) d->neighbors = new NeighborCache();
  NeighborCache* cache = d->neighbors;
  if (!allDirty && cache->mask == mask && cache->col == d->col && cache->row == d->row &&
      cache->angle == d->angle) return;
  cache->mask = mask;
  cache->col = d->col;
  cache->row = d->row;
  cache->angle = d->angle;
  cache->revision++;
  cache->dirty = true;
  if (!mask) { cache->list.clear(); return; }
  if (!allDirty) {
    int lc = static_cast<int>(d->col & 63), lr = static_cast<int>(d->row & 63);
    int m = stencilMargin_;
    if (lc >= m && lc < 64 - m && lr >= m && lr < 64 - m) {
      int base = (lr << 6) + lc;
      Device** near = d->page->near;
      for (size_t k = 0; k < stencilFlat_.size(); k += 2) {
        Device* a = near[base - (stencilFlat_[k + 1] << 6) - stencilFlat_[k]];
        if (a && a->neighbors) a->neighbors->dirty = true;
      }
    } else {
      for (size_t k = 0; k < stencilFlat_.size(); k += 2) {
        Device* a = grid.neighbor(d, -stencilFlat_[k], -stencilFlat_[k + 1]);
        if (a && a->neighbors) a->neighbors->dirty = true;
      }
    }
  }
}

void World::collectNeighbors(Device* a, double r2) {
  NeighborCache* cache = a->neighbors;
  cache->dirty = false;
  cache->list.clear();
  int lc = static_cast<int>(a->col & 63), lr = static_cast<int>(a->row & 63);
  int m = stencilMargin_;
  bool inside = (lc >= m && lc < 64 - m && lr >= m && lr < 64 - m);
  int base = inside ? ((lr << 6) + lc) : 0;
  Device** near = a->page->near;
  for (size_t k = 0; k < stencilFlat_.size(); k += 2) {
    Device* b = inside ? near[base + (stencilFlat_[k + 1] << 6) + stencilFlat_[k]]
                       : grid.neighbor(a, stencilFlat_[k], stencilFlat_[k + 1]);
    if (!b || !b->available) continue;
    uint32_t rev = b->neighbors->revision;
    for (int i = 0; i < a->arity; i++) {
      Port& p = a->ports[i];
      if (p.peer || p.broken) continue;
      for (int j = 0; j < b->arity; j++) {
        Port& q = b->ports[j];
        if (q.peer || q.broken) continue;
        double dx = p.x - q.x, dy = p.y - q.y;
        double ds = dx * dx + dy * dy;
        if (ds < r2) cache->list.push_back({&p, &q, ds, rev});
      }
    }
  }
}

void World::attractPorts() {
  double range = config.attraction;
  if (!(range > 0.0)) return;
  double r2 = range * range;
  double bindLim = std::min(0.72 * range, 84.04);
  double bind2 = bindLim * bindLim;

  // Parallel rebuild of dirty neighbor caches
  std::vector<Device*> dirtyDevs;
  for (Device* a : devices) {
    if (a->available && a->neighbors->dirty) dirtyDevs.push_back(a);
  }
  if (!dirtyDevs.empty()) {
    pool_.parallelFor(dirtyDevs.size(), 64, [&](size_t s, size_t e) {
      for (size_t i = s; i < e; i++) collectNeighbors(dirtyDevs[i], r2);
    });
  }

  bindList_.clear();
  pullList_.clear();
  for (Device* a : devices) {
    if (!a->available) continue;
    NeighborCache* cache = a->neighbors;
    for (const auto& item : cache->list) {
      Device* b = item.q->owner;
      if (!b->page || item.revision != b->neighbors->revision) {
        cache->dirty = true;
        continue;
      }
      if (!(item.p->getCooldown(item.q) > tick)) {
        if (item.ds < bind2) bindList_.push_back(item);
        else if (!a->pullToward || !b->pullToward) pullList_.push_back(item);
      }
    }
  }
  auto cmp = [](const ContactItem& x, const ContactItem& y) {
    if (x.ds != y.ds) return x.ds < y.ds;
    if (x.p->deviceId != y.p->deviceId) return x.p->deviceId < y.p->deviceId;
    return x.q->deviceId < y.q->deviceId;
  };
  if (bindList_.size() > 1) std::stable_sort(bindList_.begin(), bindList_.end(), cmp);
  for (const auto& item : bindList_) {
    if (item.p->peer || item.q->peer) continue;
    connect(item.p, item.q);
  }

  size_t keep = 0;
  for (size_t i = 0; i < pullList_.size(); i++) {
    const auto& item = pullList_[i];
    if (item.p->peer || item.q->peer || (item.p->owner->pullToward && item.q->owner->pullToward)) continue;
    pullList_[keep++] = item;
  }
  pullList_.resize(keep);
  if (keep > 1) std::stable_sort(pullList_.begin(), pullList_.end(), cmp);
  for (const auto& item : pullList_) {
    if (item.p->peer || item.q->peer) continue;
    if (!item.p->owner->pullToward) item.p->owner->pullToward = item.q->owner;
    if (!item.q->owner->pullToward) item.q->owner->pullToward = item.p->owner;
  }
}

void World::moveDevice(Device* d) {
  if (d->pinned) { d->kickDir = -1; d->pullToward = nullptr; return; }
  int h = d->heading & 3;
  int dir = d->kickDir;
  d->kickDir = -1;
  if (d->turn) {
    d->spin += config.motion;
    if (d->spin >= 30.0 * TURN_UNIT) {
      d->spin -= 30.0 * TURN_UNIT;
      h = (h + 1) & 3;
    }
  }
  if (dir < 0 && d->forward) {
    d->walk += 20.0 * config.motion;
    if (d->walk >= 30.0 * STEP) {
      d->walk -= 30.0 * STEP;
      dir = h;
    }
  }
  if (!d->pullToward) d->pull = 0;
  else if (dir < 0 && ++d->pull >= 8) {
    dir = toward(d, d->pullToward);
    d->pull = 0;
  }
  d->pullToward = nullptr;
  double angle = h * TURN_UNIT;
  if (dir < 0 && d->angle == angle) return;
  double nx = d->x + (dir < 0 ? 0.0 : STEP * AXIS_X[dir]);
  double ny = d->y + (dir < 0 ? 0.0 : STEP * AXIS_Y[dir]);
  if (grid.set(d, nx, ny, angle)) positionPorts(d);
  else if (d->angle != angle) { grid.set(d, d->x, d->y, angle); positionPorts(d); }
}

void World::physicsStep() {
  double range = config.attraction;
  bool allDirty = (searchRadius_ != range);
  if (allDirty) {
    searchRadius_ = range;
    stencilFlat_.clear();
    stencilMargin_ = 0;
    double reach = range + 44.0;
    for (int j = 0; j * STEP < reach; j++) {
      for (int i = j ? -static_cast<int>(std::floor(reach / STEP)) : 1; i * STEP < reach; i++) {
        if ((i * i + j * j) * STEP * STEP < reach * reach) {
          stencilFlat_.push_back(i);
          stencilFlat_.push_back(j);
          int m = std::max(std::abs(i), j);
          if (m > stencilMargin_) stencilMargin_ = m;
        }
      }
    }
  }

  uint16_t lowMask = static_cast<uint16_t>((1u << (static_cast<int>(std::floor(config.cutoff)) + 1)) - 2u);
  bool canDrive = (config.interval > 0.0 && config.motion > 0.0);
  double invInterval = config.interval > 0.0 ? (1.0 / config.interval) : 0.0;

  pool_.parallelFor(devices.size(), 256, [&](size_t s, size_t e) {
    for (size_t di = s; di < e; di++) {
      Device* d = devices[di];
      d->forward = d->turn = false;
      if (!d->pinned && canDrive) {
        for (int i = 0; i < d->arity; i++) {
          const Port& p = d->ports[i];
          if (!p.awake || p.broken) continue;
          double n = p.mav * invInterval;
          double f = n - std::floor(n);
          double eps = 4.0 * 2.220446049250313e-16 * std::max(1.0, n);
          if (f < 0.05 - eps || f > 0.2 + eps) continue;
          uint16_t mask = p.spectrum.mask & 0x1ffeu;
          if (mask & lowMask) d->forward = true;
          if (mask & ~lowMask) d->turn = true;
          if (d->forward && d->turn) break;
        }
      }
      uint8_t avail = 0;
      for (int i = 0; i < d->arity; i++) {
        const Port& p = d->ports[i];
        avail <<= 1;
        if (!p.peer && !p.broken) avail |= 1;
        if (p.peer && !d->pullToward) {
          Device* b = p.peer->owner;
          if (std::max(std::abs(d->col - b->col), std::abs(d->row - b->row)) > 2) d->pullToward = b;
        }
      }
      d->available = avail;
    }
  });

  if (range > 0.0) {
    for (Device* d : devices) updateNeighbors(d, d->available, allDirty);
  } else if (allDirty) {
    for (Device* d : devices) {
      if (d->neighbors) { delete d->neighbors; d->neighbors = nullptr; }
    }
  }

  attractPorts();
  for (Device* d : devices) moveDevice(d);
}

// ==================== Noise & Field ====================

void World::excite() {
  for (size_t i = 0; i < pendingNoise.size(); i += 2) {
    Port* p = pendingNoise[i];
    Port* q = pendingNoise[i + 1];
    if (p->peer != q || p->broken || q->broken || p->spectrum.size || q->spectrum.size) continue;
    double amp = config.noise;
    if (amp == 0.0) continue;
    int freq = 1 + static_cast<int>(std::floor(noiseRng_.next() * 12.0));
    double ph = TAU * noiseRng_.next();
    p->spectrum.set(freq, amp, ph);
    q->spectrum.set(freq, amp, ph);
    Event ex; ex.frequency = freq; ex.other = q->deviceId;
    emit("pulse", p, &ex);
  }
  pendingNoise.clear();
}

void World::sampleField() {
  size_t nDev = devices.size();
  if (nDev <= 1) {
    for (Device* d : devices) {
      for (int i = 0; i < d->arity; i++) {
        Port& p = d->ports[i];
        p.fieldId = 0; p.fieldDs = 0.0; p.fieldPeak = 0.0;
        if (!p.broken && !p.peer && p.proposal.size) p.proposal.clear();
      }
    }
    return;
  }

  // Phase 1: precompute peak port for every device in parallel (read-only later)
  pool_.parallelFor(nDev, 256, [&](size_t s, size_t e) {
    for (size_t di = s; di < e; di++) {
      Device* d = devices[di];
      double peak = 0.0;
      Port* src = nullptr;
      for (int k = 0; k < d->arity; k++) {
        Port& q = d->ports[k];
        if (q.broken || !q.spectrum.size) continue;
        double top = 0.0;
        for (int i = 0; i < q.spectrum.size; i++) {
          double a = q.spectrum.amp[q.spectrum.order[i]];
          if (a > top) top = a;
        }
        if (top > peak || (top == peak && top > 0.0 && q.index < src->index)) {
          peak = top;
          src = &q;
        }
      }
      d->pickPeak = peak;
      d->pickPort = src;
    }
  });

  auto applyReceive = [](Port* p, Device* d, double ds) {
    p->fieldId = d->id;
    p->fieldDs = ds;
    Port* source = d->pickPort;
    if (!source) return;
    double factor = (STEP * STEP) / ds;
    p->fieldPeak = d->pickPeak * factor;
    const Spectrum& s = source->spectrum;
    Spectrum& out = p->proposal;
    uint8_t outSz = 0;
    uint16_t mask = 0;
    for (int i = 0; i < s.size; i++) {
      int f = s.order[i];
      double a = s.amp[f] * factor;
      if (a > 0.0) {
        out.order[outSz++] = static_cast<uint8_t>(f);
        mask |= static_cast<uint16_t>(1u << f);
        out.amp[f] = a;
        out.phase[f] = s.phase[f];
      }
    }
    out.size = outSz;
    out.mask = mask;
    out.axis = s.axis;
  };

  struct Fallback { Port* p; Device* best; double ds; };
  std::mutex fbMtx;
  std::vector<Fallback> fallbacks;

  // Phase 2: ring search in parallel across all devices
  pool_.parallelFor(nDev, 128, [&](size_t s, size_t e) {
    std::vector<Fallback> localFb;
    Port* ports[4];
    Device* best[4];
    double dist2[4];
    double off[4];

    for (size_t di = s; di < e; di++) {
      Device* d = devices[di];
      int n = 0;
      for (int pi = 0; pi < d->arity; pi++) {
        Port& p = d->ports[pi];
        p.fieldId = 0; p.fieldDs = 0.0; p.fieldPeak = 0.0;
        if (p.broken || p.peer) continue;
        if (p.proposal.size) p.proposal.clear();
        ports[n] = &p;
        best[n] = nullptr;
        dist2[n] = std::numeric_limits<double>::infinity();
        off[n] = std::max(std::abs(p.x - d->x), std::abs(p.y - d->y));
        n++;
      }
      if (!n) continue;
      int pending = n;
      int lc = static_cast<int>(d->col & 63), lr = static_cast<int>(d->row & 63);
      Device** near = d->page->near;
      for (int r = 0; r < 5 && pending; r++) {
        if (r == 0 && lc >= 1 && lc <= 62 && lr >= 1 && lr <= 62) {
          int base = (lr << 6) + lc;
          for (int j = 0; j < 8; j++) {
            Device* b = near[base + RING0_CELL[j]];
            if (!b) continue;
            for (int i = 0; i < pending; i++) {
              double dx = ports[i]->x - b->x, dy = ports[i]->y - b->y;
              double ds = dx * dx + dy * dy;
              if (ds < dist2[i] || (ds == dist2[i] && b->id < best[i]->id)) {
                dist2[i] = ds; best[i] = b;
              }
            }
          }
        } else {
          const auto& offs = RINGS.rings[r];
          for (size_t j = 0; j < offs.size(); j += 2) {
            Device* b = grid.neighbor(d, offs[j], offs[j + 1]);
            if (!b) continue;
            for (int i = 0; i < pending; i++) {
              double dx = ports[i]->x - b->x, dy = ports[i]->y - b->y;
              double ds = dx * dx + dy * dy;
              if (ds < dist2[i] || (ds == dist2[i] && b->id < best[i]->id)) {
                dist2[i] = ds; best[i] = b;
              }
            }
          }
        }
        double limitStep = (r + 2) * STEP;
        for (int i = pending - 1; i >= 0; i--) {
          double bnd = limitStep - off[i];
          if (dist2[i] >= bnd * bnd) continue;
          applyReceive(ports[i], best[i], dist2[i]);
          pending--;
          if (i != pending) {
            ports[i] = ports[pending];
            dist2[i] = dist2[pending];
            off[i] = off[pending];
            best[i] = best[pending];
          }
        }
      }
      for (int i = 0; i < pending; i++) {
        localFb.push_back({ports[i], best[i], dist2[i]});
      }
    }
    if (!localFb.empty()) {
      std::lock_guard<std::mutex> lk(fbMtx);
      fallbacks.insert(fallbacks.end(), localFb.begin(), localFb.end());
    }
  });

  // Phase 3: BVH fallback only if any port missed the 5-ring search
  if (!fallbacks.empty()) {
    std::vector<Device*> bvhList = devices;
    std::vector<BVHNode> bvhNodes;
    bvhNodes.reserve(nDev / 2);
    int root = buildBVH(bvhList, bvhNodes, 0, static_cast<int>(bvhList.size()));
    pool_.parallelFor(fallbacks.size(), 64, [&](size_t s, size_t e) {
      for (size_t i = s; i < e; i++) {
        double ds = fallbacks[i].ds;
        Device* src = fallbacks[i].best;
        searchBVH(bvhList, bvhNodes, root, fallbacks[i].p, ds, src);
        applyReceive(fallbacks[i].p, src, ds);
      }
    });
  }
}

// ==================== Signals ====================

void World::proposeDevice(Device* d, double time, const double* cosNow) {
  d->deltaA = d->deltaB = 0.0;
  if (d->kind == KIND_LATCH) {
    latchProposals(d, time, cosNow);
    return;
  }
  static const Spectrum emptySpec{};
  int n = d->arity;
  for (int i = 0; i < n; i++) {
    Port& p = d->ports[i];
    p.error = p.da = p.db = p.predicted = p.target = 0.0;
    if (p.broken || !p.peer) continue;
    const Port& left = d->ports[i == 0 ? n - 1 : i - 1];
    const Port& right = d->ports[i + 1 == n ? 0 : i + 1];
    const Spectrum& x = left.broken ? emptySpec : left.spectrum;
    const Spectrum& y = right.broken ? emptySpec : right.spectrum;
    if (!x.size && !y.size) {
      if (p.proposal.size) p.proposal.clear();
      continue;
    }
    calculate(d->kind, d->a, d->b, x, y, p.proposal);
    p.predicted = sampleSpectrum(p.proposal, time, cosNow);
    if (d->kind == KIND_MIX) {
      if (d->a != 0.0) p.da = p.predicted / d->a;
      else {
        Spectrum deriv;
        calculate(KIND_MIX, 1.0, 0.0, x, y, deriv);
        p.da = sampleSpectrum(deriv, time, cosNow);
      }
    } else {
      p.da = sampleSpectrum(x, time, cosNow);
      if (d->kind == KIND_SUM) p.db = sampleSpectrum(y, time, cosNow);
    }
  }
}

int World::spawnPort(Port* p, const int* candFreq, const Kind* candKind, const double* candPhase, int candCount) {
  Device* at = p->owner;
  if (candCount > 1 && at->page &&
      grid.neighbor(at, 0, -1) && grid.neighbor(at, 0, 1) &&
      grid.neighbor(at, -1, 0) && grid.neighbor(at, 1, 0)) {
    stats.blocked += candCount;
    return 0;
  }
  int slots[4][2] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}};
  bool used[4] = {false, false, false, false};
  int placed = 0;
  for (int c = 0; c < candCount; c++) {
    for (int s = 0; s < 4; s++) {
      if (used[s]) continue;
      double sx = p->x + STEP * slots[s][0];
      double sy = p->y + STEP * slots[s][1];
      if (!grid.free(sx, sy, 44.0)) continue;
      Device* child = make(candKind[c], sx, sy, true, candPhase[c], true);
      child->frequency = candFreq[c];
      child->rootId = at->rootId;
      child->generation = at->generation + 1;
      child->origin.valid = true;
      child->origin.id = p->deviceId;
      child->origin.port = p->index;
      child->origin.frequency = candFreq[c];
      child->origin.phase = candPhase[c];
      if (candKind[c] == KIND_LATCH && at->kind == KIND_LATCH) {
        child->origin.hasParentSign = true;
        child->origin.parentSign = at->readLevel;
      }
      Event ex;
      ex.child = child->id;
      ex.kind = child->kind;
      ex.frequency = candFreq[c];
      ex.x = child->x;
      ex.y = child->y;
      emit("birth", p, &ex);
      used[s] = true;
      placed++;
      break;
    }
    if (placed == 4) break;
  }
  stats.blocked += candCount - placed;
  return placed;
}

double World::signalStep(FieldInput input) {
  int tickMod = tick % SIGNAL_HZ;
  double time = tickMod * TAU / SIGNAL_HZ;
  const double* cosNow = GEOM.cosTab[tickMod];
  excite();
  if (input == FieldInput::Nearest) sampleField();

  bool latchEnabled = (config.latchMode != LATCH_OFF);
  bool latchMem = (latchEnabled && config.latchMode != LATCH_BLANK);
  double learningRate = config.learningRate;
  double interval = config.interval;
  double minAmp = config.minAmp;
  size_t nDev = devices.size();

  // Phase 1: Parallel propose across all devices (reads only old spectrum)
  pool_.parallelFor(nDev, 128, [&](size_t s, size_t e) {
    for (size_t i = s; i < e; i++) {
      proposeDevice(devices[i], time, cosNow);
    }
  });

  // Phase 2: Parallel join for all wires (lower ID owns wire) & free-port swap
  pool_.parallelFor(nDev, 128, [&](size_t s, size_t e) {
    for (size_t i = s; i < e; i++) {
      Device* d = devices[i];
      for (int pi = 0; pi < d->arity; pi++) {
        Port& p = d->ports[pi];
        if (p.broken) continue;
        Port* q = p.peer;
        if (!q) {
          std::swap(p.spectrum, p.proposal);
        } else if (d->id < q->deviceId) {
          double v = combineJoin(p.proposal, q->proposal, p.spectrum, q->spectrum, cosNow, time);
          p.value = q->value = v;
          double mean = (p.predicted + q->predicted) * 0.5;
          p.target = q->target = mean;
          p.error = mean - p.predicted;
          q->error = mean - q->predicted;
        }
      }
    }
  });

  // Phase 3: Parallel writeMemory / learn + awake + free-port sampling
  pool_.parallelFor(nDev, 128, [&](size_t s, size_t e) {
    for (size_t i = s; i < e; i++) {
      Device* d = devices[i];
      if (d->kind == KIND_LATCH) {
        if (latchMem) writeMemory(d, tick);
      } else if (learningRate > 0.0) {
        double ga = 0.0, gb = 0.0, norm = 1.0;
        for (int pi = 0; pi < d->arity; pi++) {
          const Port& p = d->ports[pi];
          if (!p.peer || p.broken) continue;
          ga += p.error * p.da;
          gb += p.error * p.db;
          norm += p.da * p.da + p.db * p.db;
        }
        if (ga != 0.0) { d->deltaA = learningRate * ga / norm; d->a += d->deltaA; }
        if (gb != 0.0) { d->deltaB = learningRate * gb / norm; d->b += d->deltaB; }
      }
      for (int pi = 0; pi < d->arity; pi++) {
        Port& p = d->ports[pi];
        if (p.broken) continue;
        const Spectrum& sp = p.spectrum;
        bool isAwake = false;
        for (int k = 0; k < sp.size; k++) {
          if (sp.amp[sp.order[k]] >= ACTIVITY_FLOOR) { isAwake = true; break; }
        }
        p.awake = isAwake;
        if (isAwake && !p.peer) {
          p.value = sampleSpectrum(sp, time, cosNow);
        } else if (!isAwake) {
          p.value = 0.0;
        }
      }
    }
  });

  // Phase 4: Deterministic MAV integration, quietCheck, spawn & break collection
  static const int LATCH_ORDER[14] = {13, 14, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
  static const int REG_ORDER[12]   = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12};
  static const Kind FREQ_KIND[15]  = {
    KIND_LINEAR, KIND_LINEAR, KIND_LINEAR, KIND_LINEAR, KIND_LINEAR,
    KIND_SUM, KIND_SUM, KIND_SUM, KIND_SUM,
    KIND_MIX, KIND_MIX, KIND_MIX, KIND_MIX,
    KIND_LATCH, KIND_LATCH
  };

  quietCheck.clear();
  std::vector<Port*> broken;
  double power = 0.0;
  const int* orderArr = latchEnabled ? LATCH_ORDER : REG_ORDER;
  int orderLen = latchEnabled ? 14 : 12;

  for (size_t di = 0; di < nDev; di++) {
    Device* d = devices[di];
    bool alive = false;
    double limit = d->limit;
    for (int pi = 0; pi < d->arity; pi++) {
      Port& p = d->ports[pi];
      if (p.broken) continue;
      if (p.peer && p.deviceId < p.peer->deviceId) {
        if (!p.awake) quietCheck.push_back(&p);
        else if (p.quiet) p.quiet = p.peer->quiet = 0;
      }
      if (config.mavRetention != 1.0) p.mav *= config.mavRetention;
      if (!p.awake && p.mav <= limit) {
        p.recordSample(0.0);
        alive = true;
        continue;
      }
      double value = p.awake ? p.value : 0.0;
      if (p.awake) d->lastActive = tick;
      p.recordSample(value);
      double before = p.mav;
      p.mav += std::abs(value) / SIGNAL_HZ;
      if (interval > 0.0 && p.mav > before && before < limit) {
        int crossed = static_cast<int>(std::floor(std::min(p.mav, limit) / interval))
                    - static_cast<int>(std::floor(before / interval));
        if (crossed > 0) {
          int candFreq[14];
          Kind candKind[14];
          double candPhase[14];
          int candCount = 0;
          uint16_t mask = p.spectrum.mask;
          for (int k = 0; k < orderLen; k++) {
            int f = orderArr[k];
            if ((mask & (1u << f)) && p.spectrum.amp[f] > 0.0 && p.spectrum.amp[f] >= minAmp) {
              candFreq[candCount] = f;
              candKind[candCount] = FREQ_KIND[f];
              candPhase[candCount] = p.spectrum.phase[f];
              candCount++;
            }
          }
          if (candCount > 0) {
            int reps = std::min(crossed, 4);
            for (int k = 0; k < reps; k++) {
              if (spawnPort(&p, candFreq, candKind, candPhase, candCount) == 0) break;
            }
          }
        }
      }
      if (p.mav > limit) broken.push_back(&p);
      else { alive = true; power += std::abs(value); }
    }
    d->hasPort = alive;
  }

  for (Port* p : broken) {
    topologyVersion++;
    p->broken = true;
    p->awake = false;
    p->limitAtBreak = p->owner->limit;
    p->spectrum.clear();
    p->value = 0.0;
    if (p->peer) { p->peer->peer = nullptr; p->peer->quiet = 0; }
    p->quiet = 0;
    p->peer = nullptr;
    emit("break", p);
  }
  return power;
}

void World::releaseQuiet() {
  int limit = static_cast<int>(std::llround(config.quiet * 30.0));
  if (!limit) return;
  for (Port* p : quietCheck) {
    Device* d = p->owner;
    if (!p->peer || d->id >= p->peer->deviceId) continue;
    Port* q = p->peer;
    q->quiet = ++p->quiet;
    if (p->quiet < limit) continue;
    p->peer = q->peer = nullptr;
    topologyVersion++;
    p->quiet = q->quiet = 0;
    int until = tick + 1 + static_cast<int>(std::llround(30.0 * config.cooldown));
    p->setCooldown(q, until);
    q->setCooldown(p, until);
    Device* b = q->owner;
    int dir = toward(b, d);
    recoil(d, dir, config.kick);
    recoil(b, dir ^ 2, config.kick);
    Event ex;
    ex.other = b->id;
    ex.dx = AXIS_X[dir];
    ex.dy = AXIS_Y[dir];
    ex.x = (p->x + q->x) * 0.5;
    ex.y = (p->y + q->y) * 0.5;
    emit("release", p, &ex);
  }
}

void World::distribute(const std::vector<Device*>& dead) {
  static const int CARD[4][2] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}};
  for (Device* d : dead) {
    double remaining = 0.0;
    for (int i = 0; i < d->arity; i++) {
      if (!d->ports[i].broken) remaining += std::max(0.0, d->limit - d->ports[i].mav);
    }
    Device* nbrs[4];
    int nCount = 0;
    for (int k = 0; k < 4; k++) {
      Device* q = grid.atCell(d->col + CARD[k][0], d->row + CARD[k][1]);
      if (q) nbrs[nCount++] = q;
    }
    double shared = nCount ? remaining : 0.0;
    Event ex;
    ex.x = d->x; ex.y = d->y;
    ex.remaining = remaining; ex.shared = shared;
    for (int k = 0; k < nCount; k++) {
      Device* q = nbrs[k];
      double amount = remaining / nCount;
      int intact = 0;
      for (int i = 0; i < q->arity; i++) if (!q->ports[i].broken) intact++;
      q->received += amount;
      q->bonus += amount / intact;
      q->limit += amount / intact;
      ex.recipients.push_back({q->id, q->x, q->y, amount});
    }
    stats.shared += shared;
    stats.wasted += remaining - shared;
    emit("burst", &d->ports[0], &ex);
    destroyDevice(d);
  }
}

void World::step(FieldInput input) {
  tick++;
  physicsStep();
  double amplitude = signalStep(input);
  releaseQuiet();

  int silence = static_cast<int>(std::llround(config.burstSeconds * 30.0));
  std::vector<Device*> dead;
  size_t keep = 0;
  for (size_t i = 0; i < devices.size(); i++) {
    Device* d = devices[i];
    if (!d->hasPort) {
      grid.remove(d);
      emit("gone", &d->ports[0]);
      destroyDevice(d);
      continue;
    }
    if (silence > 0 && d->lastActive >= 0 && tick - d->lastActive >= silence) {
      topologyVersion++;
      for (int pi = 0; pi < d->arity; pi++) {
        Port& p = d->ports[pi];
        if (p.peer) { p.quiet = p.peer->quiet = 0; p.peer->peer = nullptr; p.peer = nullptr; }
      }
      grid.remove(d);
      dead.push_back(d);
    } else {
      devices[keep++] = d;
    }
  }
  devices.resize(keep);
  if (!dead.empty()) distribute(dead);

  for (Device* b : births) devices.push_back(b);
  births.clear();
  finishStep(amplitude);
}

void World::finishStep(double amplitude) {
  history.push_back(amplitude);
  if (history.size() > 180) history.erase(history.begin());

  while (!bursts.empty() && bursts.back().tick <= tick - 24) bursts.pop_back();
  while (firstRecent < recentBirths.size() && recentBirths[firstRecent].tick <= tick - 300) firstRecent++;
  if (firstRecent > 0 && (firstRecent == recentBirths.size() || (firstRecent >= 512 && firstRecent * 2 >= recentBirths.size()))) {
    recentBirths.erase(recentBirths.begin(), recentBirths.begin() + firstRecent);
    firstRecent = 0;
  }

  if (config.jitterPercent > 0.0 && config.jitterSeconds > 0.0 && tick >= nextJitter) adjust();
}

void World::pack(const std::string& mode, uint32_t selectedId, PackResult& out) const {
  int count = static_cast<int>(devices.size());
  out.count = count;
  out.edges = 0;
  out.active = 0;
  out.selected = nullptr;
  for (int i = 0; i < 4; i++) out.counts[i] = 0;
  for (int i = 0; i < 3; i++) out.memoryCounts[i] = 0;

  out.data.resize(static_cast<size_t>(count) * 14);
  bool tones = (mode == "frequency" || mode == "amplitude");
  bool isWear = (mode == "wear");
  bool isField = (mode == "field");
  if (isField) {
    out.field.assign(static_cast<size_t>(count) * 4, 0.0f);
    out.nearest.assign(static_cast<size_t>(count) * 4, 0u);
  } else {
    out.field.clear();
    out.nearest.clear();
  }

  uint32_t* data = out.data.data();
  for (int di = 0; di < count; di++) {
    Device* d = devices[di];
    size_t off = static_cast<size_t>(di) * 14;
    uint32_t flags = static_cast<uint32_t>(d->kind)
                   | (static_cast<uint32_t>(d->heading) << 2)
                   | (d->pinned ? 256u : 0u)
                   | (d->forward ? 512u : 0u)
                   | (d->turn ? 1024u : 0u);
    out.counts[d->kind]++;
    if (d->kind == KIND_LATCH) {
      flags |= static_cast<uint32_t>(d->level + 1) << 28;
      out.memoryCounts[d->level + 1]++;
    }
    if (d->id == selectedId) out.selected = d;
    data[off + 4] = data[off + 5] = data[off + 6] = data[off + 13] = 0;
    for (int pi = 0; pi < d->arity; pi++) {
      const Port& p = d->ports[pi];
      if (isField && !p.broken && !p.peer) {
        size_t fi = static_cast<size_t>(di) * 4 + pi;
        out.field[fi] = static_cast<float>(p.fieldPeak);
        out.nearest[fi] = p.fieldId;
      }
      if (p.broken) flags |= 1u << (12 + pi);
      if (p.awake) { out.active++; flags |= 1u << (16 + pi); }
      if (p.peer && d->id < p.peer->deviceId) {
        data[off + (pi == 3 ? 13 : 4 + pi)] = p.peer->deviceId;
        flags |= static_cast<uint32_t>(p.peer->index) << (20 + 2 * pi);
        out.edges++;
      }
    }
    data[off] = d->id;
    data[off + 1] = static_cast<uint32_t>(d->col);
    data[off + 2] = static_cast<uint32_t>(d->row);
    data[off + 3] = flags;
    data[off + 7] = static_cast<uint32_t>(d->born);
    data[off + 8] = d->rootId;
    data[off + 9] = static_cast<uint32_t>(d->generation);
    if (tones) {
      int hz = -1;
      double amp = 0.0;
      for (int pi = 0; pi < d->arity; pi++) {
        const Port& p = d->ports[pi];
        if (p.broken || !p.awake) continue;
        for (int k = 0; k < p.spectrum.size; k++) {
          int f = p.spectrum.order[k];
          double a = p.spectrum.amp[f];
          if (a > amp || (a == amp && a > 0.0 && f < hz)) { amp = a; hz = f; }
        }
      }
      data[off + 10] = static_cast<uint32_t>(hz + 1);
      float af = static_cast<float>(amp);
      std::memcpy(&data[off + 11], &af, sizeof(float));
    }
    if (isWear) {
      double wv = 0.0;
      bool anyBrk = false;
      for (int pi = 0; pi < d->arity; pi++) {
        if (d->ports[pi].broken) { anyBrk = true; break; }
        if (d->ports[pi].mav > wv) wv = d->ports[pi].mav;
      }
      float wf = anyBrk ? 1.0f : static_cast<float>(std::min(1.0, wv / d->limit));
      std::memcpy(&data[off + 12], &wf, sizeof(float));
    }
  }

  out.heat.clear();
  if (mode == "heat") {
    std::unordered_map<uint64_t, int> bins;
    for (size_t i = firstRecent; i < recentBirths.size(); i++) {
      uint64_t key = static_cast<uint64_t>(recentBirths[i].row) * static_cast<uint64_t>(GRID_SIDE)
                   + static_cast<uint64_t>(recentBirths[i].col);
      bins[key]++;
    }
    out.heat.reserve(bins.size() * 3);
    for (const auto& kv : bins) {
      out.heat.push_back((static_cast<double>(kv.first % GRID_SIDE) + 0.5) * STEP);
      out.heat.push_back((static_cast<double>(kv.first / GRID_SIDE) + 0.5) * STEP);
      out.heat.push_back(static_cast<double>(kv.second));
    }
  }
}

void World::buildStress(int targetCount, uint32_t seed) {
  Config pcfg = config;
  pcfg.demo = false;
  pcfg.seed = seed;
  pcfg.count = 42;
  World patch(pcfg, 1);
  while (static_cast<int>(patch.devices.size()) < 1700 && patch.tick < 560) patch.step();
  if (patch.devices.size() < 500) throw std::runtime_error("Patch failed to grow");

  int64_t x0 = INT64_MAX, x1 = INT64_MIN, y0 = INT64_MAX, y1 = INT64_MIN;
  for (Device* d : patch.devices) {
    if (d->col < x0) x0 = d->col;
    if (d->col > x1) x1 = d->col;
    if (d->row < y0) y0 = d->row;
    if (d->row > y1) y1 = d->row;
  }
  int64_t pw = x1 - x0 + 2, ph = y1 - y0 + 2;
  int tiles = (targetCount + static_cast<int>(patch.devices.size()) - 1) / static_cast<int>(patch.devices.size());
  int cols = static_cast<int>(std::ceil(std::sqrt(static_cast<double>(tiles))));
  int rows = (tiles + cols - 1) / cols;

  config = patch.config;
  initial.count = base.count = config.count = targetCount;
  tick = patch.tick;
  nextJitter = patch.nextJitter;

  for (int c = 0; c < tiles; c++) {
    std::unordered_map<Device*, Device*> mapping;
    mapping.reserve(patch.devices.size());
    int64_t dx = (c % cols) * pw - (cols * pw) / 2 - x0;
    int64_t dy = (c / cols) * ph - (rows * ph) / 2 - y0;
    for (Device* d : patch.devices) {
      if (static_cast<int>(devices.size()) >= targetCount) break;
      double wx = width * 0.5 + (d->col + dx + 0.5) * STEP;
      double wy = height * 0.5 + (d->row + dy + 0.5) * STEP;
      Device* r = make(d->kind, wx, wy, true, d->phase);
      r->angle = d->angle;
      grid.set(r, r->x, r->y, r->angle);
      positionPorts(r);
      r->frequency = d->frequency; r->a = d->a; r->b = d->b;
      r->level = d->level; r->memory = d->memory; r->held = d->held;
      r->firstSign = d->firstSign; r->firstAt = d->firstAt;
      r->excitation = d->excitation; r->readLevel = d->readLevel;
      r->walk = d->walk; r->pull = d->pull; r->spin = d->spin;
      r->kickDir = d->kickDir; r->kickCredit = d->kickCredit;
      r->lastActive = d->lastActive; r->received = d->received;
      r->limit = d->limit; r->bonus = d->bonus; r->born = d->born;
      r->generation = d->generation;
      for (int i = 0; i < d->arity; i++) {
        Port& p = d->ports[i];
        Port& q = r->ports[i];
        q.spectrum.copyFrom(p.spectrum);
        q.proposal.copyFrom(p.proposal);
        q.quiet = p.quiet; q.broken = p.broken; q.awake = p.awake;
        q.mav = p.mav; q.value = p.value; q.samples = p.samples;
      }
      mapping[d] = r;
    }
    for (const auto& kv : mapping) {
      Device* d = kv.first;
      Device* r = kv.second;
      for (int i = 0; i < d->arity; i++) {
        Port& p = d->ports[i];
        if (!p.peer) continue;
        auto it = mapping.find(p.peer->owner);
        if (it == mapping.end()) continue;
        r->ports[i].peer = &it->second->ports[p.peer->index];
      }
    }
  }
  topologyVersion = 1;
}

} // namespace sw
