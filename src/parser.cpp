#include "parser.hpp"

#include <cstdlib>

namespace ach {

Parser::Parser(std::vector<Token> tokens) : tokens_(std::move(tokens)) {}

const Token& Parser::peek(size_t offset) const {
    if (pos_ + offset >= tokens_.size()) return tokens_.back();
    return tokens_[pos_ + offset];
}

const Token& Parser::advance() {
    if (!is_at_end()) ++pos_;
    return tokens_[pos_ - 1];
}

bool Parser::check(TokenKind k) const {
    return peek().kind == k;
}

bool Parser::match(TokenKind k) {
    if (check(k)) {
        advance();
        return true;
    }
    return false;
}

const Token& Parser::expect(TokenKind k, const std::string& msg, const std::string& hint) {
    if (check(k)) return advance();
    const Token& tok = peek();
    throw ParseError(msg + " (got " + token_kind_name(tok.kind) +
                     (tok.text.empty() ? "" : " '" + tok.text + "'") + ")",
                     tok.line, tok.col, hint);
}

bool Parser::is_at_end() const {
    return peek().kind == TokenKind::Eof;
}

TypeName Parser::parse_type() {
    TypeName t;
    if (match(TokenKind::LBracket)) {
        t.is_array = true;
        t.inner = std::make_shared<TypeName>(parse_type());
        expect(TokenKind::RBracket, "Expected ']' after array element type",
               "Array types use bracket syntax, e.g. `[int]` or `[float]`.");
        return t;
    }
    if (match(TokenKind::Star)) {
        t.is_ptr = true;
        t.inner = std::make_shared<TypeName>(parse_type());
        return t;
    }
    const Token& name_tok = expect(TokenKind::Ident, "Expected type name",
                                   "Use built-in types like `int`, `float`, `bool`, `string`, `void`, or a struct name.");
    t.base = name_tok.text;
    // Support Ptr<T>
    if (t.base == "Ptr" && match(TokenKind::Lt)) {
        t.is_ptr = true;
        t.base.clear();
        t.inner = std::make_shared<TypeName>(parse_type());
        expect(TokenKind::Gt, "Expected '>' after Ptr<T> type argument",
               "Manual pointer types are written `Ptr<int>` or `*int`.");
    }
    return t;
}

Program Parser::parse_program() {
    Program prog;
    while (!is_at_end()) {
        prog.stmts.push_back(parse_stmt());
    }
    return prog;
}

StmtPtr Parser::parse_stmt() {
    if (check(TokenKind::KwFn)) return parse_fn_decl(false);
    if (check(TokenKind::KwStruct)) return parse_struct_decl(false);
    if (check(TokenKind::KwClass)) return parse_struct_decl(true);
    if (check(TokenKind::KwImpl)) return parse_impl_decl();
    if (check(TokenKind::KwLet)) return parse_let_stmt(false);
    if (check(TokenKind::KwMut)) return parse_let_stmt(true);
    if (check(TokenKind::KwIf)) return parse_if_stmt();
    if (check(TokenKind::KwWhile)) return parse_while_stmt();
    if (check(TokenKind::KwFor)) return parse_for_stmt();
    if (check(TokenKind::KwReturn)) return parse_return_stmt();
    if (check(TokenKind::KwManual)) return parse_manual_stmt();
    if (check(TokenKind::KwFree)) return parse_free_stmt();
    if (check(TokenKind::KwBreak)) {
        Token tok = advance();
        expect(TokenKind::Semicolon, "Expected ';' after 'break'", "Statements in ACH-Cpp end with `;`.");
        auto s = std::make_unique<BreakStmt>();
        s->line = tok.line;
        s->col = tok.col;
        return s;
    }
    if (check(TokenKind::KwContinue)) {
        Token tok = advance();
        expect(TokenKind::Semicolon, "Expected ';' after 'continue'", "Statements in ACH-Cpp end with `;`.");
        auto s = std::make_unique<ContinueStmt>();
        s->line = tok.line;
        s->col = tok.col;
        return s;
    }
    if (check(TokenKind::LBrace)) {
        return parse_block();
    }

    Token start = peek();
    auto expr = parse_expr();
    expect(TokenKind::Semicolon, "Expected ';' after expression",
           "Add `;` at the end of the statement.");
    auto stmt = std::make_unique<ExprStmt>();
    stmt->line = start.line;
    stmt->col = start.col;
    stmt->expr = std::move(expr);
    return stmt;
}

std::unique_ptr<FnDecl> Parser::parse_fn_decl(bool allow_self) {
    Token fn_tok = expect(TokenKind::KwFn, "Expected 'fn'");
    Token name_tok = expect(TokenKind::Ident, "Expected function name",
                            "Functions are declared as `fn name(a: int) -> int { ... }`.");
    expect(TokenKind::LParen, "Expected '(' after function name");

    auto fn = std::make_unique<FnDecl>();
    fn->line = fn_tok.line;
    fn->col = fn_tok.col;
    fn->name = name_tok.text;

    if (!check(TokenKind::RParen)) {
        bool first = true;
        do {
            if (first && allow_self) {
                if (check(TokenKind::KwMut) && peek(1).kind == TokenKind::KwSelf) {
                    advance();
                    advance();
                    fn->has_self = true;
                    fn->self_mut = true;
                    first = false;
                    continue;
                }
                if (match(TokenKind::KwSelf)) {
                    fn->has_self = true;
                    fn->self_mut = false;
                    first = false;
                    continue;
                }
            }
            first = false;
            Param p;
            if (match(TokenKind::KwMut)) p.is_mut = true;
            Token pname = expect(TokenKind::Ident, "Expected parameter name");
            p.name = pname.text;
            if (match(TokenKind::Colon)) {
                p.type = parse_type();
            }
            fn->params.push_back(std::move(p));
        } while (match(TokenKind::Comma));
    }
    expect(TokenKind::RParen, "Expected ')' after parameter list");

    if (match(TokenKind::Arrow)) {
        fn->return_type = parse_type();
    }

    fn->body = parse_block();
    return fn;
}

StmtPtr Parser::parse_struct_decl(bool is_class) {
    Token kw = advance(); // struct or class
    Token name_tok = expect(TokenKind::Ident, "Expected struct/class name");
    expect(TokenKind::LBrace, "Expected '{' after struct/class name");

    auto decl = std::make_unique<StructDecl>();
    decl->line = kw.line;
    decl->col = kw.col;
    decl->name = name_tok.text;
    decl->is_class = is_class;

    while (!check(TokenKind::RBrace) && !is_at_end()) {
        if (check(TokenKind::KwFn)) {
            decl->methods.push_back(parse_fn_decl(true));
        } else {
            Token fname = expect(TokenKind::Ident, "Expected field name or 'fn' in struct/class body");
            expect(TokenKind::Colon, "Expected ':' after field name",
                   "Struct fields use `name: type` syntax, e.g. `x: float`.");
            TypeName ftype = parse_type();
            decl->fields.push_back(FieldDecl{fname.text, std::move(ftype), fname.line});
            // Allow optional comma or semicolon between fields
            if (!match(TokenKind::Comma)) {
                match(TokenKind::Semicolon);
            }
        }
    }
    expect(TokenKind::RBrace, "Expected '}' after struct/class body");
    return decl;
}

StmtPtr Parser::parse_impl_decl() {
    Token kw = expect(TokenKind::KwImpl, "Expected 'impl'");
    Token target = expect(TokenKind::Ident, "Expected struct/class name after 'impl'");
    expect(TokenKind::LBrace, "Expected '{' after impl target name");

    auto decl = std::make_unique<ImplDecl>();
    decl->line = kw.line;
    decl->col = kw.col;
    decl->target_name = target.text;

    while (!check(TokenKind::RBrace) && !is_at_end()) {
        decl->methods.push_back(parse_fn_decl(true));
    }
    expect(TokenKind::RBrace, "Expected '}' after impl block");
    return decl;
}

StmtPtr Parser::parse_let_stmt(bool is_mut) {
    Token kw = advance(); // let or mut
    if (!is_mut && match(TokenKind::KwMut)) {
        is_mut = true; // allow `let mut x = ...;` as well as `mut x = ...;`
    }
    Token name_tok = expect(TokenKind::Ident, "Expected variable name");
    auto stmt = std::make_unique<LetStmt>();
    stmt->line = kw.line;
    stmt->col = kw.col;
    stmt->name = name_tok.text;
    stmt->is_mut = is_mut;

    if (match(TokenKind::Colon)) {
        stmt->type = parse_type();
    }
    expect(TokenKind::Assign, "Expected '=' in variable declaration",
           "Variables in ACH-Cpp must be initialized, e.g. `let x: int = 10;`.");
    stmt->init = parse_expr();
    expect(TokenKind::Semicolon, "Expected ';' after variable declaration",
           "Add `;` at the end of the declaration.");
    return stmt;
}

StmtPtr Parser::parse_if_stmt() {
    Token kw = expect(TokenKind::KwIf, "Expected 'if'");
    auto stmt = std::make_unique<IfStmt>();
    stmt->line = kw.line;
    stmt->col = kw.col;
    stmt->cond = parse_expr();
    stmt->then_branch = parse_block();
    if (match(TokenKind::KwElse)) {
        if (check(TokenKind::KwIf)) {
            stmt->else_branch = parse_if_stmt();
        } else {
            stmt->else_branch = parse_block();
        }
    }
    return stmt;
}

StmtPtr Parser::parse_while_stmt() {
    Token kw = expect(TokenKind::KwWhile, "Expected 'while'");
    auto stmt = std::make_unique<WhileStmt>();
    stmt->line = kw.line;
    stmt->col = kw.col;
    stmt->cond = parse_expr();
    stmt->body = parse_block();
    return stmt;
}

StmtPtr Parser::parse_for_stmt() {
    Token kw = expect(TokenKind::KwFor, "Expected 'for'");
    Token var = expect(TokenKind::Ident, "Expected loop variable name after 'for'",
                       "For-loops use `for i in 0..10 { ... }` or `for item in items { ... }`.");
    expect(TokenKind::KwIn, "Expected 'in' after loop variable");

    auto stmt = std::make_unique<ForStmt>();
    stmt->line = kw.line;
    stmt->col = kw.col;
    stmt->var_name = var.text;
    stmt->start = parse_expr();

    if (match(TokenKind::DotDot)) {
        stmt->is_range = true;
        stmt->inclusive = false;
        stmt->end = parse_expr();
    } else if (match(TokenKind::DotDotEq)) {
        stmt->is_range = true;
        stmt->inclusive = true;
        stmt->end = parse_expr();
    }

    stmt->body = parse_block();
    return stmt;
}

StmtPtr Parser::parse_return_stmt() {
    Token kw = expect(TokenKind::KwReturn, "Expected 'return'");
    auto stmt = std::make_unique<ReturnStmt>();
    stmt->line = kw.line;
    stmt->col = kw.col;
    if (!check(TokenKind::Semicolon)) {
        stmt->value = parse_expr();
    }
    expect(TokenKind::Semicolon, "Expected ';' after return statement");
    return stmt;
}

StmtPtr Parser::parse_manual_stmt() {
    Token kw = expect(TokenKind::KwManual, "Expected 'manual'");
    auto blk = parse_block();
    auto stmt = std::make_unique<ManualStmt>();
    stmt->line = kw.line;
    stmt->col = kw.col;
    stmt->stmts = std::move(blk->stmts);
    return stmt;
}

StmtPtr Parser::parse_free_stmt() {
    Token kw = expect(TokenKind::KwFree, "Expected 'free'");
    expect(TokenKind::LParen, "Expected '(' after 'free'",
           "Manual deallocation uses `free(ptr);`.");
    auto target = parse_expr();
    expect(TokenKind::RParen, "Expected ')' after free argument");
    expect(TokenKind::Semicolon, "Expected ';' after free(...)");
    auto stmt = std::make_unique<FreeStmt>();
    stmt->line = kw.line;
    stmt->col = kw.col;
    stmt->target = std::move(target);
    return stmt;
}

std::unique_ptr<BlockStmt> Parser::parse_block() {
    Token lb = expect(TokenKind::LBrace, "Expected '{'");
    auto blk = std::make_unique<BlockStmt>();
    blk->line = lb.line;
    blk->col = lb.col;
    while (!check(TokenKind::RBrace) && !is_at_end()) {
        blk->stmts.push_back(parse_stmt());
    }
    expect(TokenKind::RBrace, "Expected '}' to close block");
    return blk;
}

// ---- Expressions ----

ExprPtr Parser::parse_expr() {
    return parse_assignment();
}

ExprPtr Parser::parse_assignment() {
    ExprPtr left = parse_or();
    Token tok = peek();
    if (tok.kind == TokenKind::Assign || tok.kind == TokenKind::PlusAssign ||
        tok.kind == TokenKind::MinusAssign || tok.kind == TokenKind::StarAssign ||
        tok.kind == TokenKind::SlashAssign) {
        advance();
        ExprPtr value = parse_assignment();
        auto assign = std::make_unique<AssignExpr>();
        assign->line = tok.line;
        assign->col = tok.col;
        assign->op = tok.text;
        assign->target = std::move(left);
        assign->value = std::move(value);
        return assign;
    }
    return left;
}

ExprPtr Parser::parse_or() {
    ExprPtr left = parse_and();
    while (check(TokenKind::Or)) {
        Token op = advance();
        auto node = std::make_unique<BinaryExpr>();
        node->line = op.line;
        node->col = op.col;
        node->op = "||";
        node->left = std::move(left);
        node->right = parse_and();
        left = std::move(node);
    }
    return left;
}

ExprPtr Parser::parse_and() {
    ExprPtr left = parse_equality();
    while (check(TokenKind::And)) {
        Token op = advance();
        auto node = std::make_unique<BinaryExpr>();
        node->line = op.line;
        node->col = op.col;
        node->op = "&&";
        node->left = std::move(left);
        node->right = parse_equality();
        left = std::move(node);
    }
    return left;
}

ExprPtr Parser::parse_equality() {
    ExprPtr left = parse_comparison();
    while (check(TokenKind::Eq) || check(TokenKind::NotEq)) {
        Token op = advance();
        auto node = std::make_unique<BinaryExpr>();
        node->line = op.line;
        node->col = op.col;
        node->op = op.text;
        node->left = std::move(left);
        node->right = parse_comparison();
        left = std::move(node);
    }
    return left;
}

ExprPtr Parser::parse_comparison() {
    ExprPtr left = parse_term();
    while (check(TokenKind::Lt) || check(TokenKind::LtEq) ||
           check(TokenKind::Gt) || check(TokenKind::GtEq)) {
        Token op = advance();
        auto node = std::make_unique<BinaryExpr>();
        node->line = op.line;
        node->col = op.col;
        node->op = op.text;
        node->left = std::move(left);
        node->right = parse_term();
        left = std::move(node);
    }
    return left;
}

ExprPtr Parser::parse_term() {
    ExprPtr left = parse_factor();
    while (check(TokenKind::Plus) || check(TokenKind::Minus)) {
        Token op = advance();
        auto node = std::make_unique<BinaryExpr>();
        node->line = op.line;
        node->col = op.col;
        node->op = op.text;
        node->left = std::move(left);
        node->right = parse_factor();
        left = std::move(node);
    }
    return left;
}

ExprPtr Parser::parse_factor() {
    ExprPtr left = parse_unary();
    while (check(TokenKind::Star) || check(TokenKind::Slash) || check(TokenKind::Percent)) {
        Token op = advance();
        auto node = std::make_unique<BinaryExpr>();
        node->line = op.line;
        node->col = op.col;
        node->op = op.text;
        node->left = std::move(left);
        node->right = parse_unary();
        left = std::move(node);
    }
    return left;
}

ExprPtr Parser::parse_unary() {
    if (check(TokenKind::Minus) || check(TokenKind::Not) || check(TokenKind::Star)) {
        Token op = advance();
        auto node = std::make_unique<UnaryExpr>();
        node->line = op.line;
        node->col = op.col;
        node->op = (op.kind == TokenKind::Not) ? "!" : op.text;
        node->operand = parse_unary();
        return node;
    }
    return parse_postfix();
}

ExprPtr Parser::parse_postfix() {
    ExprPtr expr = parse_primary();
    while (true) {
        if (match(TokenKind::LParen)) {
            auto call = std::make_unique<CallExpr>();
            call->line = expr->line;
            call->col = expr->col;
            call->callee = std::move(expr);
            if (!check(TokenKind::RParen)) {
                do {
                    call->args.push_back(parse_expr());
                } while (match(TokenKind::Comma));
            }
            expect(TokenKind::RParen, "Expected ')' after arguments");
            expr = std::move(call);
        } else if (match(TokenKind::Dot)) {
            Token field = expect(TokenKind::Ident, "Expected field or method name after '.'");
            auto node = std::make_unique<FieldExpr>();
            node->line = field.line;
            node->col = field.col;
            node->object = std::move(expr);
            node->field = field.text;
            node->is_arrow = false;
            expr = std::move(node);
        } else if (match(TokenKind::Arrow)) {
            Token field = expect(TokenKind::Ident, "Expected field or method name after '->'");
            auto node = std::make_unique<FieldExpr>();
            node->line = field.line;
            node->col = field.col;
            node->object = std::move(expr);
            node->field = field.text;
            node->is_arrow = true;
            expr = std::move(node);
        } else if (match(TokenKind::LBracket)) {
            Token lb = peek();
            ExprPtr idx = parse_expr();
            expect(TokenKind::RBracket, "Expected ']' after index");
            auto node = std::make_unique<IndexExpr>();
            node->line = lb.line;
            node->col = lb.col;
            node->object = std::move(expr);
            node->index = std::move(idx);
            expr = std::move(node);
        } else {
            break;
        }
    }
    return expr;
}

bool Parser::looks_like_struct_lit() const {
    if (peek(0).kind != TokenKind::Ident || peek(1).kind != TokenKind::LBrace) {
        return false;
    }
    if (peek(2).kind == TokenKind::RBrace) {
        return true;
    }
    if (peek(2).kind == TokenKind::Ident && peek(3).kind == TokenKind::Colon) {
        return true;
    }
    return false;
}

ExprPtr Parser::parse_primary() {
    Token tok = peek();
    if (match(TokenKind::Int)) {
        auto node = std::make_unique<IntLitExpr>();
        node->line = tok.line;
        node->col = tok.col;
        node->value = std::stoll(tok.text);
        return node;
    }
    if (match(TokenKind::Float)) {
        auto node = std::make_unique<FloatLitExpr>();
        node->line = tok.line;
        node->col = tok.col;
        node->value = std::stod(tok.text);
        return node;
    }
    if (match(TokenKind::String)) {
        auto node = std::make_unique<StringLitExpr>();
        node->line = tok.line;
        node->col = tok.col;
        node->value = tok.text;
        return node;
    }
    if (match(TokenKind::KwTrue)) {
        auto node = std::make_unique<BoolLitExpr>();
        node->line = tok.line;
        node->col = tok.col;
        node->value = true;
        return node;
    }
    if (match(TokenKind::KwFalse)) {
        auto node = std::make_unique<BoolLitExpr>();
        node->line = tok.line;
        node->col = tok.col;
        node->value = false;
        return node;
    }
    if (match(TokenKind::KwNull)) {
        auto node = std::make_unique<NullLitExpr>();
        node->line = tok.line;
        node->col = tok.col;
        return node;
    }
    if (match(TokenKind::KwSelf)) {
        auto node = std::make_unique<IdentExpr>();
        node->line = tok.line;
        node->col = tok.col;
        node->name = "self";
        return node;
    }
    if (match(TokenKind::KwAlloc)) {
        auto node = std::make_unique<AllocExpr>();
        node->line = tok.line;
        node->col = tok.col;
        if (match(TokenKind::Lt)) {
            node->explicit_type = parse_type();
            expect(TokenKind::Gt, "Expected '>' after alloc<T> type");
        }
        expect(TokenKind::LParen, "Expected '(' after 'alloc'",
               "Manual allocation uses `alloc(value)` or `alloc<int>(42)`.");
        node->value = parse_expr();
        expect(TokenKind::RParen, "Expected ')' after alloc value");
        return node;
    }
    if (looks_like_struct_lit()) {
        Token type_tok = advance();
        advance(); // '{'
        auto node = std::make_unique<StructLitExpr>();
        node->line = type_tok.line;
        node->col = type_tok.col;
        node->type_name = type_tok.text;
        if (!check(TokenKind::RBrace)) {
            do {
                if (check(TokenKind::RBrace)) break; // trailing comma
                Token fname = expect(TokenKind::Ident, "Expected field name in struct literal");
                expect(TokenKind::Colon, "Expected ':' after field name in struct literal");
                ExprPtr fval = parse_expr();
                node->fields.emplace_back(fname.text, std::move(fval));
            } while (match(TokenKind::Comma));
        }
        expect(TokenKind::RBrace, "Expected '}' after struct literal");
        return node;
    }
    if (match(TokenKind::Ident)) {
        // Support Type::static_method
        if (match(TokenKind::ColonColon)) {
            Token member = expect(TokenKind::Ident, "Expected identifier after '::'");
            auto obj = std::make_unique<IdentExpr>();
            obj->line = tok.line;
            obj->col = tok.col;
            obj->name = tok.text;
            auto field = std::make_unique<FieldExpr>();
            field->line = member.line;
            field->col = member.col;
            field->object = std::move(obj);
            field->field = member.text;
            return field;
        }
        auto node = std::make_unique<IdentExpr>();
        node->line = tok.line;
        node->col = tok.col;
        node->name = tok.text;
        return node;
    }
    if (match(TokenKind::LParen)) {
        ExprPtr inner = parse_expr();
        expect(TokenKind::RParen, "Expected ')' after expression");
        return inner;
    }
    if (match(TokenKind::LBracket)) {
        auto node = std::make_unique<ArrayLitExpr>();
        node->line = tok.line;
        node->col = tok.col;
        if (!check(TokenKind::RBracket)) {
            do {
                if (check(TokenKind::RBracket)) break; // trailing comma
                node->elements.push_back(parse_expr());
            } while (match(TokenKind::Comma));
        }
        expect(TokenKind::RBracket, "Expected ']' after array literal");
        return node;
    }

    throw ParseError("Expected expression (got " + std::string(token_kind_name(tok.kind)) +
                     (tok.text.empty() ? "" : " '" + tok.text + "'") + ")",
                     tok.line, tok.col, "Check for a missing operand or misplaced symbol.");
}

} // namespace ach
