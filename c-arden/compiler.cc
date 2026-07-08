#include "compiler.hh"
#include "builtings.hh"
#include "parser.hh"
#include <algorithm>
#include <iostream>
#include <optional>
#include <ostream>
#include <string>
#include <unordered_map>

namespace {

std::string identifier_name(const AstNode &root) {
  auto *ident = dynamic_cast<const IdentifierExression *>(&root);
  if (ident == nullptr) {
    return {};
  }
  return std::string(ident->value);
}

std::optional<std::size_t> find_index(const std::vector<std::string> &values,
                                       const std::string &value) {
  auto it = std::find(values.rbegin(), values.rend(), value);
  if (it == values.rend()) {
    return std::nullopt;
  }
  return values.size() - 1 -
         static_cast<std::size_t>(std::distance(values.rbegin(), it));
}

void add_unsupported_operator_error(CompilerResult &result,
                                    const AstNode &root) {
  result.errors.push_back(
      {"unsupported operator", BytecodeSourceLocation(root)});
}

bool node_leaves_statement_value(AstTag tag) {
  switch (tag) {
  case AstTag::NumberLiteral:
  case AstTag::StringLiteral:
  case AstTag::BooleanLiteral:
  case AstTag::Identifier:
  case AstTag::InfixExpression:
  case AstTag::PrefixExpression:
  case AstTag::PostfixExpression:
  case AstTag::FunctionCallExpression:
  case AstTag::ListExpression:
    return true;
  default:
    return false;
  }
}

std::string_view opcode_name(OpCode op) {
  switch (op) {
  case OpCode::PushConstant:
    return "PushConstant";
  case OpCode::PushUnit:
    return "PushUnit";
  case OpCode::LoadGlobal:
    return "LoadGlobal";
  case OpCode::StoreGlobal:
    return "StoreGlobal";
  case OpCode::LoadLocal:
    return "LoadLocal";
  case OpCode::StoreLocal:
    return "StoreLocal";
  case OpCode::Add:
    return "Add";
  case OpCode::Subtract:
    return "Subtract";
  case OpCode::Multiply:
    return "Multiply";
  case OpCode::Divide:
    return "Divide";
  case OpCode::Power:
    return "Power";
  case OpCode::Less:
    return "Less";
  case OpCode::Greater:
    return "Greater";
  case OpCode::Negate:
    return "Negate";
  case OpCode::ToYears:
    return "ToYears";
  case OpCode::ToMonths:
    return "ToMonths";
  case OpCode::ToWeeks:
    return "ToWeeks";
  case OpCode::ToDays:
    return "ToDays";
  case OpCode::ToHours:
    return "ToHours";
  case OpCode::ToMinutes:
    return "ToMinutes";
  case OpCode::ToSeconds:
    return "ToSeconds";
  case OpCode::MakeList:
    return "MakeList";
  case OpCode::ListLength:
    return "ListLength";
  case OpCode::ListGet:
    return "ListGet";
  case OpCode::Dup:
    return "Dup";
  case OpCode::CallBuiltin:
    return "CallBuiltin";
  case OpCode::CallFunction:
    return "CallFunction";
  case OpCode::Pop:
    return "Pop";
  case OpCode::JumpIfFalse:
    return "JumpIfFalse";
  case OpCode::Jump:
    return "Jump";
  case OpCode::RemoveGlobal:
    return "RemoveGlobal";
  case OpCode::Return:
    return "Return";
  }
  return "Unknown";
}

void print_constant(const BytecodeConstant &constant, std::ostream &out) {
  switch (constant.tag) {
  case BytecodeConstantTag::Number:
    out << std::get<double>(constant.data);
    break;
  case BytecodeConstantTag::String:
    out << '"' << std::get<std::string>(constant.data) << '"';
    break;
  case BytecodeConstantTag::Bool:
    out << (std::get<bool>(constant.data) ? "true" : "false");
    break;
  case BytecodeConstantTag::Unit:
    out << "unit";
    break;
  }
}

bool instruction_has_operand2(OpCode op) {
  return op == OpCode::CallBuiltin || op == OpCode::CallFunction;
}

bool instruction_has_operand(OpCode op) {
  switch (op) {
  case OpCode::PushConstant:
  case OpCode::LoadGlobal:
  case OpCode::StoreGlobal:
  case OpCode::LoadLocal:
  case OpCode::StoreLocal:
  case OpCode::MakeList:
  case OpCode::CallBuiltin:
  case OpCode::CallFunction:
  case OpCode::JumpIfFalse:
  case OpCode::Jump:
  case OpCode::RemoveGlobal:
    return true;
  default:
    return false;
  }
}

void print_chunk(std::string_view name, const Chunk &chunk, std::ostream &out) {
  out << "== " << name << " ==\n";

  if (!chunk.constants.empty()) {
    out << "constants:\n";
    for (std::size_t i = 0; i < chunk.constants.size(); ++i) {
      out << "  [" << i << "] ";
      print_constant(chunk.constants[i], out);
      out << '\n';
    }
  }

  if (!chunk.names.empty()) {
    out << "names:\n";
    for (std::size_t i = 0; i < chunk.names.size(); ++i) {
      out << "  [" << i << "] " << chunk.names[i] << '\n';
    }
  }

  out << "instructions:\n";
  for (std::size_t i = 0; i < chunk.instructions.size(); ++i) {
    const auto &instruction = chunk.instructions[i];
    out << "  " << i << " " << opcode_name(instruction.op);
    if (instruction_has_operand(instruction.op)) {
      out << " " << instruction.operand;
    }
    if (instruction_has_operand2(instruction.op)) {
      out << " " << instruction.operand2;
    }
    out << " @ " << instruction.location.line << ':'
        << instruction.location.column << '\n';
  }
}

void add_function_definition(CompilerContext &context,
                             const FunctionDefinitionStatement &definition) {
  auto name = identifier_name(*definition.name);
  if (name.empty()) {
    context.result.errors.push_back(
        {"expected function name", BytecodeSourceLocation(definition)});
    return;
  }

  if (context.function_indexes.find(name) != context.function_indexes.end()) {
    return;
  }

  auto index =
      static_cast<FunctionIndex>(context.result.program.functions.size());
  context.function_indexes.emplace(name, index);
  context.result.program.functions.push_back(BytecodeFunction{
      .name = std::move(name),
      .parameters = {},
      .chunk = {},
      .location = BytecodeSourceLocation(definition),
  });
}

void predeclare_statement_block_functions(CompilerContext &context,
                                          const StatementBlock &block) {
  for (const auto &statement : block.block) {
    if (statement->tag != AstTag::FunctionDefinitionStatement) {
      continue;
    }
    auto *definition =
        dynamic_cast<const FunctionDefinitionStatement *>(statement.get());
    if (definition != nullptr) {
      add_function_definition(context, *definition);
    }
  }
}

} // namespace

void add_number_literal(CompilerContext &context, const AstNode &root) {
  auto *num = dynamic_cast<const NumberLiteral *>(&root);
  if (num == nullptr) {
    context.result.errors.push_back(
        {"expected number literal", BytecodeSourceLocation(root)});
    return;
  }
  auto value = num->value;
  auto const_index =
      context.chunk.add_constant(BytecodeConstant::number(value));
  context.chunk.emit(OpCode::PushConstant, BytecodeSourceLocation(root),
                     const_index);
}

void add_number_literal(CompilerResult &result, const AstNode &root) {
  std::unordered_map<std::string, FunctionIndex> function_indexes;
  CompilerContext context{.result = result,
                          .chunk = result.program.main,
                          .function_indexes = function_indexes,
                          .locals = {},
                          .in_function = false};
  add_number_literal(context, root);
}

void add_string_literal(CompilerContext &context, const AstNode &root) {
  auto *str = dynamic_cast<const StringLiteral *>(&root);
  if (str == nullptr) {
    context.result.errors.push_back(
        {"expected string literal", BytecodeSourceLocation(root)});
    return;
  }
  auto value = str->value;
  auto const_index =
      context.chunk.add_constant(BytecodeConstant::string(std::string(value)));
  context.chunk.emit(OpCode::PushConstant, BytecodeSourceLocation(root),
                     const_index);
}

void add_bool_literal(CompilerContext &context, const AstNode &root) {
  auto *boolean = dynamic_cast<const BooleanLiteral *>(&root);
  if (boolean == nullptr) {
    context.result.errors.push_back(
        {"expected boolean literal", BytecodeSourceLocation(root)});
    return;
  }
  auto value = boolean->value;
  auto const_index =
      context.chunk.add_constant(BytecodeConstant::boolean(value));
  context.chunk.emit(OpCode::PushConstant, BytecodeSourceLocation(root),
                     const_index);
}

void identifier_expression(CompilerContext &context, const AstNode &root) {
  auto *ident = dynamic_cast<const IdentifierExression *>(&root);
  if (ident == nullptr) {
    context.result.errors.push_back(
        {"expected identifier", BytecodeSourceLocation(root)});
    return;
  }
  auto value = std::string(ident->value);
  if (auto local_index = find_index(context.locals, value)) {
    context.chunk.emit(OpCode::LoadLocal, BytecodeSourceLocation(root),
                       static_cast<NameIndex>(*local_index));
    return;
  }

  auto &names = context.chunk.names;
  auto ident_index = std::find(names.begin(), names.end(), value);
  if (ident_index == names.end()) {
    context.result.errors.push_back(
        {"unknown global name", BytecodeSourceLocation(root)});
    return;
  }
  context.chunk.emit(
      OpCode::LoadGlobal, BytecodeSourceLocation(root),
      static_cast<NameIndex>(std::distance(names.begin(), ident_index)));
}

void infix_expression(CompilerContext &context, const AstNode &root) {
  auto *infix = dynamic_cast<const InfixExpression *>(&root);
  if (infix == nullptr) {
    context.result.errors.push_back(
        {"expected infix expression", BytecodeSourceLocation(root)});
    return;
  }
  //
  // eval left -> left is on the stack now
  // eval right -> right is on the stack now
  // pop -> right
  // pop -> left
  // push left + right
  //
  compile_node(context, *infix->left_hand_side);
  compile_node(context, *infix->right_hand_side);
  switch (infix->op) {
  case Operator::Plus:
    context.chunk.emit(OpCode::Add, BytecodeSourceLocation(root));
    break;
  case Operator::Minus:
    context.chunk.emit(OpCode::Subtract, BytecodeSourceLocation(root));
    break;
  case Operator::Multipy:
    context.chunk.emit(OpCode::Multiply, BytecodeSourceLocation(root));
    break;
  case Operator::Divide:
    context.chunk.emit(OpCode::Divide, BytecodeSourceLocation(root));
    break;
  case Operator::Power:
    context.chunk.emit(OpCode::Power, BytecodeSourceLocation(root));
    break;
  case Operator::Lt:
    context.chunk.emit(OpCode::Less, BytecodeSourceLocation(root));
    break;
  case Operator::Gt:
    context.chunk.emit(OpCode::Greater, BytecodeSourceLocation(root));
    break;
  default:
    add_unsupported_operator_error(context.result, root);
    break;
  }
}

void prefix_expression(CompilerContext &context, const AstNode &root) {
  auto *prefix = dynamic_cast<const PrefixExpression *>(&root);
  if (prefix == nullptr) {
    context.result.errors.push_back(
        {"expected prefix expression", BytecodeSourceLocation(root)});
    return;
  }

  compile_node(context, *prefix->right_hand_side);
  switch (prefix->op) {
  case Operator::Minus:
    context.chunk.emit(OpCode::Negate, BytecodeSourceLocation(root));
    break;
  default:
    add_unsupported_operator_error(context.result, root);
    break;
  }
}

void postfix_expression(CompilerContext &context, const AstNode &root) {
  auto *postfix = dynamic_cast<const PostfixExpression *>(&root);
  if (postfix == nullptr) {
    context.result.errors.push_back(
        {"expected postfix expression", BytecodeSourceLocation(root)});
    return;
  }

  compile_node(context, *postfix->left_hand_side);
  switch (postfix->op) {
  case Operator::Year:
    context.chunk.emit(OpCode::ToYears, BytecodeSourceLocation(root));
    break;
  case Operator::Month:
    context.chunk.emit(OpCode::ToMonths, BytecodeSourceLocation(root));
    break;
  case Operator::Week:
    context.chunk.emit(OpCode::ToWeeks, BytecodeSourceLocation(root));
    break;
  case Operator::Day:
    context.chunk.emit(OpCode::ToDays, BytecodeSourceLocation(root));
    break;
  case Operator::Hours:
    context.chunk.emit(OpCode::ToHours, BytecodeSourceLocation(root));
    break;
  case Operator::Minutes:
    context.chunk.emit(OpCode::ToMinutes, BytecodeSourceLocation(root));
    break;
  case Operator::Seconds:
    context.chunk.emit(OpCode::ToSeconds, BytecodeSourceLocation(root));
    break;
  default:
    add_unsupported_operator_error(context.result, root);
    break;
  }
}

void list_expression(CompilerContext &context, const AstNode &root) {
  auto *list = dynamic_cast<const ListExpresssion *>(&root);
  if (list == nullptr) {
    context.result.errors.push_back(
        {"expected list expression", BytecodeSourceLocation(root)});
    return;
  }
  for (const auto &item : list->items) {
    compile_node(context, *item);
  }
  context.chunk.emit(OpCode::MakeList, BytecodeSourceLocation(root),
                     static_cast<std::uint32_t>(list->items.size()));
}

void assignment_statement(CompilerContext &context, const AstNode &root) {
  auto *assignment = dynamic_cast<const AssignmentStatement *>(&root);
  if (assignment == nullptr) {
    context.result.errors.push_back(
        {"expected assignment statement", BytecodeSourceLocation(root)});
    return;
  }

  auto name = identifier_name(*assignment->ident);
  compile_node(context, *assignment->expression);
  if (auto local_index = find_index(context.locals, name)) {
    context.chunk.emit(OpCode::StoreLocal, BytecodeSourceLocation(root),
                       static_cast<NameIndex>(*local_index));
    return;
  }

  if (context.in_function) {
    context.locals.push_back(name);
    context.chunk.emit(OpCode::StoreLocal, BytecodeSourceLocation(root),
                       static_cast<NameIndex>(context.locals.size() - 1));
    return;
  }

  auto name_index = context.chunk.add_name(name);
  context.chunk.emit(OpCode::StoreGlobal, BytecodeSourceLocation(root),
                     name_index);
}

void function_call_expression(CompilerContext &context, const AstNode &root) {
  auto *call = dynamic_cast<const FunctionCallExpression *>(&root);
  if (call == nullptr) {
    context.result.errors.push_back(
        {"expected function call", BytecodeSourceLocation(root)});
    return;
  }

  auto name = identifier_name(*call->function_name_identifier);
  auto function = context.function_indexes.find(name);
  if (function == context.function_indexes.end()) {
    auto builtin = find_default_vm_builtin_index(name);
    if (!builtin.has_value()) {
      context.result.errors.push_back(
          {"unknown function name", BytecodeSourceLocation(root)});
      return;
    }

    for (const auto &arg : call->args) {
      compile_node(context, *arg);
    }
    context.chunk.emit(OpCode::CallBuiltin, BytecodeSourceLocation(root),
                       *builtin, static_cast<std::uint32_t>(call->args.size()));
    return;
  }

  for (const auto &arg : call->args) {
    compile_node(context, *arg);
  }
  context.chunk.emit(OpCode::CallFunction, BytecodeSourceLocation(root),
                     function->second,
                     static_cast<std::uint32_t>(call->args.size()));
}

void return_statement(CompilerContext &context, const AstNode &root) {
  auto *return_node = dynamic_cast<const ReturnStatement *>(&root);
  if (return_node == nullptr) {
    context.result.errors.push_back(
        {"expected return statement", BytecodeSourceLocation(root)});
    return;
  }
  //
  // puts down the return on top of the stack
  //
  compile_node(context, *return_node->value);
  context.chunk.emit(OpCode::Return, BytecodeSourceLocation(root));
}

void write_statement(CompilerContext &context, const AstNode &root) {
  auto *write = dynamic_cast<const WriteStatement *>(&root);
  if (write == nullptr) {
    context.result.errors.push_back(
        {"expected write statement", BytecodeSourceLocation(root)});
    return;
  }

  compile_node(context, *write->right_hand_side);
  auto builtin =
      find_default_vm_builtin_index(write->trace ? "trace" : "write");
  if (!builtin.has_value()) {
    context.result.errors.push_back(
        {"unknown builtin name", BytecodeSourceLocation(root)});
    return;
  }
  context.chunk.emit(OpCode::CallBuiltin, BytecodeSourceLocation(root), *builtin,
                     1);
  context.chunk.emit(OpCode::Pop, BytecodeSourceLocation(root));
}

void function_definition_statement(CompilerContext &context,
                                   const AstNode &root) {
  auto *definition = dynamic_cast<const FunctionDefinitionStatement *>(&root);
  if (definition == nullptr) {
    context.result.errors.push_back(
        {"expected function definition", BytecodeSourceLocation(root)});
    return;
  }
  add_function_definition(context, *definition);

  auto name = identifier_name(*definition->name);
  auto function_index = context.function_indexes.find(name);
  // @warning this is a ai-ism just not overwrite somethign that is defined
  // later this is not how things work normally
  if (function_index == context.function_indexes.end()) {
    return;
  }

  auto &function = context.result.program.functions[function_index->second];
  function.chunk = {};
  function.parameters.clear();
  for (const auto &arg : definition->args) {
    auto arg_name = identifier_name(*arg);
    if (arg_name.empty()) {
      context.result.errors.push_back(
          {"expected parameter name", BytecodeSourceLocation(*arg)});
      continue;
    }
    function.parameters.push_back(std::move(arg_name));
  }

  CompilerContext function_context{.result = context.result,
                                   .chunk = function.chunk,
                                   .function_indexes = context.function_indexes,
                                   .locals = function.parameters,
                                   .in_function = true};
  compile_node(function_context, *definition->body);
  if (function.chunk.instructions.empty() ||
      function.chunk.instructions.back().op != OpCode::Return) {
    function.chunk.emit(OpCode::PushUnit, BytecodeSourceLocation(root));
    function.chunk.emit(OpCode::Return, BytecodeSourceLocation(root));
  }
}

void compile_if_statement(CompilerContext &context, const AstNode &root) {
  auto *if_statement = dynamic_cast<const IfStatement *>(&root);
  if (if_statement == nullptr) {
    context.result.errors.push_back(
        {"expected if statement", BytecodeSourceLocation(root)});
    return;
  }
  std::vector<int> jumps;
  for (const auto &ex_block_pair : if_statement->if_else) {
    auto &expression = ex_block_pair.first;
    auto &block = ex_block_pair.second;
    compile_node(context, *expression);
    auto pos = context.chunk.emit(OpCode::JumpIfFalse,
                                  BytecodeSourceLocation(*expression));
    compile_node(context, *block);
    jumps.push_back(
        context.chunk.emit(OpCode::Jump, BytecodeSourceLocation(*expression)));
    context.chunk.instructions[pos].operand = context.chunk.instructions.size();
  }
  if (if_statement->else_statement.has_value()) {
    auto &else_stmt = if_statement->else_statement.value();
    compile_node(context, *else_stmt);
  }
  for (auto jump : jumps) {
    context.chunk.instructions[jump].operand =
        context.chunk.instructions.size();
  }
}

void statement_block(CompilerContext &context, const AstNode &root) {
  auto *block = dynamic_cast<const StatementBlock *>(&root);
  if (block == nullptr) {
    context.result.errors.push_back(
        {"expected statement block", BytecodeSourceLocation(root)});
    return;
  }

  predeclare_statement_block_functions(context, *block);
  for (std::size_t i = 0; i < block->block.size(); ++i) {
    const auto &statement = block->block[i];
    compile_node(context, *statement);
    if (i + 1 < block->block.size() &&
        node_leaves_statement_value(statement->tag)) {
      context.chunk.emit(OpCode::Pop, BytecodeSourceLocation(*statement));
    }
  }
}

void compile_for_statement(CompilerContext &context, const AstNode &root) {
  auto *for_statement = dynamic_cast<const ForStatement *>(&root);
  if (for_statement == nullptr) {
    context.result.errors.push_back(
        {"expected for statement", BytecodeSourceLocation(root)});
    return;
  }

  auto location = BytecodeSourceLocation(root);
  auto zero_index = context.chunk.add_constant(BytecodeConstant::number(0));
  auto one_index = context.chunk.add_constant(BytecodeConstant::number(1));

  if (context.in_function) {
    auto locals_count = context.locals.size();

    auto list_local = context.locals.size();
    context.locals.push_back("__for_list");
    compile_node(context, *for_statement->list_expression);
    context.chunk.emit(OpCode::StoreLocal, location,
                       static_cast<std::uint32_t>(list_local));

    auto index_local = context.locals.size();
    context.locals.push_back("__for_index");
    context.chunk.emit(OpCode::PushConstant, location, zero_index);
    context.chunk.emit(OpCode::StoreLocal, location,
                       static_cast<std::uint32_t>(index_local));

    auto local_index = context.locals.size();
    context.locals.push_back("it");

    auto loop_start =
        static_cast<std::uint32_t>(context.chunk.instructions.size());
    context.chunk.emit(OpCode::LoadLocal, location,
                       static_cast<std::uint32_t>(index_local));
    context.chunk.emit(OpCode::LoadLocal, location,
                       static_cast<std::uint32_t>(list_local));
    context.chunk.emit(OpCode::ListLength, location);
    context.chunk.emit(OpCode::Less, location);
    auto exit_jump = context.chunk.emit(OpCode::JumpIfFalse, location);

    context.chunk.emit(OpCode::LoadLocal, location,
                       static_cast<std::uint32_t>(list_local));
    context.chunk.emit(OpCode::LoadLocal, location,
                       static_cast<std::uint32_t>(index_local));
    context.chunk.emit(OpCode::ListGet, location);
    context.chunk.emit(OpCode::StoreLocal, location,
                       static_cast<std::uint32_t>(local_index));
    compile_node(context, *for_statement->block);
    context.chunk.emit(OpCode::LoadLocal, location,
                       static_cast<std::uint32_t>(index_local));
    context.chunk.emit(OpCode::PushConstant, location, one_index);
    context.chunk.emit(OpCode::Add, location);
    context.chunk.emit(OpCode::StoreLocal, location,
                       static_cast<std::uint32_t>(index_local));
    context.chunk.emit(OpCode::Jump, location, loop_start);
    context.chunk.instructions[exit_jump].operand =
        static_cast<std::uint32_t>(context.chunk.instructions.size());

    context.locals.resize(locals_count);
    return;
  }

  auto it_name = context.chunk.add_name("it");
  auto list_name = context.chunk.add_name("__for_list");
  auto index_name = context.chunk.add_name("__for_index");

  compile_node(context, *for_statement->list_expression);
  context.chunk.emit(OpCode::StoreGlobal, location, list_name);
  context.chunk.emit(OpCode::PushConstant, location, zero_index);
  context.chunk.emit(OpCode::StoreGlobal, location, index_name);

  auto loop_start =
      static_cast<std::uint32_t>(context.chunk.instructions.size());
  context.chunk.emit(OpCode::LoadGlobal, location, index_name);
  context.chunk.emit(OpCode::LoadGlobal, location, list_name);
  context.chunk.emit(OpCode::ListLength, location);
  context.chunk.emit(OpCode::Less, location);
  auto exit_jump = context.chunk.emit(OpCode::JumpIfFalse, location);

  context.chunk.emit(OpCode::LoadGlobal, location, list_name);
  context.chunk.emit(OpCode::LoadGlobal, location, index_name);
  context.chunk.emit(OpCode::ListGet, location);
  context.chunk.emit(OpCode::StoreGlobal, location, it_name);
  compile_node(context, *for_statement->block);
  context.chunk.emit(OpCode::LoadGlobal, location, index_name);
  context.chunk.emit(OpCode::PushConstant, location, one_index);
  context.chunk.emit(OpCode::Add, location);
  context.chunk.emit(OpCode::StoreGlobal, location, index_name);
  context.chunk.emit(OpCode::Jump, location, loop_start);
  context.chunk.instructions[exit_jump].operand =
      static_cast<std::uint32_t>(context.chunk.instructions.size());
  context.chunk.emit(OpCode::RemoveGlobal, location, list_name);
  context.chunk.emit(OpCode::RemoveGlobal, location, index_name);
  context.chunk.emit(OpCode::RemoveGlobal, location, it_name);
}

void compile_node(CompilerContext &context, const AstNode &root) {
  switch (root.tag) {
  case AstTag::NumberLiteral: {
    add_number_literal(context, root);
    break;
  }
  case AstTag::StringLiteral: {
    add_string_literal(context, root);
    break;
  }
  case AstTag::BooleanLiteral: {
    add_bool_literal(context, root);
    break;
  }
  case AstTag::Identifier: {
    identifier_expression(context, root);
    break;
  }
  case AstTag::InfixExpression: {
    infix_expression(context, root);
    break;
  }
  case AstTag::PrefixExpression: {
    prefix_expression(context, root);
    break;
  }
  case AstTag::PostfixExpression: {
    postfix_expression(context, root);
    break;
  }
  case AstTag::FunctionCallExpression: {
    function_call_expression(context, root);
    break;
  }
  case AstTag::AssignmentStatement: {
    assignment_statement(context, root);
    break;
  }
  case AstTag::StatementBlock: {
    statement_block(context, root);
    break;
  }
  case AstTag::ListExpression: {
    list_expression(context, root);
    break;
  }
  case AstTag::FunctionDefinitionStatement: {
    function_definition_statement(context, root);
    break;
  }
  case AstTag::ReturnStatement: {
    return_statement(context, root);
    break;
  }
  case AstTag::WriteStatement: {
    write_statement(context, root);
    break;
  }
  case AstTag::IfStatement: {
    compile_if_statement(context, root);
    break;
  }
  case AstTag::ForStatement:
    compile_for_statement(context, root);
    break;
  }
}

CompilerResult compile_program(const AstNode &root) {
  std::unordered_map<std::string, FunctionIndex> function_indexes;
  CompilerResult result;
  CompilerContext context{.result = result,
                          .chunk = result.program.main,
                          .function_indexes = function_indexes,
                          .locals = {},
                          .in_function = false};
  compile_node(context, root);
  return result;
}

void print_bytecode(const BytecodeProgram &program) {
  print_bytecode(program, std::cout);
}

void print_bytecode(const BytecodeProgram &program, std::ostream &out) {
  print_chunk("main", program.main, out);
  for (std::size_t i = 0; i < program.functions.size(); ++i) {
    const auto &function = program.functions[i];
    out << '\n' << "function [" << i << "] " << function.name << '(';
    for (std::size_t parameter = 0; parameter < function.parameters.size();
         ++parameter) {
      if (parameter != 0) {
        out << ", ";
      }
      out << function.parameters[parameter];
    }
    out << ") @ " << function.location.line << ':' << function.location.column
        << '\n';
    print_chunk(function.name, function.chunk, out);
  }
}
