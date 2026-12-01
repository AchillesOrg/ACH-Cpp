#include "explain.hpp"

#include "ast.hpp"
#include "lexer.hpp"
#include "parser.hpp"
#include <sstream>
#include <unordered_map>
#include <vector>

namespace ach {

namespace {

std::vector<std::string> split_lines(const std::string& src) {
    std::vector<std::string> lines;
    std::istringstream iss(src);
    std::string line;
    while (std::getline(iss, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        lines.push_back(line);
    }
    return lines;
}

std::string trim(const std::string& s) {
    size_t start = s.find_first_not_of(" \t");
    if (start == std::string::npos) return "";
    size_t end = s.find_last_not_of(" \t");
    return s.substr(start, end - start + 1);
}

struct FnSig {
    std::vector<std::string> param_types;
    std::string return_type;
};

class Explainer {
public:
    Explainer(const std::vector<std::string>& lines, const Program& prog)
        : lines_(lines) {
        // Register built-in signatures
        fn_sigs_["print"] = {{"any..."}, "void"};
        fn_sigs_["println"] = {{"any..."}, "void"};
        fn_sigs_["len"] = {{"array|string"}, "int"};
        fn_sigs_["push"] = {{"[T]", "T"}, "void"};
        fn_sigs_["pop"] = {{"[T]"}, "T"};
        fn_sigs_["sqrt"] = {{"float"}, "float"};
        fn_sigs_["abs"] = {{"number"}, "number"};
        fn_sigs_["min"] = {{"number", "number"}, "number"};
        fn_sigs_["max"] = {{"number", "number"}, "number"};
        fn_sigs_["pow"] = {{"float", "float"}, "float"};
        fn_sigs_["to_int"] = {{"any"}, "int"};
        fn_sigs_["to_float"] = {{"any"}, "float"};
        fn_sigs_["to_string"] = {{"any"}, "string"};

        // First pass: index structs, functions, and impl methods
        for (const auto& stmt : prog.stmts) {
            if (auto* fn = dynamic_cast<const FnDecl*>(stmt.get())) {
                fn_sigs_[fn->name] = build_sig(*fn);
                ++fn_count_;
            } else if (auto* st = dynamic_cast<const StructDecl*>(stmt.get())) {
                ++struct_count_;
                for (const auto& f : st->fields) {
                    struct_fields_[st->name][f.name] = f.type.to_string();
                }
                for (const auto& m : st->methods) {
                    method_sigs_[st->name][m->name] = build_sig(*m);
                }
            } else if (auto* impl = dynamic_cast<const ImplDecl*>(stmt.get())) {
                for (const auto& m : impl->methods) {
                    method_sigs_[impl->target_name][m->name] = build_sig(*m);
                }
            }
        }
    }

    std::string explain(const Program& prog, const std::string& filename) {
        std::ostringstream body;
        for (const auto& stmt : prog.stmts) {
            explain_stmt(*stmt, body, 0);
        }

        std::ostringstream out;
        out << "=== ACH-Cpp Explain: " << filename << " ===\n";
        out << "Summary: " << fn_count_ << " function(s), "
            << struct_count_ << " struct/class(es), "
            << manual_blocks_ << " manual memory block(s).\n";
        out << "Memory model: Automatic value/RAII by default; manual control via `manual`, `alloc`, and `free`.\n\n";
        out << body.str();
        return out.str();
    }

private:
    FnSig build_sig(const FnDecl& fn) const {
        FnSig sig;
        for (const auto& p : fn.params) {
            sig.param_types.push_back(p.type.has_value() ? p.type->to_string() : "auto");
        }
        sig.return_type = fn.return_type.has_value() ? fn.return_type->to_string() : "void";
        return sig;
    }

    std::string line_snippet(int line) const {
        if (line >= 1 && static_cast<size_t>(line) <= lines_.size()) {
            return trim(lines_[static_cast<size_t>(line - 1)]);
        }
        return "";
    }

    std::string indent_str(int depth) const {
        return std::string(static_cast<size_t>(depth * 2), ' ');
    }

    std::string infer_type(const Expr& expr) const {
        if (dynamic_cast<const IntLitExpr*>(&expr)) return "int";
        if (dynamic_cast<const FloatLitExpr*>(&expr)) return "float";
        if (dynamic_cast<const BoolLitExpr*>(&expr)) return "bool";
        if (dynamic_cast<const StringLitExpr*>(&expr)) return "string";
        if (dynamic_cast<const NullLitExpr*>(&expr)) return "null";
        if (auto* id = dynamic_cast<const IdentExpr*>(&expr)) {
            if (id->name == "self" && !current_struct_.empty()) return current_struct_;
            auto it = var_types_.find(id->name);
            if (it != var_types_.end()) return it->second;
            return "unknown";
        }
        if (auto* al = dynamic_cast<const AllocExpr*>(&expr)) {
            std::string inner = al->explicit_type.has_value()
                                    ? al->explicit_type->to_string()
                                    : infer_type(*al->value);
            return "*" + inner;
        }
        if (auto* un = dynamic_cast<const UnaryExpr*>(&expr)) {
            std::string t = infer_type(*un->operand);
            if (un->op == "!") return "bool";
            if (un->op == "*" && !t.empty() && t[0] == '*') return t.substr(1);
            return t;
        }
        if (auto* bin = dynamic_cast<const BinaryExpr*>(&expr)) {
            if (bin->op == "==" || bin->op == "!=" || bin->op == "<" ||
                bin->op == "<=" || bin->op == ">" || bin->op == ">=" ||
                bin->op == "&&" || bin->op == "||") {
                return "bool";
            }
            std::string lt = infer_type(*bin->left);
            std::string rt = infer_type(*bin->right);
            if (lt == "string" || rt == "string") return "string";
            if (lt == "float" || rt == "float") return "float";
            return lt != "unknown" ? lt : rt;
        }
        if (auto* arr = dynamic_cast<const ArrayLitExpr*>(&expr)) {
            if (arr->elements.empty()) return "[any]";
            return "[" + infer_type(*arr->elements[0]) + "]";
        }
        if (auto* sl = dynamic_cast<const StructLitExpr*>(&expr)) {
            return sl->type_name;
        }
        if (auto* fld = dynamic_cast<const FieldExpr*>(&expr)) {
            std::string obj_t = infer_type(*fld->object);
            if (!obj_t.empty() && obj_t[0] == '*') obj_t = obj_t.substr(1);
            auto sit = struct_fields_.find(obj_t);
            if (sit != struct_fields_.end()) {
                auto fit = sit->second.find(fld->field);
                if (fit != sit->second.end()) return fit->second;
            }
            return "unknown";
        }
        if (auto* idx = dynamic_cast<const IndexExpr*>(&expr)) {
            std::string ot = infer_type(*idx->object);
            if (ot.size() > 2 && ot.front() == '[' && ot.back() == ']') {
                return ot.substr(1, ot.size() - 2);
            }
            if (ot == "string") return "string";
            return "unknown";
        }
        if (auto* call = dynamic_cast<const CallExpr*>(&expr)) {
            if (auto* id = dynamic_cast<const IdentExpr*>(call->callee.get())) {
                auto it = fn_sigs_.find(id->name);
                if (it != fn_sigs_.end()) return it->second.return_type;
            }
            if (auto* fld = dynamic_cast<const FieldExpr*>(call->callee.get())) {
                std::string owner;
                if (auto* tid = dynamic_cast<const IdentExpr*>(fld->object.get())) {
                    if (method_sigs_.count(tid->name)) owner = tid->name;
                }
                if (owner.empty()) owner = infer_type(*fld->object);
                if (!owner.empty() && owner[0] == '*') owner = owner.substr(1);
                auto mit = method_sigs_.find(owner);
                if (mit != method_sigs_.end()) {
                    auto fit = mit->second.find(fld->field);
                    if (fit != mit->second.end()) return fit->second.return_type;
                }
                if (fld->field == "len") return "int";
                if (fld->field == "push") return "void";
            }
            return "unknown";
        }
        return "unknown";
    }

    std::string memory_note_for_type(const std::string& type_name, const Expr* init) const {
        if (init && dynamic_cast<const AllocExpr*>(init)) {
            return "Manual heap allocation (`alloc` -> raw pointer " + type_name +
                   "); must be released explicitly with `free()`.";
        }
        if (!type_name.empty() && type_name[0] == '*') {
            return "Manual pointer (" + type_name + "); lifetime controlled manually.";
        }
        if (type_name == "int" || type_name == "float" || type_name == "bool") {
            return "Automatic stack value (" + type_name + "); no heap allocation is required.";
        }
        if (type_name == "string" || (!type_name.empty() && type_name[0] == '[')) {
            return "Automatic RAII-managed heap container (" + type_name +
                   "); freed automatically when leaving scope.";
        }
        if (struct_fields_.count(type_name)) {
            return "Automatic stack/value struct (" + type_name +
                   "); no manual new/delete required.";
        }
        return "Automatic value/RAII storage; lifetime managed by scope.";
    }

    void describe_call(const CallExpr& call, std::ostringstream& out, int depth) const {
        std::string pad = indent_str(depth + 1);
        std::string callee_name = "<expr>";
        std::string ret_type = infer_type(call);

        if (auto* id = dynamic_cast<const IdentExpr*>(call.callee.get())) {
            callee_name = id->name;
        } else if (auto* fld = dynamic_cast<const FieldExpr*>(call.callee.get())) {
            std::string obj_t = infer_type(*fld->object);
            callee_name = (obj_t != "unknown" ? obj_t : "object") + "." + fld->field;
        }

        out << pad << "-> Calls `" << callee_name << "(";
        for (size_t i = 0; i < call.args.size(); ++i) {
            if (i > 0) out << ", ";
            out << infer_type(*call.args[i]);
        }
        out << ")` returning `" << ret_type << "`.\n";
    }

    void explain_stmt(const Stmt& stmt, std::ostringstream& out, int depth) {
        std::string pad = indent_str(depth);
        std::string snip = line_snippet(stmt.line);

        if (auto* st = dynamic_cast<const StructDecl*>(&stmt)) {
            out << pad << "Line " << st->line << ": " << snip << "\n";
            out << pad << "  Defines " << (st->is_class ? "class" : "struct") << " `" << st->name
                << "` with " << st->fields.size() << " field(s)";
            if (!st->fields.empty()) {
                out << " (";
                for (size_t i = 0; i < st->fields.size(); ++i) {
                    if (i > 0) out << ", ";
                    out << st->fields[i].name << ": " << st->fields[i].type.to_string();
                }
                out << ")";
            }
            out << ".\n";
            out << pad << "  Memory: Value type by default (stack/RAII); can also be manually heap-allocated via `alloc(...)`.\n";
            std::string prev = current_struct_;
            current_struct_ = st->name;
            for (const auto& m : st->methods) {
                explain_stmt(*m, out, depth + 1);
            }
            current_struct_ = prev;
            return;
        }

        if (auto* impl = dynamic_cast<const ImplDecl*>(&stmt)) {
            out << pad << "Line " << impl->line << ": " << snip << "\n";
            out << pad << "  Attaches " << impl->methods.size() << " method(s) to `" << impl->target_name << "`.\n";
            std::string prev = current_struct_;
            current_struct_ = impl->target_name;
            for (const auto& m : impl->methods) {
                explain_stmt(*m, out, depth + 1);
            }
            current_struct_ = prev;
            return;
        }

        if (auto* fn = dynamic_cast<const FnDecl*>(&stmt)) {
            out << pad << "Line " << fn->line << ": " << snip << "\n";
            std::string ret = fn->return_type.has_value() ? fn->return_type->to_string() : "void";
            out << pad << "  Defines " << (fn->has_self ? "method" : "function") << " `" << fn->name << "`";
            out << " taking (";
            bool first = true;
            if (fn->has_self) {
                out << (fn->self_mut ? "mut self" : "self") << ": " << current_struct_;
                first = false;
            }
            for (const auto& p : fn->params) {
                if (!first) out << ", ";
                first = false;
                out << p.name << ": " << (p.type.has_value() ? p.type->to_string() : "auto");
            }
            out << ") -> `" << ret << "`.\n";

            auto saved_vars = var_types_;
            for (const auto& p : fn->params) {
                var_types_[p.name] = p.type.has_value() ? p.type->to_string() : "auto";
            }
            for (const auto& s : fn->body->stmts) {
                explain_stmt(*s, out, depth + 1);
            }
            var_types_ = std::move(saved_vars);
            return;
        }

        if (auto* let_s = dynamic_cast<const LetStmt*>(&stmt)) {
            std::string t = let_s->type.has_value() ? let_s->type->to_string() : infer_type(*let_s->init);
            var_types_[let_s->name] = t;
            out << pad << "Line " << let_s->line << ": " << snip << "\n";
            out << pad << "  Binds " << (let_s->is_mut ? "mutable" : "immutable")
                << " variable `" << let_s->name << "` of type `" << t << "`.\n";
            if (auto* call = dynamic_cast<const CallExpr*>(let_s->init.get())) {
                describe_call(*call, out, depth);
            }
            out << pad << "  Memory: " << memory_note_for_type(t, let_s->init.get()) << "\n";
            return;
        }

        if (auto* man = dynamic_cast<const ManualStmt*>(&stmt)) {
            ++manual_blocks_;
            out << pad << "Line " << man->line << ": " << snip << "\n";
            out << pad << "  Enters manual memory control block (`manual { ... }`).\n";
            out << pad << "  Memory: Explicit heap allocations (`alloc`) inside this block require matching `free()` calls.\n";
            auto saved = var_types_;
            for (const auto& s : man->stmts) {
                explain_stmt(*s, out, depth + 1);
            }
            var_types_ = std::move(saved);
            return;
        }

        if (auto* fr = dynamic_cast<const FreeStmt*>(&stmt)) {
            std::string pt = infer_type(*fr->target);
            out << pad << "Line " << fr->line << ": " << snip << "\n";
            out << pad << "  Explicitly frees manual pointer of type `" << pt << "`.\n";
            out << pad << "  Memory: Releases raw heap allocation immediately (prevents memory leaks).\n";
            return;
        }

        if (auto* if_s = dynamic_cast<const IfStmt*>(&stmt)) {
            out << pad << "Line " << if_s->line << ": " << snip << "\n";
            out << pad << "  Conditional branch; condition evaluates to `" << infer_type(*if_s->cond) << "`.\n";
            for (const auto& s : if_s->then_branch->stmts) {
                explain_stmt(*s, out, depth + 1);
            }
            if (if_s->else_branch) {
                if (auto* eb = dynamic_cast<const BlockStmt*>(if_s->else_branch.get())) {
                    out << pad << "  Else branch:\n";
                    for (const auto& s : eb->stmts) explain_stmt(*s, out, depth + 1);
                } else {
                    explain_stmt(*if_s->else_branch, out, depth);
                }
            }
            return;
        }

        if (auto* wh = dynamic_cast<const WhileStmt*>(&stmt)) {
            out << pad << "Line " << wh->line << ": " << snip << "\n";
            out << pad << "  While loop; condition evaluates to `" << infer_type(*wh->cond) << "`.\n";
            for (const auto& s : wh->body->stmts) explain_stmt(*s, out, depth + 1);
            return;
        }

        if (auto* fl = dynamic_cast<const ForStmt*>(&stmt)) {
            out << pad << "Line " << fl->line << ": " << snip << "\n";
            if (fl->is_range) {
                out << pad << "  Range loop binding `" << fl->var_name << ": int` ("
                    << (fl->inclusive ? "inclusive" : "half-open") << " range).\n";
                out << pad << "  Memory: Loop counter `" << fl->var_name << "` lives on the stack; no heap allocation is required.\n";
            } else {
                std::string it_type = infer_type(*fl->start);
                out << pad << "  Iterates `" << fl->var_name << "` over `" << it_type << "`.\n";
            }
            auto saved = var_types_;
            var_types_[fl->var_name] = fl->is_range ? "int" : "auto";
            for (const auto& s : fl->body->stmts) explain_stmt(*s, out, depth + 1);
            var_types_ = std::move(saved);
            return;
        }

        if (auto* ret = dynamic_cast<const ReturnStmt*>(&stmt)) {
            out << pad << "Line " << ret->line << ": " << snip << "\n";
            if (ret->value) {
                std::string rt = infer_type(*ret->value);
                out << pad << "  Returns value of type `" << rt << "` to caller.\n";
                if (auto* call = dynamic_cast<const CallExpr*>(ret->value.get())) {
                    describe_call(*call, out, depth);
                }
            } else {
                out << pad << "  Returns `void` to caller.\n";
            }
            return;
        }

        if (auto* es = dynamic_cast<const ExprStmt*>(&stmt)) {
            out << pad << "Line " << es->line << ": " << snip << "\n";
            if (auto* call = dynamic_cast<const CallExpr*>(es->expr.get())) {
                describe_call(*call, out, depth);
                out << pad << "  Memory: Temporary arguments are automatically cleaned up after the call.\n";
            } else if (auto* asg = dynamic_cast<const AssignExpr*>(es->expr.get())) {
                out << pad << "  Updates target using `" << asg->op << "` with value of type `"
                    << infer_type(*asg->value) << "`.\n";
                if (auto* un = dynamic_cast<const UnaryExpr*>(asg->target.get()); un && un->op == "*") {
                    out << pad << "  Memory: Writes directly through manual raw pointer (`*ptr`).\n";
                }
            } else {
                out << pad << "  Evaluates expression of type `" << infer_type(*es->expr) << "`.\n";
            }
            return;
        }
    }

    const std::vector<std::string>& lines_;
    std::unordered_map<std::string, FnSig> fn_sigs_;
    std::unordered_map<std::string, std::unordered_map<std::string, std::string>> struct_fields_;
    std::unordered_map<std::string, std::unordered_map<std::string, FnSig>> method_sigs_;
    std::unordered_map<std::string, std::string> var_types_;
    std::string current_struct_;
    size_t fn_count_ = 0;
    size_t struct_count_ = 0;
    size_t manual_blocks_ = 0;
};

std::string format_error_explanation(const std::string& filename, const std::vector<std::string>& lines,
                                     const std::string& kind, int line, int col,
                                     const std::string& message, const std::string& hint) {
    std::ostringstream out;
    out << "=== ACH-Cpp Explain: " << kind << " in " << filename << " ===\n";
    out << "Location: line " << line << ", column " << col << "\n";
    out << "Problem : " << message << "\n";
    if (line >= 1 && static_cast<size_t>(line) <= lines.size()) {
        const std::string& src_line = lines[static_cast<size_t>(line - 1)];
        out << "\n  " << line << " | " << src_line << "\n";
        std::string prefix = "  " + std::to_string(line) + " | ";
        out << std::string(prefix.size() + static_cast<size_t>(std::max(0, col - 1)), ' ') << "^\n";
    }
    if (!hint.empty()) {
        out << "\nHow to fix: " << hint << "\n";
    }
    return out.str();
}

} // namespace

ExplainResult explain_source(const std::string& source, const std::string& filename) {
    auto lines = split_lines(source);
    try {
        Lexer lexer(source);
        auto tokens = lexer.tokenize();
        Parser parser(std::move(tokens));
        Program prog = parser.parse_program();
        Explainer explainer(lines, prog);
        return ExplainResult{true, explainer.explain(prog, filename)};
    } catch (const LexError& e) {
        return ExplainResult{
            false,
            format_error_explanation(filename, lines, "Lexical Error", e.line, e.col,
                                     e.what(), "Check string quotes, escape sequences, and operator spelling.")
        };
    } catch (const ParseError& e) {
        return ExplainResult{
            false,
            format_error_explanation(filename, lines, "Syntax Error", e.line, e.col,
                                     e.what(), e.hint.empty() ? "Check surrounding syntax and semicolons." : e.hint)
        };
    }
}

} // namespace ach
