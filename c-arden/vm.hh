#pragma once

#include "compiler.hh"
#include "garbage.hh"
#include "builtings.hh"

#include <cstddef>
#include <optional>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

using VmError = Diagnostic;

struct VmResult {
  std::optional<VmValue> value;
  std::vector<VmError> errors;

  bool ok() const;
};

using VmGlobals = std::unordered_map<std::string, VmValue>;

struct Vm;

using VmFunction = BytecodeFunction;
using VmFunctions = std::span<const VmFunction>;

struct VmCallFrame {
  const Chunk *chunk;
  InstructionOffset instruction_pointer;
  std::size_t stack_base;
  FunctionIndex function_index;
};

struct Vm {
  const BytecodeProgram *program;
  GarbageCollectionContext gc;
  std::vector<VmValue> stack;
  std::vector<VmCallFrame> frames;
  VmGlobals globals;
  VmFunctions functions;
  VmBuiltins builtins;
};

Vm make_vm(const BytecodeProgram &program);
Vm make_vm(const BytecodeProgram &program, VmGlobals globals,
           VmBuiltins builtins);
VmBuiltins make_default_vm_builtins();

VmResult run(Vm &vm);
VmResult run_program(const BytecodeProgram &program);
VmResult run_program(const BytecodeProgram &program, VmGlobals globals,
                     VmBuiltins builtins);

VmResult vm_error(std::string message, BytecodeSourceLocation location);
VmResult vm_success(VmValue value);
VmResult vm_wrong_arity(const char *name, std::size_t expected,
                        std::size_t actual, BytecodeSourceLocation location);

std::optional<VmValue> vm_materialize_constant(
    Vm &vm, const BytecodeConstant &constant);
VmResult vm_load_local(Vm &vm, const Chunk &chunk,
                       const Instruction &instruction);
VmResult vm_store_local(Vm &vm, const Chunk &chunk,
                        const Instruction &instruction);
VmResult vm_load_global(Vm &vm, const Chunk &chunk,
                        const Instruction &instruction);
VmResult vm_store_global(Vm &vm, const Chunk &chunk,
                         const Instruction &instruction);
VmResult vm_binary(Vm &vm, const Instruction &instruction);
VmResult vm_negate(Vm &vm, const Instruction &instruction);
VmResult vm_to_years(Vm &vm, const Instruction &instruction);
VmResult vm_to_months(Vm &vm, const Instruction &instruction);
VmResult vm_to_weeks(Vm &vm, const Instruction &instruction);
VmResult vm_to_days(Vm &vm, const Instruction &instruction);
VmResult vm_to_hours(Vm &vm, const Instruction &instruction);
VmResult vm_to_minutes(Vm &vm, const Instruction &instruction);
VmResult vm_to_seconds(Vm &vm, const Instruction &instruction);
VmResult vm_make_list(Vm &vm, const Instruction &instruction);
VmResult vm_call_builtin(Vm &vm, const Chunk &chunk,
                          const Instruction &instruction);
VmResult vm_call_function(Vm &vm, const Instruction &instruction, int pc);
VmResult vm_write_value(Vm &vm, const VmValue &value,
                        std::optional<std::size_t> line, bool newline);
VmResult vm_read_to_string(Vm &vm, const VmValue &value,
                           BytecodeSourceLocation location);
std::string vm_write_type(Vm &vm, const VmValue &value);
