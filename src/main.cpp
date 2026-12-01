#include "codegen.hpp"
#include "explain.hpp"
#include "interp.hpp"
#include "lexer.hpp"
#include "parser.hpp"
#include "repl.hpp"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

namespace {

constexpr const char* kVersion = "0.1.0";

void print_usage() {
    std::cout << "ACH-Cpp (" << kVersion << ") — Simplified C++ with automatic memory by default and manual control\n\n"
              << "Usage:\n"
              << "  achcpp run <file.ach>              Run via fast built-in AST interpreter\n"
              << "  achcpp <file.ach>                  Shorthand for `achcpp run <file.ach>`\n"
              << "  achcpp <file.ach> --explain        Offline line-by-line AST/type/memory explanation\n"
              << "  achcpp explain <file.ach>          Offline line-by-line AST/type/memory explanation\n"
              << "  achcpp emit-cpp <file.ach> [-o f]  Transpile .ach to standalone C++20\n"
              << "  achcpp build <file.ach> [-o out]   Transpile to C++20 and compile native binary\n"
              << "  achcpp repl                        Start interactive REPL\n"
              << "  achcpp --version | --help          Show version or help\n";
}

std::string read_file(const std::string& path) {
    std::ifstream ifs(path);
    if (!ifs) {
        throw std::runtime_error("Could not open file: " + path);
    }
    std::ostringstream oss;
    oss << ifs.rdbuf();
    return oss.str();
}

int cmd_run(const std::string& path) {
    std::string source = read_file(path);
    ach::Lexer lexer(source);
    auto tokens = lexer.tokenize();
    ach::Parser parser(std::move(tokens));
    ach::Program prog = parser.parse_program();
    ach::Interpreter interp(std::cout);
    ach::Value res = interp.run_program(std::move(prog));
    if (res.is_int()) {
        return static_cast<int>(std::get<int64_t>(res.data));
    }
    return 0;
}

int cmd_explain(const std::string& path) {
    std::string source = read_file(path);
    auto result = ach::explain_source(source, path);
    std::cout << result.report;
    return result.ok ? 0 : 1;
}

int cmd_emit_cpp(const std::string& path, const std::string& out_path) {
    std::string source = read_file(path);
    ach::Lexer lexer(source);
    auto tokens = lexer.tokenize();
    ach::Parser parser(std::move(tokens));
    ach::Program prog = parser.parse_program();
    ach::CppCodegen codegen;
    std::string cpp = codegen.emit(prog);

    if (out_path.empty()) {
        std::cout << cpp;
    } else {
        std::ofstream ofs(out_path);
        if (!ofs) throw std::runtime_error("Could not write output file: " + out_path);
        ofs << cpp;
    }
    return 0;
}

int cmd_build(const std::string& path, const std::string& out_path) {
    std::string source = read_file(path);
    ach::Lexer lexer(source);
    auto tokens = lexer.tokenize();
    ach::Parser parser(std::move(tokens));
    ach::Program prog = parser.parse_program();
    ach::CppCodegen codegen;
    std::string cpp = codegen.emit(prog);

    std::filesystem::path src_p(path);
    std::string binary = out_path.empty() ? src_p.stem().string() : out_path;
    std::filesystem::path tmp_cpp = std::filesystem::temp_directory_path() /
                                    ("achcpp_" + src_p.stem().string() + ".cpp");

    {
        std::ofstream ofs(tmp_cpp);
        if (!ofs) throw std::runtime_error("Could not create temporary C++ file");
        ofs << cpp;
    }

    const char* cxx_env = std::getenv("CXX");
    std::string cxx = (cxx_env && *cxx_env) ? cxx_env : "c++";
    std::string cmd = cxx + " -std=c++20 -O2 \"" + tmp_cpp.string() + "\" -o \"" + binary + "\"";
    int rc = std::system(cmd.c_str());

    std::error_code ec;
    std::filesystem::remove(tmp_cpp, ec);

    if (rc != 0) {
        std::cerr << "Error: C++20 compilation failed (exit code " << rc << ")\n";
        return 1;
    }
    return 0;
}

} // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        print_usage();
        return 0;
    }

    std::vector<std::string> args;
    for (int i = 1; i < argc; ++i) args.emplace_back(argv[i]);

    bool explain_flag = false;
    std::vector<std::string> filtered;
    for (const auto& a : args) {
        if (a == "--explain") {
            explain_flag = true;
        } else {
            filtered.push_back(a);
        }
    }

    if (filtered.empty()) {
        print_usage();
        return 0;
    }

    const std::string& cmd = filtered[0];

    try {
        if (cmd == "--help" || cmd == "-h" || cmd == "help") {
            print_usage();
            return 0;
        }
        if (cmd == "--version" || cmd == "-v" || cmd == "version") {
            std::cout << "achcpp " << kVersion << "\n";
            return 0;
        }
        if (cmd == "repl") {
            return ach::run_repl();
        }
        if (cmd == "explain") {
            if (filtered.size() < 2) {
                std::cerr << "Usage: achcpp explain <file.ach>\n";
                return 1;
            }
            return cmd_explain(filtered[1]);
        }
        if (cmd == "run") {
            if (filtered.size() < 2) {
                std::cerr << "Usage: achcpp run <file.ach>\n";
                return 1;
            }
            if (explain_flag) return cmd_explain(filtered[1]);
            return cmd_run(filtered[1]);
        }
        if (cmd == "emit-cpp") {
            if (filtered.size() < 2) {
                std::cerr << "Usage: achcpp emit-cpp <file.ach> [-o out.cpp]\n";
                return 1;
            }
            std::string out_path;
            for (size_t i = 2; i + 1 < filtered.size(); ++i) {
                if (filtered[i] == "-o") out_path = filtered[i + 1];
            }
            return cmd_emit_cpp(filtered[1], out_path);
        }
        if (cmd == "build") {
            if (filtered.size() < 2) {
                std::cerr << "Usage: achcpp build <file.ach> [-o out]\n";
                return 1;
            }
            std::string out_path;
            for (size_t i = 2; i + 1 < filtered.size(); ++i) {
                if (filtered[i] == "-o") out_path = filtered[i + 1];
            }
            return cmd_build(filtered[1], out_path);
        }

        // Shorthand: `achcpp file.ach` or `achcpp file.ach --explain`
        if (explain_flag) {
            return cmd_explain(cmd);
        }
        return cmd_run(cmd);
    } catch (const ach::LexError& e) {
        std::cerr << "LexError [" << e.line << ":" << e.col << "]: " << e.what() << "\n";
        return 1;
    } catch (const ach::ParseError& e) {
        std::cerr << "ParseError [" << e.line << ":" << e.col << "]: " << e.what() << "\n";
        if (!e.hint.empty()) std::cerr << "Hint: " << e.hint << "\n";
        return 1;
    } catch (const ach::RuntimeError& e) {
        std::cerr << "RuntimeError";
        if (e.line > 0) std::cerr << " [line " << e.line << "]";
        std::cerr << ": " << e.what() << "\n";
        return 1;
    } catch (const std::exception& e) {
        std::cerr << "Error: " << e.what() << "\n";
        return 1;
    }
}
