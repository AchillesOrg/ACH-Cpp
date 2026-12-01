#pragma once

#include "ast.hpp"
#include "value.hpp"
#include <iostream>
#include <memory>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <vector>

namespace ach {

struct RuntimeError : public std::runtime_error {
    int line;
    RuntimeError(const std::string& msg, int l = 0)
        : std::runtime_error(msg), line(l) {}
};

struct Binding {
    Value value;
    bool is_mut = false;
};

struct Env {
    std::shared_ptr<Env> parent;
    std::unordered_map<std::string, Binding> vars;

    explicit Env(std::shared_ptr<Env> p = nullptr) : parent(std::move(p)) {}

    void define(const std::string& name, Value val, bool is_mut) {
        vars[name] = Binding{std::move(val), is_mut};
    }

    Binding* lookup(const std::string& name) {
        auto it = vars.find(name);
        if (it != vars.end()) return &it->second;
        if (parent) return parent->lookup(name);
        return nullptr;
    }
};

class Interpreter {
public:
    explicit Interpreter(std::ostream& out = std::cout);

    // Runs a complete program (registers structs/fns, executes top-level stmts,
    // and invokes main() if defined). Returns main()'s value or last expression value.
    Value run_program(Program prog);

    // Executes statements in the persistent global environment (for REPL).
    Value eval_repl(Program prog);

    // Resets all state (for REPL :reset).
    void reset();

    // Diagnostics for manual memory tracking
    size_t live_manual_allocs() const { return live_manual_allocs_; }

private:
    struct ReturnSignal { Value value; };
    struct BreakSignal {};
    struct ContinueSignal {};

    void register_decls(const Program& prog);
    Value exec_stmt(const Stmt& stmt, std::shared_ptr<Env> env);
    Value exec_block(const std::vector<StmtPtr>& stmts, std::shared_ptr<Env> env);
    Value eval_expr(const Expr& expr, std::shared_ptr<Env> env);
    Value call_function(const FnDecl& fn, const std::vector<Value>& args,
                        std::optional<Value> self_val, int call_line);
    Value call_builtin(const std::string& name, const std::vector<Value>& args, int line);
    Value apply_binary(const std::string& op, const Value& l, const Value& r, int line);
    bool values_equal(const Value& l, const Value& r);
    void assign_target(const Expr& target, const std::string& op, const Value& rhs,
                       std::shared_ptr<Env> env, int line);

    std::ostream& out_;
    std::shared_ptr<Env> globals_;
    std::vector<std::unique_ptr<Program>> owned_programs_;
    std::unordered_map<std::string, const FnDecl*> functions_;
    std::unordered_map<std::string, const StructDecl*> structs_;
    std::unordered_map<std::string, std::unordered_map<std::string, const FnDecl*>> methods_;
    uint64_t next_ptr_id_ = 1;
    size_t live_manual_allocs_ = 0;
};

} // namespace ach
