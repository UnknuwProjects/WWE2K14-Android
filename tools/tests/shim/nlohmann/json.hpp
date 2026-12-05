#pragma once
// Host-test shim: just enough of nlohmann/json for src/launcher_mobile/mobile_settings.h to compile on a
// host without the SDK (the real header lives in the SDK: thirdparty/rexglue-sdk-src/thirdparty/inja/...).
// Only LoadSettings/Save use it, and the wiring test never calls either: this only has to be syntactically
// sufficient, with the same shapes (contains/at/get/dump/parse, object construction from pairs).
// On Windows the test's .ps1 passes the SDK's real header first, so this shim is never used there.
#include <cstdint>
#include <initializer_list>
#include <istream>
#include <map>
#include <string>
#include <type_traits>
#include <variant>
#include <vector>

namespace nlohmann {

class json {
 public:
  using Object = std::map<std::string, json>;
  using Array = std::vector<json>;

  json() = default;
  json(bool v) : v_(v) {}
  json(int v) : v_(static_cast<long long>(v)) {}
  json(long long v) : v_(v) {}
  json(double v) : v_(v) {}
  json(const char* v) : v_(v ? std::string(v) : std::string()) {}
  json(const std::string& v) : v_(v) {}
  json(Object o) : v_(std::move(o)) {}
  json(Array a) : v_(std::move(a)) {}
  json(std::initializer_list<json> items) {
    bool object = items.size() != 0;
    for (const json& e : items) {
      const Array* a = std::get_if<Array>(&e.v_);
      const std::string* k = a && a->size() == 2 ? std::get_if<std::string>(&(*a)[0].v_) : nullptr;
      if (!k) {
        object = false;
        break;
      }
    }
    if (object) {
      Object o;
      for (const json& e : items) {
        const Array& a = std::get<Array>(e.v_);
        o[std::get<std::string>(a[0].v_)] = a[1];
      }
      v_ = std::move(o);
    } else {
      v_ = Array(items);
    }
  }

  static json parse(std::istream&) { return json(Object{}); }  // never executed by the test; Load only
  static json parse(const std::string&) { return json(Object{}); }

  bool contains(const std::string& k) const {
    const Object* o = std::get_if<Object>(&v_);
    return o && o->find(k) != o->end();
  }
  const json& at(const std::string& k) const {
    static const json kEmpty;
    const Object* o = std::get_if<Object>(&v_);
    if (!o) return kEmpty;
    auto it = o->find(k);
    return it == o->end() ? kEmpty : it->second;
  }
  template <class T>
  T get() const {
    if constexpr (std::is_same_v<T, bool>) {
      return std::get<bool>(v_);
    } else if constexpr (std::is_same_v<T, int>) {
      return int(std::get<long long>(v_));
    } else if constexpr (std::is_same_v<T, long long>) {
      return std::get<long long>(v_);
    } else if constexpr (std::is_same_v<T, double>) {
      return std::get<double>(v_);
    } else if constexpr (std::is_same_v<T, std::string>) {
      return std::get<std::string>(v_);
    } else {
      static_assert(!sizeof(T), "json shim: unsupported get<T>");
    }
  }
  std::string dump(int = -1) const { return "{}"; }

 private:
  using Value = std::variant<std::monostate, bool, long long, double, std::string, Object, Array>;
  Value v_;
};

}  // namespace nlohmann
