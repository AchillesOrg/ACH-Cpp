#pragma once

#include "token.hpp"
#include <stdexcept>
#include <string>
#include <vector>

namespace ach {

struct LexError : public std::runtime_error {
    int line;
    int col;
    LexError(const std::string& msg, int l, int c)
        : std::runtime_error(msg), line(l), col(c) {}
};

class Lexer {
public:
    explicit Lexer(std::string source);
    std::vector<Token> tokenize();

private:
    char peek(size_t offset = 0) const;
    char advance();
    bool is_at_end() const;
    void skip_whitespace_and_comments();
    Token scan_number();
    Token scan_string();
    Token scan_ident();

    std::string source_;
    size_t pos_ = 0;
    int line_ = 1;
    int col_ = 1;
};

} // namespace ach
