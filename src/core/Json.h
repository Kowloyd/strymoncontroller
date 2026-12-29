#pragma once
// Minimal, dependency-free JSON value used for protocol files, state and library storage.
#include <cstdint>
#include <map>
#include <optional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace sdc
{
struct JsonError : std::runtime_error
{
    using std::runtime_error::runtime_error;
};

class Json
{
public:
    using Array = std::vector<Json>;
    using Object = std::map<std::string, Json>;

    Json() = default;

    Json (std::nullptr_t) {}

    Json (bool b) : v (b) {}

    Json (int i) : v (static_cast<double> (i)) {}

    Json (double d) : v (d) {}

    Json (const char* s) : v (std::string (s)) {}

    Json (std::string s) : v (std::move (s)) {}

    Json (Array a) : v (std::move (a)) {}

    Json (Object o) : v (std::move (o)) {}

    static Json object () { return Json (Object{}); }

    static Json array () { return Json (Array{}); }

    bool isNull () const { return std::holds_alternative<std::monostate> (v); }

    bool isBool () const { return std::holds_alternative<bool> (v); }

    bool isNumber () const { return std::holds_alternative<double> (v); }

    bool isString () const { return std::holds_alternative<std::string> (v); }

    bool isArray () const { return std::holds_alternative<Array> (v); }

    bool isObject () const { return std::holds_alternative<Object> (v); }

    // Strict accessors: throw JsonError on a type mismatch.
    const Array& arr () const;
    const Object& obj () const;
    const std::string& str () const;
    double num () const;
    int integer () const;

    // Tolerant accessors for user files: return the fallback on a mismatch.
    bool boolOr (bool f) const
    {
        auto* p = std::get_if<bool> (&v);
        return p ? *p : f;
    }

    double numOr (double f) const
    {
        auto* p = std::get_if<double> (&v);
        return p ? *p : f;
    }

    int intOr (int f) const;

    std::string strOr (std::string f) const
    {
        auto* p = std::get_if<std::string> (&v);
        return p ? *p : f;
    }

    const Json& operator[] (std::string_view key) const; // null when absent
    Json& set (const std::string& key, Json value);      // turns null into an object
    void push (Json value);                              // turns null into an array
    const Array& items () const;                         // empty when not an array
    const Object& members () const;                      // empty when not an object

    std::string dump (bool pretty = false) const;
    static Json parse (std::string_view text);
    static std::optional<Json> tryParse (std::string_view text, std::string* error = nullptr);

private:
    void write (std::string& out, bool pretty, int depth) const;
    std::variant<std::monostate, bool, double, std::string, Array, Object> v;
};
} // namespace sdc
