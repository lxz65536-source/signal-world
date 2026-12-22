#pragma once
#include <cstdint>
#include <cmath>
#include <vector>
#include <deque>
#include <unordered_map>
#include <string>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <atomic>
#include <functional>

namespace sw {

constexpr double STEP = 48.0;
constexpr double PI = 3.14159265358979323846;
constexpr double TAU = 2.0 * PI;
constexpr double TURN_UNIT = PI * 0.5;
constexpr int64_t GRID_SIDE = (1LL << 26);
constexpr int TILE_SIDE = 64;
constexpr int64_t TILE_STRIDE = GRID_SIDE / TILE_SIDE;
constexpr int SIGNAL_HZ = 30;
constexpr int TRACE_LEN = 90;
constexpr double ACTIVITY_FLOOR = 8e-4;
constexpr double LATCH_BARRIER = 0.31;
constexpr double LATCH_MATURE = 0.75;
constexpr int LATCH_HOLD = 3;
constexpr double LATCH_STRENGTH = 0.65;

enum Kind : uint8_t {
  KIND_LINEAR = 0,
  KIND_SUM = 1,
  KIND_MIX = 2,
  KIND_LATCH = 3
};

enum LatchMode : uint8_t {
  LATCH_ON = 0,
  LATCH_BLANK = 1,
  LATCH_OFF = 2
};

struct Config {
  uint32_t seed = 173;
  bool demo = false; // false = random, true = demo
  int count = 42;
  double learningRate = 0.1;
  double burstSeconds = 0.5;
  double quiet = 4.0;
  double kick = 140.0;
  double cooldown = 2.0;
  double motion = 1.0;
  double cutoff = 6.0;
  double attraction = 88.0;
  double interval = 10.0;
  double minAmp = 0.2;
  double threshold = 30.0;
  double jitterSeconds = 10.0;
  double jitterPercent = 5.0;
  LatchMode latchMode = LATCH_ON;
  double noise = 1e-4;
  // Fraction of accumulated port load retained per tick. Legacy wear is
  // permanent (1). Values below 1 model dissipative load, not port repair.
  double mavRetention = 1.0;
};

struct Stats {
  int64_t birth = 0;
  int64_t brk = 0;
  int64_t pulse = 0;
  int64_t gone = 0;
  int64_t blocked = 0;
  int64_t release = 0;
  int64_t burst = 0;
  double shared = 0.0;
  double wasted = 0.0;
};

struct Spectrum {
  uint8_t order[15];
  uint8_t size = 0;
  int8_t axis = 0;
  uint16_t mask = 0;
  bool nonpositive = false;
  double amp[15];
  double phase[15];

  inline void clear() {
    size = 0;
    axis = 0;
    mask = 0;
    nonpositive = false;
  }
  inline bool has(int f) const {
    return f >= 0 && f < 15 && (mask & (1u << f)) != 0;
  }
  inline void put(int f, double a, double p) {
    axis = 0;
    uint16_t bit = static_cast<uint16_t>(1u << f);
    if (!(mask & bit)) {
      order[size++] = static_cast<uint8_t>(f);
      mask |= bit;
    }
    amp[f] = a;
    phase[f] = p;
  }
  inline void set(int f, double a, double p) {
    if (!(a > 0.0)) nonpositive = true;
    put(f, a, p);
  }
  inline bool del(int f) {
    if (!has(f)) return false;
    int i = 0;
    while (order[i] != f) i++;
    size--;
    for (; i < size; i++) order[i] = order[i + 1];
    mask ^= static_cast<uint16_t>(1u << f);
    return true;
  }
  inline void copyFrom(const Spectrum& s) {
    size = s.size;
    axis = s.axis;
    mask = s.mask;
    nonpositive = s.nonpositive;
    for (int i = 0; i < size; i++) {
      int f = s.order[i];
      order[i] = static_cast<uint8_t>(f);
      amp[f] = s.amp[f];
      phase[f] = s.phase[f];
    }
  }
};

struct Device;
struct Port;
struct Tile;

struct CooldownEntry {
  Port* peer;
  int until;
};

struct Port {
  Device* owner = nullptr;
  uint32_t deviceId = 0;
  uint8_t index = 0;
  double angle = 0.0;
  Port* peer = nullptr;
  bool awake = false;
  bool broken = false;
  double x = 0.0, y = 0.0;
  double nx = 0.0, ny = 0.0;
  int quiet = 0;
  double mav = 0.0;
  double value = 0.0;
  double predicted = 0.0;
  double target = 0.0;
  double error = 0.0;
  double da = 0.0, db = 0.0;
  double limitAtBreak = 0.0;
  uint32_t fieldId = 0;
  double fieldDs = 0.0;
  double fieldPeak = 0.0;
  int samples = 0;
  double* trace = nullptr; // lazily allocated 90 doubles
  std::vector<CooldownEntry> cooldowns;
  Spectrum spectrum;
  Spectrum proposal;

  inline int getCooldown(Port* q) const {
    for (const auto& e : cooldowns) {
      if (e.peer == q) return e.until;
    }
    return -1;
  }
  inline void setCooldown(Port* q, int until) {
    for (auto& e : cooldowns) {
      if (e.peer == q) { e.until = until; return; }
    }
    cooldowns.push_back({q, until});
  }
  inline void recordSample(double v) {
    if (!trace && v != 0.0) {
      trace = new double[TRACE_LEN]();
    }
    if (trace) trace[samples % TRACE_LEN] = v;
    samples++;
  }
};

struct ContactItem {
  Port* p;
  Port* q;
  double ds;
  uint32_t revision;
};

struct NeighborCache {
  std::vector<ContactItem> list;
  uint32_t revision = 0;
  uint8_t mask = 0;
  int64_t col = -1, row = -1;
  double angle = -1.0;
  bool dirty = true;
};

struct OriginInfo {
  bool valid = false;
  uint32_t id = 0;
  uint8_t port = 0;
  int frequency = 0;
  double phase = 0.0;
  int8_t parentSign = 0;
  bool hasParentSign = false;
};

struct Device {
  uint32_t id = 0;
  double x = 0.0, y = 0.0;
  Kind kind = KIND_LINEAR;
  uint8_t arity = 2;
  double r = 22.0;
  double angle = 0.0;
  uint8_t heading = 0;
  bool pinned = false;
  double walk = 0.0, spin = 0.0;
  int pull = 0;
  Device* pullToward = nullptr;
  int8_t kickDir = -1;
  double kickCredit = 0.0;
  double phase = 0.0;
  int frequency = 1;
  double a = 0.0, b = 0.0;
  bool forward = false, turn = false;
  uint8_t available = 0;
  NeighborCache* neighbors = nullptr;
  Port* pickPort = nullptr;
  double pickPeak = 0.0;
  bool hasPort = true;
  double deltaA = 0.0, deltaB = 0.0;
  Tile* page = nullptr;
  int64_t col = 0, row = 0;
  OriginInfo origin;
  bool example = false, manual = false;
  double limit = 30.0;
  int born = 0;
  int lastActive = -1;
  double bonus = 0.0, received = 0.0;
  uint32_t rootId = 0;
  int generation = 0;
  double memory = 0.0;
  int8_t level = 0;
  int held = 0;
  double excitation = 0.0;
  int8_t readLevel = 0;
  int8_t firstSign = 0;
  int firstAt = 0;
  Port ports[4];
};

struct Tile {
  uint8_t cells[4096];
  Device* near[4096];
  uint16_t size = 0;
  uint64_t key = 0;
};

struct Recipient {
  uint32_t id;
  double x, y, amount;
};

struct Event {
  int tick = 0;
  std::string type;
  uint32_t id = 0;
  uint8_t port = 0;
  double x = 0.0, y = 0.0;
  uint32_t other = 0;
  uint32_t child = 0;
  Kind kind = KIND_LINEAR;
  int frequency = 0;
  double dx = 0.0, dy = 0.0;
  double remaining = 0.0, shared = 0.0;
  std::vector<Recipient> recipients;
};

struct Action {
  int tick = 0;
  std::string type;
  uint32_t id = 0;
  uint8_t port = 0;
  uint32_t other = 0;
  uint8_t target = 0;
  double x = 0.0, y = 0.0;
  Kind kind = KIND_LINEAR;
  std::string key;
  double value = 0.0;
  bool pin = false;
};

struct Mulberry32 {
  uint32_t state = 0;
  Mulberry32(uint32_t s = 0) : state(s) {}
  inline double next() {
    state += 0x6D2B79F5u;
    uint32_t t = (state ^ (state >> 15)) * (1u | state);
    t ^= t + ((t ^ (t >> 7)) * (61u | t));
    return static_cast<double>(t ^ (t >> 14)) / 4294967296.0;
  }
};

class ThreadPool {
public:
  explicit ThreadPool(int numThreads = 0);
  ~ThreadPool();
  void parallelFor(size_t count, size_t minChunk, const std::function<void(size_t, size_t)>& fn);
  int size() const { return static_cast<int>(workers_.size()) + 1; }
private:
  std::vector<std::thread> workers_;
  std::mutex mtx_;
  std::condition_variable cvStart_;
  std::condition_variable cvDone_;
  std::function<void(size_t, size_t)> task_;
  size_t total_ = 0;
  size_t chunk_ = 1;
  std::atomic<size_t> nextIdx_{0};
  int activeWorkers_ = 0;
  uint64_t generation_ = 0;
  bool stop_ = false;
};

class Grid {
public:
  ~Grid();
  size_t bytes() const { return tiles_.size() * 4096; }
  static inline uint64_t tileKey(int64_t i, int64_t j) {
    return (static_cast<uint64_t>(j >> 6) * static_cast<uint64_t>(TILE_STRIDE)) + static_cast<uint64_t>(i >> 6);
  }
  uint8_t code(int64_t i, int64_t j) const;
  Device* atCell(int64_t i, int64_t j) const;
  Device* at(double x, double y) const;
  inline Device* neighbor(const Device* d, int64_t dx, int64_t dy) const {
    int64_t i = d->col + dx, j = d->row + dy;
    if (!(((i ^ d->col) | (j ^ d->row)) & ~63LL)) {
      int offset = static_cast<int>(((j & 63) << 6) + (i & 63));
      return d->page->near[offset];
    }
    return atCell(i, j);
  }
  bool free(double x, double y, double gap = STEP) const;
  bool set(Device* d, double x, double y, double angle);
  void remove(Device* d);
private:
  std::unordered_map<uint64_t, Tile*> tiles_;
};

struct PackResult {
  std::vector<uint32_t> data; // count * 14 uint32s
  std::vector<float> field;   // optional: count * 4
  std::vector<uint32_t> nearest; // optional: count * 4
  std::vector<double> heat;   // optional: bins * 3
  int count = 0;
  int edges = 0;
  int active = 0;
  int counts[4] = {0, 0, 0, 0};
  int memoryCounts[3] = {0, 0, 0};
  Device* selected = nullptr;
};

// In supplied mode the caller fills every intact, unwired port's proposal
// before each step. Wired calculation, sampling and failure still run here.
enum class FieldInput { Nearest, Supplied };

class World {
public:
  explicit World(const Config& cfg, int threads = 0);
  ~World();

  Config initial;
  Config config;
  Config base;
  Config raw;
  Stats stats;
  Grid grid;
  int tick = 0;
  uint32_t serial = 0;
  int topologyVersion = 0;
  int nextJitter = 0;
  int jitterCount = 0;
  double width = STEP * GRID_SIDE;
  double height = STEP * GRID_SIDE;
  double frameWidth = 1200.0;
  double frameHeight = 820.0;

  std::vector<Device*> devices;
  std::vector<Device*> births;
  std::vector<double> history;
  std::vector<Action> actions;
  std::vector<Port*> pendingNoise;
  std::vector<Port*> quietCheck;

  // Bounded event logs
  std::vector<Event> logBuf;
  int logHead = 0;
  int logSize = 0;
  std::deque<Event> burstLog;
  std::deque<Event> bursts;
  struct BirthRec { int tick; int64_t col; int64_t row; };
  std::vector<BirthRec> recentBirths;
  size_t firstRecent = 0;

  // Public operations
  Device* make(Kind kind, double x, double y, bool hasPhase = false, double phaseVal = 0.0,
               bool pushToBirths = false, int heading = -1);
  bool connect(Port* p, Port* q);
  bool edit(const Action& a);
  void step(FieldInput input = FieldInput::Nearest);
  Device* get(uint32_t id) const;
  void setValue(const std::string& key, double value);
  std::vector<Event> recentEvents(int limit) const;
  void pack(const std::string& mode, uint32_t selectedId, PackResult& out) const;
  void buildStress(int targetCount, uint32_t seed);

private:
  friend class PhaseSheet;
  Mulberry32 rng_;
  Mulberry32 paramRng_;
  Mulberry32 noiseRng_;
  std::deque<Device> storage_;
  std::vector<Device*> freeList_;
  ThreadPool pool_;

  // Physics stencil
  double searchRadius_ = -1.0;
  std::vector<int> stencilFlat_;
  int stencilMargin_ = 0;
  std::vector<ContactItem> bindList_;
  std::vector<ContactItem> pullList_;

  // Helpers
  void circuits(int n);
  void emit(const std::string& type, const Port* p, const Event* extra = nullptr);
  void adjust();
  void physicsStep();
  void updateNeighbors(Device* d, uint8_t mask, bool allDirty);
  void collectNeighbors(Device* a, double r2);
  void attractPorts();
  void moveDevice(Device* d);
  void excite();
  void sampleField();
  double signalStep(FieldInput input);
  void finishStep(double amplitude);
  void proposeDevice(Device* d, double time, const double* cosNow);
  void releaseQuiet();
  void distribute(const std::vector<Device*>& dead);
  int spawnPort(Port* p, const int* candFreq, const Kind* candKind, const double* candPhase, int candCount);
  void destroyDevice(Device* d);
};

} // namespace sw
