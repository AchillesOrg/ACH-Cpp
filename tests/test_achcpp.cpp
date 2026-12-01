#include "codegen.hpp"
#include "explain.hpp"
#include "interp.hpp"
#include "lexer.hpp"
#include "parser.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>

namespace {

int g_passed = 0;
int g_failed = 0;

#define ASSERT_TRUE(cond)                                                     \
    do {                                                                      \
        if (!(cond)) {                                                        \
            throw std::runtime_error(std::string("Assertion failed: ") + #cond); \
        }                                                                     \
    } while (0)

#define ASSERT_EQ(a, b)                                                       \
    do {                                                                      \
        auto _a = (a);                                                        \
        auto _b = (b);                                                        \
        if (!(_a == _b)) {                                                    \
            std::ostringstream _oss;                                          \
            _oss << "Expected equal: " << _a << " != " << _b;                 \
            throw std::runtime_error(_oss.str());                             \
        }                                                                     \
    } while (0)

void run_test(const std::string& name, void (*fn)()) {
    try {
        fn();
        ++g_passed;
        std::cout << "  [PASS] " << name << "\n";
    } catch (const std::exception& e) {
        ++g_failed;
        std::cout << "  [FAIL] " << name << ": " << e.what() << "\n";
    }
}

std::string run_source(const std::string& src, ach::Value* ret_out = nullptr) {
    ach::Lexer lx(src);
    auto toks = lx.tokenize();
    ach::Parser ps(std::move(toks));
    auto prog = ps.parse_program();
    std::ostringstream out;
    ach::Interpreter interp(out);
    ach::Value v = interp.run_program(std::move(prog));
    if (ret_out) *ret_out = v;
    return out.str();
}

std::string read_file_str(const std::string& path) {
    std::ifstream ifs(path);
    ASSERT_TRUE(static_cast<bool>(ifs));
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

void test_lexer_basic() {
    std::string src = R"(
        // line comment
        /* block comment */
        fn main() -> int {
            let x: int = 42;
            mut y = 3.14;
            manual { let p = alloc(x); free(p); }
            return 0;
        }
    )";
    ach::Lexer lx(src);
    auto toks = lx.tokenize();
    ASSERT_TRUE(toks.size() > 20);
    ASSERT_TRUE(toks[0].kind == ach::TokenKind::KwFn);
    ASSERT_TRUE(toks[1].kind == ach::TokenKind::Ident && toks[1].text == "main");
    ASSERT_TRUE(toks.back().kind == ach::TokenKind::Eof);

    bool threw = false;
    try {
        ach::Lexer bad("\"unterminated");
        bad.tokenize();
    } catch (const ach::LexError&) {
        threw = true;
    }
    ASSERT_TRUE(threw);
}

void test_parser_and_errors() {
    std::string src = R"(
        struct Point { x: int, y: int }
        impl Point {
            fn sum(self) -> int { return self.x + self.y; }
        }
        fn main() -> int {
            let p = Point { x: 2, y: 3 };
            return p.sum();
        }
    )";
    ach::Lexer lx(src);
    ach::Parser ps(lx.tokenize());
    auto prog = ps.parse_program();
    ASSERT_EQ(prog.stmts.size(), static_cast<size_t>(3));

    bool threw = false;
    try {
        ach::Lexer bad_lx("let x = 10"); // missing ';'
        ach::Parser bad_ps(bad_lx.tokenize());
        bad_ps.parse_program();
    } catch (const ach::ParseError& e) {
        threw = true;
        ASSERT_TRUE(!e.hint.empty());
    }
    ASSERT_TRUE(threw);
}

void test_interpreter_control_flow_and_recursion() {
    std::string src = R"(
        fn fib(n: int) -> int {
            if n <= 1 { return n; }
            return fib(n - 1) + fib(n - 2);
        }
        fn main() -> int {
            mut sum: int = 0;
            for i in 0..5 {
                sum += i;
            }
            mut w: int = 0;
            while w < 3 {
                w += 1;
            }
            print(sum, w, fib(10));
            return fib(10);
        }
    )";
    ach::Value ret;
    std::string out = run_source(src, &ret);
    ASSERT_EQ(out, std::string("10 3 55\n"));
    ASSERT_TRUE(ret.is_int());
    ASSERT_EQ(std::get<int64_t>(ret.data), static_cast<int64_t>(55));
}

void test_immutability_and_arrays() {
    std::string src = R"(
        fn main() -> int {
            mut nums: [int] = [1, 2, 3];
            nums.push(4);
            let popped: int = nums.pop();
            mut acc: int = 0;
            for n in nums {
                acc += n;
            }
            print(nums.len(), popped, acc);
            return 0;
        }
    )";
    std::string out = run_source(src);
    ASSERT_EQ(out, std::string("3 4 6\n"));

    bool threw = false;
    try {
        run_source("fn main() -> int { let x: int = 5; x = 6; return x; }");
    } catch (const ach::RuntimeError&) {
        threw = true;
    }
    ASSERT_TRUE(threw);
}

void test_structs_classes_and_methods() {
    std::string src = R"(
        class Counter {
            value: int,
            fn inc(mut self, by: int) -> int {
                self.value += by;
                return self.value;
            }
        }
        struct Vec2 { x: float, y: float }
        impl Vec2 {
            fn len(self) -> float {
                return sqrt(self.x * self.x + self.y * self.y);
            }
        }
        fn main() -> int {
            mut c = Counter { value: 10 };
            c.inc(5);
            let v = Vec2 { x: 3.0, y: 4.0 };
            print(c.value, v.len());
            return 0;
        }
    )";
    std::string out = run_source(src);
    ASSERT_EQ(out, std::string("15 5\n"));
}

void test_manual_and_automatic_memory() {
    std::string src = read_file_str("examples/memory.ach");
    ach::Lexer lx(src);
    ach::Parser ps(lx.tokenize());
    auto prog = ps.parse_program();
    std::ostringstream out;
    ach::Interpreter interp(out);
    interp.run_program(std::move(prog));
    ASSERT_EQ(interp.live_manual_allocs(), static_cast<size_t>(0));
    ASSERT_TRUE(out.str().find("Manual int after: 99") != std::string::npos);
    ASSERT_TRUE(out.str().find("Updated manual struct: 128") != std::string::npos);

    // Use-after-free detection
    bool uaf_caught = false;
    try {
        run_source("fn main() -> int { manual { let p = alloc(10); free(p); return *p; } }");
    } catch (const ach::RuntimeError& e) {
        uaf_caught = std::string(e.what()).find("Use-after-free") != std::string::npos;
    }
    ASSERT_TRUE(uaf_caught);

    // Double-free detection
    bool df_caught = false;
    try {
        run_source("fn main() -> int { manual { let p = alloc(10); free(p); free(p); } return 0; }");
    } catch (const ach::RuntimeError& e) {
        df_caught = std::string(e.what()).find("Double-free") != std::string::npos;
    }
    ASSERT_TRUE(df_caught);
}

void test_explain_mode() {
    std::string src = read_file_str("examples/memory.ach");
    auto res = ach::explain_source(src, "examples/memory.ach");
    ASSERT_TRUE(res.ok);
    ASSERT_TRUE(res.report.find("no heap allocation is required") != std::string::npos);
    ASSERT_TRUE(res.report.find("RAII-managed") != std::string::npos);
    ASSERT_TRUE(res.report.find("Manual heap allocation") != std::string::npos);
    ASSERT_TRUE(res.report.find("Releases raw heap allocation") != std::string::npos);

    // Error explanation mode
    auto bad = ach::explain_source("fn main() -> int {\n  let x = 10\n}\n", "broken.ach");
    ASSERT_TRUE(!bad.ok);
    ASSERT_TRUE(bad.report.find("Syntax Error") != std::string::npos);
    ASSERT_TRUE(bad.report.find("How to fix:") != std::string::npos);
}

void test_calculator_example() {
    std::string src = read_file_str("examples/calculator.ach");
    std::string out = run_source(src);
    ASSERT_TRUE(out.find("12 + 8 = 20") != std::string::npos);
    ASSERT_TRUE(out.find("20 * 3.5 = 70") != std::string::npos);
    ASSERT_TRUE(out.find("70 - 14 = 56") != std::string::npos);
    ASSERT_TRUE(out.find("56 / 7 = 8") != std::string::npos);
    ASSERT_TRUE(out.find("Operations performed: 4") != std::string::npos);
}

void test_emit_cpp_and_native_build() {
    const std::vector<std::string> examples = {
        "examples/hello.ach",
        "examples/structs.ach",
        "examples/calculator.ach",
        "examples/memory.ach"
    };

    for (const auto& ex : examples) {
        std::string src = read_file_str(ex);
        std::string interp_out = run_source(src);

        ach::Lexer lx(src);
        ach::Parser ps(lx.tokenize());
        auto prog = ps.parse_program();
        ach::CppCodegen cg;
        std::string cpp = cg.emit(prog);
        ASSERT_TRUE(cpp.find("int main()") != std::string::npos);

        auto stem = std::filesystem::path(ex).stem().string();
        auto tmp_cpp = std::filesystem::temp_directory_path() / ("achcpp_test_" + stem + ".cpp");
        auto tmp_bin = std::filesystem::temp_directory_path() / ("achcpp_test_" + stem + ".bin");
        auto tmp_out = std::filesystem::temp_directory_path() / ("achcpp_test_" + stem + ".out");

        {
            std::ofstream ofs(tmp_cpp);
            ofs << cpp;
        }

        std::string compile_cmd = "c++ -std=c++20 -O2 -Wall -Wextra -Wpedantic \"" +
                                  tmp_cpp.string() + "\" -o \"" + tmp_bin.string() + "\"";
        int rc = std::system(compile_cmd.c_str());
        ASSERT_EQ(rc, 0);

        std::string run_cmd = "\"" + tmp_bin.string() + "\" > \"" + tmp_out.string() + "\"";
        rc = std::system(run_cmd.c_str());
        ASSERT_EQ(rc, 0);

        std::string native_out = read_file_str(tmp_out.string());
        ASSERT_EQ(native_out, interp_out);

        std::error_code ec;
        std::filesystem::remove(tmp_cpp, ec);
        std::filesystem::remove(tmp_bin, ec);
        std::filesystem::remove(tmp_out, ec);
    }
}

} // namespace

int main() {
    std::cout << "Running ACH-Cpp test suite...\n";
    run_test("Lexer basics & error handling", test_lexer_basic);
    run_test("Parser & syntax error hints", test_parser_and_errors);
    run_test("Interpreter control flow & recursion", test_interpreter_control_flow_and_recursion);
    run_test("Immutability & arrays", test_immutability_and_arrays);
    run_test("Structs, classes & impl methods", test_structs_classes_and_methods);
    run_test("Automatic & manual memory (alloc/free/UAF/DF)", test_manual_and_automatic_memory);
    run_test("Offline Explain Mode (--explain)", test_explain_mode);
    run_test("Calculator example", test_calculator_example);
    run_test("emit-cpp transpilation & native C++20 build", test_emit_cpp_and_native_build);

    std::cout << "\nResults: " << g_passed << " passed, " << g_failed << " failed.\n";
    return g_failed == 0 ? 0 : 1;
}
