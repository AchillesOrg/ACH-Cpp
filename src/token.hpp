#pragma once

#include <string>

namespace ach {

enum class TokenKind {
    // End / Error
    Eof,
    Error,

    // Literals
    Int,
    Float,
    String,
    Ident,

    // Keywords
    KwFn,
    KwLet,
    KwMut,
    KwStruct,
    KwClass,
    KwImpl,
    KwIf,
    KwElse,
    KwWhile,
    KwFor,
    KwIn,
    KwReturn,
    KwBreak,
    KwContinue,
    KwTrue,
    KwFalse,
    KwNull,
    KwSelf,
    KwManual,
    KwAlloc,
    KwFree,

    // Operators
    Plus,
    Minus,
    Star,
    Slash,
    Percent,
    Assign,
    PlusAssign,
    MinusAssign,
    StarAssign,
    SlashAssign,
    Eq,
    NotEq,
    Lt,
    LtEq,
    Gt,
    GtEq,
    And,
    Or,
    Not,
    Arrow,       // ->
    DotDot,      // ..
    DotDotEq,    // ..=
    ColonColon,  // ::

    // Delimiters
    LParen,
    RParen,
    LBrace,
    RBrace,
    LBracket,
    RBracket,
    Comma,
    Dot,
    Colon,
    Semicolon
};

struct Token {
    TokenKind kind = TokenKind::Eof;
    std::string text;
    int line = 1;
    int col = 1;
};

inline const char* token_kind_name(TokenKind k) {
    switch (k) {
        case TokenKind::Eof: return "end of file";
        case TokenKind::Error: return "error";
        case TokenKind::Int: return "integer";
        case TokenKind::Float: return "float";
        case TokenKind::String: return "string";
        case TokenKind::Ident: return "identifier";
        case TokenKind::KwFn: return "'fn'";
        case TokenKind::KwLet: return "'let'";
        case TokenKind::KwMut: return "'mut'";
        case TokenKind::KwStruct: return "'struct'";
        case TokenKind::KwClass: return "'class'";
        case TokenKind::KwImpl: return "'impl'";
        case TokenKind::KwIf: return "'if'";
        case TokenKind::KwElse: return "'else'";
        case TokenKind::KwWhile: return "'while'";
        case TokenKind::KwFor: return "'for'";
        case TokenKind::KwIn: return "'in'";
        case TokenKind::KwReturn: return "'return'";
        case TokenKind::KwBreak: return "'break'";
        case TokenKind::KwContinue: return "'continue'";
        case TokenKind::KwTrue: return "'true'";
        case TokenKind::KwFalse: return "'false'";
        case TokenKind::KwNull: return "'null'";
        case TokenKind::KwSelf: return "'self'";
        case TokenKind::KwManual: return "'manual'";
        case TokenKind::KwAlloc: return "'alloc'";
        case TokenKind::KwFree: return "'free'";
        case TokenKind::Plus: return "'+'";
        case TokenKind::Minus: return "'-'";
        case TokenKind::Star: return "'*'";
        case TokenKind::Slash: return "'/'";
        case TokenKind::Percent: return "'%'";
        case TokenKind::Assign: return "'='";
        case TokenKind::PlusAssign: return "'+='";
        case TokenKind::MinusAssign: return "'-='";
        case TokenKind::StarAssign: return "'*='";
        case TokenKind::SlashAssign: return "'/='";
        case TokenKind::Eq: return "'=='";
        case TokenKind::NotEq: return "'!='";
        case TokenKind::Lt: return "'<'";
        case TokenKind::LtEq: return "'<='";
        case TokenKind::Gt: return "'>'";
        case TokenKind::GtEq: return "'>='";
        case TokenKind::And: return "'&&'";
        case TokenKind::Or: return "'||'";
        case TokenKind::Not: return "'!'";
        case TokenKind::Arrow: return "'->'";
        case TokenKind::DotDot: return "'..'";
        case TokenKind::DotDotEq: return "'..='";
        case TokenKind::ColonColon: return "'::'";
        case TokenKind::LParen: return "'('";
        case TokenKind::RParen: return "')'";
        case TokenKind::LBrace: return "'{'";
        case TokenKind::RBrace: return "'}'";
        case TokenKind::LBracket: return "'['";
        case TokenKind::RBracket: return "']'";
        case TokenKind::Comma: return "','";
        case TokenKind::Dot: return "'.'";
        case TokenKind::Colon: return "':'";
        case TokenKind::Semicolon: return "';'";
    }
    return "unknown";
}

} // namespace ach
