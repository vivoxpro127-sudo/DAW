#include "Json.h"

#include <charconv>
#include <cmath>
#include <cstdint>

namespace wb {
namespace {

const Json nothing;

struct Reader {
    const std::string& s; size_t p = 0; int depth = 0;
    [[noreturn]] void fail(const char* why) const { throw std::runtime_error(std::string("This file is damaged: ") + why + " at character " + std::to_string(p + 1) + "."); }
    void space() { while (p < s.size() && (s[p] == ' ' || s[p] == '\n' || s[p] == '\r' || s[p] == '\t')) p++; }
    bool take(char c) { space(); if (p < s.size() && s[p] == c) { p++; return true; } return false; }
    void need(char c) { if (!take(c)) fail("something is missing"); }
    bool word(const char* w) { const size_t n = std::string(w).size(); if (s.compare(p, n, w) == 0) { p += n; return true; } return false; }

    unsigned hex4() {
        if (p + 4 > s.size()) fail("a letter code is cut short");
        unsigned v = 0;
        for (int i = 0; i < 4; i++) { const char c = s[p++]; v = v * 16 + (unsigned) (c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : (fail("a letter code is wrong"), 0)); }
        return v;
    }
    static void utf8(std::string& o, unsigned c) {
        if (c < 0x80) o += (char) c;
        else if (c < 0x800) { o += (char) (0xc0 | (c >> 6)); o += (char) (0x80 | (c & 63)); }
        else if (c < 0x10000) { o += (char) (0xe0 | (c >> 12)); o += (char) (0x80 | ((c >> 6) & 63)); o += (char) (0x80 | (c & 63)); }
        else { o += (char) (0xf0 | (c >> 18)); o += (char) (0x80 | ((c >> 12) & 63)); o += (char) (0x80 | ((c >> 6) & 63)); o += (char) (0x80 | (c & 63)); }
    }
    std::string quoted() {
        need('"'); std::string o;
        for (;;) {
            if (p >= s.size()) fail("some text has no end");
            const char c = s[p++];
            if (c == '"') return o;
            if (c != '\\') { o += c; continue; }
            if (p >= s.size()) fail("some text has no end");
            switch (const char e = s[p++]) {
                case 'n': o += '\n'; break; case 't': o += '\t'; break; case 'r': o += '\r'; break; case 'b': o += '\b'; break; case 'f': o += '\f'; break;
                case '"': case '\\': case '/': o += e; break;
                case 'u': { unsigned u = hex4(); if (u >= 0xd800 && u < 0xdc00 && word("\\u")) { const unsigned low = hex4(); u = 0x10000 + ((u - 0xd800) << 10) + (low - 0xdc00); } utf8(o, u); break; }
                default: fail("a letter code is wrong");
            }
        }
    }
    Json value() {
        space();
        if (++depth > 200) fail("it is nested too deeply");
        struct Leave { int& d; ~Leave() { d--; } } leave { depth };
        if (p >= s.size()) fail("it ends too early");
        if (take('{')) { Json o = Json::makeObject(); if (take('}')) return o; do { space(); std::string k = quoted(); need(':'); o.set(k, value()); } while (take(',')); need('}'); return o; }
        if (take('[')) { Json l = Json::makeList(); if (take(']')) return l; do l.add(value()); while (take(',')); need(']'); return l; }
        if (s[p] == '"') return quoted();
        if (word("true")) return true;
        if (word("false")) return false;
        if (word("null")) return {};
        double v = 0;
        const char* from = s.data() + p; const auto r = std::from_chars(from, s.data() + s.size(), v);
        if (r.ec != std::errc()) fail("a value is not understood");
        p += (size_t) (r.ptr - from);
        return v;
    }
};

void writeText(std::string& o, const std::string& s) {
    o += '"';
    for (const char c : s) switch (c) {
        case '"': o += "\\\""; break; case '\\': o += "\\\\"; break; case '\n': o += "\\n"; break; case '\r': o += "\\r"; break; case '\t': o += "\\t"; break;
        default: if ((unsigned char) c < 32) { static const char* h = "0123456789abcdef"; o += "\\u00"; o += h[c >> 4]; o += h[c & 15]; } else o += c;
    }
    o += '"';
}

} // namespace

Json Json::parse(const std::string& text) {
    Reader r { text };
    if (text.compare(0, 3, "\xef\xbb\xbf") == 0) r.p = 3;
    Json j = r.value();
    r.space();
    if (r.p != text.size()) r.fail("there is something after the end");
    return j;
}

const Json& Json::operator[](const std::string& name) const { for (auto& [k, v] : members) if (k == name) return v; return nothing; }
const Json& Json::operator[](size_t i) const { return i < items.size() ? items[i] : nothing; }
bool Json::has(const std::string& name) const { for (auto& m : members) if (m.first == name) return true; return false; }
Json& Json::set(const std::string& name, Json v) {
    kind = Kind::object;
    for (auto& m : members) if (m.first == name) { m.second = std::move(v); return *this; }
    members.emplace_back(name, std::move(v));
    return *this;
}

std::string Json::write(int indent) const { std::string o; write(o, indent, 0); return o; }

void Json::write(std::string& o, int indent, int depth) const {
    // short lists of plain values (such as one note) stay on one line, so the file is easy to read
    const auto plain = [](const Json& j) { return j.kind != Kind::list && j.kind != Kind::object; };
    const auto line = [&](int d) { if (indent) { o += '\n'; o.append((size_t) (indent * d), ' '); } };
    switch (kind) {
        case Kind::null: o += "null"; break;
        case Kind::boolean: o += flag ? "true" : "false"; break;
        case Kind::number: {
            if (!std::isfinite(value)) { o += "null"; break; }
            char b[40]; const auto r = std::to_chars(b, b + sizeof b, value); o.append(b, r.ptr); break;
        }
        case Kind::text: writeText(o, string); break;
        case Kind::list: {
            bool flat = true; for (auto& i : items) flat = flat && plain(i);
            o += '[';
            for (size_t i = 0; i < items.size(); i++) { if (i) o += flat && indent ? ", " : ","; if (!flat) line(depth + 1); items[i].write(o, indent, depth + 1); }
            if (!flat) line(depth);
            o += ']'; break;
        }
        case Kind::object:
            o += '{';
            for (size_t i = 0; i < members.size(); i++) { if (i) o += ','; line(depth + 1); writeText(o, members[i].first); o += indent ? ": " : ":"; members[i].second.write(o, indent, depth + 1); }
            if (!members.empty()) line(depth);
            o += '}'; break;
    }
}

} // namespace wb
