#pragma once
// Host-test shim (tools/tests/dynres_wiring_test.cpp): just enough of rex/logging.h for src/dynamic_res.h
// and src/android_thermal.h. Formats the {} and {:.Nf} placeholders (the only shapes the code under test
// logs) and captures every line in test_log::Log() so the harness can assert on what was — and was not —
// logged. No fmt dependency: the host has none (run_dynres_test.ps1's shim uses fmt; this one does not).
#include <cstdio>
#include <string>
#include <string_view>
#include <type_traits>
#include <utility>

namespace test_log {

inline std::string& Log() {
  static std::string s;
  return s;
}
inline void Clear() { Log().clear(); }
inline bool Contains(const std::string& needle) { return Log().find(needle) != std::string::npos; }

struct Val {
  std::string text;
  double num = 0.0;
  bool is_num = false;
};

inline Val V(const char* v) { return {v ? v : "", 0.0, false}; }
inline Val V(const std::string& v) { return {v, 0.0, false}; }
inline Val V(std::string_view v) { return {std::string(v), 0.0, false}; }
inline Val V(bool v) { return {v ? "true" : "false", v ? 1.0 : 0.0, false}; }
template <class T>
std::enable_if_t<std::is_integral_v<T> && !std::is_same_v<T, bool>, Val> V(T v) {
  return {std::to_string(v), double(v), false};
}
template <class T>
std::enable_if_t<std::is_floating_point_v<T>, Val> V(T v) {
  char buf[32];
  std::snprintf(buf, sizeof(buf), "%f", double(v));
  return {buf, double(v), true};
}

inline std::string Format(std::string_view fmt) { return std::string(fmt); }

template <class A, class... Rest>
std::string Format(std::string_view fmt, A&& a, Rest&&... rest) {
  const size_t open = fmt.find('{');
  if (open == std::string_view::npos) return std::string(fmt);
  const size_t close = fmt.find('}', open);
  if (close == std::string_view::npos) return std::string(fmt);
  const std::string_view spec = fmt.substr(open + 1, close - open - 1);
  const Val v = V(std::forward<A>(a));
  std::string out;
  if (spec.empty()) {
    out = v.text;
  } else if (spec.size() == 4 && spec[0] == ':' && spec[1] == '.' && spec[3] == 'f' && spec[2] >= '0' &&
             spec[2] <= '9') {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.*f", spec[2] - '0', v.num);
    out = buf;
  } else {
    out = v.text;  // unknown spec: fall back to the plain text
  }
  return std::string(fmt.substr(0, open)) + out + Format(fmt.substr(close + 1), std::forward<Rest>(rest)...);
}

}  // namespace test_log

#define REXLOG_INFO(...)                                                                                 \
  do {                                                                                                     \
    const std::string line = test_log::Format(__VA_ARGS__);                                               \
    test_log::Log() += line;                                                                              \
    test_log::Log() += '\n';                                                                              \
    std::printf("  log: %s\n", line.c_str());                                                             \
  } while (0)
#define REXLOG_ERROR(...) REXLOG_INFO(__VA_ARGS__)
#define REXLOG_WARN(...) REXLOG_INFO(__VA_ARGS__)
