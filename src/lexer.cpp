#include "lexer.hpp"

#include <cctype>
#include <unordered_map>

namespace ach {

Lexer::Lexer(std::string source) : source_(std::move(source)) {}

bool Lexer::is_at_end() const {
    return pos_ >= source_.size();
}

char Lexer::peek(size_t offset) const {
    if (pos_ + offset >= source_.size()) return '\0';
    return source_[pos_ + offset];
}

char Lexer::advance() {
    char c = source_[pos_++];
    if (c == '\n') {
        ++line_;
        col_ = 1;
    } else {
        ++col_;
    }
    return c;
}

void Lexer::skip_whitespace_and_comments() {
    while (!is_at_end()) {
        char c = peek();
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            advance();
        } else if (c == '/' && peek(1) == '/') {
            while (!is_at_end() && peek() != '\n') advance();
        } else if (c == '/' && peek(1) == '*') {
            int start_line = line_;
            int start_col = col_;
            advance();
            advance();
            bool closed = false;
            while (!is_at_end()) {
                if (peek() == '*' && peek(1) == '/') {
                    advance();
                    advance();
                    closed = true;
                    break;
                }
                advance();
            }
            if (!closed) {
                throw LexError("Unterminated block comment", start_line, start_col);
            }
        } else {
            break;
        }
    }
}

Token Lexer::scan_number() {
    int start_line = line_;
    int start_col = col_;
    std::string num;
    bool is_float = false;

    while (!is_at_end() && std::isdigit(static_cast<unsigned char>(peek()))) {
        num.push_back(advance());
    }

    if (peek() == '.' && std::isdigit(static_cast<unsigned char>(peek(1)))) {
        is_float = true;
        num.push_back(advance()); // '.'
        while (!is_at_end() && std::isdigit(static_cast<unsigned char>(peek()))) {
            num.push_back(advance());
        }
    }

    if (peek() == 'e' || peek() == 'E') {
        is_float = true;
        num.push_back(advance());
        if (peek() == '+' || peek() == '-') num.push_back(advance());
        if (!std::isdigit(static_cast<unsigned char>(peek()))) {
            throw LexError("Invalid exponent in numeric literal", line_, col_);
        }
        while (!is_at_end() && std::isdigit(static_cast<unsigned char>(peek()))) {
            num.push_back(advance());
        }
    }

    return Token{is_float ? TokenKind::Float : TokenKind::Int, num, start_line, start_col};
}

Token Lexer::scan_string() {
    int start_line = line_;
    int start_col = col_;
    advance(); // opening '"'
    std::string out;

    while (!is_at_end() && peek() != '"') {
        char c = advance();
        if (c == '\\') {
            if (is_at_end()) {
                throw LexError("Unterminated escape sequence in string literal", line_, col_);
            }
            char esc = advance();
            switch (esc) {
                case 'n': out.push_back('\n'); break;
                case 't': out.push_back('\t'); break;
                case 'r': out.push_back('\r'); break;
                case '\\': out.push_back('\\'); break;
                case '"': out.push_back('"'); break;
                case '0': out.push_back('\0'); break;
                default:
                    throw LexError(std::string("Unknown escape sequence '\\") + esc + "'", line_, col_);
            }
        } else {
            out.push_back(c);
        }
    }

    if (is_at_end()) {
        throw LexError("Unterminated string literal", start_line, start_col);
    }
    advance(); // closing '"'
    return Token{TokenKind::String, out, start_line, start_col};
}

Token Lexer::scan_ident() {
    int start_line = line_;
    int start_col = col_;
    std::string id;
    while (!is_at_end() && (std::isalnum(static_cast<unsigned char>(peek())) || peek() == '_')) {
        id.push_back(advance());
    }

    static const std::unordered_map<std::string, TokenKind> keywords = {
        {"fn", TokenKind::KwFn},
        {"let", TokenKind::KwLet},
        {"mut", TokenKind::KwMut},
        {"struct", TokenKind::KwStruct},
        {"class", TokenKind::KwClass},
        {"impl", TokenKind::KwImpl},
        {"if", TokenKind::KwIf},
        {"else", TokenKind::KwElse},
        {"while", TokenKind::KwWhile},
        {"for", TokenKind::KwFor},
        {"in", TokenKind::KwIn},
        {"return", TokenKind::KwReturn},
        {"break", TokenKind::KwBreak},
        {"continue", TokenKind::KwContinue},
        {"true", TokenKind::KwTrue},
        {"false", TokenKind::KwFalse},
        {"null", TokenKind::KwNull},
        {"self", TokenKind::KwSelf},
        {"manual", TokenKind::KwManual},
        {"alloc", TokenKind::KwAlloc},
        {"free", TokenKind::KwFree},
        {"and", TokenKind::And},
        {"or", TokenKind::Or},
        {"not", TokenKind::Not},
    };

    auto it = keywords.find(id);
    if (it != keywords.end()) {
        return Token{it->second, id, start_line, start_col};
    }
    return Token{TokenKind::Ident, id, start_line, start_col};
}

std::vector<Token> Lexer::tokenize() {
    std::vector<Token> tokens;
    while (true) {
        skip_whitespace_and_comments();
        if (is_at_end()) {
            tokens.push_back(Token{TokenKind::Eof, "", line_, col_});
            break;
        }

        int start_line = line_;
        int start_col = col_;
        char c = peek();

        if (std::isdigit(static_cast<unsigned char>(c))) {
            tokens.push_back(scan_number());
            continue;
        }
        if (c == '"') {
            tokens.push_back(scan_string());
            continue;
        }
        if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
            tokens.push_back(scan_ident());
            continue;
        }

        advance();
        switch (c) {
            case '(': tokens.push_back({TokenKind::LParen, "(", start_line, start_col}); break;
            case ')': tokens.push_back({TokenKind::RParen, ")", start_line, start_col}); break;
            case '{': tokens.push_back({TokenKind::LBrace, "{", start_line, start_col}); break;
            case '}': tokens.push_back({TokenKind::RBrace, "}", start_line, start_col}); break;
            case '[': tokens.push_back({TokenKind::LBracket, "[", start_line, start_col}); break;
            case ']': tokens.push_back({TokenKind::RBracket, "]", start_line, start_col}); break;
            case ',': tokens.push_back({TokenKind::Comma, ",", start_line, start_col}); break;
            case ';': tokens.push_back({TokenKind::Semicolon, ";", start_line, start_col}); break;
            case '%': tokens.push_back({TokenKind::Percent, "%", start_line, start_col}); break;
            case '+':
                if (peek() == '=') { advance(); tokens.push_back({TokenKind::PlusAssign, "+=", start_line, start_col}); }
                else tokens.push_back({TokenKind::Plus, "+", start_line, start_col});
                break;
            case '-':
                if (peek() == '>') { advance(); tokens.push_back({TokenKind::Arrow, "->", start_line, start_col}); }
                else if (peek() == '=') { advance(); tokens.push_back({TokenKind::MinusAssign, "-=", start_line, start_col}); }
                else tokens.push_back({TokenKind::Minus, "-", start_line, start_col});
                break;
            case '*':
                if (peek() == '=') { advance(); tokens.push_back({TokenKind::StarAssign, "*=", start_line, start_col}); }
                else tokens.push_back({TokenKind::Star, "*", start_line, start_col});
                break;
            case '/':
                if (peek() == '=') { advance(); tokens.push_back({TokenKind::SlashAssign, "/=", start_line, start_col}); }
                else tokens.push_back({TokenKind::Slash, "/", start_line, start_col});
                break;
            case '=':
                if (peek() == '=') { advance(); tokens.push_back({TokenKind::Eq, "==", start_line, start_col}); }
                else tokens.push_back({TokenKind::Assign, "=", start_line, start_col});
                break;
            case '!':
                if (peek() == '=') { advance(); tokens.push_back({TokenKind::NotEq, "!=", start_line, start_col}); }
                else tokens.push_back({TokenKind::Not, "!", start_line, start_col});
                break;
            case '<':
                if (peek() == '=') { advance(); tokens.push_back({TokenKind::LtEq, "<=", start_line, start_col}); }
                else tokens.push_back({TokenKind::Lt, "<", start_line, start_col});
                break;
            case '>':
                if (peek() == '=') { advance(); tokens.push_back({TokenKind::GtEq, ">=", start_line, start_col}); }
                else tokens.push_back({TokenKind::Gt, ">", start_line, start_col});
                break;
            case '&':
                if (peek() == '&') { advance(); tokens.push_back({TokenKind::And, "&&", start_line, start_col}); }
                else throw LexError("Unexpected '&' (did you mean '&&'?)", start_line, start_col);
                break;
            case '|':
                if (peek() == '|') { advance(); tokens.push_back({TokenKind::Or, "||", start_line, start_col}); }
                else throw LexError("Unexpected '|' (did you mean '||'?)", start_line, start_col);
                break;
            case '.':
                if (peek() == '.') {
                    advance();
                    if (peek() == '=') { advance(); tokens.push_back({TokenKind::DotDotEq, "..=", start_line, start_col}); }
                    else tokens.push_back({TokenKind::DotDot, "..", start_line, start_col});
                } else {
                    tokens.push_back({TokenKind::Dot, ".", start_line, start_col});
                }
                break;
            case ':':
                if (peek() == ':') { advance(); tokens.push_back({TokenKind::ColonColon, "::", start_line, start_col}); }
                else tokens.push_back({TokenKind::Colon, ":", start_line, start_col});
                break;
            default:
                throw LexError(std::string("Unexpected character '") + c + "'", start_line, start_col);
        }
    }
    return tokens;
}

} // namespace ach
