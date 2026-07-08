# Performance Testing

Performance tests should measure the interpreter in layers instead of only timing
the command line executable. The full executable includes file IO, tokenizing,
parsing, compiling, VM execution, and currently bytecode printing.

## Build

Use the release binary for timing:

```sh
make release
```

Do not benchmark the default build. The default C++ flags use `-O0 -g`, which is
useful for debugging but not representative for runtime performance.

Also avoid timing bytecode printing. `main.cc` currently calls
`print_bytecode(res.program)` before running the VM, so command line timings will
include disassembly output unless that is disabled or guarded behind a flag.

## Measure Stages Separately

Break the pipeline into separate measurements:

```text
source text -> tokenize -> parse -> compile to bytecode -> run VM
```

Useful benchmark modes:

```text
tokenize only
parse only
compile only
VM run only
end-to-end
```

This makes it clear whether a slowdown is in the frontend or in runtime
execution.

## Benchmark Harness

Add a separate benchmark binary, for example `bench.cc`, rather than using the
normal CLI for all measurements.

The harness should:

1. Read a program file.
2. Tokenize, parse, and compile it.
3. For VM benchmarks, run the compiled bytecode many times.
4. Report elapsed time and iterations per second.
5. Keep correctness checks separate from timing.

Example interface:

```sh
bin/bench parse tests/bench/large_expr.ardi
bin/bench compile tests/bench/functions.ardi
bin/bench run tests/bench/loops.ardi --iterations 10000
bin/bench e2e tests/bench/realistic.ardi --iterations 1000
```

For VM-only timings, compile once and run many times. Otherwise parser and
compiler costs can hide VM performance.

## Benchmark Programs

Keep benchmark programs focused on different pressure points:

```text
arithmetic.ardi    numeric operation dispatch
globals.ardi       assignment, load, and store overhead
functions.ardi     function call overhead
nested_loops.ardi  branch and loop dispatch overhead
lists.ardi         list allocation, indexing, and iteration
strings.ardi       string allocation and copying
io.ardi            read_to_string and write behavior
realistic.ardi     representative DSM-style workload
```

Avoid `write(...)` inside hot loops unless output performance is the thing being
measured. Console IO will dominate interpreter costs.

## CLI Timing

Use `hyperfine` for end-to-end command line measurements:

```sh
hyperfine --warmup 5 './bin/c-arden-release tests/bench/arithmetic.ardi'
```

This is useful for user-visible runtime, but it includes process startup, file
reading, parsing, compiling, VM execution, and any output produced by the
program.

## Profiling

After a benchmark identifies a slowdown, profile the relevant case.

CPU profiling:

```sh
perf record --call-graph=dwarf ./bin/c-arden-release tests/bench/arithmetic.ardi
perf report
```

Allocation profiling:

```sh
valgrind --tool=massif ./bin/c-arden-release tests/bench/lists.ardi
```

Instruction-level profiling:

```sh
valgrind --tool=callgrind ./bin/c-arden-release tests/bench/functions.ardi
```

## Regression Tracking

Correctness tests should continue to use:

```sh
make test
```

Performance tests should be separate, for example:

```sh
make bench
```

Do not fail performance tests on tiny timing differences. If automated failure is
needed, use a large threshold such as a 20% slowdown against a recorded baseline.

## Likely Hotspots

Areas to watch in this interpreter:

```text
VM dispatch loop
std::variant access in VmValue
garbage collector allocation paths
function call frame setup
builtin call overhead
parser AST allocation
bytecode printing in main
```

The first practical improvement is to add a benchmark harness that supports
`parse`, `compile`, `run`, and `e2e` modes, then disable or flag-gate bytecode
printing for release CLI runs.
