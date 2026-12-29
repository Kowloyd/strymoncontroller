#include "Json.h"
#include <cmath>
#include <cstdio>
#include <locale>
#include <sstream>

namespace sdc
{
namespace
{
constexpr int maxDepth = 64;

class Parser
{
public:
    explicit Parser (std::string_view t) : s (t) {}

    Json run ()
    {
        auto r = value (0);
        ws();
        if (i != s.size())
            fail ("trailing characters");
        return r;
    }

private:
    [[noreturn]] void fail (const char* m) const
    {
        throw JsonError (std::string ("JSON: ") + m + " at offset " + std::to_string (i));
    }

    void ws ()
    {
        while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\n' || s[i] == '\r'))
            ++i;
    }

    char peek () const { return i < s.size() ? s[i] : '\0'; }

    void expect (char c)
    {
        if (peek() != c)
            fail ("unexpected character");
        ++i;
    }

    bool literal (std::string_view w)
    {
        if (s.substr (i, w.size()) != w)
            return false;
        i += w.size();
        return true;
    }

    Json value (int depth)
    {
        if (depth > maxDepth)
            fail ("nesting too deep");
        ws();
        switch (peek())
        {
            case '{':
            {
                ++i;
                Json::Object o;
                ws();
                if (peek() == '}')
                {
                    ++i;
                    return o;
                }
                for (;;)
                {
                    ws();
                    auto k = string();
                    ws();
                    expect (':');
                    o.insert_or_assign (std::move (k), value (depth + 1));
                    ws();
                    if (peek() == ',')
                    {
                        ++i;
                        continue;
                    }
                    expect ('}');
                    return o;
                }
            }
            case '[':
            {
                ++i;
                Json::Array a;
                ws();
                if (peek() == ']')
                {
                    ++i;
                    return a;
                }
                for (;;)
                {
                    a.push_back (value (depth + 1));
                    ws();
                    if (peek() == ',')
                    {
                        ++i;
                        continue;
                    }
                    expect (']');
                    return a;
                }
            }
            case '"':
                return string();
            case 't':
                if (literal ("true"))
                    return true;
                fail ("bad literal");
            case 'f':
                if (literal ("false"))
                    return false;
                fail ("bad literal");
            case 'n':
                if (literal ("null"))
                    return nullptr;
                fail ("bad literal");
            default:
                return number();
        }
    }

    Json number ()
    {
        const auto start = i;
        while (i < s.size() && (std::string_view ("+-.eE0123456789").find (s[i]) != std::string_view::npos))
            ++i;
        if (start == i)
            fail ("expected a value");
        std::istringstream in{ std::string (s.substr (start, i - start)) };
        in.imbue (std::locale::classic()); // independent of the host's locale
        double d = 0;
        in >> d;
        if (in.fail() || ! in.eof() || ! std::isfinite (d))
            fail ("bad number");
        return d;
    }

    unsigned hex4 ()
    {
        if (i + 4 > s.size())
            fail ("bad escape");
        unsigned r = 0;
        for (int k = 0; k < 4; ++k)
        {
            const char c = s[i++];
            r = r * 16 + (c >= '0' && c <= '9'   ? unsigned (c - '0')
                          : c >= 'a' && c <= 'f' ? unsigned (c - 'a' + 10)
                          : c >= 'A' && c <= 'F' ? unsigned (c - 'A' + 10)
                                                 : (fail ("bad escape"), 0u));
        }
        return r;
    }

    static void utf8 (std::string& o, unsigned c)
    {
        auto put = [&o] (unsigned b)
        {
            o.push_back (static_cast<char> (b));
        };
        if (c < 0x80)
            put (c);
        else if (c < 0x800)
        {
            put (0xC0 | (c >> 6));
            put (0x80 | (c & 63));
        }
        else if (c < 0x10000)
        {
            put (0xE0 | (c >> 12));
            put (0x80 | ((c >> 6) & 63));
            put (0x80 | (c & 63));
        }
        else
        {
            put (0xF0 | (c >> 18));
            put (0x80 | ((c >> 12) & 63));
            put (0x80 | ((c >> 6) & 63));
            put (0x80 | (c & 63));
        }
    }

    std::string string ()
    {
        expect ('"');
        std::string o;
        for (;;)
        {
            if (i >= s.size())
                fail ("unterminated string");
            const char c = s[i++];
            if (c == '"')
                return o;
            if (static_cast<unsigned char> (c) < 0x20)
                fail ("control character in string");
            if (c != '\\')
            {
                o.push_back (c);
                continue;
            }
            switch (i < s.size() ? s[i++] : '\0')
            {
                case '"':
                    o += '"';
                    break;
                case '\\':
                    o += '\\';
                    break;
                case '/':
                    o += '/';
                    break;
                case 'b':
                    o += '\b';
                    break;
                case 'f':
                    o += '\f';
                    break;
                case 'n':
                    o += '\n';
                    break;
                case 'r':
                    o += '\r';
                    break;
                case 't':
                    o += '\t';
                    break;
                case 'u':
                {
                    auto c1 = hex4();
                    if (c1 >= 0xD800 && c1 < 0xDC00)
                    {
                        if (! literal ("\\u"))
                            fail ("bad surrogate");
                        const auto c2 = hex4();
                        if (c2 < 0xDC00 || c2 > 0xDFFF)
                            fail ("bad surrogate");
                        c1 = 0x10000 + ((c1 - 0xD800) << 10) + (c2 - 0xDC00);
                    }
                    else if (c1 >= 0xDC00 && c1 <= 0xDFFF)
                        fail ("bad surrogate");
                    utf8 (o, c1);
                    break;
                }
                default:
                    fail ("bad escape");
            }
        }
    }

    std::string_view s;
    std::size_t i = 0;
};

void writeString (std::string& out, const std::string& s)
{
    out += '"';
    for (const char c : s)
    {
        switch (c)
        {
            case '"':
                out += "\\\"";
                break;
            case '\\':
                out += "\\\\";
                break;
            case '\n':
                out += "\\n";
                break;
            case '\r':
                out += "\\r";
                break;
            case '\t':
                out += "\\t";
                break;
            default:
                if (static_cast<unsigned char> (c) < 0x20)
                {
                    char b[8];
                    std::snprintf (b, sizeof b, "\\u%04x", c);
                    out += b;
                }
                else
                    out += c;
        }
    }
    out += '"';
}
} // namespace

const Json::Array& Json::arr() const
{
    if (auto* p = std::get_if<Array> (&v))
        return *p;
    throw JsonError ("JSON: array expected");
}

const Json::Object& Json::obj() const
{
    if (auto* p = std::get_if<Object> (&v))
        return *p;
    throw JsonError ("JSON: object expected");
}

const std::string& Json::str() const
{
    if (auto* p = std::get_if<std::string> (&v))
        return *p;
    throw JsonError ("JSON: string expected");
}

double Json::num() const
{
    if (auto* p = std::get_if<double> (&v))
        return *p;
    throw JsonError ("JSON: number expected");
}

int Json::integer() const
{
    const auto d = num();
    if (d != std::floor (d) || std::abs (d) > 1e9)
        throw JsonError ("JSON: integer expected");
    return static_cast<int> (d);
}

int Json::intOr (int f) const
{
    auto* p = std::get_if<double> (&v);
    return p != nullptr && std::abs (*p) < 1e9 ? static_cast<int> (std::lround (*p)) : f;
}

const Json& Json::operator[] (std::string_view key) const
{
    static const Json null;
    if (auto* o = std::get_if<Object> (&v))
        if (auto it = o->find (std::string (key)); it != o->end())
            return it->second;
    return null;
}

Json& Json::set (const std::string& key, Json value)
{
    if (! isObject())
        v = Object{};
    std::get<Object> (v).insert_or_assign (key, std::move (value));
    return *this;
}

void Json::push (Json value)
{
    if (! isArray())
        v = Array{};
    std::get<Array> (v).push_back (std::move (value));
}

const Json::Array& Json::items() const
{
    static const Array e;
    auto* p = std::get_if<Array> (&v);
    return p ? *p : e;
}

const Json::Object& Json::members() const
{
    static const Object e;
    auto* p = std::get_if<Object> (&v);
    return p ? *p : e;
}

void Json::write (std::string& out, bool pretty, int depth) const
{
    const auto nl = [&] (int d)
    {
        if (pretty)
        {
            out += '\n';
            out.append (static_cast<std::size_t> (d) * 2, ' ');
        }
    };
    if (isNull())
        out += "null";
    else if (auto* b = std::get_if<bool> (&v))
        out += *b ? "true" : "false";
    else if (auto* d = std::get_if<double> (&v))
    {
        if (! std::isfinite (*d))
        {
            out += "null";
            return;
        }
        std::ostringstream os;
        os.imbue (std::locale::classic());
        if (*d == std::floor (*d) && std::abs (*d) < 1e15)
            os << static_cast<long long> (*d);
        else
        {
            os.precision (17);
            os << *d;
        }
        out += os.str();
    }
    else if (auto* s = std::get_if<std::string> (&v))
        writeString (out, *s);
    else if (auto* a = std::get_if<Array> (&v))
    {
        out += '[';
        bool first = true;
        for (auto& e : *a)
        {
            if (! first)
                out += ',';
            first = false;
            nl (depth + 1);
            e.write (out, pretty, depth + 1);
        }
        if (! first)
            nl (depth);
        out += ']';
    }
    else
    {
        out += '{';
        bool first = true;
        for (auto& [k, e] : std::get<Object> (v))
        {
            if (! first)
                out += ',';
            first = false;
            nl (depth + 1);
            writeString (out, k);
            out += pretty ? ": " : ":";
            e.write (out, pretty, depth + 1);
        }
        if (! first)
            nl (depth);
        out += '}';
    }
}

std::string Json::dump (bool pretty) const
{
    std::string o;
    write (o, pretty, 0);
    return o;
}

Json Json::parse (std::string_view t) { return Parser (t).run(); }

std::optional<Json> Json::tryParse (std::string_view t, std::string* error)
{
    try
    {
        return parse (t);
    }
    catch (const std::exception& e)
    {
        if (error)
            *error = e.what();
        return std::nullopt;
    }
}
} // namespace sdc
