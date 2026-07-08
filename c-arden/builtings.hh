#pragma once

#include "compiler.hh"
#include "value.hh"
#include <functional>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

struct Vm;
struct VmResult;

using VmBuiltinFn = std::function<VmResult(Vm &, std::span<const VmValue>,
                                           BytecodeSourceLocation)>;

struct VmBuiltin {
  std::string name;
  Arity arity;
  bool variadic = false;
  VmBuiltinFn function;
};

using VmBuiltins = std::vector<VmBuiltin>;
using VmBuiltinMap = std::map<std::string, VmBuiltin, std::less<>>;

const VmBuiltinMap &default_vm_builtin_map();
std::optional<BuiltinIndex>
find_default_vm_builtin_index(std::string_view name);
VmBuiltins make_default_vm_builtins();
