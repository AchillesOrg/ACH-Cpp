#include "interp.hpp"

#include <algorithm>
#include <cmath>

namespace ach {

Interpreter::Interpreter(std::ostream& out)
    : out_(out), globals_(std::make_shared<Env>()) {}

void Interpreter::reset() {
    globals_ = std::make_shared<Env>();
    owned_programs_.clear();
    functions_.clear();
    structs_.clear();
    methods_.clear();
    next_ptr_id_ = 1;
    live_manual_allocs_ = 0;
}

void Interpreter::register_decls(const Program& prog) {
    for (const auto& stmt : prog.stmts) {
        if (auto* fn = dynamic_cast<const FnDecl*>(stmt.get())) {
            functions_[fn->name] = fn;
        } else if (auto* st = dynamic_cast<const StructDecl*>(stmt.get())) {
            structs_[st->name] = st;
            for (const auto& m : st->methods) {
                methods_[st->name][m->name] = m.get();
            }
        } else if (auto* impl = dynamic_cast<const ImplDecl*>(stmt.get())) {
            for (const auto& m : impl->methods) {
                methods_[impl->target_name][m->name] = m.get();
            }
        }
    }
}

Value Interpreter::run_program(Program prog) {
    auto stored = std::make_unique<Program>(std::move(prog));
    const Program& ref = *stored;
    owned_programs_.push_back(std::move(stored));

    register_decls(ref);

    Value last;
    for (const auto& stmt : ref.stmts) {
        if (dynamic_cast<const FnDecl*>(stmt.get()) ||
            dynamic_cast<const StructDecl*>(stmt.get()) ||
            dynamic_cast<const ImplDecl*>(stmt.get())) {
            continue;
        }
        last = exec_stmt(*stmt, globals_);
    }

    auto main_it = functions_.find("main");
    if (main_it != functions_.end()) {
        return call_function(*main_it->second, {}, std::nullopt, main_it->second->line);
    }
    return last;
}

Value Interpreter::eval_repl(Program prog) {
    auto stored = std::make_unique<Program>(std::move(prog));
    const Program& ref = *stored;
    owned_programs_.push_back(std::move(stored));

    register_decls(ref);

    Value last;
    for (const auto& stmt : ref.stmts) {
        if (dynamic_cast<const FnDecl*>(stmt.get()) ||
            dynamic_cast<const StructDecl*>(stmt.get()) ||
            dynamic_cast<const ImplDecl*>(stmt.get())) {
            continue;
        }
        last = exec_stmt(*stmt, globals_);
    }
    return last;
}

Value Interpreter::exec_block(const std::vector<StmtPtr>& stmts, std::shared_ptr<Env> env) {
    Value last;
    for (const auto& s : stmts) {
        last = exec_stmt(*s, env);
    }
    return last;
}

Value Interpreter::exec_stmt(const Stmt& stmt, std::shared_ptr<Env> env) {
    if (auto* let_s = dynamic_cast<const LetStmt*>(&stmt)) {
        Value v = eval_expr(*let_s->init, env);
        env->define(let_s->name, std::move(v), let_s->is_mut);
        return Value{};
    }
    if (auto* expr_s = dynamic_cast<const ExprStmt*>(&stmt)) {
        return eval_expr(*expr_s->expr, env);
    }
    if (auto* blk = dynamic_cast<const BlockStmt*>(&stmt)) {
        auto child = std::make_shared<Env>(env);
        return exec_block(blk->stmts, child);
    }
    if (auto* man = dynamic_cast<const ManualStmt*>(&stmt)) {
        auto child = std::make_shared<Env>(env);
        return exec_block(man->stmts, child);
    }
    if (auto* fr = dynamic_cast<const FreeStmt*>(&stmt)) {
        Value target = eval_expr(*fr->target, env);
        if (!target.is_ptr()) {
            throw RuntimeError("free() requires a manual pointer allocated with alloc()", fr->line);
        }
        auto ptr = std::get<std::shared_ptr<ManualPtr>>(target.data);
        if (ptr->freed) {
            throw RuntimeError("Double-free: manual pointer was already freed", fr->line);
        }
        ptr->freed = true;
        ptr->cell.reset();
        if (live_manual_allocs_ > 0) --live_manual_allocs_;
        return Value{};
    }
    if (auto* if_s = dynamic_cast<const IfStmt*>(&stmt)) {
        Value cond = eval_expr(*if_s->cond, env);
        if (cond.is_truthy()) {
            auto child = std::make_shared<Env>(env);
            return exec_block(if_s->then_branch->stmts, child);
        } else if (if_s->else_branch) {
            return exec_stmt(*if_s->else_branch, env);
        }
        return Value{};
    }
    if (auto* wh = dynamic_cast<const WhileStmt*>(&stmt)) {
        while (eval_expr(*wh->cond, env).is_truthy()) {
            auto child = std::make_shared<Env>(env);
            try {
                exec_block(wh->body->stmts, child);
            } catch (const BreakSignal&) {
                break;
            } catch (const ContinueSignal&) {
                continue;
            }
        }
        return Value{};
    }
    if (auto* fl = dynamic_cast<const ForStmt*>(&stmt)) {
        if (fl->is_range) {
            Value s_val = eval_expr(*fl->start, env);
            Value e_val = eval_expr(*fl->end, env);
            if (!s_val.is_int() || !e_val.is_int()) {
                throw RuntimeError("Range bounds in 'for' loop must be integers", fl->line);
            }
            int64_t start = std::get<int64_t>(s_val.data);
            int64_t end = std::get<int64_t>(e_val.data);
            for (int64_t i = start; fl->inclusive ? (i <= end) : (i < end); ++i) {
                auto child = std::make_shared<Env>(env);
                child->define(fl->var_name, Value{i}, false);
                try {
                    exec_block(fl->body->stmts, child);
                } catch (const BreakSignal&) {
                    break;
                } catch (const ContinueSignal&) {
                    continue;
                }
            }
        } else {
            Value iter = eval_expr(*fl->start, env);
            if (!iter.is_array()) {
                throw RuntimeError("Cannot iterate over non-array value of type '" + iter.type_name() + "'", fl->line);
            }
            auto arr = std::get<std::shared_ptr<ArrayValue>>(iter.data);
            for (const auto& elem : arr->elements) {
                auto child = std::make_shared<Env>(env);
                child->define(fl->var_name, elem, false);
                try {
                    exec_block(fl->body->stmts, child);
                } catch (const BreakSignal&) {
                    break;
                } catch (const ContinueSignal&) {
                    continue;
                }
            }
        }
        return Value{};
    }
    if (auto* ret = dynamic_cast<const ReturnStmt*>(&stmt)) {
        Value v = ret->value ? eval_expr(*ret->value, env) : Value{};
        throw ReturnSignal{std::move(v)};
    }
    if (dynamic_cast<const BreakStmt*>(&stmt)) {
        throw BreakSignal{};
    }
    if (dynamic_cast<const ContinueStmt*>(&stmt)) {
        throw ContinueSignal{};
    }
    if (auto* fn = dynamic_cast<const FnDecl*>(&stmt)) {
        functions_[fn->name] = fn;
        return Value{};
    }
    if (auto* st = dynamic_cast<const StructDecl*>(&stmt)) {
        structs_[st->name] = st;
        for (const auto& m : st->methods) {
            methods_[st->name][m->name] = m.get();
        }
        return Value{};
    }
    if (auto* impl = dynamic_cast<const ImplDecl*>(&stmt)) {
        for (const auto& m : impl->methods) {
            methods_[impl->target_name][m->name] = m.get();
        }
        return Value{};
    }
    return Value{};
}

bool Interpreter::values_equal(const Value& l, const Value& r) {
    if (l.is_null() && r.is_null()) return true;
    if (l.is_number() && r.is_number()) return l.as_double() == r.as_double();
    if (l.is_bool() && r.is_bool()) return std::get<bool>(l.data) == std::get<bool>(r.data);
    if (l.is_string() && r.is_string()) return std::get<std::string>(l.data) == std::get<std::string>(r.data);
    return false;
}

Value Interpreter::apply_binary(const std::string& op, const Value& l, const Value& r, int line) {
    if (op == "==") return Value{values_equal(l, r)};
    if (op == "!=") return Value{!values_equal(l, r)};

    if (op == "+" && (l.is_string() || r.is_string())) {
        return Value{l.to_string() + r.to_string()};
    }

    if (l.is_number() && r.is_number()) {
        bool both_int = l.is_int() && r.is_int();
        if (op == "+") {
            if (both_int) return Value{std::get<int64_t>(l.data) + std::get<int64_t>(r.data)};
            return Value{l.as_double() + r.as_double()};
        }
        if (op == "-") {
            if (both_int) return Value{std::get<int64_t>(l.data) - std::get<int64_t>(r.data)};
            return Value{l.as_double() - r.as_double()};
        }
        if (op == "*") {
            if (both_int) return Value{std::get<int64_t>(l.data) * std::get<int64_t>(r.data)};
            return Value{l.as_double() * r.as_double()};
        }
        if (op == "/") {
            if (r.as_double() == 0.0) throw RuntimeError("Division by zero", line);
            if (both_int) return Value{std::get<int64_t>(l.data) / std::get<int64_t>(r.data)};
            return Value{l.as_double() / r.as_double()};
        }
        if (op == "%") {
            if (!both_int) throw RuntimeError("Modulo '%' requires integer operands", line);
            int64_t rv = std::get<int64_t>(r.data);
            if (rv == 0) throw RuntimeError("Modulo by zero", line);
            return Value{std::get<int64_t>(l.data) % rv};
        }
        if (op == "<") return Value{l.as_double() < r.as_double()};
        if (op == "<=") return Value{l.as_double() <= r.as_double()};
        if (op == ">") return Value{l.as_double() > r.as_double()};
        if (op == ">=") return Value{l.as_double() >= r.as_double()};
    }

    if (l.is_string() && r.is_string()) {
        const auto& ls = std::get<std::string>(l.data);
        const auto& rs = std::get<std::string>(r.data);
        if (op == "<") return Value{ls < rs};
        if (op == "<=") return Value{ls <= rs};
        if (op == ">") return Value{ls > rs};
        if (op == ">=") return Value{ls >= rs};
    }

    throw RuntimeError("Invalid operands for '" + op + "': " + l.type_name() + " and " + r.type_name(), line);
}

void Interpreter::assign_target(const Expr& target, const std::string& op, const Value& rhs,
                                std::shared_ptr<Env> env, int line) {
    auto compute_new = [&](const Value& cur) -> Value {
        if (op == "=") return rhs;
        if (op == "+=") return apply_binary("+", cur, rhs, line);
        if (op == "-=") return apply_binary("-", cur, rhs, line);
        if (op == "*=") return apply_binary("*", cur, rhs, line);
        if (op == "/=") return apply_binary("/", cur, rhs, line);
        throw RuntimeError("Unknown assignment operator '" + op + "'", line);
    };

    if (auto* id = dynamic_cast<const IdentExpr*>(&target)) {
        Binding* b = env->lookup(id->name);
        if (!b) throw RuntimeError("Undefined variable '" + id->name + "'", line);
        if (!b->is_mut) {
            throw RuntimeError("Cannot assign to immutable variable '" + id->name +
                               "' (declare with 'mut' to allow mutation)", line);
        }
        b->value = compute_new(b->value);
        return;
    }
    if (auto* fld = dynamic_cast<const FieldExpr*>(&target)) {
        Value obj = eval_expr(*fld->object, env);
        if (fld->is_arrow || obj.is_ptr()) {
            if (!obj.is_ptr()) {
                throw RuntimeError("Operator '->' requires a manual pointer", line);
            }
            auto ptr = std::get<std::shared_ptr<ManualPtr>>(obj.data);
            if (ptr->freed || !ptr->cell) {
                throw RuntimeError("Use-after-free: attempted to write field through freed pointer", line);
            }
            obj = *ptr->cell;
        }
        if (!obj.is_struct()) {
            throw RuntimeError("Cannot assign field '" + fld->field + "' on non-struct value", line);
        }
        auto inst = std::get<std::shared_ptr<StructInstance>>(obj.data);
        auto it = inst->fields.find(fld->field);
        if (it == inst->fields.end()) {
            throw RuntimeError("Struct '" + inst->type_name + "' has no field '" + fld->field + "'", line);
        }
        it->second = compute_new(it->second);
        return;
    }
    if (auto* idx = dynamic_cast<const IndexExpr*>(&target)) {
        Value obj = eval_expr(*idx->object, env);
        Value i_val = eval_expr(*idx->index, env);
        if (!obj.is_array()) throw RuntimeError("Cannot index-assign non-array", line);
        if (!i_val.is_int()) throw RuntimeError("Array index must be an integer", line);
        auto arr = std::get<std::shared_ptr<ArrayValue>>(obj.data);
        int64_t i = std::get<int64_t>(i_val.data);
        if (i < 0 || static_cast<size_t>(i) >= arr->elements.size()) {
            throw RuntimeError("Array index out of bounds: " + std::to_string(i), line);
        }
        arr->elements[static_cast<size_t>(i)] = compute_new(arr->elements[static_cast<size_t>(i)]);
        return;
    }
    if (auto* un = dynamic_cast<const UnaryExpr*>(&target)) {
        if (un->op == "*") {
            Value pval = eval_expr(*un->operand, env);
            if (!pval.is_ptr()) {
                throw RuntimeError("Cannot dereference non-pointer value", line);
            }
            auto ptr = std::get<std::shared_ptr<ManualPtr>>(pval.data);
            if (ptr->freed || !ptr->cell) {
                throw RuntimeError("Use-after-free: attempted to write through freed pointer", line);
            }
            *ptr->cell = compute_new(*ptr->cell);
            return;
        }
    }
    throw RuntimeError("Invalid assignment target", line);
}

Value Interpreter::call_builtin(const std::string& name, const std::vector<Value>& args, int line) {
    if (name == "print" || name == "println") {
        for (size_t i = 0; i < args.size(); ++i) {
            if (i > 0) out_ << " ";
            out_ << args[i].to_string();
        }
        out_ << "\n";
        return Value{};
    }
    if (name == "len") {
        if (args.size() != 1) throw RuntimeError("len() expects 1 argument", line);
        if (args[0].is_array()) {
            return Value{static_cast<int64_t>(std::get<std::shared_ptr<ArrayValue>>(args[0].data)->elements.size())};
        }
        if (args[0].is_string()) {
            return Value{static_cast<int64_t>(std::get<std::string>(args[0].data).size())};
        }
        throw RuntimeError("len() requires an array or string", line);
    }
    if (name == "push") {
        if (args.size() != 2 || !args[0].is_array()) {
            throw RuntimeError("push(arr, val) expects an array and a value", line);
        }
        std::get<std::shared_ptr<ArrayValue>>(args[0].data)->elements.push_back(args[1]);
        return Value{};
    }
    if (name == "pop") {
        if (args.size() != 1 || !args[0].is_array()) {
            throw RuntimeError("pop(arr) expects an array", line);
        }
        auto arr = std::get<std::shared_ptr<ArrayValue>>(args[0].data);
        if (arr->elements.empty()) throw RuntimeError("pop() called on empty array", line);
        Value back = arr->elements.back();
        arr->elements.pop_back();
        return back;
    }
    if (name == "sqrt") {
        if (args.size() != 1 || !args[0].is_number()) throw RuntimeError("sqrt() expects 1 number", line);
        return Value{std::sqrt(args[0].as_double())};
    }
    if (name == "abs") {
        if (args.size() != 1 || !args[0].is_number()) throw RuntimeError("abs() expects 1 number", line);
        if (args[0].is_int()) return Value{std::abs(std::get<int64_t>(args[0].data))};
        return Value{std::fabs(args[0].as_double())};
    }
    if (name == "min") {
        if (args.size() != 2 || !args[0].is_number() || !args[1].is_number())
            throw RuntimeError("min() expects 2 numbers", line);
        if (args[0].is_int() && args[1].is_int())
            return Value{std::min(std::get<int64_t>(args[0].data), std::get<int64_t>(args[1].data))};
        return Value{std::min(args[0].as_double(), args[1].as_double())};
    }
    if (name == "max") {
        if (args.size() != 2 || !args[0].is_number() || !args[1].is_number())
            throw RuntimeError("max() expects 2 numbers", line);
        if (args[0].is_int() && args[1].is_int())
            return Value{std::max(std::get<int64_t>(args[0].data), std::get<int64_t>(args[1].data))};
        return Value{std::max(args[0].as_double(), args[1].as_double())};
    }
    if (name == "pow") {
        if (args.size() != 2 || !args[0].is_number() || !args[1].is_number())
            throw RuntimeError("pow() expects 2 numbers", line);
        return Value{std::pow(args[0].as_double(), args[1].as_double())};
    }
    if (name == "to_int") {
        if (args.size() != 1) throw RuntimeError("to_int() expects 1 argument", line);
        if (args[0].is_int()) return args[0];
        if (args[0].is_float()) return Value{static_cast<int64_t>(std::get<double>(args[0].data))};
        if (args[0].is_string()) return Value{static_cast<int64_t>(std::stoll(std::get<std::string>(args[0].data)))};
        if (args[0].is_bool()) return Value{static_cast<int64_t>(std::get<bool>(args[0].data) ? 1 : 0)};
        throw RuntimeError("Cannot convert to int", line);
    }
    if (name == "to_float") {
        if (args.size() != 1) throw RuntimeError("to_float() expects 1 argument", line);
        if (args[0].is_number()) return Value{args[0].as_double()};
        if (args[0].is_string()) return Value{std::stod(std::get<std::string>(args[0].data))};
        throw RuntimeError("Cannot convert to float", line);
    }
    if (name == "to_string") {
        if (args.size() != 1) throw RuntimeError("to_string() expects 1 argument", line);
        return Value{args[0].to_string()};
    }
    throw RuntimeError("Undefined function '" + name + "'", line);
}

Value Interpreter::call_function(const FnDecl& fn, const std::vector<Value>& args,
                                 std::optional<Value> self_val, int call_line) {
    if (args.size() != fn.params.size()) {
        throw RuntimeError("Function '" + fn.name + "' expects " + std::to_string(fn.params.size()) +
                           " argument(s), got " + std::to_string(args.size()), call_line);
    }
    auto fn_env = std::make_shared<Env>(globals_);
    if (fn.has_self && self_val.has_value()) {
        fn_env->define("self", *self_val, fn.self_mut);
    }
    for (size_t i = 0; i < fn.params.size(); ++i) {
        fn_env->define(fn.params[i].name, args[i], fn.params[i].is_mut);
    }
    try {
        exec_block(fn.body->stmts, fn_env);
    } catch (const ReturnSignal& ret) {
        return ret.value;
    }
    return Value{};
}

Value Interpreter::eval_expr(const Expr& expr, std::shared_ptr<Env> env) {
    if (auto* i = dynamic_cast<const IntLitExpr*>(&expr)) return Value{i->value};
    if (auto* f = dynamic_cast<const FloatLitExpr*>(&expr)) return Value{f->value};
    if (auto* b = dynamic_cast<const BoolLitExpr*>(&expr)) return Value{b->value};
    if (auto* s = dynamic_cast<const StringLitExpr*>(&expr)) return Value{s->value};
    if (dynamic_cast<const NullLitExpr*>(&expr)) return Value{};

    if (auto* id = dynamic_cast<const IdentExpr*>(&expr)) {
        Binding* b = env->lookup(id->name);
        if (!b) throw RuntimeError("Undefined variable '" + id->name + "'", id->line);
        return b->value;
    }

    if (auto* un = dynamic_cast<const UnaryExpr*>(&expr)) {
        Value v = eval_expr(*un->operand, env);
        if (un->op == "-") {
            if (v.is_int()) return Value{-std::get<int64_t>(v.data)};
            if (v.is_float()) return Value{-std::get<double>(v.data)};
            throw RuntimeError("Unary '-' requires a number", un->line);
        }
        if (un->op == "!") {
            return Value{!v.is_truthy()};
        }
        if (un->op == "*") {
            if (!v.is_ptr()) throw RuntimeError("Cannot dereference non-pointer value", un->line);
            auto ptr = std::get<std::shared_ptr<ManualPtr>>(v.data);
            if (ptr->freed || !ptr->cell) {
                throw RuntimeError("Use-after-free: attempted to dereference freed manual pointer", un->line);
            }
            return *ptr->cell;
        }
        throw RuntimeError("Unknown unary operator '" + un->op + "'", un->line);
    }

    if (auto* bin = dynamic_cast<const BinaryExpr*>(&expr)) {
        if (bin->op == "&&") {
            Value l = eval_expr(*bin->left, env);
            if (!l.is_truthy()) return Value{false};
            return Value{eval_expr(*bin->right, env).is_truthy()};
        }
        if (bin->op == "||") {
            Value l = eval_expr(*bin->left, env);
            if (l.is_truthy()) return Value{true};
            return Value{eval_expr(*bin->right, env).is_truthy()};
        }
        Value l = eval_expr(*bin->left, env);
        Value r = eval_expr(*bin->right, env);
        return apply_binary(bin->op, l, r, bin->line);
    }

    if (auto* asg = dynamic_cast<const AssignExpr*>(&expr)) {
        Value rhs = eval_expr(*asg->value, env);
        assign_target(*asg->target, asg->op, rhs, env, asg->line);
        return rhs;
    }

    if (auto* al = dynamic_cast<const AllocExpr*>(&expr)) {
        Value init = eval_expr(*al->value, env);
        auto ptr = std::make_shared<ManualPtr>();
        ptr->id = next_ptr_id_++;
        ptr->cell = std::make_shared<Value>(std::move(init));
        ptr->freed = false;
        ++live_manual_allocs_;
        return Value{ptr};
    }

    if (auto* arr_lit = dynamic_cast<const ArrayLitExpr*>(&expr)) {
        auto arr = std::make_shared<ArrayValue>();
        arr->elements.reserve(arr_lit->elements.size());
        for (const auto& e : arr_lit->elements) {
            arr->elements.push_back(eval_expr(*e, env));
        }
        return Value{arr};
    }

    if (auto* sl = dynamic_cast<const StructLitExpr*>(&expr)) {
        auto inst = std::make_shared<StructInstance>();
        inst->type_name = sl->type_name;
        for (const auto& [fname, fexpr] : sl->fields) {
            inst->field_order.push_back(fname);
            inst->fields[fname] = eval_expr(*fexpr, env);
        }
        return Value{inst};
    }

    if (auto* fld = dynamic_cast<const FieldExpr*>(&expr)) {
        Value obj = eval_expr(*fld->object, env);
        if (fld->is_arrow || obj.is_ptr()) {
            if (!obj.is_ptr()) throw RuntimeError("Operator '->' requires a manual pointer", fld->line);
            auto ptr = std::get<std::shared_ptr<ManualPtr>>(obj.data);
            if (ptr->freed || !ptr->cell) {
                throw RuntimeError("Use-after-free: attempted to access field through freed pointer", fld->line);
            }
            obj = *ptr->cell;
        }
        if (!obj.is_struct()) {
            throw RuntimeError("Cannot access field '" + fld->field + "' on type '" + obj.type_name() + "'", fld->line);
        }
        auto inst = std::get<std::shared_ptr<StructInstance>>(obj.data);
        auto it = inst->fields.find(fld->field);
        if (it == inst->fields.end()) {
            throw RuntimeError("Struct '" + inst->type_name + "' has no field '" + fld->field + "'", fld->line);
        }
        return it->second;
    }

    if (auto* idx = dynamic_cast<const IndexExpr*>(&expr)) {
        Value obj = eval_expr(*idx->object, env);
        Value i_val = eval_expr(*idx->index, env);
        if (!i_val.is_int()) throw RuntimeError("Index must be an integer", idx->line);
        int64_t i = std::get<int64_t>(i_val.data);
        if (obj.is_array()) {
            auto arr = std::get<std::shared_ptr<ArrayValue>>(obj.data);
            if (i < 0 || static_cast<size_t>(i) >= arr->elements.size()) {
                throw RuntimeError("Array index out of bounds: " + std::to_string(i), idx->line);
            }
            return arr->elements[static_cast<size_t>(i)];
        }
        if (obj.is_string()) {
            const auto& s = std::get<std::string>(obj.data);
            if (i < 0 || static_cast<size_t>(i) >= s.size()) {
                throw RuntimeError("String index out of bounds: " + std::to_string(i), idx->line);
            }
            return Value{std::string(1, s[static_cast<size_t>(i)])};
        }
        throw RuntimeError("Cannot index value of type '" + obj.type_name() + "'", idx->line);
    }

    if (auto* call = dynamic_cast<const CallExpr*>(&expr)) {
        std::vector<Value> args;
        args.reserve(call->args.size());
        for (const auto& a : call->args) {
            args.push_back(eval_expr(*a, env));
        }

        // Method call or static Type::method / Type.method
        if (auto* fld = dynamic_cast<const FieldExpr*>(call->callee.get())) {
            // Check static method on struct type name first
            if (auto* type_id = dynamic_cast<const IdentExpr*>(fld->object.get())) {
                if (structs_.count(type_id->name) || methods_.count(type_id->name)) {
                    if (!env->lookup(type_id->name)) {
                        auto mit = methods_.find(type_id->name);
                        if (mit != methods_.end()) {
                            auto fn_it = mit->second.find(fld->field);
                            if (fn_it != mit->second.end()) {
                                return call_function(*fn_it->second, args, std::nullopt, call->line);
                            }
                        }
                        throw RuntimeError("Type '" + type_id->name + "' has no static method '" + fld->field + "'", call->line);
                    }
                }
            }

            Value obj = eval_expr(*fld->object, env);
            if (fld->is_arrow || obj.is_ptr()) {
                if (!obj.is_ptr()) throw RuntimeError("Operator '->' requires a manual pointer", call->line);
                auto ptr = std::get<std::shared_ptr<ManualPtr>>(obj.data);
                if (ptr->freed || !ptr->cell) {
                    throw RuntimeError("Use-after-free: attempted to call method through freed pointer", call->line);
                }
                obj = *ptr->cell;
            }

            if (obj.is_array()) {
                auto arr = std::get<std::shared_ptr<ArrayValue>>(obj.data);
                if (fld->field == "len") return Value{static_cast<int64_t>(arr->elements.size())};
                if (fld->field == "push") {
                    if (args.size() != 1) throw RuntimeError("arr.push() expects 1 argument", call->line);
                    arr->elements.push_back(args[0]);
                    return Value{};
                }
                if (fld->field == "pop") {
                    if (arr->elements.empty()) throw RuntimeError("arr.pop() on empty array", call->line);
                    Value back = arr->elements.back();
                    arr->elements.pop_back();
                    return back;
                }
            }
            if (obj.is_string()) {
                if (fld->field == "len") {
                    return Value{static_cast<int64_t>(std::get<std::string>(obj.data).size())};
                }
            }
            if (obj.is_struct()) {
                auto inst = std::get<std::shared_ptr<StructInstance>>(obj.data);
                auto mit = methods_.find(inst->type_name);
                if (mit != methods_.end()) {
                    auto fn_it = mit->second.find(fld->field);
                    if (fn_it != mit->second.end()) {
                        return call_function(*fn_it->second, args, obj, call->line);
                    }
                }
                throw RuntimeError("Struct '" + inst->type_name + "' has no method '" + fld->field + "'", call->line);
            }
            throw RuntimeError("Type '" + obj.type_name() + "' has no method '" + fld->field + "'", call->line);
        }

        if (auto* id = dynamic_cast<const IdentExpr*>(call->callee.get())) {
            auto fit = functions_.find(id->name);
            if (fit != functions_.end()) {
                return call_function(*fit->second, args, std::nullopt, call->line);
            }
            return call_builtin(id->name, args, call->line);
        }

        throw RuntimeError("Expression is not callable", call->line);
    }

    throw RuntimeError("Unhandled expression", expr.line);
}

} // namespace ach
