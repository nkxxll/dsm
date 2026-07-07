#pragma once

#include <cassert>
#include <cstdint>
#include <limits>
#include <variant>

using ObjRef = uint32_t;
constexpr ObjRef NO_FORWARDING_REF = std::numeric_limits<ObjRef>::max();

enum class VmValueTag {
  Number,
  String,
  Bool,
  List,
  Unit,
};

struct VmValue {
  VmValueTag tag;
  std::variant<std::monostate, double, bool, ObjRef> data;

  static VmValue number(double value) {
    return VmValue{.tag = VmValueTag::Number, .data = value};
  }

  static VmValue string(ObjRef ref) {
    assert(ref != NO_FORWARDING_REF);
    return VmValue{.tag = VmValueTag::String, .data = ref};
  }

  static VmValue boolean(bool value) {
    return VmValue{.tag = VmValueTag::Bool, .data = value};
  }

  static VmValue list(ObjRef ref) {
    assert(ref != NO_FORWARDING_REF);
    return VmValue{.tag = VmValueTag::List, .data = ref};
  }

  static VmValue unit() {
    return VmValue{.tag = VmValueTag::Unit, .data = std::monostate{}};
  }
};

enum class ObjTag { String, List };

struct GcHeader {
  ObjTag tag;
  ObjRef forward_ptr = NO_FORWARDING_REF;
};

struct StringObj : GcHeader {
  uint32_t length;

  char *chars() { return reinterpret_cast<char *>(this + 1); }
  const char *chars() const { return reinterpret_cast<const char *>(this + 1); }
};

struct ListObj : GcHeader {
  uint32_t length;
  uint32_t capacity;

  VmValue *items() { return reinterpret_cast<VmValue *>(this + 1); }
  const VmValue *items() const {
    return reinterpret_cast<const VmValue *>(this + 1);
  }
};
