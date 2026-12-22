// Zero-import-library Node-API (N-API) binding for Windows (works in both node.exe and electron.exe).
// All napi_* functions are resolved at module load time from GetModuleHandleA(NULL).
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#undef near
#undef far
#include <node_api.h>
#include "engine.hpp"
#include "phase.hpp"
#include "predictive.hpp"
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace {

// Dynamic N-API function table
#define NAPI_FNS(X) \
  X(napi_define_properties) \
  X(napi_create_function) \
  X(napi_get_cb_info) \
  X(napi_create_external) \
  X(napi_get_value_external) \
  X(napi_create_object) \
  X(napi_create_array_with_length) \
  X(napi_set_element) \
  X(napi_set_named_property) \
  X(napi_get_named_property) \
  X(napi_is_array) \
  X(napi_get_array_length) \
  X(napi_get_element) \
  X(napi_has_named_property) \
  X(napi_typeof) \
  X(napi_get_value_double) \
  X(napi_get_value_int32) \
  X(napi_get_value_uint32) \
  X(napi_get_value_bool) \
  X(napi_get_value_string_utf8) \
  X(napi_create_double) \
  X(napi_create_int32) \
  X(napi_create_uint32) \
  X(napi_create_int64) \
  X(napi_create_string_utf8) \
  X(napi_get_boolean) \
  X(napi_get_null) \
  X(napi_get_undefined) \
  X(napi_create_arraybuffer) \
  X(napi_create_typedarray) \
  X(napi_throw_error)

#define DECLARE_FN(name) static decltype(&::name) p_##name = nullptr;
NAPI_FNS(DECLARE_FN)
#undef DECLARE_FN

static bool loadNapi() {
  HMODULE host = GetModuleHandleA(NULL);
  if (!host) return false;
#define LOAD_FN(name) \
  p_##name = reinterpret_cast<decltype(&::name)>(GetProcAddress(host, #name)); \
  if (!p_##name) return false;
  NAPI_FNS(LOAD_FN)
#undef LOAD_FN
  return true;
}

static const char* kindName(sw::Kind k) {
  switch (k) {
    case sw::KIND_LINEAR: return "linear";
    case sw::KIND_SUM: return "sum";
    case sw::KIND_MIX: return "mix";
    case sw::KIND_LATCH: return "latch";
  }
  return "linear";
}

static sw::Kind parseKind(const std::string& s) {
  if (s == "sum") return sw::KIND_SUM;
  if (s == "mix") return sw::KIND_MIX;
  if (s == "latch") return sw::KIND_LATCH;
  return sw::KIND_LINEAR;
}

static const char* latchModeName(sw::LatchMode m) {
  switch (m) {
    case sw::LATCH_ON: return "on";
    case sw::LATCH_BLANK: return "blank";
    case sw::LATCH_OFF: return "off";
  }
  return "on";
}

static sw::LatchMode parseLatchMode(const std::string& s) {
  if (s == "blank") return sw::LATCH_BLANK;
  if (s == "off") return sw::LATCH_OFF;
  return sw::LATCH_ON;
}

static std::string getStr(napi_env env, napi_value val) {
  size_t len = 0;
  p_napi_get_value_string_utf8(env, val, nullptr, 0, &len);
  std::string out(len, '\0');
  if (len > 0) p_napi_get_value_string_utf8(env, val, &out[0], len + 1, &len);
  return out;
}

static bool hasProp(napi_env env, napi_value obj, const char* key) {
  bool has = false;
  p_napi_has_named_property(env, obj, key, &has);
  if (!has) return false;
  napi_value v;
  p_napi_get_named_property(env, obj, key, &v);
  napi_valuetype t;
  p_napi_typeof(env, v, &t);
  return t != napi_undefined && t != napi_null;
}

static double getNumProp(napi_env env, napi_value obj, const char* key, double def) {
  if (!hasProp(env, obj, key)) return def;
  napi_value v;
  p_napi_get_named_property(env, obj, key, &v);
  double out = def;
  p_napi_get_value_double(env, v, &out);
  return out;
}

static bool getBoolProp(napi_env env, napi_value obj, const char* key, bool def) {
  if (!hasProp(env, obj, key)) return def;
  napi_value v;
  p_napi_get_named_property(env, obj, key, &v);
  bool out = def;
  p_napi_get_value_bool(env, v, &out);
  return out;
}

static std::string getStrProp(napi_env env, napi_value obj, const char* key, const char* def) {
  if (!hasProp(env, obj, key)) return def;
  napi_value v;
  p_napi_get_named_property(env, obj, key, &v);
  return getStr(env, v);
}

static void setDouble(napi_env env, napi_value obj, const char* k, double v) {
  napi_value nv; p_napi_create_double(env, v, &nv);
  p_napi_set_named_property(env, obj, k, nv);
}
static void setInt(napi_env env, napi_value obj, const char* k, int32_t v) {
  napi_value nv; p_napi_create_int32(env, v, &nv);
  p_napi_set_named_property(env, obj, k, nv);
}
static void setUint(napi_env env, napi_value obj, const char* k, uint32_t v) {
  napi_value nv; p_napi_create_uint32(env, v, &nv);
  p_napi_set_named_property(env, obj, k, nv);
}
static void setBool(napi_env env, napi_value obj, const char* k, bool v) {
  napi_value nv; p_napi_get_boolean(env, v, &nv);
  p_napi_set_named_property(env, obj, k, nv);
}
static void setStr(napi_env env, napi_value obj, const char* k, const char* s) {
  napi_value nv; p_napi_create_string_utf8(env, s, NAPI_AUTO_LENGTH, &nv);
  p_napi_set_named_property(env, obj, k, nv);
}

static napi_value configToJs(napi_env env, const sw::Config& c) {
  napi_value o; p_napi_create_object(env, &o);
  setUint(env, o, "seed", c.seed);
  setStr(env, o, "scenario", c.demo ? "demo" : "random");
  setInt(env, o, "count", c.count);
  setDouble(env, o, "learningRate", c.learningRate);
  setDouble(env, o, "burstSeconds", c.burstSeconds);
  setDouble(env, o, "quiet", c.quiet);
  setDouble(env, o, "kick", c.kick);
  setDouble(env, o, "cooldown", c.cooldown);
  setDouble(env, o, "motion", c.motion);
  setDouble(env, o, "cutoff", c.cutoff);
  setDouble(env, o, "attraction", c.attraction);
  setDouble(env, o, "interval", c.interval);
  setDouble(env, o, "minAmp", c.minAmp);
  setDouble(env, o, "threshold", c.threshold);
  setDouble(env, o, "jitterSeconds", c.jitterSeconds);
  setDouble(env, o, "jitterPercent", c.jitterPercent);
  setStr(env, o, "latchMode", latchModeName(c.latchMode));
  setDouble(env, o, "noise", c.noise);
  return o;
}

static sw::Config jsToConfig(napi_env env, napi_value o) {
  sw::Config c;
  napi_valuetype t;
  p_napi_typeof(env, o, &t);
  if (t != napi_object) return c;
  c.seed = static_cast<uint32_t>(getNumProp(env, o, "seed", c.seed));
  c.demo = getStrProp(env, o, "scenario", "random") == "demo";
  c.count = static_cast<int>(getNumProp(env, o, "count", c.count));
  c.learningRate = getNumProp(env, o, "learningRate", c.learningRate);
  c.burstSeconds = getNumProp(env, o, "burstSeconds", c.burstSeconds);
  c.quiet = getNumProp(env, o, "quiet", c.quiet);
  c.kick = getNumProp(env, o, "kick", c.kick);
  c.cooldown = getNumProp(env, o, "cooldown", c.cooldown);
  c.motion = getNumProp(env, o, "motion", c.motion);
  c.cutoff = getNumProp(env, o, "cutoff", c.cutoff);
  c.attraction = getNumProp(env, o, "attraction", c.attraction);
  c.interval = getNumProp(env, o, "interval", c.interval);
  c.minAmp = getNumProp(env, o, "minAmp", c.minAmp);
  c.threshold = getNumProp(env, o, "threshold", c.threshold);
  c.jitterSeconds = getNumProp(env, o, "jitterSeconds", c.jitterSeconds);
  c.jitterPercent = getNumProp(env, o, "jitterPercent", c.jitterPercent);
  c.latchMode = parseLatchMode(getStrProp(env, o, "latchMode", "on"));
  c.noise = getNumProp(env, o, "noise", c.noise);
  return c;
}

static napi_value statsToJs(napi_env env, const sw::Stats& s) {
  napi_value o; p_napi_create_object(env, &o);
  setDouble(env, o, "birth", static_cast<double>(s.birth));
  setDouble(env, o, "break", static_cast<double>(s.brk));
  setDouble(env, o, "pulse", static_cast<double>(s.pulse));
  setDouble(env, o, "gone", static_cast<double>(s.gone));
  setDouble(env, o, "blocked", static_cast<double>(s.blocked));
  setDouble(env, o, "release", static_cast<double>(s.release));
  setDouble(env, o, "burst", static_cast<double>(s.burst));
  setDouble(env, o, "shared", s.shared);
  setDouble(env, o, "wasted", s.wasted);
  return o;
}

static napi_value eventToJs(napi_env env, const sw::Event& e) {
  napi_value o; p_napi_create_object(env, &o);
  setInt(env, o, "tick", e.tick);
  setStr(env, o, "type", e.type.c_str());
  setUint(env, o, "id", e.id);
  setInt(env, o, "port", e.port);
  setDouble(env, o, "x", e.x);
  setDouble(env, o, "y", e.y);
  if (e.other) setUint(env, o, "other", e.other);
  if (e.child) {
    setUint(env, o, "child", e.child);
    setStr(env, o, "kind", kindName(e.kind));
    setInt(env, o, "frequency", e.frequency);
  } else if (e.type == "pulse") {
    setInt(env, o, "frequency", e.frequency);
  }
  if (e.type == "release") {
    setDouble(env, o, "dx", e.dx);
    setDouble(env, o, "dy", e.dy);
  }
  if (e.type == "burst") {
    setDouble(env, o, "remaining", e.remaining);
    setDouble(env, o, "shared", e.shared);
    napi_value arr;
    p_napi_create_array_with_length(env, e.recipients.size(), &arr);
    for (size_t i = 0; i < e.recipients.size(); i++) {
      napi_value r; p_napi_create_object(env, &r);
      setUint(env, r, "id", e.recipients[i].id);
      setDouble(env, r, "x", e.recipients[i].x);
      setDouble(env, r, "y", e.recipients[i].y);
      setDouble(env, r, "amount", e.recipients[i].amount);
      p_napi_set_element(env, arr, static_cast<uint32_t>(i), r);
    }
    p_napi_set_named_property(env, o, "recipients", arr);
  }
  return o;
}

static napi_value detailToJs(napi_env env, const sw::Device* d) {
  napi_value o; p_napi_create_object(env, &o);
  setUint(env, o, "id", d->id);
  if (d->origin.valid) {
    napi_value org; p_napi_create_object(env, &org);
    setUint(env, org, "id", d->origin.id);
    setInt(env, org, "port", d->origin.port);
    setInt(env, org, "frequency", d->origin.frequency);
    setDouble(env, org, "phase", d->origin.phase);
    if (d->origin.hasParentSign) setInt(env, org, "parentSign", d->origin.parentSign);
    p_napi_set_named_property(env, o, "origin", org);
  } else {
    napi_value nul; p_napi_get_null(env, &nul);
    p_napi_set_named_property(env, o, "origin", nul);
  }
  setDouble(env, o, "memory", d->memory);
  setInt(env, o, "level", d->level);
  setInt(env, o, "held", d->held);
  setDouble(env, o, "excitation", d->excitation);
  setInt(env, o, "firstSign", d->firstSign);
  setInt(env, o, "firstAt", d->firstAt);
  setBool(env, o, "manual", d->manual);
  setBool(env, o, "example", d->example);
  setDouble(env, o, "a", d->a);
  setDouble(env, o, "b", d->b);
  setDouble(env, o, "deltaA", d->deltaA);
  setDouble(env, o, "deltaB", d->deltaB);
  setDouble(env, o, "limit", d->limit);
  setUint(env, o, "rootId", d->rootId);
  setInt(env, o, "generation", d->generation);
  setInt(env, o, "lastActive", d->lastActive);
  setDouble(env, o, "bonus", d->bonus);
  setDouble(env, o, "received", d->received);

  int hz = -1; double amp = 0.0;
  double maxMav = 0.0; bool anyBrk = false;
  for (int i = 0; i < d->arity; i++) {
    const sw::Port& p = d->ports[i];
    if (p.broken) { anyBrk = true; continue; }
    if (p.mav > maxMav) maxMav = p.mav;
    if (p.awake) {
      for (int k = 0; k < p.spectrum.size; k++) {
        int f = p.spectrum.order[k];
        double a = p.spectrum.amp[f];
        if (a > amp || (a == amp && a > 0.0 && f < hz)) { amp = a; hz = f; }
      }
    }
  }
  setInt(env, o, "hz", hz);
  setDouble(env, o, "amp", amp);
  setDouble(env, o, "wear", anyBrk ? 1.0 : std::min(1.0, maxMav / d->limit));

  napi_value portsArr;
  p_napi_create_array_with_length(env, d->arity, &portsArr);
  for (int i = 0; i < d->arity; i++) {
    const sw::Port& p = d->ports[i];
    napi_value po; p_napi_create_object(env, &po);
    setDouble(env, po, "mav", p.mav);
    setDouble(env, po, "limitAtBreak", p.limitAtBreak);
    setInt(env, po, "quiet", p.quiet);
    setDouble(env, po, "value", p.value);
    setDouble(env, po, "fieldPeak", p.fieldPeak);
    setUint(env, po, "fieldId", p.fieldId);
    setDouble(env, po, "fieldDistance", p.fieldDs > 0.0 ? std::sqrt(p.fieldDs) / sw::STEP : 0.0);
    setDouble(env, po, "predicted", p.predicted);
    setDouble(env, po, "target", p.target);
    setDouble(env, po, "error", p.error);

    // Spectrum entries array [[f, {amplitude, phase}], ...] -> converted to Map in JS wrapper
    napi_value spArr;
    p_napi_create_array_with_length(env, p.spectrum.size, &spArr);
    for (int k = 0; k < p.spectrum.size; k++) {
      int f = p.spectrum.order[k];
      napi_value pair; p_napi_create_array_with_length(env, 2, &pair);
      napi_value fn; p_napi_create_int32(env, f, &fn);
      napi_value tone; p_napi_create_object(env, &tone);
      setDouble(env, tone, "amplitude", p.spectrum.amp[f]);
      setDouble(env, tone, "phase", p.spectrum.phase[f]);
      p_napi_set_element(env, pair, 0, fn);
      p_napi_set_element(env, pair, 1, tone);
      p_napi_set_element(env, spArr, static_cast<uint32_t>(k), pair);
    }
    p_napi_set_named_property(env, po, "spectrumEntries", spArr);

    // History trace
    int hLen = std::min(p.samples, sw::TRACE_LEN);
    int hStart = p.samples - hLen;
    napi_value hArr;
    p_napi_create_array_with_length(env, hLen, &hArr);
    for (int k = 0; k < hLen; k++) {
      double v = p.trace ? p.trace[(hStart + k) % sw::TRACE_LEN] : 0.0;
      napi_value nv; p_napi_create_double(env, v, &nv);
      p_napi_set_element(env, hArr, static_cast<uint32_t>(k), nv);
    }
    p_napi_set_named_property(env, po, "history", hArr);
    p_napi_set_element(env, portsArr, static_cast<uint32_t>(i), po);
  }
  p_napi_set_named_property(env, o, "ports", portsArr);
  return o;
}

struct WorldHandle {
  std::unique_ptr<sw::World> standard;
  std::unique_ptr<sw::PhaseSheet> sheet;
  std::unique_ptr<sw::PredictiveArray> array;
  sw::PackResult packScratch;
  const sw::World* world() const {
    if (sheet) return &sheet->state();
    if (array) return &array->world;
    return standard.get();
  }
};

static void finalizeWorld(napi_env, void* data, void*) {
  delete static_cast<WorldHandle*>(data);
}

static WorldHandle* getHandle(napi_env env, napi_value ext) {
  void* ptr = nullptr;
  p_napi_get_value_external(env, ext, &ptr);
  return static_cast<WorldHandle*>(ptr);
}

// Optional explicit initial state for perturbation and material tests.
// Each entry is [grid x, grid y, polarity]. No template survives creation.
static std::vector<sw::PhaseCell> phaseInput(napi_env env, napi_value opts, uint32_t seed) {
  if (!hasProp(env,opts,"cells")) return sw::PhaseSheet::scatter(seed);
  napi_value input;
  p_napi_get_named_property(env,opts,"cells",&input);
  auto length=[&](napi_value obj) {
    bool array=false;
    uint32_t size=0;
    if (p_napi_is_array(env,obj,&array)!=napi_ok || !array ||
        p_napi_get_array_length(env,obj,&size)!=napi_ok)
      throw std::invalid_argument("Expected an array of [x,y,sign] entries");
    return size;
  };
  std::vector<sw::PhaseCell> cells;
  uint32_t count=length(input);
  for (uint32_t i=0;i<count;++i) {
    napi_value entry;
    if (p_napi_get_element(env,input,i,&entry)!=napi_ok || length(entry)!=3)
      throw std::invalid_argument("Invalid phase cell");
    int values[3];
    for (uint32_t k=0;k<3;++k) {
      napi_value number;
      double v;
      if (p_napi_get_element(env,entry,k,&number)!=napi_ok ||
          p_napi_get_value_double(env,number,&v)!=napi_ok ||
          !(v>=-sw::GRID_SIDE/2 && v<sw::GRID_SIDE/2 && v==std::floor(v)))
        throw std::invalid_argument("Invalid phase coordinate or polarity");
      values[k]=int(v);
    }
    cells.push_back({values[0],values[1],values[2]});
  }
  return cells;
}

static napi_value fnCreate(napi_env env, napi_callback_info info) {
  size_t argc = 2;
  napi_value args[2];
  p_napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);
  sw::Config cfg;
  if (argc >= 1) cfg = jsToConfig(env, args[0]);
  int threads = 0;
  if (argc >= 2) p_napi_get_value_int32(env, args[1], &threads);
  try {
    auto h = std::make_unique<WorldHandle>();
    napi_valuetype type=napi_undefined;
    if (argc) p_napi_typeof(env,args[0],&type);
    std::string lab = type==napi_object ? getStrProp(env,args[0],"lab","") : "";
    if (lab=="phase") {
      auto term = [&](const char* name,int fallback) {
        double v = getNumProp(env,args[0],name,fallback);
        if (!(v>=-64 && v<=64 && v==std::floor(v))) throw std::invalid_argument("Invalid phase parameter");
        return int(v);
      };
      sw::PhaseRule r{term("diagonal",-1),term("self",0),term("low",3),term("high",3),term("hysteresis",1)};
      h->sheet = std::make_unique<sw::PhaseSheet>(r,phaseInput(env,args[0],cfg.seed),cfg.seed);
    } else if (lab=="predictive") {
      sw::ArrayParams settings;
      settings.rate = getNumProp(env,args[0],"learningRate",settings.rate);
      h->array = std::make_unique<sw::PredictiveArray>(cfg.seed,settings);
    } else if (lab.empty()) {
      h->standard = std::make_unique<sw::World>(cfg, threads);
    } else throw std::invalid_argument("Unknown lab");
    napi_value ext;
    if (p_napi_create_external(env, h.get(), finalizeWorld, nullptr, &ext)!=napi_ok)
      throw std::runtime_error("Cannot create world handle");
    h.release();
    return ext;
  } catch (const std::exception& ex) {
    p_napi_throw_error(env, nullptr, ex.what());
    return nullptr;
  }
}

static napi_value fnDestroy(napi_env env, napi_callback_info info) {
  size_t argc = 1; napi_value args[1];
  p_napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);
  if (argc >= 1) {
    auto* h = getHandle(env, args[0]);
    if (h) { h->standard.reset(); h->sheet.reset(); h->array.reset(); }
  }
  napi_value u; p_napi_get_undefined(env, &u); return u;
}

static napi_value fnStep(napi_env env, napi_callback_info info) {
  size_t argc = 2; napi_value args[2];
  p_napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);
  auto* h = getHandle(env, args[0]);
  int n = 1;
  if (argc >= 2) p_napi_get_value_int32(env, args[1], &n);
  try {
    if (h && h->world()) {
      for (int i = 0; i < n; i++) {
        if (h->standard) h->standard->step();
        else if (h->sheet) h->sheet->step();
        else h->array->step();
      }
    }
  } catch (const std::exception& ex) {
    p_napi_throw_error(env, nullptr, ex.what());
    return nullptr;
  }
  napi_value u; p_napi_get_undefined(env, &u); return u;
}

static napi_value fnStress(napi_env env, napi_callback_info info) {
  size_t argc = 3; napi_value args[3];
  p_napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);
  auto* h = getHandle(env, args[0]);
  int target = 50000; uint32_t seed = 176;
  if (argc >= 2) p_napi_get_value_int32(env, args[1], &target);
  if (argc >= 3) p_napi_get_value_uint32(env, args[2], &seed);
  try {
    if (h && h->standard) h->standard->buildStress(target, seed);
  } catch (const std::exception& ex) {
    p_napi_throw_error(env, nullptr, ex.what());
    return nullptr;
  }
  napi_value u; p_napi_get_undefined(env, &u); return u;
}

static napi_value fnEdit(napi_env env, napi_callback_info info) {
  size_t argc = 2; napi_value args[2];
  p_napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);
  auto* h = getHandle(env, args[0]);
  bool ok = false;
  if (h && h->world() && argc >= 2) {
    sw::Action a;
    a.type = getStrProp(env, args[1], "type", "");
    a.id = static_cast<uint32_t>(getNumProp(env, args[1], "id", 0));
    a.port = static_cast<uint8_t>(getNumProp(env, args[1], "port", 0));
    a.other = static_cast<uint32_t>(getNumProp(env, args[1], "other", 0));
    a.target = static_cast<uint8_t>(getNumProp(env, args[1], "target", 0));
    a.x = getNumProp(env, args[1], "x", 0.0);
    a.y = getNumProp(env, args[1], "y", 0.0);
    a.kind = parseKind(getStrProp(env, args[1], "kind", "linear"));
    a.key = getStrProp(env, args[1], "key", "");
    a.value = getNumProp(env, args[1], "value", 0.0);
    a.pin = getBoolProp(env, args[1], "pin", false);
    if (h->standard) ok = h->standard->edit(a);
    else if (h->array && a.type=="config" && std::isfinite(a.value) &&
             ((a.key=="threshold" && a.value>0) ||
              (a.key=="learningRate" && a.value>=0 && a.value<=1))) {
      ok=h->array->world.edit(a);
    } else if (h->array && a.type=="erase") {
      for (auto& f:h->array->filters) f.weights.fill(0);
      ok=true;
    } else if (h->sheet && (a.type=="remove" || a.type=="invert")) {
      if (const auto* d=h->sheet->state().get(a.id)) {
        int x=int(d->col-sw::GRID_SIDE/2), y=int(d->row-sw::GRID_SIDE/2);
        if (a.type=="remove") h->sheet->remove(x,y);
        else h->sheet->invert(x,y);
        ok=true;
      }
    }
  }
  napi_value r; p_napi_get_boolean(env, ok, &r); return r;
}

static napi_value fnPack(napi_env env, napi_callback_info info) {
  size_t argc = 2; napi_value args[2];
  p_napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);
  auto* h = getHandle(env, args[0]);
  if (!h || !h->world()) { napi_value u; p_napi_get_undefined(env, &u); return u; }
  const sw::World* w = h->world();
  std::string mode = argc >= 2 ? getStrProp(env, args[1], "mode", "network") : "network";
  uint32_t selectedId = argc >= 2 ? static_cast<uint32_t>(getNumProp(env, args[1], "selected", 0)) : 0;
  bool wantOverview = argc >= 2 ? getBoolProp(env, args[1], "overview", true) : true;
  bool wantLog = argc >= 2 ? getBoolProp(env, args[1], "log", false) : false;
  bool wantBurstLog = argc >= 2 ? getBoolProp(env, args[1], "burstLog", false) : false;

  w->pack(mode, selectedId, h->packScratch);
  const auto& pr = h->packScratch;

  napi_value res; p_napi_create_object(env, &res);

  // Binary buffer
  size_t byteLen = pr.data.size() * sizeof(uint32_t);
  void* abPtr = nullptr;
  napi_value ab;
  p_napi_create_arraybuffer(env, byteLen, &abPtr, &ab);
  if (byteLen > 0) std::memcpy(abPtr, pr.data.data(), byteLen);
  p_napi_set_named_property(env, res, "buffer", ab);

  napi_value nul; p_napi_get_null(env, &nul);
  if (!pr.field.empty()) {
    void* fp = nullptr; napi_value fab, fta;
    p_napi_create_arraybuffer(env, pr.field.size() * sizeof(float), &fp, &fab);
    std::memcpy(fp, pr.field.data(), pr.field.size() * sizeof(float));
    p_napi_create_typedarray(env, napi_float32_array, pr.field.size(), fab, 0, &fta);
    p_napi_set_named_property(env, res, "field", fta);

    void* np = nullptr; napi_value nab, nta;
    p_napi_create_arraybuffer(env, pr.nearest.size() * sizeof(uint32_t), &np, &nab);
    std::memcpy(np, pr.nearest.data(), pr.nearest.size() * sizeof(uint32_t));
    p_napi_create_typedarray(env, napi_uint32_array, pr.nearest.size(), nab, 0, &nta);
    p_napi_set_named_property(env, res, "nearest", nta);
  } else {
    p_napi_set_named_property(env, res, "field", nul);
    p_napi_set_named_property(env, res, "nearest", nul);
  }

  if (mode == "heat") {
    void* hp = nullptr; napi_value hab, hta;
    p_napi_create_arraybuffer(env, pr.heat.size() * sizeof(double), &hp, &hab);
    if (!pr.heat.empty()) std::memcpy(hp, pr.heat.data(), pr.heat.size() * sizeof(double));
    p_napi_create_typedarray(env, napi_float64_array, pr.heat.size(), hab, 0, &hta);
    p_napi_set_named_property(env, res, "heat", hta);
  } else {
    p_napi_set_named_property(env, res, "heat", nul);
  }

  setInt(env, res, "count", pr.count);
  setInt(env, res, "tick", w->tick);
  setDouble(env, res, "width", w->width);
  setDouble(env, res, "height", w->height);
  setDouble(env, res, "frameWidth", w->frameWidth);
  setDouble(env, res, "frameHeight", w->frameHeight);
  setDouble(env, res, "gridBytes", static_cast<double>(w->grid.bytes()));
  p_napi_set_named_property(env, res, "stats", statsToJs(env, w->stats));
  auto settings=[&](const char* key,const sw::Config& c) {
    napi_value js=configToJs(env,c);
    if (h->sheet) {
      const auto& r=h->sheet->rule();
      setStr(env,js,"lab","phase");
      setInt(env,js,"diagonal",r.diagonal); setInt(env,js,"self",r.self);
      setInt(env,js,"low",r.low); setInt(env,js,"high",r.high);
      setInt(env,js,"hysteresis",r.hysteresis);
    } else if (h->array) {
      setStr(env,js,"lab","predictive");
      setDouble(env,js,"mavRetention",c.mavRetention);
    }
    p_napi_set_named_property(env,res,key,js);
  };
  settings("config",w->config);
  settings("initial",w->initial);
  settings("base",w->base);
  setInt(env, res, "nextJitter", w->nextJitter);
  setInt(env, res, "jitterCount", w->jitterCount);
  setStr(env, res, "mode", mode.c_str());

  if (pr.selected) {
    p_napi_set_named_property(env, res, "selected", detailToJs(env, pr.selected));
  } else {
    napi_value u; p_napi_get_undefined(env, &u);
    p_napi_set_named_property(env, res, "selected", u);
  }

  napi_value countsObj; p_napi_create_object(env, &countsObj);
  setInt(env, countsObj, "linear", pr.counts[0]);
  setInt(env, countsObj, "sum", pr.counts[1]);
  setInt(env, countsObj, "mix", pr.counts[2]);
  setInt(env, countsObj, "latch", pr.counts[3]);
  p_napi_set_named_property(env, res, "counts", countsObj);

  napi_value memArr; p_napi_create_array_with_length(env, 3, &memArr);
  for (int i = 0; i < 3; i++) {
    napi_value nv; p_napi_create_int32(env, pr.memoryCounts[i], &nv);
    p_napi_set_element(env, memArr, static_cast<uint32_t>(i), nv);
  }
  p_napi_set_named_property(env, res, "memoryCounts", memArr);

  setInt(env, res, "active", pr.active);
  setInt(env, res, "edges", pr.edges);

  napi_value burstsArr; p_napi_create_array_with_length(env, w->bursts.size(), &burstsArr);
  for (size_t i = 0; i < w->bursts.size(); i++) {
    p_napi_set_element(env, burstsArr, static_cast<uint32_t>(i), eventToJs(env, w->bursts[i]));
  }
  p_napi_set_named_property(env, res, "bursts", burstsArr);

  if (wantBurstLog) {
    napi_value blArr; p_napi_create_array_with_length(env, w->burstLog.size(), &blArr);
    for (size_t i = 0; i < w->burstLog.size(); i++) {
      p_napi_set_element(env, blArr, static_cast<uint32_t>(i), eventToJs(env, w->burstLog[i]));
    }
    p_napi_set_named_property(env, res, "burstLog", blArr);
  } else {
    p_napi_set_named_property(env, res, "burstLog", nul);
  }

  auto evs = w->recentEvents(wantLog && !wantBurstLog ? 350 : 48);
  napi_value evArr; p_napi_create_array_with_length(env, evs.size(), &evArr);
  for (size_t i = 0; i < evs.size(); i++) {
    p_napi_set_element(env, evArr, static_cast<uint32_t>(i), eventToJs(env, evs[i]));
  }
  p_napi_set_named_property(env, res, "events", evArr);

  if (wantOverview) {
    napi_value hArr; p_napi_create_array_with_length(env, w->history.size(), &hArr);
    for (size_t i = 0; i < w->history.size(); i++) {
      napi_value nv; p_napi_create_double(env, w->history[i], &nv);
      p_napi_set_element(env, hArr, static_cast<uint32_t>(i), nv);
    }
    p_napi_set_named_property(env, res, "history", hArr);
  } else {
    p_napi_set_named_property(env, res, "history", nul);
  }

  return res;
}

static napi_value fnSummary(napi_env env, napi_callback_info info) {
  size_t argc = 1; napi_value args[1];
  p_napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);
  auto* h = getHandle(env, args[0]);
  if (!h || !h->world()) { napi_value u; p_napi_get_undefined(env, &u); return u; }
  const sw::World* w = h->world();
  napi_value o; p_napi_create_object(env, &o);
  setInt(env, o, "tick", w->tick);
  setInt(env, o, "count", static_cast<int>(w->devices.size()));
  setDouble(env, o, "power", w->history.empty() ? 0.0 : w->history.back());
  if (h->array) {
    setDouble(env, o, "gain", h->array->meanGain());
    setInt(env, o, "live", int(2*w->serial-w->stats.brk));
  }
  setInt(env, o, "jitterCount", w->jitterCount);
  p_napi_set_named_property(env, o, "stats", statsToJs(env, w->stats));

  int32_t hash = 0;
  for (const sw::Device* d : w->devices) {
    hash = static_cast<int32_t>(hash * 31 + static_cast<int32_t>(d->id) + static_cast<int32_t>(d->col) * 7
         + static_cast<int32_t>(d->row) * 13 + static_cast<int32_t>(std::llround(d->angle * 100.0)));
    for (int i = 0; i < d->arity; i++) {
      const sw::Port& p = d->ports[i];
      hash = static_cast<int32_t>(hash * 31 + (p.broken ? 1 : 0) + (p.awake ? 2 : 0) + (p.peer ? static_cast<int32_t>(p.peer->deviceId) : 0));
    }
  }
  setInt(env, o, "hash", hash);
  return o;
}

static napi_value fnActions(napi_env env, napi_callback_info info) {
  size_t argc = 1; napi_value args[1];
  p_napi_get_cb_info(env, info, &argc, args, nullptr, nullptr);
  auto* h = getHandle(env, args[0]);
  if (!h || !h->world()) { napi_value u; p_napi_get_undefined(env, &u); return u; }
  const auto& acts = h->world()->actions;
  napi_value arr; p_napi_create_array_with_length(env, acts.size(), &arr);
  for (size_t i = 0; i < acts.size(); i++) {
    const auto& a = acts[i];
    napi_value o; p_napi_create_object(env, &o);
    setInt(env, o, "tick", a.tick);
    setStr(env, o, "type", a.type.c_str());
    setUint(env, o, "id", a.id);
    setInt(env, o, "port", a.port);
    setUint(env, o, "other", a.other);
    setInt(env, o, "target", a.target);
    setDouble(env, o, "x", a.x);
    setDouble(env, o, "y", a.y);
    setStr(env, o, "kind", kindName(a.kind));
    setStr(env, o, "key", a.key.c_str());
    setDouble(env, o, "value", a.value);
    setBool(env, o, "pin", a.pin);
    p_napi_set_element(env, arr, static_cast<uint32_t>(i), o);
  }
  return arr;
}

} // namespace

extern "C" __declspec(dllexport) napi_value napi_register_module_v1(napi_env env, napi_value exports) {
  if (!loadNapi()) return nullptr;
  napi_property_descriptor props[] = {
    {"create",  nullptr, fnCreate,  nullptr, nullptr, nullptr, napi_default, nullptr},
    {"destroy", nullptr, fnDestroy, nullptr, nullptr, nullptr, napi_default, nullptr},
    {"step",    nullptr, fnStep,    nullptr, nullptr, nullptr, napi_default, nullptr},
    {"stress",  nullptr, fnStress,  nullptr, nullptr, nullptr, napi_default, nullptr},
    {"edit",    nullptr, fnEdit,    nullptr, nullptr, nullptr, napi_default, nullptr},
    {"pack",    nullptr, fnPack,    nullptr, nullptr, nullptr, napi_default, nullptr},
    {"summary", nullptr, fnSummary, nullptr, nullptr, nullptr, napi_default, nullptr},
    {"actions", nullptr, fnActions, nullptr, nullptr, nullptr, napi_default, nullptr},
  };
  p_napi_define_properties(env, exports, sizeof(props) / sizeof(props[0]), props);
  return exports;
}
