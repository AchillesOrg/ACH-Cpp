#pragma once

#include <cstdint>
#include <iomanip>
#include <memory>
#include <sstream>
#include <string>
#include <unordered_map>
#include <variant>
#include <vector>

namespace ach {

struct Value;

struct ArrayValue {
    std::vector<Value> elements;
};

struct StructInstance {
    std::string type_name;
    std::vector<std::string> field_order;
    std::unordered_map<std::string, Value> fields;
};

struct ManualPtr {
    uint64_t id = 0;
    std::shared_ptr<Value> cell;
    bool freed = false;
};

struct Value {
    using Storage = std::variant<
        std::monostate,
        int64_t,
        double,
        bool,
        std::string,
        std::shared_ptr<ArrayValue>,
        std::shared_ptr<StructInstance>,
        std::shared_ptr<ManualPtr>
    >;

    Storage data;

    Value() : data(std::monostate{}) {}
    Value(int64_t v) : data(v) {}
    Value(double v) : data(v) {}
    Value(bool v) : data(v) {}
    Value(std::string v) : data(std::move(v)) {}
    Value(std::shared_ptr<ArrayValue> v) : data(std::move(v)) {}
    Value(std::shared_ptr<StructInstance> v) : data(std::move(v)) {}
    Value(std::shared_ptr<ManualPtr> v) : data(std::move(v)) {}

    bool is_null() const { return std::holds_alternative<std::monostate>(data); }
    bool is_int() const { return std::holds_alternative<int64_t>(data); }
    bool is_float() const { return std::holds_alternative<double>(data); }
    bool is_number() const { return is_int() || is_float(); }
    bool is_bool() const { return std::holds_alternative<bool>(data); }
    bool is_string() const { return std::holds_alternative<std::string>(data); }
    bool is_array() const { return std::holds_alternative<std::shared_ptr<ArrayValue>>(data); }
    bool is_struct() const { return std::holds_alternative<std::shared_ptr<StructInstance>>(data); }
    bool is_ptr() const { return std::holds_alternative<std::shared_ptr<ManualPtr>>(data); }

    double as_double() const {
        if (is_int()) return static_cast<double>(std::get<int64_t>(data));
        return std::get<double>(data);
    }

    bool is_truthy() const {
        if (is_null()) return false;
        if (is_bool()) return std::get<bool>(data);
        if (is_int()) return std::get<int64_t>(data) != 0;
        if (is_float()) return std::get<double>(data) != 0.0;
        if (is_string()) return !std::get<std::string>(data).empty();
        if (is_array()) return !std::get<std::shared_ptr<ArrayValue>>(data)->elements.empty();
        return true;
    }

    std::string type_name() const {
        if (is_null()) return "null";
        if (is_int()) return "int";
        if (is_float()) return "float";
        if (is_bool()) return "bool";
        if (is_string()) return "string";
        if (is_array()) return "array";
        if (is_struct()) return std::get<std::shared_ptr<StructInstance>>(data)->type_name;
        if (is_ptr()) return "ptr";
        return "unknown";
    }

    std::string to_string() const {
        if (is_null()) return "null";
        if (is_int()) return std::to_string(std::get<int64_t>(data));
        if (is_float()) {
            std::ostringstream oss;
            oss << std::setprecision(12) << std::get<double>(data);
            return oss.str();
        }
        if (is_bool()) return std::get<bool>(data) ? "true" : "false";
        if (is_string()) return std::get<std::string>(data);
        if (is_array()) {
            const auto& elems = std::get<std::shared_ptr<ArrayValue>>(data)->elements;
            std::ostringstream oss;
            oss << "[";
            for (size_t i = 0; i < elems.size(); ++i) {
                if (i > 0) oss << ", ";
                oss << elems[i].to_string();
            }
            oss << "]";
            return oss.str();
        }
        if (is_struct()) {
            const auto& inst = std::get<std::shared_ptr<StructInstance>>(data);
            std::ostringstream oss;
            oss << inst->type_name << " { ";
            for (size_t i = 0; i < inst->field_order.size(); ++i) {
                if (i > 0) oss << ", ";
                const auto& fname = inst->field_order[i];
                oss << fname << ": " << inst->fields.at(fname).to_string();
            }
            oss << " }";
            return oss.str();
        }
        if (is_ptr()) {
            const auto& ptr = std::get<std::shared_ptr<ManualPtr>>(data);
            std::ostringstream oss;
            oss << "Ptr(0x" << std::hex << ptr->id << (ptr->freed ? " freed" : "") << ")";
            return oss.str();
        }
        return "";
    }
};

} // namespace ach
