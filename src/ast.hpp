#pragma once

#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace ach {

struct TypeName {
    std::string base;           // e.g. "int", "float", "Vec2"
    bool is_array = false;      // [T]
    bool is_ptr = false;        // *T or Ptr<T>
    std::shared_ptr<TypeName> inner;

    std::string to_string() const {
        if (is_array && inner) return "[" + inner->to_string() + "]";
        if (is_ptr && inner) return "*" + inner->to_string();
        return base.empty() ? "auto" : base;
    }
};

struct Expr {
    int line = 1;
    int col = 1;
    virtual ~Expr() = default;
};
using ExprPtr = std::unique_ptr<Expr>;

struct Stmt {
    int line = 1;
    int col = 1;
    virtual ~Stmt() = default;
};
using StmtPtr = std::unique_ptr<Stmt>;

// ---- Expressions ----

struct IntLitExpr : Expr {
    int64_t value = 0;
};

struct FloatLitExpr : Expr {
    double value = 0.0;
};

struct BoolLitExpr : Expr {
    bool value = false;
};

struct StringLitExpr : Expr {
    std::string value;
};

struct NullLitExpr : Expr {};

struct IdentExpr : Expr {
    std::string name;
};

struct UnaryExpr : Expr {
    std::string op; // "-", "!", "*" (deref)
    ExprPtr operand;
};

struct BinaryExpr : Expr {
    std::string op;
    ExprPtr left;
    ExprPtr right;
};

struct AssignExpr : Expr {
    std::string op; // "=", "+=", "-=", "*=", "/="
    ExprPtr target;
    ExprPtr value;
};

struct CallExpr : Expr {
    ExprPtr callee;
    std::vector<ExprPtr> args;
};

struct FieldExpr : Expr {
    ExprPtr object;
    std::string field;
    bool is_arrow = false; // true for ptr->field
};

struct IndexExpr : Expr {
    ExprPtr object;
    ExprPtr index;
};

struct ArrayLitExpr : Expr {
    std::vector<ExprPtr> elements;
};

struct StructLitExpr : Expr {
    std::string type_name;
    std::vector<std::pair<std::string, ExprPtr>> fields;
};

struct AllocExpr : Expr {
    std::optional<TypeName> explicit_type;
    ExprPtr value;
};

// ---- Statements & Declarations ----

struct LetStmt : Stmt {
    std::string name;
    bool is_mut = false;
    std::optional<TypeName> type;
    ExprPtr init;
};

struct ExprStmt : Stmt {
    ExprPtr expr;
};

struct BlockStmt : Stmt {
    std::vector<StmtPtr> stmts;
};

struct ManualStmt : Stmt {
    std::vector<StmtPtr> stmts;
};

struct FreeStmt : Stmt {
    ExprPtr target;
};

struct IfStmt : Stmt {
    ExprPtr cond;
    std::unique_ptr<BlockStmt> then_branch;
    StmtPtr else_branch; // nullptr, BlockStmt, or nested IfStmt
};

struct WhileStmt : Stmt {
    ExprPtr cond;
    std::unique_ptr<BlockStmt> body;
};

struct ForStmt : Stmt {
    std::string var_name;
    bool is_range = false;
    bool inclusive = false;
    ExprPtr start;    // range start OR iterable if !is_range
    ExprPtr end;      // range end (nullptr if !is_range)
    std::unique_ptr<BlockStmt> body;
};

struct ReturnStmt : Stmt {
    ExprPtr value; // optional
};

struct BreakStmt : Stmt {};
struct ContinueStmt : Stmt {};

struct Param {
    std::string name;
    std::optional<TypeName> type;
    bool is_mut = false;
};

struct FnDecl : Stmt {
    std::string name;
    bool has_self = false;
    bool self_mut = false;
    std::vector<Param> params;
    std::optional<TypeName> return_type;
    std::unique_ptr<BlockStmt> body;
};

struct FieldDecl {
    std::string name;
    TypeName type;
    int line = 1;
};

struct StructDecl : Stmt {
    std::string name;
    bool is_class = false;
    std::vector<FieldDecl> fields;
    std::vector<std::unique_ptr<FnDecl>> methods;
};

struct ImplDecl : Stmt {
    std::string target_name;
    std::vector<std::unique_ptr<FnDecl>> methods;
};

struct Program {
    std::vector<StmtPtr> stmts;
};

} // namespace ach
