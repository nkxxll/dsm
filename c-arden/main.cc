#include "compiler.hh"
#include "interpreter.hh"
#include "parser.hh"
#include "tokenizer.hh"
#include "vm.hh"

#include <cstdio>
#include <cstring>
#include <exception>
#include <fstream>
#include <iostream>
#include <iterator>
#include <string>
#include <vector>

static void print_help() {
  std::cout << "c-arden <file> [-v|--verbose]" << std::endl;
  std::cout << "--verbose|-v" << std::endl;
  std::cout << "\tprint the bytecode and run the program" << std::endl;
}

static void print_diagnostics(const char *kind,
                              const std::vector<Diagnostic> &errors) {
  for (const auto &error : errors) {
    std::fprintf(stderr, "%s error at %zu:%zu: %s\n", kind, error.location.line,
                 error.location.column, error.message.c_str());
  }
}

int main(int argc, char *argv[]) {
  if (argc < 2) {
    std::fprintf(stderr, "Usage: %s <input_file>\n", argv[0]);
    return 1;
  }

  const char *input_file = argv[1];
  std::ifstream file(input_file, std::ios::binary);
  if (!file) {
    std::fprintf(stderr, "Could not open file: %s\n", input_file);
    return 1;
  }

  std::string input((std::istreambuf_iterator<char>(file)),
                    std::istreambuf_iterator<char>());
  Tokenizer tokenizer{};
  init_tokenizer(tokenizer, input_file, input);

  try {
    Parser parser = make_parser(input, tokenizer);
    auto ast = parse_statement_block(parser);
    auto next = tokenizer_next_token(tokenizer);
    if (next.type != Type::Eof) {
      throw ParserError("unexpected token after statement block", next);
    }

    auto res = compile_program(*ast);
    if (!res.ok()) {
      print_diagnostics("Compile", res.errors);
      destroy_tokenizer(tokenizer);
      return 1;
    }

    if (argc >= 3 &&
        (strcmp(argv[2], "--verbose") == 0 || strcmp(argv[2], "-v") == 0)) {
      print_bytecode(res.program);
    } else if (argc >= 3) {
      print_help();
      exit(1);
    }

    auto vm = make_vm(res.program);
    auto vm_res = run(vm);
    if (!vm_res.ok()) {
      print_diagnostics("Runtime", vm_res.errors);
      destroy_tokenizer(tokenizer);
      return 1;
    }
  } catch (const ParserError &error) {
    std::fprintf(stderr, "Parse error: %s\n", error.what());
    destroy_tokenizer(tokenizer);
    return 1;
  } catch (const RuntimeError &error) {
    std::fprintf(stderr, "Runtime error: %s\n", error.what());
    destroy_tokenizer(tokenizer);
    return 1;
  } catch (const std::exception &error) {
    std::fprintf(stderr, "Error: %s\n", error.what());
    destroy_tokenizer(tokenizer);
    return 1;
  }

  destroy_tokenizer(tokenizer);
  return 0;
}
