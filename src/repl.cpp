#include "repl.hpp"

#include "codegen.hpp"
#include "explain.hpp"
#include "interp.hpp"
#include "lexer.hpp"
#include "parser.hpp"
#include <iostream>
#include <string>

namespace ach {

namespace {

int brace_delta(const std::string& s) {
    int delta = 0;
    bool in_str = false;
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '"' && (i == 0 || s[i - 1] != '\\')) {
            in_str = !in_str;
        } else if (!in_str) {
            if (s[i] == '{') ++delta;
            else if (s[i] == '}') --delta;
        }
    }
    return delta;
}

std::string trim_ws(const std::string& s) {
    size_t a = s.find_first_not_of(" \t\r\n");
    if (a == std::string::npos) return "";
    size_t b = s.find_last_not_of(" \t\r\n");
    return s.substr(a, b - a + 1);
}

} // namespace

int run_repl() {
    std::cout << "ACH-Cpp 0.1.0 REPL (C++20-inspired | automatic memory + manual control)\n";
    std::cout << "Type :help for commands, :quit to exit.\n";

    Interpreter interp(std::cout);
    std::string buffer;
    int depth = 0;

    while (true) {
        std::cout << (depth > 0 ? "...> " : "ach> ") << std::flush;
        std::string line;
        if (!std::getline(std::cin, line)) {
            std::cout << "\n";
            break;
        }

        std::string trimmed = trim_ws(line);
        if (depth == 0) {
            if (trimmed.empty()) continue;
            if (trimmed == ":quit" || trimmed == ":exit") break;
            if (trimmed == ":help") {
                std::cout << "Commands:\n"
                          << "  :help             Show this help message\n"
                          << "  :reset            Reset REPL environment\n"
                          << "  :explain <code>   Explain a snippet line-by-line\n"
                          << "  :cpp <code>       Emit C++20 for a snippet\n"
                          << "  :quit / :exit     Exit the REPL\n";
                continue;
            }
            if (trimmed == ":reset") {
                interp.reset();
                std::cout << "Environment reset.\n";
                continue;
            }
            if (trimmed.rfind(":explain ", 0) == 0) {
                std::string code = trimmed.substr(9);
                auto res = explain_source(code, "<repl>");
                std::cout << res.report;
                continue;
            }
            if (trimmed.rfind(":cpp ", 0) == 0) {
                std::string code = trimmed.substr(5);
                try {
                    Lexer lx(code);
                    Parser ps(lx.tokenize());
                    Program prog = ps.parse_program();
                    CppCodegen cg;
                    std::cout << cg.emit(prog);
                } catch (const std::exception& e) {
                    std::cerr << "Error: " << e.what() << "\n";
                }
                continue;
            }
        }

        buffer += line + "\n";
        depth += brace_delta(line);
        if (depth > 0) continue;
        depth = 0;

        std::string src = trim_ws(buffer);
        buffer.clear();
        if (src.empty()) continue;

        // Allow bare expressions in REPL without trailing ';'
        bool auto_semi = (src.back() != ';' && src.back() != '}');
        std::string eval_src = auto_semi ? (src + ";") : src;

        try {
            Lexer lexer(eval_src);
            auto tokens = lexer.tokenize();
            Parser parser(std::move(tokens));
            Program prog = parser.parse_program();
            Value res = interp.eval_repl(std::move(prog));
            if (!res.is_null()) {
                std::cout << res.to_string() << "\n";
            }
        } catch (const LexError& e) {
            std::cerr << "LexError [" << e.line << ":" << e.col << "]: " << e.what() << "\n";
        } catch (const ParseError& e) {
            std::cerr << "ParseError [" << e.line << ":" << e.col << "]: " << e.what() << "\n";
        } catch (const RuntimeError& e) {
            std::cerr << "RuntimeError: " << e.what() << "\n";
        }
    }
    return 0;
}

} // namespace ach
