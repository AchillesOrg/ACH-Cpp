#pragma once

#include "ast.hpp"
#include "token.hpp"
#include <stdexcept>
#include <string>
#include <vector>

namespace ach {

struct ParseError : public std::runtime_error {
    int line;
    int col;
    std::string hint;
    ParseError(const std::string& msg, int l, int c, std::string h = "")
        : std::runtime_error(msg), line(l), col(c), hint(std::move(h)) {}
};

class Parser {
public:
    explicit Parser(std::vector<Token> tokens);
    Program parse_program();

private:
    const Token& peek(size_t offset = 0) const;
    const Token& advance();
    bool check(TokenKind k) const;
    bool match(TokenKind k);
    const Token& expect(TokenKind k, const std::string& msg, const std::string& hint = "");
    bool is_at_end() const;

    TypeName parse_type();

    StmtPtr parse_stmt();
    std::unique_ptr<FnDecl> parse_fn_decl(bool allow_self);
    StmtPtr parse_struct_decl(bool is_class);
    StmtPtr parse_impl_decl();
    StmtPtr parse_let_stmt(bool is_mut);
    StmtPtr parse_if_stmt();
    StmtPtr parse_while_stmt();
    StmtPtr parse_for_stmt();
    StmtPtr parse_return_stmt();
    StmtPtr parse_manual_stmt();
    StmtPtr parse_free_stmt();
    std::unique_ptr<BlockStmt> parse_block();

    ExprPtr parse_expr();
    ExprPtr parse_assignment();
    ExprPtr parse_or();
    ExprPtr parse_and();
    ExprPtr parse_equality();
    ExprPtr parse_comparison();
    ExprPtr parse_term();
    ExprPtr parse_factor();
    ExprPtr parse_unary();
    ExprPtr parse_postfix();
    ExprPtr parse_primary();

    bool looks_like_struct_lit() const;

    std::vector<Token> tokens_;
    size_t pos_ = 0;
};

} // namespace ach
