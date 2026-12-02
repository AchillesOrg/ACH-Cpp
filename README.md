<img src="assets/logo.svg" alt="ACH-Cpp logo" width="128" height="128" />

# ACH-Cpp (`achcpp`)

**ACH-Cpp** is a fast, zero-dependency C++20 implementation of the Achilles C++-inspired programming language (`.ach`).

> **C++ with simplified syntax and automatic memory management by default, while retaining manual control.**

No header-file boilerplate, no `.h`/`.cpp` splits — write clean, modern code that runs immediately in the built-in AST interpreter or compiles directly to standalone native C++20.

## Key Features

- **Simplified C++-familiar syntax**: `fn`, `let` (immutable) / `mut` (mutable), `struct` / `class`, `impl` blocks, `if / else`, `while`, `for i in 0..10`, arrays `[T]`, strings, functions, recursion, and methods.
- **Automatic memory management by default**: Stack values and RAII-managed containers (`string`, `[T]`, structs) are cleaned up automatically with zero `new`/`delete` boilerplate.
- **Optional manual memory control**: Drop into a `manual { ... }` block with `alloc<T>(val)`, `*ptr`, `ptr->field`, and `free(ptr)` whenever you want explicit heap control. The interpreter catches use-after-free and double-free bugs; `emit-cpp` generates real C++20 `new`/`delete` pointers.
- **Offline Explain Mode (`--explain`)**: Deterministic, AST + type-driven line-by-line explanations showing calls, types passed/returned, memory behavior (stack vs. RAII vs. manual heap), and helpful error diagnostics.
- **Dual execution modes**:
  - `achcpp run <file.ach>` — Fast built-in AST interpreter
  - `achcpp emit-cpp <file.ach>` — Transpile `.ach` to clean standalone C++20
  - `achcpp build <file.ach> -o out` — Transpile to C++20 and compile a native binary
  - `achcpp <file.ach> --explain` / `achcpp explain <file.ach>` — Offline line-by-line code & memory explainer
  - `achcpp repl` — Interactive REPL with `:explain` and `:cpp` commands
- **Zero external dependencies**: Pure C++20 standard library.

## Quick Install

```sh
curl -fsSL https://hub.mandrusia.tech/AchillesOrg/ACH-Cpp/raw/main/install.sh | sh
```

## Quick Start

```bash
make
make test
```

### Run an example
```bash
./build/achcpp run examples/hello.ach
./build/achcpp run examples/structs.ach
./build/achcpp run examples/fibonacci.ach
./build/achcpp run examples/calculator.ach
./build/achcpp run examples/memory.ach
```

### Explain Mode (offline)
```bash
./build/achcpp examples/memory.ach --explain
# or
./build/achcpp explain examples/structs.ach
```

### Transpile to C++20 or build a native binary
```bash
./build/achcpp emit-cpp examples/hello.ach
./build/achcpp build examples/fibonacci.ach -o fib
./fib
```

### Interactive REPL
```bash
./build/achcpp repl
```

### Install locally
```bash
make install
```

## Language Snapshot

```ach
struct Vec2 {
    x: float,
    y: float
}

impl Vec2 {
    fn len(self) -> float {
        return sqrt(self.x * self.x + self.y * self.y);
    }
}

fn main() -> int {
    // Automatic value/RAII memory by default
    let v: Vec2 = Vec2 { x: 3.0, y: 4.0 };
    print("Length:", v.len());

    // Optional manual memory control
    manual {
        let p = alloc<int>(42);
        *p = 99;
        print("Manual value:", *p);
        free(p);
    }
    return 0;
}
```

## License

MIT License — see [LICENSE](LICENSE).
