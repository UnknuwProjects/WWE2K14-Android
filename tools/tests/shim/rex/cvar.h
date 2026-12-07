#pragma once
// Host-test shim (tools/tests/dynres_wiring_test.cpp): just enough of rex/cvar.h for src/dynamic_res.h,
// src/frame_word.h and src/android_thermal.h. Mirrors the shim run_dynres_test.ps1 writes for
// dynres_test.cpp (S110 CVARSHARD: headers only DECLARE cvars now; the shim holds each one's default
// as the shard defines it). The flags map is also how the test models the SDK's startup parsing:
// --name=value on the command line sets the same-named cvar (proven live by the launcher's
// --wwe2k14_android_thermal=true reaching the game in the user's run-020 log).
#include <map>
#include <string>

namespace rex::cvar {

inline std::map<std::string, std::string>& Flags() {
  static std::map<std::string, std::string> m;
  return m;
}
inline std::string GetFlagByName(const std::string& n) {
  auto it = Flags().find(n);
  return it == Flags().end() ? "" : it->second;
}
inline void SetFlagByName(const std::string& n, const std::string& v) { Flags()[n] = v; }

}  // namespace rex::cvar

#define REXCVAR_DEFINE_BOOL(name, def, cat, desc) inline bool cvar_##name = def
#define REXCVAR_DEFINE_INT32(name, def, cat, desc) inline int cvar_##name = def
#define REXCVAR_DEFINE_DOUBLE(name, def, cat, desc) inline double cvar_##name = def
#define REXCVAR_GET(name) cvar_##name
#define REXCVAR_DECLARE(type, name) inline type cvar_##name = SHIM_DEFAULT_##name
#define SHIM_DEFAULT_wwe2k14_dynamic_res false
#define SHIM_DEFAULT_wwe2k14_dynamic_res_min_percent 60
#define SHIM_DEFAULT_wwe2k14_dynamic_res_owned true
#define SHIM_DEFAULT_wwe2k14_dynamic_res_target_ms 0.0
#define SHIM_DEFAULT_wwe2k14_dynamic_res_battery_temp_c 42
#define SHIM_DEFAULT_wwe2k14_android_thermal false
