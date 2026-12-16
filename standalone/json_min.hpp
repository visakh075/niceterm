#pragma once

#include <cctype>
#include <cstdint>
#include <map>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>

namespace niceterm_cli {

struct JsonValue;
using JsonArray = std::vector<JsonValue>;
using JsonObject = std::map<std::string, JsonValue>;

struct JsonValue {
    using Variant = std::variant<std::nullptr_t, bool, int64_t, double, std::string, JsonArray, JsonObject>;
    Variant data = nullptr;

    bool isNull() const { return std::holds_alternative<std::nullptr_t>(data); }
    bool isBool() const { return std::holds_alternative<bool>(data); }
    bool isInt() const { return std::holds_alternative<int64_t>(data); }
    bool isDouble() const { return std::holds_alternative<double>(data); }
    bool isString() const { return std::holds_alternative<std::string>(data); }
    bool isArray() const { return std::holds_alternative<JsonArray>(data); }
    bool isObject() const { return std::holds_alternative<JsonObject>(data); }

    bool asBool(bool def = false) const {
        return isBool() ? std::get<bool>(data) : def;
    }
    int64_t asInt(int64_t def = 0) const {
        if (isInt()) return std::get<int64_t>(data);
        if (isDouble()) return static_cast<int64_t>(std::get<double>(data));
        return def;
    }
    std::string asString(const std::string& def = "") const {
        return isString() ? std::get<std::string>(data) : def;
    }
    const JsonArray& asArray() const {
        static const JsonArray empty;
        return isArray() ? std::get<JsonArray>(data) : empty;
    }
    const JsonObject& asObject() const {
        static const JsonObject empty;
        return isObject() ? std::get<JsonObject>(data) : empty;
    }
    bool contains(const std::string& key) const {
        return isObject() && std::get<JsonObject>(data).count(key) > 0;
    }
    const JsonValue& get(const std::string& key) const {
        static const JsonValue nullVal;
        if (!isObject()) return nullVal;
        const auto& obj = std::get<JsonObject>(data);
        auto it = obj.find(key);
        return (it != obj.end()) ? it->second : nullVal;
    }
};

class JsonParser {
public:
    static bool parse(const std::string& src, JsonValue& out) {
        JsonParser p(src);
        try {
            out = p.parseValue();
            p.skipWs();
            return p.pos_ == src.size();
        } catch (...) {
            return false;
        }
    }

private:
    explicit JsonParser(const std::string& s) : s_(s) {}
    const std::string& s_;
    size_t pos_ = 0;

    void skipWs() {
        while (pos_ < s_.size() && std::isspace(static_cast<unsigned char>(s_[pos_]))) {
            ++pos_;
        }
    }
    char peek() {
        skipWs();
        if (pos_ >= s_.size()) throw std::runtime_error("eof");
        return s_[pos_];
    }
    char next() {
        if (pos_ >= s_.size()) throw std::runtime_error("eof");
        return s_[pos_++];
    }

    JsonValue parseValue() {
        char c = peek();
        if (c == '{') return parseObject();
        if (c == '[') return parseArray();
        if (c == '"') return JsonValue{parseString()};
        if (c == 't') { expect("true"); return JsonValue{true}; }
        if (c == 'f') { expect("false"); return JsonValue{false}; }
        if (c == 'n') { expect("null"); return JsonValue{nullptr}; }
        if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) return parseNumber();
        throw std::runtime_error("unexpected");
    }

    void expect(const char* lit) {
        for (const char* p = lit; *p; ++p) {
            if (next() != *p) throw std::runtime_error("literal");
        }
    }

    std::string parseString() {
        if (next() != '"') throw std::runtime_error("quote");
        std::string out;
        while (pos_ < s_.size()) {
            char c = next();
            if (c == '"') return out;
            if (c == '\\') {
                char e = next();
                switch (e) {
                    case '"': out += '"'; break;
                    case '\\': out += '\\'; break;
                    case '/': out += '/'; break;
                    case 'b': out += '\b'; break;
                    case 'f': out += '\f'; break;
                    case 'n': out += '\n'; break;
                    case 'r': out += '\r'; break;
                    case 't': out += '\t'; break;
                    case 'u': {
                        if (pos_ + 4 > s_.size()) throw std::runtime_error("u");
                        unsigned int cp = std::stoul(s_.substr(pos_, 4), nullptr, 16);
                        pos_ += 4;
                        if (cp < 0x80) {
                            out += static_cast<char>(cp);
                        } else if (cp < 0x800) {
                            out += static_cast<char>(0xC0 | (cp >> 6));
                            out += static_cast<char>(0x80 | (cp & 0x3F));
                        } else {
                            out += static_cast<char>(0xE0 | (cp >> 12));
                            out += static_cast<char>(0x80 | ((cp >> 6) & 0x3F));
                            out += static_cast<char>(0x80 | (cp & 0x3F));
                        }
                        break;
                    }
                    default: out += e; break;
                }
            } else {
                out += c;
            }
        }
        throw std::runtime_error("unterminated");
    }

    JsonValue parseNumber() {
        size_t start = pos_;
        if (s_[pos_] == '-') ++pos_;
        while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) ++pos_;
        bool isFloat = false;
        if (pos_ < s_.size() && s_[pos_] == '.') {
            isFloat = true;
            ++pos_;
            while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) ++pos_;
        }
        if (pos_ < s_.size() && (s_[pos_] == 'e' || s_[pos_] == 'E')) {
            isFloat = true;
            ++pos_;
            if (pos_ < s_.size() && (s_[pos_] == '+' || s_[pos_] == '-')) ++pos_;
            while (pos_ < s_.size() && std::isdigit(static_cast<unsigned char>(s_[pos_]))) ++pos_;
        }
        std::string numStr = s_.substr(start, pos_ - start);
        if (isFloat) return JsonValue{std::stod(numStr)};
        return JsonValue{static_cast<int64_t>(std::stoll(numStr))};
    }

    JsonValue parseArray() {
        next(); // '['
        JsonArray arr;
        if (peek() == ']') { next(); return JsonValue{std::move(arr)}; }
        while (true) {
            arr.push_back(parseValue());
            char c = peek();
            if (c == ']') { next(); break; }
            if (c != ',') throw std::runtime_error("comma");
            next();
        }
        return JsonValue{std::move(arr)};
    }

    JsonValue parseObject() {
        next(); // '{'
        JsonObject obj;
        if (peek() == '}') { next(); return JsonValue{std::move(obj)}; }
        while (true) {
            if (peek() != '"') throw std::runtime_error("key");
            std::string key = parseString();
            if (peek() != ':') throw std::runtime_error("colon");
            next();
            obj[std::move(key)] = parseValue();
            char c = peek();
            if (c == '}') { next(); break; }
            if (c != ',') throw std::runtime_error("comma");
            next();
        }
        return JsonValue{std::move(obj)};
    }
};

class JsonWriter {
public:
    static std::string stringify(const JsonValue& val, int indent = 2) {
        std::string out;
        writeVal(val, out, indent, 0);
        out += '\n';
        return out;
    }

private:
    static void writeEscaped(const std::string& s, std::string& out) {
        out += '"';
        for (unsigned char c : s) {
            switch (c) {
                case '"': out += "\\\""; break;
                case '\\': out += "\\\\"; break;
                case '\b': out += "\\b"; break;
                case '\f': out += "\\f"; break;
                case '\n': out += "\\n"; break;
                case '\r': out += "\\r"; break;
                case '\t': out += "\\t"; break;
                default:
                    if (c < 0x20) {
                        char buf[8];
                        std::snprintf(buf, sizeof(buf), "\\u%04x", c);
                        out += buf;
                    } else {
                        out += static_cast<char>(c);
                    }
                    break;
            }
        }
        out += '"';
    }

    static void writeVal(const JsonValue& v, std::string& out, int indent, int depth) {
        if (v.isNull()) { out += "null"; return; }
        if (v.isBool()) { out += (v.asBool() ? "true" : "false"); return; }
        if (v.isInt()) { out += std::to_string(v.asInt()); return; }
        if (v.isDouble()) { out += std::to_string(std::get<double>(v.data)); return; }
        if (v.isString()) { writeEscaped(v.asString(), out); return; }
        if (v.isArray()) {
            const auto& arr = v.asArray();
            if (arr.empty()) { out += "[]"; return; }
            out += "[\n";
            for (size_t i = 0; i < arr.size(); ++i) {
                out.append(static_cast<size_t>((depth + 1) * indent), ' ');
                writeVal(arr[i], out, indent, depth + 1);
                if (i + 1 < arr.size()) out += ',';
                out += '\n';
            }
            out.append(static_cast<size_t>(depth * indent), ' ');
            out += ']';
            return;
        }
        const auto& obj = v.asObject();
        if (obj.empty()) { out += "{}"; return; }
        out += "{\n";
        size_t idx = 0;
        for (const auto& kv : obj) {
            out.append(static_cast<size_t>((depth + 1) * indent), ' ');
            writeEscaped(kv.first, out);
            out += ": ";
            writeVal(kv.second, out, indent, depth + 1);
            if (++idx < obj.size()) out += ',';
            out += '\n';
        }
        out.append(static_cast<size_t>(depth * indent), ' ');
        out += '}';
    }
};

} // namespace niceterm_cli
