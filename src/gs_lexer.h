
#pragma once
#include "gs_types.h"
#include "gs_preproc.h"

// ---- General-purpose escape decoding, shared by char literals, string literals and interpolated strings ----
// `i` indexes the character AFTER the backslash. On success: cp = decoded value, `raw` = the character was an unknown
// escape that passes through unchanged as a single source byte (so UTF-8 sequences after a backslash are not re-encoded),
// i advanced. On malformed \x / \u: returns false with a diagnostic.
inline bool gsDecodeEscape(const std::string& s, size_t& i, uint32_t& cp, bool& raw, std::string& err, std::string& hint) {
    raw = false;
    if (i >= s.size()) { err = "Incomplete escape sequence: the literal ends right after a backslash"; hint = "Write the escaped character after '\\', or '\\\\' for a backslash."; return false; }
    char e = s[i++];
    switch (e) {
        case 'n': cp = '\n'; return true;   case 't': cp = '\t'; return true;
        case 'r': cp = '\r'; return true;   case '0': cp = 0;    return true;
        case 'a': cp = 7;    return true;   case 'b': cp = 8;    return true;
        case 'f': cp = 12;   return true;   case 'v': cp = 11;   return true;
        case '\\': cp = '\\'; return true; case '\'': cp = '\''; return true; case '"': cp = '"'; return true;
        case 'x': case 'u': {
            int want = (e == 'x') ? 2 : 4; uint32_t v = 0; int got = 0;
            while (got < want && i < s.size() && isxdigit((unsigned char)s[i])) {
                char h = s[i++]; v = v * 16 + (uint32_t)(isdigit((unsigned char)h) ? h - '0' : (tolower(h) - 'a' + 10)); ++got;
            }
            if (got < want) {
                string found = (i < s.size()) ? string("'") + s[i] + "'" : string("the end of the literal");
                err = string("Malformed '\\") + e + "' escape: expected exactly " + std::to_string(want) + " hexadecimal digits, found " + std::to_string(got) + " (next is " + found + ")";
                hint = (e == 'x') ? "Write \\xHH with two hex digits, e.g. \\x1B." : "Write \\uHHHH with four hex digits, e.g. \\u001B.";
                return false;
            }
            cp = v; return true;
        }
        default: cp = (unsigned char)e; raw = true; return true;     // unknown escape: the character itself (unchanged behaviour)
    }
}
inline void gsAppendUtf8(std::string& o, uint32_t cp) {
    if (cp < 0x80) o += (char)cp;
    else if (cp < 0x800) { o += (char)(0xC0 | (cp >> 6)); o += (char)(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { o += (char)(0xE0 | (cp >> 12)); o += (char)(0x80 | ((cp >> 6) & 0x3F)); o += (char)(0x80 | (cp & 0x3F)); }
    else { o += (char)(0xF0 | (cp >> 18)); o += (char)(0x80 | ((cp >> 12) & 0x3F)); o += (char)(0x80 | ((cp >> 6) & 0x3F)); o += (char)(0x80 | (cp & 0x3F)); }
}

class Lexer {
    string src_;
    size_t pos_{0};
    int    line_{1};
    int    col_{1};
    int    tokLine_{1};
    int    tokCol_{1};

    char peek(int offset = 0) const {
        size_t p = pos_ + offset;
        return p < src_.size() ? (char)src_[p] : '\0';
    }
    char advance() {
        char c = peek();
        if (!c) return '\0';
        ++pos_;
        if (c == '\n') { ++line_; col_ = 1; }
        else if (((unsigned char)c & 0xC0) != 0x80) { ++col_; }   // columns count code points, not UTF-8 bytes
        return c;
    }
    bool matchChar(char expected) {
        if (peek() != expected) return false;
        advance();
        return true;
    }

    void skipWhitespaceAndComments() {
        for (;;) {
            char c = peek();
            if (isspace((unsigned char)c)) { advance(); continue; }
            if (c == '/' && peek(1) == '/') {
                while (peek() && peek() != '\n') advance();
                continue;
            }
            if (c == '/' && peek(1) == '*') {
                advance(); advance();
                while (peek() && !(peek() == '*' && peek(1) == '/')) advance();
                if (peek()) { advance(); advance(); }
                continue;
            }
            break;
        }
    }

    Token make(TT t, string lex, double n = 0, bool isFloatLit = false) {
        Token tok{t, move(lex), n, isFloatLit, tokLine_, tokCol_};
        return tok;
    }

    Token lexNumber() {
        string s;
        char c = peek();

        if (c == '0' && (peek(1) == 'x' || peek(1) == 'X')) {
            s += advance(); s += advance();
            while (isxdigit((unsigned char)peek()) || peek() == '_') {
                char ch = advance();
                if (ch != '_') s += ch;
            }
            return make(TT::Number, s, (double)stoull(s, nullptr, 16));
        }
        if (c == '0' && (peek(1) == 'b' || peek(1) == 'B')) {
            s += advance(); s += advance();
            while (peek() == '0' || peek() == '1' || peek() == '_') {
                char ch = advance();
                if (ch != '_') s += ch;
            }
            return make(TT::Number, s, (double)stoull(s, nullptr, 2));
        }
        if (c == '0' && (peek(1) == 'o' || peek(1) == 'O')) {
            s += advance(); s += advance();
            while ((peek() >= '0' && peek() <= '7') || peek() == '_') {
                char ch = advance();
                if (ch != '_') s += ch;
            }
            return make(TT::Number, s, (double)stoull(s, nullptr, 8));
        }
        bool hasDot = false, hasExp = false;
        while (isdigit((unsigned char)peek()) || peek() == '_'
               || (!hasDot && peek() == '.' && isdigit((unsigned char)peek(1)))
               || ((peek() == 'e' || peek() == 'E')
                   && (isdigit((unsigned char)peek(1)) || peek(1) == '+' || peek(1) == '-')))
        {
            char ch = advance();
            if (ch == '_') continue;
            if (ch == '.') hasDot = true;
            if (ch == 'e' || ch == 'E') hasExp = true;
            s += ch;
        }
        bool suffixSaysFloat = false;
        if (peek()=='f'||peek()=='F'||peek()=='d'||peek()=='D'||peek()=='l'||peek()=='L') {
            if (!(isalnum((unsigned char)peek(1)) || peek(1) == '_')) {
                char suf = advance();
                suffixSaysFloat = (suf == 'f' || suf == 'F' || suf == 'd' || suf == 'D');
            }
        }
        return make(TT::Number, s, stod(s), hasDot || hasExp || suffixSaysFloat);
    }

    // Decodes one escape (backslash already consumed) using the shared decoder; malformed input is a compile error.
    uint32_t lexEscape(bool& raw) {
        size_t i = pos_; uint32_t cp = 0; string err, hint;
        int escCol = col_ - 1;
        if (!gsDecodeEscape(src_, i, cp, raw, err, hint))
            throw SyntaxError("GS0010", err, line_, escCol, (int)(i - pos_) + 1, hint);
        col_ += (int)(i - pos_); pos_ = i;
        return cp;
    }

    Token lexString() {
        advance();
        string s;
        while (peek() && peek() != '"') {
            char ch = advance();
            if (ch == '\\') {
                bool raw; uint32_t cp = lexEscape(raw);
                if (raw) s += (char)cp; else gsAppendUtf8(s, cp);
            } else {
                s += ch;
            }
        }
        if (peek() != '"')
            throw SyntaxError("GS0001", "Unterminated string literal", tokLine_, tokCol_, 1, "Add a closing '\"' before the end of the line.");
        advance();
        return make(TT::String, s);
    }

    Token lexRawString() {
        advance();
        if (peek() != '"')
            throw SyntaxError("GS0001", "Expected '\"' after 'r'", tokLine_, tokCol_, 1, "Raw strings are written r\"text\".");
        advance();
        string s;
        while (peek() && peek() != '"') s += advance();
        if (peek() != '"')
            throw SyntaxError("GS0001", "Unterminated raw string literal", tokLine_, tokCol_, 1, "Add a closing '\"' to end the raw string.");
        advance();
        return make(TT::RawString, s);
    }

    Token lexChar() {
        advance();
        uint32_t cp = 0;
        unsigned char c0 = (unsigned char)advance();
        if (c0 == '\\') {
            bool raw; cp = lexEscape(raw);
        } else if (c0 < 0x80) {
            cp = c0;
        } else {                                   // UTF-8 multi-byte sequence -> one code point
            int extra = (c0 >= 0xF0) ? 3 : (c0 >= 0xE0) ? 2 : (c0 >= 0xC0) ? 1 : 0;
            cp = c0 & (0x3F >> extra);
            for (int i = 0; i < extra; ++i) {
                unsigned char cc = (unsigned char)peek();
                if ((cc & 0xC0) != 0x80) break;
                cp = (cp << 6) | (cc & 0x3F);
                advance();
            }
        }
        if (peek() != '\'')
            throw SyntaxError("GS0001", "Unterminated char literal", tokLine_, tokCol_, 1, "A char literal holds exactly one character, e.g. 'a'.");
        advance();
        Token t = make(TT::Number, std::to_string(cp), (double)cp); t.isCharLiteral = true;
        return t;
    }

public:
    explicit Lexer(string s) : src_(gspp::preprocess(s)) {}      // #define / #if ... #endif are resolved here, before tokenising

    vector<Token> tokenize() {
        vector<Token> out;
        for (;;) {
            Token t = next();
            out.push_back(t);
            if (t.type == TT::End) break;
        }
        return out;
    }

    Token next() {
        skipWhitespaceAndComments();
        tokLine_ = line_;
        tokCol_ = col_;
        char c = peek();
        if (!c) return make(TT::End, "");

        if (isdigit((unsigned char)c) || (c == '.' && isdigit((unsigned char)peek(1))))
            return lexNumber();

        if (c == '"' && peek(1) == '"' && peek(2) == '"') {
            advance(); advance(); advance();
            string raw;
            while (pos_ < src_.size()) {
                if (peek(0) == '"' && peek(1) == '"' && peek(2) == '"') {
                    advance(); advance(); advance(); break;
                }
                if (peek(0) == '\n') { line_++; raw += '\n'; advance(); }
                else                 { raw += advance(); }
            }
            vector<string> lines_v; string cur;
            for (char ch : raw) {
                if (ch == '\n') { lines_v.push_back(cur); cur.clear(); }
                else cur += ch;
            }
            if (!cur.empty()) lines_v.push_back(cur);
            if (!lines_v.empty() && lines_v.front().find_first_not_of(" \t\r") == string::npos)
                lines_v.erase(lines_v.begin());
            size_t minIndent = string::npos;
            for (auto& l : lines_v) {
                size_t ni = l.find_first_not_of(" \t");
                if (ni == string::npos) continue;
                if (ni < minIndent || minIndent == string::npos) minIndent = ni;
            }
            if (minIndent == string::npos) minIndent = 0;
            string result;
            for (size_t li = 0; li < lines_v.size(); ++li) {
                string& l = lines_v[li];
                string stripped = (l.size() >= minIndent) ? l.substr(minIndent) : l;
                if (li + 1 < lines_v.size()) stripped += '\n';
                result += stripped;
            }
            return make(TT::String, result);
        }

        if (c == '"') return lexString();

        if (c == '$' && peek(1) == '"') {
            advance();
            advance();
            string s;
            int depth = 0;
            while (peek()) {
                char ch = peek();
                if (ch == '"' && depth == 0) { advance(); break; }
                if (ch == '{') depth++;
                if (ch == '}') depth--;
                if (ch == '\\' && depth == 0) { advance(); s += '\\'; s += advance(); continue; }
                s += advance();
            }
            return make(TT::InterpString, s);
        }

        if (c == 'r' && peek(1) == '"') return lexRawString();

        if (c == '\'') return lexChar();

        if (isalpha((unsigned char)c) || c == '_') {
            string s;
            while (isalnum((unsigned char)peek()) || peek() == '_') s += advance();

            if (s.size() > 2 && s[0] == '_' && s[1] == '_')
                return make(TT::Intrinsic, s);

            static const unordered_map<string, TT> kws = {
                {"void",      TT::KwVoid},
                {"bool",      TT::KwBool},
                {"char",      TT::KwChar},
                {"Char",      TT::KwChar},          // alias, like String/string
                {"int",       TT::KwInt},
                {"int8",      TT::KwInt8},
                {"int16",     TT::KwInt16},
                {"int32",     TT::KwInt32},
                {"int64",     TT::KwLong},
                {"long",      TT::KwLong},
                {"uint",      TT::KwUInt},
                {"uint8",     TT::KwUInt8},
                {"uint16",    TT::KwUInt16},
                {"uint32",    TT::KwUInt32},
                {"uint64",    TT::KwUInt64},
                {"float",     TT::KwFloat},
                {"float32",   TT::KwFloat32},
                {"float64",   TT::KwDouble},
                {"double",    TT::KwDouble},
                {"string",    TT::KwString},
                {"cstring",   TT::KwCString},
                {"let",       TT::KwLet},
                {"const",     TT::KwConst},
                {"fn",        TT::KwFn},
                {"function",  TT::KwFunction},
                {"main",      TT::KwMain},
                {"return",    TT::KwReturn},
                {"class",     TT::KwClass},
                {"struct",    TT::KwStruct},
                {"delegate",  TT::KwDelegate},
                {"new",       TT::KwNew},
                {"extension", TT::KwExtension},
                {"interface", TT::KwInterface},
                {"native",    TT::KwNative},
                {"base",      TT::KwBase},
                {"default",   TT::KwDefault},
                {"instanceof",TT::KwInstanceof},
                {"as",        TT::KwAs},
                {"public",    TT::KwPublic},
                {"private",   TT::KwPrivate},
                {"protected", TT::KwProtected},
                {"internal",  TT::KwInternal},
                {"Internal",  TT::KwInternal},
                {"static",    TT::KwStatic},
                {"override",  TT::KwOverride},
                {"abstract",  TT::KwAbstract},
                {"sealed",    TT::KwSealed},
                {"final",     TT::KwFinal},
                {"readonly",  TT::KwReadonly},
                {"virtual",   TT::KwVirtual},
                {"get",       TT::KwGet},
                {"set",       TT::KwSet},
                {"value",     TT::KwValue},
                {"this",      TT::KwThis},
                {"unsafe",    TT::KwUnsafe},
                {"volatile",  TT::KwVolatile},
                {"_string_",  TT::KwString_},
                {"if",        TT::KwIf},
                {"else",      TT::KwElse},
                {"while",     TT::KwWhile},
                {"for",       TT::KwFor},
                {"in",        TT::KwIn},
                {"step",      TT::KwStep},
                {"break",     TT::KwBreak},
                {"continue",  TT::KwContinue},
                {"try",       TT::KwTry},
                {"catch",     TT::KwCatch},
                {"throw",     TT::KwThrow},
                {"finally",   TT::KwFinally},
                {"import",    TT::KwImport},
                {"null",      TT::KwNull},
                {"nullptr",   TT::KwNullptr},
                {"true",      TT::KwTrue},
                {"false",     TT::KwFalse},
                {"sizeof",    TT::KwSizeof},
                {"cast",      TT::KwCast},
                {"package",   TT::KwPackage},
                {"namespace", TT::KwLegacyNamespace},
                {"using",     TT::KwLegacyUsing},
                {"enum",      TT::KwEnum},
                {"byte",      TT::KwByte},
                {"short",     TT::KwShort},
                {"boolean",   TT::KwBoolean},
            };
            auto it = kws.find(s);
            if (it != kws.end()) return make(it->second, s);
            return make(TT::Ident, s);
        }

        advance();

        switch (c) {
            case '+':
                if (matchChar('+')) return make(TT::PlusPlus,  "++");
                if (matchChar('=')) return make(TT::PlusEq,    "+=");
                return make(TT::Plus, "+");
            case '-':
                if (matchChar('-')) return make(TT::MinusMinus, "--");
                if (matchChar('=')) return make(TT::MinusEq,    "-=");
                if (matchChar('>')) return make(TT::Arrow,      "->");
                return make(TT::Minus, "-");
            case '*':
                return matchChar('=') ? make(TT::StarEq,    "*=") : make(TT::Star,    "*");
            case '/':
                return matchChar('=') ? make(TT::SlashEq,   "/=") : make(TT::Slash,   "/");
            case '%':
                return matchChar('=') ? make(TT::PercentEq, "%=") : make(TT::Percent, "%");
            case '!':
                return matchChar('=') ? make(TT::BangEq, "!=") : make(TT::Bang, "!");
            case '=':
                if (matchChar('=')) return make(TT::EqEq, "==");
                if (matchChar('>')) return make(TT::FatArrow, "=>");
                return make(TT::Eq, "=");
            case '<':
                if (matchChar('<')) return make(TT::ShiftL, "<<");
                return matchChar('=') ? make(TT::Le, "<=") : make(TT::Lt, "<");
            case '>':
                if (matchChar('>')) {
                    if (matchChar('>')) return make(TT::UShiftR, ">>>");
                    return make(TT::ShiftR, ">>");
                }
                return matchChar('=') ? make(TT::Ge, ">=") : make(TT::Gt, ">");
            case '.':
                if (matchChar('.')) {
                    if (matchChar('=')) return make(TT::DotDotEq, "..=");
                    return make(TT::DotDot, "..");
                }
                return make(TT::Dot, ".");
            case '&':
                return matchChar('&') ? make(TT::AndAnd, "&&") : make(TT::Ampersand, "&");
            case '|':
                return matchChar('|') ? make(TT::OrOr, "||") : make(TT::Pipe, "|");
            case ':':
                return matchChar(':') ? make(TT::ColonColon, "::") : make(TT::Colon, ":");
            case '(': return make(TT::LParen,    "(");
            case ')': return make(TT::RParen,    ")");
            case '{': return make(TT::LBrace,    "{");
            case '}': return make(TT::RBrace,    "}");
            case '[': return make(TT::LBracket,  "[");
            case ']': return make(TT::RBracket,  "]");
            case ',': return make(TT::Comma,     ",");
            case ';': return make(TT::Semi,      ";");
            case '~': return make(TT::Tilde,     "~");
            case '^': return make(TT::Caret,     "^");
            case '?':
                if (matchChar('.')) return make(TT::QDot, "?.");
                return make(TT::Question,  "?");
            case '@': return make(TT::AtSign,    "@");
        }

        throw SyntaxError("GS0001", string("Unexpected character '") + c + "'", tokLine_, tokCol_, 1, "This character is not part of the G# language. Remove it or put it inside a string.");
    }
};

