// Reads and writes JSON, the readable text format used for song and project files. Keeps the order of entries.
#pragma once
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

namespace wb {

class Json {
public:
    enum class Kind { null, boolean, number, text, list, object };
    Json() = default;
    Json(bool b) : kind(Kind::boolean), flag(b) {}
    Json(double n) : kind(Kind::number), value(n) {}
    Json(int n) : Json((double) n) {}
    Json(std::string s) : kind(Kind::text), string(std::move(s)) {}
    Json(const char* s) : Json(std::string(s)) {}
    static Json makeList(std::vector<Json> v = {}) { Json j; j.kind = Kind::list; j.items = std::move(v); return j; }
    static Json makeObject() { Json j; j.kind = Kind::object; return j; }

    static Json parse(const std::string&);                  // throws std::runtime_error with a plain message
    std::string write(int indent = 0) const;                // indent 0: one line

    Kind type() const { return kind; }
    bool isNull() const { return kind == Kind::null; }
    bool isList() const { return kind == Kind::list; }
    bool isObject() const { return kind == Kind::object; }
    bool isNumber() const { return kind == Kind::number; }
    bool isText() const { return kind == Kind::text; }

    double number(double otherwise = 0) const { return kind == Kind::number ? value : otherwise; }
    bool truthy() const { return kind == Kind::boolean ? flag : kind == Kind::number ? value != 0 : kind == Kind::text ? !string.empty() : kind != Kind::null; }
    std::string text(const std::string& otherwise = {}) const { return kind == Kind::text ? string : otherwise; }
    const std::vector<Json>& list() const { return items; }
    std::vector<Json>& list() { return items; }
    const std::vector<std::pair<std::string, Json>>& entries() const { return members; }

    const Json& operator[](const std::string& name) const;  // a missing entry reads as null
    const Json& operator[](const char* name) const { return (*this)[std::string(name)]; }
    const Json& operator[](size_t i) const;
    const Json& operator[](int i) const { return (*this)[(size_t) i]; }
    bool has(const std::string& name) const;
    Json& set(const std::string& name, Json);               // adds or replaces, returns this object
    void add(Json j) { items.push_back(std::move(j)); }

private:
    void write(std::string&, int indent, int depth) const;
    Kind kind = Kind::null;
    bool flag = false;
    double value = 0;
    std::string string;
    std::vector<Json> items;
    std::vector<std::pair<std::string, Json>> members;
};

} // namespace wb
