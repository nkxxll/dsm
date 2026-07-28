#include "vm.hh"
#include <format>
#include <iostream>
#include <iterator>
#include <string>

namespace {

std::string vm_string_value(Vm &vm, const VmValue &value) {
  auto *string = as_obj<StringObj>(vm.gc, std::get<ObjRef>(value.data));
  return std::string(string->chars(), string->length);
}

VmResult vm_print_format(Vm &vm, std::span<const VmValue> args,
                         BytecodeSourceLocation location, bool newline) {
  if (args.empty()) {
    return vm_wrong_arity(newline ? "println" : "print", 1, args.size(),
                          location);
  }
  if (args.size() == 1) {
    return vm_write_value(vm, args.front(), std::nullopt, newline);
  }
  if (args.front().tag != VmValueTag::String) {
    return vm_error("print format argument must be a string", location);
  }

  auto format = vm_string_value(vm, args.front());
  std::string out;
  std::size_t arg_index = 1;
  for (std::size_t i = 0; i < format.size(); ++i) {
    switch (format[i]) {
    case '%': {
      if (i + 1 < format.size() && format[i + 1] == '%') {
        out.push_back('%');
        ++i;
        continue;
      }

      if (arg_index >= args.size()) {
        return vm_error("not enough arguments for print format", location);
      }
      out += vm_write_type(vm, args[arg_index]);
      ++arg_index;

      break;
    }
    case '\\': {
      if (i + 1 < format.size()) {
        switch (format[i + 1]) {
        case 'n': {
          out.push_back('\n');
          i++;
          break;
        }
        case 't': {
          out.push_back('\t');
          i++;
          break;
        }
        case '\\': {
          out.push_back('\\');
          i++;
          break;
        }
        default: {
          return vm_error(
              std::format("unknown escape sequence \\{}", format[i + 1]),
              location);
        }
        }
        break;
      }
      break;
    }
    default: {
      out.push_back(format[i]);
    }
    }
  }
  if (arg_index < args.size()) {
    return vm_error(
        std::format("too many arguments for print format have {} got {}",
                    args.size(), arg_index),
        location);
  }
  std::cout << out;
  if (newline) {
    std::cout << '\n';
  }
  return vm_success(VmValue::unit());
}

} // namespace

const VmBuiltinMap &default_vm_builtin_map() {
  static const VmBuiltinMap builtins = [] {
    VmBuiltinMap map;
    map.emplace("is_list",
                VmBuiltin{.name = "is_list",
                          .arity = 1,
                          .function = [](Vm &, std::span<const VmValue> args,
                                         BytecodeSourceLocation location) {
                            if (args.size() != 1) {
                              return vm_wrong_arity("is_list", 1, args.size(),
                                                    location);
                            }
                            return vm_success(VmValue::boolean(
                                args.front().tag == VmValueTag::List));
                          }});
    map.emplace("is_number",
                VmBuiltin{.name = "is_number",
                          .arity = 1,
                          .function = [](Vm &, std::span<const VmValue> args,
                                         BytecodeSourceLocation location) {
                            if (args.size() != 1) {
                              return vm_wrong_arity("is_number", 1, args.size(),
                                                    location);
                            }
                            return vm_success(VmValue::boolean(
                                args.front().tag == VmValueTag::Number));
                          }});
    map.emplace("print",
                VmBuiltin{.name = "print",
                          .arity = 1,
                          .variadic = true,
                          .function = [](Vm &vm, std::span<const VmValue> args,
                                         BytecodeSourceLocation location) {
                            return vm_print_format(vm, args, location, false);
                          }});
    map.emplace("println",
                VmBuiltin{.name = "println",
                          .arity = 1,
                          .variadic = true,
                          .function = [](Vm &vm, std::span<const VmValue> args,
                                         BytecodeSourceLocation location) {
                            return vm_print_format(vm, args, location, true);
                          }});
    map.emplace("read_to_string",
                VmBuiltin{.name = "read_to_string",
                          .arity = 1,
                          .function = [](Vm &vm, std::span<const VmValue> args,
                                         BytecodeSourceLocation location) {
                            if (args.size() != 1) {
                              return vm_wrong_arity("read_to_string", 1,
                                                    args.size(), location);
                            }
                            return vm_read_to_string(vm, args.front(),
                                                     location);
                          }});
    map.emplace("trace",
                VmBuiltin{.name = "trace",
                          .arity = 1,
                          .function = [](Vm &vm, std::span<const VmValue> args,
                                         BytecodeSourceLocation location) {
                            if (args.size() != 1) {
                              return vm_wrong_arity("trace", 1, args.size(),
                                                    location);
                            }
                            return vm_write_value(vm, args.front(),
                                                  location.line, true);
                          }});
    map.emplace(
        "write",
        VmBuiltin{.name = "write",
                  .arity = 1,
                  .function = [](Vm &vm, std::span<const VmValue> args,
                                 BytecodeSourceLocation location) {
                    if (args.size() != 1) {
                      return vm_wrong_arity("write", 1, args.size(), location);
                    }
                    return vm_write_value(vm, args.front(), std::nullopt, true);
                  }});
    return map;
  }();
  return builtins;
}

std::optional<BuiltinIndex>
find_default_vm_builtin_index(std::string_view name) {
  const auto &builtins = default_vm_builtin_map();
  auto it = builtins.find(name);
  if (it == builtins.end()) {
    return std::nullopt;
  }
  return static_cast<BuiltinIndex>(std::distance(builtins.begin(), it));
}

VmBuiltins make_default_vm_builtins() {
  VmBuiltins result;
  const auto &builtins = default_vm_builtin_map();
  result.reserve(builtins.size());
  for (const auto &[name, builtin] : builtins) {
    result.push_back(builtin);
  }
  return result;
}
