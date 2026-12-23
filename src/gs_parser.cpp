
#include "gs_parser.h"
#include "gs_lexer.h"
#include "gs_typeref.h"

static bool isNameLikeTT(TT tt) {
    return tt == TT::Ident   || tt == TT::KwThis    || tt == TT::KwValue
        || tt == TT::KwBase  || tt == TT::KwDefault  || tt == TT::KwSealed
        || tt == TT::KwInterface || tt == TT::KwNative || tt == TT::KwIn
        || tt == TT::KwStep  || tt == TT::KwLong      || tt == TT::KwMain
        || tt == TT::KwInstanceof || tt == TT::KwAs;
}

static bool isTypeStartTT(TT tt) {
    return tt==TT::Ident
        || tt==TT::KwInt||tt==TT::KwInt8||tt==TT::KwInt16||tt==TT::KwInt32
        || tt==TT::KwUInt||tt==TT::KwUInt8||tt==TT::KwUInt16||tt==TT::KwUInt32||tt==TT::KwUInt64
        || tt==TT::KwFloat||tt==TT::KwFloat32||tt==TT::KwDouble||tt==TT::KwLong
        || tt==TT::KwBool||tt==TT::KwBoolean||tt==TT::KwChar||tt==TT::KwString
        || tt==TT::KwCString||tt==TT::KwVoid||tt==TT::KwByte||tt==TT::KwShort;
}

const Token& Parser::peek(int offset) const {
    size_t idx = cur_ + offset;
    if (idx >= tokens_.size()) return tokens_.back();
    return tokens_[idx];
}
const Token& Parser::prev()  const { return tokens_[cur_ - 1]; }
bool  Parser::atEnd()        const { return peek().type == TT::End; }
bool  Parser::check(TT tt)   const { return !atEnd() && peek().type == tt; }

const Token& Parser::advance() {
    if (!atEnd()) ++cur_;
    return prev();
}
bool Parser::match(TT tt) {
    if (!check(tt)) return false;
    advance();
    return true;
}
bool Parser::matchAny(initializer_list<TT> ts) {
    for (auto t : ts) if (match(t)) return true;
    return false;
}
string Parser::describeToken(const Token& t) {
    if (t.type == TT::End) return "end of file";
    if (t.type == TT::String || t.type == TT::RawString) return "string literal";
    return "'" + t.lexeme + "'";
}
string Parser::tokenTypeText(TT tt) {
    switch (tt) {
        case TT::Semi: return "';'";       case TT::LParen: return "'('";
        case TT::RParen: return "')'";     case TT::LBrace: return "'{'";
        case TT::RBrace: return "'}'";     case TT::LBracket: return "'['";
        case TT::RBracket: return "']'";   case TT::Comma: return "','";
        case TT::Colon: return "':'";      case TT::Ident: return "identifier";
        default: return "";
    }
}
void Parser::failAt(const Token& t, const string& code, const string& msg,
                    const string& hint, const string& expected) const {
    throw SyntaxError(code, msg, t.line, t.col, t.type == TT::End ? 1 : (int)t.lexeme.size(),
                      hint, expected, describeToken(t));
}
bool Parser::atRemovedVar() const {
    return check(TT::Ident) && peek().lexeme == "var" && isNameLikeTT(peek(1).type);
}
void Parser::rejectVar() const {
    failAt(peek(), "GS0007", "'var' is not supported in G#. Use 'let' for type inference.", "Write  let name = value;");
}
void Parser::failAfterPrev(const string& code, const string& msg,
                           const string& hint, const string& expected) const {
    if (cur_ == 0 || tokens_.empty()) failAt(peek(), code, msg, hint, expected);
    const Token& p = tokens_[cur_ - 1];
    int len = (p.type == TT::String || p.type == TT::RawString) ? (int)p.lexeme.size() + 2 : (int)p.lexeme.size();
    throw SyntaxError(code, msg, p.line, p.col + len, 1, hint, expected, describeToken(peek()));
}
const Token& Parser::consume(TT tt, const string& msg) {
    if (check(tt)) return advance();
    if (check(TT::KwIn) && (tt == TT::RParen || tt == TT::Comma))                 // `int foo(int in a)`: no `in` parameter modifier
        failAt(peek(), "GS0011", "'in' is not a parameter modifier",
               "Pass by value (the default), '&T name' for a readonly reference, or 'mut &T name' for a mutable one.", "parameter name");
    string exp = tokenTypeText(tt);
    string hint;
    if (tt == TT::Semi) hint = "Statements must end with ';'.";
    else if (tt == TT::RParen) hint = "A '(' was opened but never closed.";
    else if (tt == TT::RBrace) hint = "A '{' was opened but never closed.";
    else if (tt == TT::RBracket) hint = "A '[' was opened but never closed.";
    if (tt == TT::Semi || tt == TT::RParen || tt == TT::RBracket || tt == TT::RBrace)
        failAfterPrev("GS0002", msg, hint, exp);
    failAt(peek(), "GS0002", msg, hint, exp);
}
bool Parser::isLVal(const Expr* e) const {
    return dynamic_cast<const VarExpr*>(e)
        || dynamic_cast<const FieldExpr*>(e)
        || dynamic_cast<const IndexExpr*>(e)
        || dynamic_cast<const DerefExpr*>(e)
        || dynamic_cast<const NamespacedExpr*>(e);
}

AttributeList Parser::parseAttributes() {
    AttributeList attrs;
    while (true) {
        // `[@Name]` (original form) and the C#-style `[Name]` / `[Name(args)]`.
        bool csAttr = check(TT::LBracket)
                   && (peek(1).type == TT::Ident)
                   && (peek(2).type == TT::RBracket || peek(2).type == TT::LParen);
        if (check(TT::LBracket) && (peek(1).type == TT::AtSign || csAttr)) {
            advance();
            if (peek().type == TT::AtSign) advance();
            Attribute attr;
            attr.bracketed = true;
            if (check(TT::Ident)) {
                attr.name = advance().lexeme;
            } else {
                attr.name = consume(TT::Ident, "Expected attribute name").lexeme;
            }
            if (match(TT::LParen)) {
                while (!check(TT::RParen) && !atEnd()) {
                    // one argument = every token up to the next comma, so `Type::Value` stays a single argument
                    string arg;
                    while (!atEnd() && peek().type != TT::RParen && peek().type != TT::Comma)
                        arg += advance().lexeme;
                    if (!arg.empty()) attr.args.push_back(arg);
                    match(TT::Comma);
                }
                consume(TT::RParen, "Expected ')' after attribute args");
            }
            consume(TT::RBracket, "Expected ']' after attribute");
            attrs.push_back(move(attr));
            continue;
        }
        if (check(TT::AtSign)) {
            advance();
            Attribute attr;
            attr.bracketed = false;
            if (check(TT::Ident)) {
                attr.name = advance().lexeme;
            } else {
                attr.name = consume(TT::Ident, "Expected attribute name").lexeme;
            }
            if (match(TT::LParen)) {
                while (!check(TT::RParen) && !atEnd()) {
                    // one argument = every token up to the next comma, so `Type::Value` stays a single argument
                    string arg;
                    while (!atEnd() && peek().type != TT::RParen && peek().type != TT::Comma)
                        arg += advance().lexeme;
                    if (!arg.empty()) attr.args.push_back(arg);
                    match(TT::Comma);
                }
                consume(TT::RParen, "Expected ')' after attribute args");
            }
            attrs.push_back(move(attr));
            continue;
        }
        break;
    }
    return attrs;
}

// ── Non-throwing lookahead --------------------------------------------------
// (ENGINE PATCH, vm_patches/engine_no_exceptions_on_normal_compile.patch)
// The parser decides between "generic / cast / lambda" and "plain comparison / parenthesis" by SPECULATIVELY parsing and
// catching the SyntaxError that a failed guess throws. That works, but it means every `i < 8` or `(x + 1)` in a script
// throws a C++ exception, and exception unwinding is not reliable on every device (an Android 11 tablet crashed inside
// libc++'s unwinder on the first throw). These predicates say whether the token after the opening '<' / '(' can even START a
// type / a name, so the speculation is only attempted when it can succeed and normal code never throws.
static bool tokStartsType(TT t) {
    switch (t) {
        case TT::KwVoid: case TT::KwBool: case TT::KwBoolean: case TT::KwChar: case TT::KwByte: case TT::KwShort:
        case TT::KwInt: case TT::KwLong: case TT::KwInt8: case TT::KwInt16: case TT::KwInt32:
        case TT::KwUInt: case TT::KwUInt8: case TT::KwUInt16: case TT::KwUInt32: case TT::KwUInt64:
        case TT::KwFloat: case TT::KwFloat32: case TT::KwDouble: case TT::KwString: case TT::KwCString:
        case TT::Ident:
            return true;
        default:
            return false;
    }
}
static bool tokStartsName(TT t) {          // the tokens Parser::parseName() accepts
    switch (t) {
        case TT::Ident: case TT::KwMain: case TT::KwInt: case TT::KwLong: case TT::KwFloat: case TT::KwBool:
        case TT::KwChar: case TT::KwString: case TT::KwVoid: case TT::KwGet: case TT::KwSet: case TT::KwValue:
        case TT::KwThis: case TT::KwBase: case TT::KwDefault: case TT::KwSealed: case TT::KwInterface:
        case TT::KwNative: case TT::KwIn: case TT::KwStep: case TT::KwInstanceof: case TT::KwAs:
            return true;
        default:
            return false;
    }
}

size_t Parser::skipGenericLookahead(size_t idx) const {
    if (peek((int)idx).type != TT::Lt) return idx;
    size_t i = idx + 1;
    int depth = 1;
    while (peek((int)i).type != TT::End && depth > 0) {
        TT tt = peek((int)i).type;
        if      (tt == TT::Lt) depth++;
        else if (tt == TT::Gt) depth--;
        else if (tt == TT::ShiftR) depth -= 2;
        else if (tt == TT::Semi || tt == TT::LBrace) return idx;
        i++;
    }
    return depth <= 0 ? i : idx;
}

string Parser::parseTypeName() {
    lastTypeArgs_.clear();
    string base;
    if (check(TT::LParen)) {                                   // tuple type: (A, B) == Tuple2<A, B>
        int ln = peek().line; advance();
        vector<string> parts;
        do { parts.push_back(parseTypeCanon()); } while (match(TT::Comma));
        consume(TT::RParen, "Expected ')' to close the tuple type");
        useTuple(parts.size(), ln);
        base = "Tuple" + to_string(parts.size());
        while (check(TT::LBracket) && peek(1).type == TT::RBracket) { advance(); advance(); base += "[]"; }
        lastTypeArgs_ = parts;
        return base;
    }
    if      (match(TT::KwVoid))    base = "void";
    else if (match(TT::KwBool))    base = "bool";
    else if (match(TT::KwBoolean)) base = "boolean";
    else if (match(TT::KwChar))    base = "char";
    else if (match(TT::KwByte))    base = "byte";
    else if (match(TT::KwShort))   base = "short";
    else if (match(TT::KwInt))     base = "int";
    else if (match(TT::KwLong))    base = "long";
    else if (match(TT::KwInt8))    base = "int8";
    else if (match(TT::KwInt16))   base = "int16";
    else if (match(TT::KwInt32))   base = "int32";
    else if (match(TT::KwUInt))    base = "uint";
    else if (match(TT::KwUInt8))   base = "uint8";
    else if (match(TT::KwUInt16))  base = "uint16";
    else if (match(TT::KwUInt32))  base = "uint32";
    else if (match(TT::KwUInt64))  base = "uint64";
    else if (match(TT::KwFloat))   base = "float";
    else if (match(TT::KwFloat32)) base = "float32";
    else if (match(TT::KwDouble))  base = "float64";
    else if (match(TT::KwString))  base = "String";
    else if (match(TT::KwCString)) base = "cstring";
    else if (match(TT::Ident))     base = (prev().lexeme == "String") ? "String" : prev().lexeme;
    else failAt(peek(), "GS0003", "Expected a type name", "Use a type such as int, String, bool, or a class name.", "type name");

    if (base != "void" && base != "bool" && base != "boolean" && base != "char" && base != "byte"
        && base != "short" && base != "int" && base != "long" && base != "int8" && base != "int16"
        && base != "int32" && base != "uint" && base != "uint8" && base != "uint16" && base != "uint32"
        && base != "uint64" && base != "float" && base != "float32" && base != "float64"
        && base != "cstring") {
        while (check(TT::Dot) && peek(1).type == TT::Ident) {
            advance();
            base += "$" + consume(TT::Ident, "Expected identifier after '.'").lexeme;
        }
    }

    if (base != "int" && base != "long" && check(TT::Lt)) {
        TT tpTok = peek(1).type;
        bool looksLikeTypeArgs = tpTok == TT::Ident || tpTok == TT::KwString
            || tpTok == TT::KwInt || tpTok == TT::KwLong || tpTok == TT::KwBool
            || tpTok == TT::KwDouble || tpTok == TT::KwFloat || tpTok == TT::KwVoid
            || tpTok == TT::KwChar || tpTok == TT::KwByte || tpTok == TT::KwShort
            || tpTok == TT::KwInt8 || tpTok == TT::KwInt16 || tpTok == TT::KwInt32
            || tpTok == TT::KwUInt || tpTok == TT::KwUInt8 || tpTok == TT::KwUInt16
            || tpTok == TT::KwUInt32 || tpTok == TT::KwUInt64 || tpTok == TT::KwFloat32
            || tpTok == TT::KwCString || tpTok == TT::KwBoolean || tpTok == TT::LParen;
        if (looksLikeTypeArgs) {
            advance();
            vector<string> targs;
            size_t savedCur = cur_;
            // '>>' splitting mutates tokens_ in place (ShiftR -> two Gt closes), so a failed attempt must restore
            // every token it touched before falling back. The old fixed 64-token restore window could be shorter
            // than the span a failed attempt actually walked (long and/or deeply nested type-argument lists),
            // leaving splits beyond token 64 uncorrected and desyncing skipGenericArgList's depth count on the
            // fallback path. kSnapshotCap is generous (far beyond any realistic type-argument list) so this stays
            // correct in practice while keeping the copy bounded instead of snapshotting the rest of the file on
            // every such speculative attempt.
            constexpr size_t kSnapshotCap = 4096;
            size_t snapLen = min(tokens_.size() - savedCur, kSnapshotCap);
            vector<Token> savedToks(tokens_.begin() + savedCur, tokens_.begin() + savedCur + snapLen);
            if (parseTypeArgList(targs)) {
                lastTypeArgs_ = targs;
            } else {
                size_t touched = cur_ - savedCur;
                cur_ = savedCur;
                if (touched > savedToks.size())
                    failAt(peek(), "GS0003", "Expected a type name",
                           "This type-argument list is too long to recover from after a failed parse; split it up.",
                           "type name");
                for (size_t k = 0; k < touched; ++k) tokens_[savedCur + k] = savedToks[k];
                skipGenericArgList();
                lastTypeArgs_.clear();
            }
        }
    }
    vector<string> myArgs = lastTypeArgs_;

    while (check(TT::Star)) { advance(); base += '*'; }

    while (check(TT::LBracket) && peek(1).type == TT::RBracket) {
        advance(); advance();
        base += "[]";
    }
    // Nullable suffix: a value may hold `null` only when its type says so explicitly (`Type?`). Comes last, after
    // generics/array/pointer suffixes, so `List<int>?`, `int[]?`, `Foo*?` all read as "the whole thing, or null".
    // Safe to consume unconditionally here: parseTypeName is only ever called in type positions (declarations,
    // generic/base/cast argument lists, `new T[]`), never mid-expression where '?' could instead start a ternary.
    if (check(TT::Question)) {                                  // `T?` is not part of the language: reported once the whole file was parsed
        // only where a declaration can follow (`T? name;` / `T? name =` / `T?)` / `List<T?>` ...); `c ? a : b` stays a ternary
        TT n1 = peek(1).type, n2 = peek(2).type;
        bool declEnd = n1 == TT::RParen || n1 == TT::Gt || n1 == TT::Comma || n1 == TT::Semi || n1 == TT::LBrace || n1 == TT::Eq
                    || n1 == TT::LBracket || n1 == TT::RBracket || n1 == TT::Arrow;
        bool declName = n1 == TT::Ident && (n2 == TT::Semi || n2 == TT::Eq || n2 == TT::Comma || n2 == TT::RParen || n2 == TT::LBrace);
        if ((declEnd || declName) && !nullableLine_) { nullableLine_ = peek().line; nullableCol_ = peek().col; }
        advance(); base += "?";
    }
    lastTypeArgs_ = myArgs;
    return base;
}

// Parses `T1, T2, ...>` (the '<' is already consumed). Nested type arguments are reduced to their
// base type. Returns false (caller falls back to skipping) when the text is not a plain type list.
// parseTypeName() plus its (nested) type arguments folded into one canonical string: Box<List<int>>[]
string Parser::parseTypeCanon() {
    string t = parseTypeName();
    vector<string> inner = lastTypeArgs_;
    if (inner.empty()) return t;
    size_t k = t.size();
    while (k >= 2 && t.compare(k - 2, 2, "[]") == 0) k -= 2;
    while (k > 0 && t[k - 1] == '*') --k;
    string args;
    for (size_t i = 0; i < inner.size(); ++i) args += (i ? "," : "") + inner[i];
    return t.substr(0, k) + "<" + args + ">" + t.substr(k);
}

bool Parser::parseTypeArgList(vector<string>& out) {
    try {
        for (;;) {
            string t = parseTypeCanon();
            out.push_back(t);
            if (match(TT::Comma)) continue;
            break;
        }
        if (check(TT::ShiftR)) { tokens_[cur_].type = TT::Gt; tokens_[cur_].lexeme = ">"; return true; }
        if (check(TT::Gt)) { advance(); return true; }
        return false;
    } catch (const SyntaxError&) {
        return false;
    }
}

void Parser::useTuple(size_t n, int line) {
    if (n < 2 || n > 32) failAt(peek(), "GS0004", "A tuple has 2 to 32 elements (line " + to_string(line) + ")", "Use a class for larger records.", "");
    tupleArities_.insert((int)n);
}

// A literal in a position with a declared tuple type takes its element types from that declaration.
unique_ptr<Expr> Parser::tupleAs(unique_ptr<Expr> e, const string& type, const vector<string>& args) {
    auto* t = dynamic_cast<TupleLitExpr*>(e.get());
    if (!t || type != "Tuple" + to_string(t->elems.size()) || args.size() != t->elems.size()) return e;
    auto n = make_unique<NewExpr>(); n->line = t->line; n->col = t->col; n->typeName = type; n->typeArgs = args;
    for (size_t i = 0; i < args.size(); ++i) {
        TypeRef r = TypeRef::parse(args[i]);
        vector<string> inner(r.args.begin(), r.args.end());
        n->args.push_back(tupleAs(std::move(t->elems[i]), r.base + r.suffix, inner));
    }
    return n;
}

// `(int, String) name =` / `(..)[] name;` at the start of a statement
bool Parser::looksLikeTupleDecl() const {
    if (!check(TT::LParen)) return false;
    int depth = 0; bool comma = false; size_t i = 0;
    for (; i < 64; ++i) {
        TT t = peek(i).type;
        if (t == TT::LParen) ++depth;
        else if (t == TT::RParen) { if (--depth == 0) break; }
        else if (t == TT::Comma && depth == 1) comma = true;
        else if (t == TT::Semi || t == TT::LBrace || t == TT::Eq) return false;
    }
    if (!comma || i >= 64) return false;
    ++i;
    while (peek(i).type == TT::LBracket && peek(i + 1).type == TT::RBracket) i += 2;
    return peek(i).type == TT::Ident && (peek(i + 1).type == TT::Eq || peek(i + 1).type == TT::Semi);
}

// `let (a, b) = t;` / `(a, b) = (b, a);`  ==>  a temporary plus one statement per name (`_` skips an element)
unique_ptr<Stmt> Parser::destructure() {
    bool isLet = check(TT::KwLet);
    int i = isLet ? 1 : 0;
    if (peek(i).type != TT::LParen) return nullptr;
    int n = 0;
    do { ++i; if (peek(i).type != TT::Ident) return nullptr; ++n; ++i; } while (peek(i).type == TT::Comma);
    if (n < 2 || peek(i).type != TT::RParen || peek(i + 1).type != TT::Eq) return nullptr;
    int ln = peek().line;
    if (isLet) advance();
    advance();
    vector<string> names;
    do { names.push_back(advance().lexeme); } while (match(TT::Comma));
    advance(); advance();                                     // ')' '='
    useTuple((size_t)n, ln);
    auto out = make_unique<BlockStmt>(); out->splice = true; out->line = ln;
    string tmp = "zz_d" + to_string(n) + "_" + to_string(destructCount_++);
    auto v = make_unique<VarStmt>(); v->line = ln; v->name = tmp; v->init = expr();
    consume(TT::Semi, "Expected ';' after the destructuring statement");
    out->body.push_back(move(v));
    for (int k = 0; k < n; ++k) {
        if (names[(size_t)k] == "_") continue;
        auto o = make_unique<VarExpr>(); o->line = ln; o->name = tmp;
        auto f = make_unique<FieldExpr>(); f->line = ln; f->obj = move(o); f->field = "Item" + to_string(k);
        if (isLet) { auto d = make_unique<VarStmt>(); d->line = ln; d->name = names[(size_t)k]; d->init = move(f); out->body.push_back(move(d)); }
        else {
            auto to = make_unique<VarExpr>(); to->line = ln; to->name = names[(size_t)k];
            auto as = make_unique<AssignExpr>(); as->line = ln; as->op = TT::Eq; as->target = move(to); as->val = move(f);
            auto st = make_unique<ExprStmt>(); st->line = ln; st->expr = move(as); out->body.push_back(move(st));
        }
    }
    return out;
}

string Parser::parseName(const string& ctx) {
    static const unordered_map<TT, string> kwnames = {
        {TT::KwMain,   "main"},
        {TT::KwInt,    "int"},
        {TT::KwLong,   "long"},
        {TT::KwFloat,  "float"},
        {TT::KwBool,   "bool"},
        {TT::KwChar,   "char"},
        {TT::KwString, "string"},
        {TT::KwVoid,   "void"},
        {TT::KwGet,    "get"},
        {TT::KwSet,    "set"},
        {TT::KwValue,  "value"},
        {TT::KwThis,   "this"},
        {TT::KwBase,      "base"},
        {TT::KwDefault,   "default"},
        {TT::KwSealed,    "sealed"},
        {TT::KwInterface, "interface"},
        {TT::KwNative,    "native"},
        {TT::KwIn,        "in"},
        {TT::KwStep,      "step"},
        {TT::KwInstanceof,"instanceof"},
        {TT::KwAs,        "as"},
    };
    auto it = kwnames.find(peek().type);
    if (it != kwnames.end()) { advance(); return it->second; }
    return consume(TT::Ident, ctx).lexeme;
}

vector<unique_ptr<Stmt>> Parser::parseProgram() {
    // Pre-scan for `[TypeArgs] ... T Name<T>(...)` declarations so call sites that appear BEFORE the
    // declaration in the file (or in another class) are lowered too. A [TypeArgs] method receives
    // its call-site type arguments as extra trailing String arguments:
    //     [TypeArgs] public T FindComponent<T>(String type) { ... }
    //     Camera c = FindComponent<Camera>();      // compiled as FindComponent("Camera")
    // so reified generics need no change in sema or the code generator.
    typeArgMethods_.clear();
    for (size_t i = 0; i + 2 < tokens_.size(); ++i) {
        if (tokens_[i].type == TT::LBracket && tokens_[i+1].type == TT::Ident
            && tokens_[i+1].lexeme == "TypeArgs" && tokens_[i+2].type == TT::RBracket) {
            for (size_t j = i + 3; j < tokens_.size() && j < i + 3 + 24; ++j) {
                if (tokens_[j].type == TT::Ident && j + 1 < tokens_.size() && tokens_[j+1].type == TT::Lt) {
                    typeArgMethods_.insert(tokens_[j].lexeme);
                    break;
                }
                if (tokens_[j].type == TT::LParen) break;       // reached the parameter list with no <T>
            }
        }
    }
    vector<unique_ptr<Stmt>> out;
    while (!atEnd()) {
        out.push_back(decl());
        for (auto& nc : pendingNestedClasses_) out.push_back(move(nc));
        pendingNestedClasses_.clear();
    }
    // Automatic import: `package X;` implies `import X;` so every sibling file of the package is visible
    // (sema, the VM compiler and the AOT gatherer all see an ordinary ImportStmt).
    for (size_t i = 0; i < out.size(); ++i) {
        auto* pk = dynamic_cast<const PackageStmt*>(out[i].get());
        if (!pk) continue;
        bool has = false;
        for (auto& s : out) if (auto* u = dynamic_cast<const ImportStmt*>(s.get())) if (u->ns == pk->name) { has = true; break; }
        if (!has) {
            auto im = make_unique<ImportStmt>(); im->ns = pk->name; im->line = pk->line; im->automatic = true;
            out.insert(out.begin() + i + 1, move(im));
        }
        break;
    }
    for (int n : tupleArities_) gsTupleEmitted()[n] = true;    // the classes come from module/prelude/Tuple.gs
    if (nullableLine_)
        throw SyntaxError("GS0005", "G# has no nullable types (T?)", nullableLine_, nullableCol_, 1, "Use Optional<T> for a value that may be absent.");
    return out;
}

unique_ptr<Stmt> Parser::decl(bool topLevel) {
    if (!topLevel && check(TT::Ident) && peek().lexeme == "await" && peek(1).line == peek().line
        && (peek(1).type == TT::Ident || peek(1).type == TT::KwNew || peek(1).type == TT::KwThis))
        return stmt();                  // `await x;` is an expression statement, not a declaration of type `await`
    if (check(TT::KwLegacyNamespace))
        failAt(peek(), "GS0110", "'namespace' was renamed to 'package'", "Write 'package X;' instead.");
    if (check(TT::KwLegacyUsing))
        failAt(peek(), "GS0111", "'using' was renamed to 'import'", "Write 'import X;' instead.");

    if (match(TT::KwPackage)) {
        auto s = make_unique<PackageStmt>(); s->line = prev().line;
        s->name = consume(TT::Ident, "Expected package name").lexeme;
        while (match(TT::Dot)) s->name += "." + consume(TT::Ident, "Expected identifier").lexeme;
        consume(TT::Semi, "Expected ';' after package declaration");
        currentNamespace_ = s->name;
        return s;
    }

    // import System;  /  import lang;  /  import com.helper;
    // `import X;` imports a whole package: every class in the folder X (C#-style
    // `using X;`). There is no single-file import.
    if (match(TT::KwImport)) {
        auto s = make_unique<ImportStmt>(); s->line = prev().line;
        s->ns = consume(TT::Ident, "Expected a package name after 'import'").lexeme;
        while (match(TT::Dot)) {
            if (check(TT::Star))
                failAt(peek(), "GS0112", "'.*' imports were removed", "'import " + s->ns + ";' already imports the whole package.");
            s->ns += "." + consume(TT::Ident, "Expected identifier").lexeme;
        }
        if ((check(TT::Ident) && peek().lexeme == "from") || check(TT::KwAs))
            failAt(peek(), "GS0113", "File imports ('from' / 'as') were removed", "'import " + s->ns + ";' imports the whole package.");
        consume(TT::Semi, "Expected ';' after import declaration");
        return s;
    }

    if (check(TT::Ident) && peek().lexeme == "use"
        && peek(1).type == TT::Ident && peek(2).type == TT::ColonColon && peek(3).type == TT::Star) {
        int ln = peek().line;
        advance();
        auto s = make_unique<UseWildcardStmt>(); s->line = ln;
        s->alias = consume(TT::Ident, "Expected an identifier after 'use'").lexeme;
        advance();
        advance();
        consume(TT::Semi, "Expected ';' after use declaration");
        return s;
    }

    AttributeList attrs = parseAttributes();

    ClassVisibility classVis = ClassVisibility::Default;
    if      (match(TT::KwPublic))    classVis = ClassVisibility::Public;
    else if (match(TT::KwPrivate))   classVis = ClassVisibility::Private;
    else if (match(TT::KwProtected)) classVis = ClassVisibility::Protected;
    else if (match(TT::KwInternal))  classVis = ClassVisibility::Internal;

    bool isNativeEnum = false;
    if (check(TT::KwNative) && peek(1).type == TT::KwEnum) {
        advance();
        isNativeEnum = true;
    }

    // `error AppError { Input(InputError), ... }` is an enum of failures (always a tagged value)
    bool isError = check(TT::Ident) && peek().lexeme == "error" && peek(1).type == TT::Ident && peek(2).type == TT::LBrace;
    if (check(TT::KwEnum) || isError) {
        advance();
        auto s = make_unique<EnumDeclStmt>(); s->line = prev().line;
        s->isPublic = (classVis == ClassVisibility::Public);
        s->isNative = isNativeEnum;
        s->name = consume(TT::Ident, "Expected enum name").lexeme;
        logDecl("enum", prev());
        vector<string> enumTP;                                         // `enum Result<T, E> { ... }`
        if (match(TT::Lt)) {
            do { enumTP.push_back(consume(TT::Ident, "Expected type parameter name").lexeme); } while (match(TT::Comma));
            consume(TT::Gt, "Expected '>' after the enum type parameters");
        }
        consume(TT::LBrace, "Expected '{' for enum body");
        int64_t nextVal = 0;
        struct Var { string name; vector<string> types; };
        vector<Var> variants; bool dataEnum = isError || !enumTP.empty();
        while (!check(TT::RBrace) && !atEnd()) {
            EnumDeclStmt::Enumerator e;
            e.name = consume(TT::Ident, "Expected enumerator name").lexeme;
            logDecl("enumerator", prev());
            Var vr; vr.name = e.name;
            if (match(TT::LParen)) {                                   // data-carrying variant: Ok(T)
                dataEnum = true;
                if (!check(TT::RParen)) do { vr.types.push_back(parseTypeCanon()); } while (match(TT::Comma));
                consume(TT::RParen, "Expected ')' after the variant payload types");
            } else if (match(TT::Eq)) {
                e.hasValue = true;
                if (peek().type == TT::Number) {
                    e.value = (int64_t)peek().number; advance();
                } else if (match(TT::Minus) && peek().type == TT::Number) {
                    e.value = -(int64_t)peek().number; advance();
                }
                nextVal = e.value + 1;
            } else {
                e.value = nextVal++;
            }
            variants.push_back(vr);
            s->enumerators.push_back(move(e));
            if (!match(TT::Comma)) break;
        }
        consume(TT::RBrace, "Expected '}' to close enum");
        match(TT::Semi);
        if (!dataEnum) return s;
        // A data enum is a tagged class: `zz_tag` + one field per payload slot + a static factory per variant.
        string self = s->name, tps;
        if (!enumTP.empty()) { tps = "<"; for (size_t i = 0; i < enumTP.size(); ++i) tps += (i ? ", " : "") + enumTP[i]; tps += ">"; }
        string src = "public class " + self + tps + " {\n    public int zz_tag;\n";
        for (auto& v : variants) for (size_t k = 0; k < v.types.size(); ++k) src += "    public " + v.types[k] + " zz_" + v.name + to_string(k) + ";\n";
        for (size_t i = 0; i < variants.size(); ++i) {
            auto& v = variants[i]; string ps, body;
            for (size_t k = 0; k < v.types.size(); ++k) { ps += (k ? ", " : "") + v.types[k] + " a" + to_string(k); body += " r.zz_" + v.name + to_string(k) + " = a" + to_string(k) + ";"; }
            src += "    public static fn " + v.name + "(" + ps + ") -> " + self + tps + " { " + self + tps + " r = new " + self + tps + "(); r.zz_tag = " + to_string(i) + ";" + body + " return r; }\n";
            src += "    public fn Is" + v.name + "() -> bool { return this.zz_tag == " + to_string(i) + "; }\n";
        }
        src += "}\n";
        GsDataEnum de; de.name = self; de.noDiscard = false; de.generic = !enumTP.empty();
        for (auto& a : attrs) if (a.name == "no_discard") de.noDiscard = true;
        for (auto& v : variants) de.variants.push_back({ v.name, (int)v.types.size() });
        gsDataEnums()[self] = de;
        for (size_t i = 0; i < variants.size(); ++i) gsVariantOwners()[variants[i].name].push_back(self);
        Lexer sublex(src); auto subToks = sublex.tokenize(); Parser sub(subToks);
        auto prog = sub.parseProgram();
        for (auto& st : prog) if (dynamic_cast<ClassDeclStmt*>(st.get())) { st->line = s->line; return std::move(st); }
        failAt(peek(), "GS0004", "internal error: data enum lowering produced no class", "", "");
        return s;
    }

    bool isAbstractClass = false, isSealedClass = false, isStaticClass = false, isNativeClass = false;
    bool modLoop = true;
    while (modLoop) {
        if      (match(TT::KwAbstract)) isAbstractClass = true;
        else if (check(TT::KwSealed))   { advance(); isSealedClass = true; }
        else if (check(TT::KwStatic) && peek(1).type == TT::KwClass) {
            advance(); isStaticClass = true;
        }
        else if (match(TT::KwNative))   isNativeClass = true;
        else modLoop = false;
    }
    if (check(TT::KwClass) || check(TT::KwStruct)) {
        bool isStructDecl = check(TT::KwStruct);
        advance();
        if (isStructDecl && (isAbstractClass || isSealedClass || isStaticClass))
            failAt(prev(), "GS0210", "A struct cannot be abstract, sealed or static", "Remove the modifier: a struct is a plain value type.");
        bool isUnsafeClass = false;
        for (auto& a : attrs) if (!a.bracketed && a.name == "Unsafe") isUnsafeClass = true;
        bool savedInStruct = inStruct_; inStruct_ = isStructDecl;
        auto cls = classDecl(move(attrs));
        inStruct_ = savedInStruct;
        auto* c = static_cast<ClassDeclStmt*>(cls.get());
        c->isStruct = isStructDecl;
        if (isStructDecl) {
            if (!c->baseList.empty())
                failAt(prev(), "GS0211", "A struct cannot have a base type", "Structs are plain value types; use a class for inheritance.");
            if (!prev().lexeme.empty() && prev().type != TT::Semi)
                failAt(peek(), "GS0212", "Expected ';' after the closing '}' of struct '" + c->name + "'", "A struct declaration ends with ';' :  struct Name { ... };");
        }
        c->isAbstract    = isAbstractClass;
        c->isSealed      = isSealedClass;
        c->isUnsafe      = isUnsafeClass;
        c->isStaticClass = isStaticClass;
        c->isNative      = isNativeClass;
        c->visibility    = classVis;
        c->ns            = currentNamespace_;
        return cls;
    }
    if (check(TT::KwInterface)) { advance(); return interfaceDecl(); }
    if (check(TT::KwExtension))  { advance(); return extensionDecl(); }
    if (check(TT::KwDelegate))   { advance(); return delegateDecl(); }

    if (topLevel) {
        if (atRemovedVar()) rejectVar();
        if (check(TT::KwMain))
            failAt(peek(), "GS0004", "The entry point is declared with 'fn'", "Write: fn main() { ... }", "'fn main'");
        if (check(TT::Ident) && peek().lexeme == "constexpr") return constexprDecl();
        if (check(TT::Ident) && peek().lexeme == "static_assert") return exprStmt();
        if (check(TT::KwFn)) return funcDecl(move(attrs));                              // top-level functions: `fn name(..) -> T { }`
        if (check(TT::KwFunction) || check(TT::KwConst) || check(TT::KwLet)) {
            failAt(peek(), "GS0101", string("Top-level ") +
                (check(TT::KwConst) || check(TT::KwLet) ? "variable" : "function")
                + " declarations are not allowed", "G# is class-based; put this inside a class.");
        }
        {
            TT tt = peek().type;
            bool isTypeKw = (tt==TT::KwInt||tt==TT::KwInt8||tt==TT::KwInt16
                          ||tt==TT::KwInt32||tt==TT::KwUInt||tt==TT::KwUInt8
                          ||tt==TT::KwUInt16||tt==TT::KwUInt32||tt==TT::KwUInt64
                          ||tt==TT::KwFloat||tt==TT::KwFloat32||tt==TT::KwDouble||tt==TT::KwLong
                          ||tt==TT::KwBool||tt==TT::KwChar||tt==TT::KwString
                          ||tt==TT::KwCString||tt==TT::KwVoid||tt==TT::KwByte||tt==TT::KwShort||tt==TT::KwBoolean);
            if (isTypeKw && isNameLikeTT(peek(1).type)
                && (peek(2).type == TT::Eq || peek(2).type == TT::Semi || peek(2).type == TT::LParen)) {
                bool isFn = peek(2).type == TT::LParen;
                failAt(peek(), "GS0101", string("Top-level ") + (isFn ? "function" : "variable")
                    + " declarations are not allowed", "G# is class-based; put this inside a class.");
            }
        }
        failAt(peek(), "GS0101", "Unexpected top-level statement",
               "Only 'package', 'import', 'class', 'interface', 'struct' and 'enum' may appear outside a class.");
    }

    if (check(TT::KwFn))         return funcDecl(move(attrs));
    if (check(TT::KwFunction) || check(TT::KwMain)) return funcDeclLegacy();
    if (atRemovedVar()) rejectVar();
    if (auto d = destructure()) return d;
    if (match(TT::KwConst) || match(TT::KwLet)) return varDecl();
    if (looksLikeTupleDecl()) {
        int ln = peek().line, col = peek().col;
        string typeName = parseTypeName(); vector<string> targs = lastTypeArgs_;
        auto vs = make_unique<VarStmt>(); vs->line = ln; vs->col = col;
        vs->name = parseName("Expected variable name");
        vs->typeAnnot = typeName; vs->typeArgs = targs;
        if (match(TT::Eq)) vs->init = tupleAs(expr(), typeName, targs);
        else { vs->init = make_unique<NullExpr>(); vs->hasInit = false; }
        consume(TT::Semi, "Expected ';' after variable declaration");
        return vs;
    }

    {
        TT tt = peek().type;
        bool isTypeKw = (tt==TT::KwInt||tt==TT::KwInt8||tt==TT::KwInt16
                      ||tt==TT::KwInt32||tt==TT::KwUInt||tt==TT::KwUInt8
                      ||tt==TT::KwUInt16||tt==TT::KwUInt32||tt==TT::KwUInt64
                      ||tt==TT::KwFloat||tt==TT::KwFloat32||tt==TT::KwDouble||tt==TT::KwLong
                      ||tt==TT::KwBool||tt==TT::KwChar||tt==TT::KwString
                      ||tt==TT::KwCString||tt==TT::KwVoid||tt==TT::KwByte||tt==TT::KwShort||tt==TT::KwBoolean);
        if (isTypeKw && isNameLikeTT(peek(1).type)
            && (peek(2).type == TT::Eq || peek(2).type == TT::Semi)) {
            string typeName = parseTypeName(); vector<string> typeNameArgs = lastTypeArgs_;
            string varName  = parseName("Expected variable name");
            auto vs = make_unique<VarStmt>();
            vs->line = prev().line;
            vs->name = varName;
            vs->typeAnnot = typeName; vs->typeArgs = typeNameArgs;
            if (match(TT::Eq)) vs->init = expr();
            else             { vs->init = make_unique<NullExpr>(); vs->hasInit = false; }
            consume(TT::Semi, "Expected ';' after variable declaration");
            return vs;
        }
        if (isTypeKw && isNameLikeTT(peek(1).type) && peek(2).type == TT::LParen) {
            auto fn = make_unique<FuncStmt>();
            fn->line = peek().line;
            fn->attrs = attrs;
            fn->returnType = parseTypeName();
            fn->name = parseName("Expected function name");
            consume(TT::LParen, "Expected '('");
            if (!check(TT::RParen)) {
                do {
                    FuncStmt::Param p;
                    if (check(TT::Ident) && peek().lexeme == "mut" && peek(1).type == TT::Ampersand) { advance(); advance(); p.isRef = true; p.isMutRef = true; }
                    else if (check(TT::Ampersand)) { advance(); p.isRef = true; }
                    TT pt = peek().type;
                    bool paramTypeKw = (pt==TT::KwInt||pt==TT::KwInt8||pt==TT::KwInt16
                                     ||pt==TT::KwInt32||pt==TT::KwUInt||pt==TT::KwUInt8
                                     ||pt==TT::KwUInt16||pt==TT::KwUInt32||pt==TT::KwUInt64
                                     ||pt==TT::KwFloat||pt==TT::KwFloat32||pt==TT::KwDouble||pt==TT::KwLong
                                     ||pt==TT::KwBool||pt==TT::KwChar||pt==TT::KwString
                                     ||pt==TT::KwCString||pt==TT::KwVoid);
                    TT pnx = peek(1).type;
                    bool pNextIsName = isNameLikeTT(pnx);
                    if (!paramTypeKw && pt==TT::Ident && pNextIsName) paramTypeKw = true;
                    if (paramTypeKw && pNextIsName) {
                        p.typeAnnot = parseTypeNameT(p.typeArgs);
                        p.name = parseName("Expected param name");
                    } else {
                        p.name = parseName("Expected param name");
                        if (match(TT::Colon)) p.typeAnnot = parseTypeNameT(p.typeArgs);
                    }
                    if (match(TT::Eq)) p.defaultExpr = expr();
                    else if (!fn->params.empty() && fn->params.back().defaultExpr)
                        failAt(peek(), "GS0004", "Parameter '" + p.name + "' must have a default value", "It follows a parameter that has a default value.");
                    fn->params.push_back(move(p));
                } while (match(TT::Comma));
            }
            consume(TT::RParen, "Expected ')'");
            fn->body = blockBody();
            return fn;
        }
    }

    return stmt();
}

unique_ptr<Stmt> Parser::structDecl() {
    auto s = make_unique<StructDeclStmt>();
    s->line = prev().line;
    s->name = consume(TT::Ident, "Expected struct name").lexeme;
    logDecl("struct", prev());
    consume(TT::LBrace, "Expected '{' after struct name");

    while (!check(TT::RBrace) && !atEnd()) {
        string typeName = parseTypeName(); vector<string> typeNameArgs = lastTypeArgs_;
        do {
            string fieldName = consume(TT::Ident, "Expected field name").lexeme;
            logDecl("structfield", prev());
            s->fields.push_back({fieldName, typeName});
        } while (match(TT::Comma));
        consume(TT::Semi, "Expected ';' after struct field(s)");
    }
    consume(TT::RBrace, "Expected '}' after struct body");
    match(TT::Semi);
    return s;
}

unique_ptr<Stmt> Parser::delegateDecl() {
    auto d = make_unique<DelegateDeclStmt>();
    d->line = prev().line;
    d->returnType = parseTypeName();
    d->name = consume(TT::Ident, "Expected delegate name").lexeme;
    logDecl("delegate", prev());
    consume(TT::LParen, "Expected '(' after delegate name");
    if (!check(TT::RParen)) {
        do {
            FuncStmt::Param p;
            if (check(TT::Ident) && peek().lexeme == "mut" && peek(1).type == TT::Ampersand) { advance(); advance(); p.isRef = true; p.isMutRef = true; }
            else if (check(TT::Ampersand)) { advance(); p.isRef = true; }
            p.typeAnnot = parseTypeNameT(p.typeArgs);
            if (check(TT::Ident) || isNameLikeTT(peek().type)) p.name = parseName("Expected parameter name");
            d->params.push_back(move(p));
        } while (match(TT::Comma));
    }
    consume(TT::RParen, "Expected ')' after delegate parameters");
    consume(TT::Semi, "Expected ';' after delegate declaration");
    return d;
}

void Parser::skipGenericArgList() {
    int depth = 1;
    while (!atEnd() && depth > 0) {
        TT t = peek().type;
        if (t == TT::Lt) { depth++; advance(); continue; }
        if (t == TT::ShiftR) { tokens_[cur_].type = TT::Gt; tokens_[cur_].lexeme = ">"; depth--; continue; }
        if (t == TT::Gt) { depth--; if (depth > 0) advance(); continue; }
        advance();
    }
    consume(TT::Gt, "Expected '>' to close type arguments");
}

string Parser::parseBaseTypeName() {
    string name = consume(TT::Ident, "Expected base class/interface name").lexeme;
    lastBaseArgs_.clear();
    if (check(TT::Lt)) {
        advance();
        size_t savedCur = cur_;
        // See the identical restore in parseTypeName() above for why this is bounded generously rather than
        // fixed at a small size, and why an overrun is a hard error rather than a silent desync.
        constexpr size_t kSnapshotCap = 4096;
        size_t snapLen = min(tokens_.size() - savedCur, kSnapshotCap);
        vector<Token> savedToks(tokens_.begin() + savedCur, tokens_.begin() + savedCur + snapLen);
        vector<string> targs;
        if (parseTypeArgList(targs)) lastBaseArgs_ = targs;
        else {
            size_t touched = cur_ - savedCur;
            cur_ = savedCur;
            if (touched > savedToks.size())
                failAt(peek(), "GS0003", "Expected a type name",
                       "This base type's argument list is too long to recover from after a failed parse; split it up.",
                       "type name");
            for (size_t k = 0; k < touched; ++k) tokens_[savedCur + k] = savedToks[k];
            skipGenericArgList();
        }
    }
    return name;
}

unique_ptr<Stmt> Parser::classDecl(AttributeList attrs, const string& outerMangledPrefix) {
    auto s = make_unique<ClassDeclStmt>();
    s->line = prev().line;
    s->attrs = move(attrs);
    string rawName = consume(TT::Ident, "Expected class name").lexeme;
    logDecl("class", prev());
    s->name = outerMangledPrefix.empty() ? rawName : (outerMangledPrefix + "$" + rawName);

    if (match(TT::Lt)) {
        do {
            s->typeParams.push_back(consume(TT::Ident, "Expected type parameter name").lexeme);
        } while (match(TT::Comma));
        consume(TT::Gt, "Expected '>' after type parameters");
    }

    if (match(TT::Colon)) {
        do {
            s->baseList.push_back(parseBaseTypeName()); s->baseListArgs.push_back(lastBaseArgs_);
        } while (match(TT::Comma));
    }

    s->typeConstraints.assign(s->typeParams.size(), "");
    while (check(TT::Ident) && peek().lexeme == "where") {
        advance();
        string tp = consume(TT::Ident, "Expected type parameter name after 'where'").lexeme;
        consume(TT::Colon, "Expected ':' in where-clause");
        string constraint;
        if (match(TT::KwNew)) { consume(TT::LParen, "Expected '(' after new"); consume(TT::RParen, "Expected ')'"); constraint = "new()"; }
        else constraint = parseTypeName();
        for (size_t i = 0; i < s->typeParams.size(); ++i)
            if (s->typeParams[i] == tp) s->typeConstraints[i] = constraint;
    }

    consume(TT::LBrace, "Expected '{' after class name");
    while (!check(TT::RBrace) && !atEnd()) {
        AttributeList memberAttrs = parseAttributes();
        bool memberPublic = false, memberPrivate = false, memberInternal = false;
        while (check(TT::KwPublic) || check(TT::KwPrivate) || check(TT::KwProtected) || check(TT::KwInternal)) {
            if (match(TT::KwInternal)) { memberPublic = true; memberInternal = true; }
            else if (match(TT::KwPublic)) memberPublic = true;
            else if (match(TT::KwPrivate)) memberPrivate = true;
            else { advance(); memberPrivate = true; }
        }
        if (inStruct_ && !memberPrivate) memberPublic = true;
        {
            size_t nestedModSave = cur_;
            bool nAbstract = false, nSealed = false, nStaticClass = false, nNative = false;
            bool modLoop = true;
            while (modLoop) {
                if      (match(TT::KwAbstract)) nAbstract = true;
                else if (check(TT::KwSealed))   { advance(); nSealed = true; }
                else if (check(TT::KwStatic) && peek(1).type == TT::KwClass) { advance(); nStaticClass = true; }
                else if (match(TT::KwNative))   nNative = true;
                else modLoop = false;
            }
            if (check(TT::KwClass)) {
                advance();
                auto nested = classDecl(move(memberAttrs), s->name);
                auto* nc = static_cast<ClassDeclStmt*>(nested.get());
                nc->isAbstract    = nAbstract;
                nc->isSealed      = nSealed;
                nc->isStaticClass = nStaticClass;
                nc->isNative      = nNative;
                nc->visibility    = memberPublic ? ClassVisibility::Public
                                   : memberPrivate ? ClassVisibility::Private
                                   : ClassVisibility::Default;
                nc->ns = currentNamespace_;
                pendingNestedClasses_.push_back(move(nested));
                continue;
            }
            cur_ = nestedModSave;
        }
        bool ctorIsNative = false;
        if (check(TT::KwStatic) && peek(1).type == TT::LBrace) {
            advance();
            auto blockStmts = blockBody();
            for (auto& st : blockStmts) { s->staticInitStmts.push_back(move(st)); s->staticInitPos.push_back((int)s->members.size()); }
            s->hasStaticInit = true;
            continue;
        }
        if (check(TT::KwNative) && peek(1).type == TT::Ident && peek(1).lexeme == rawName && peek(2).type == TT::LParen) {
            advance();
            ctorIsNative = true;
        }
        bool fnInit = check(TT::KwFn) && peek(1).lexeme == "init" && peek(2).type == TT::LParen;   // `fn init(..)` is a constructor
        if (fnInit) advance();
        if (fnInit || (check(TT::Ident) && peek().lexeme == rawName && peek(1).type == TT::LParen)) {
            advance();
            CtorDecl c;
            c.line = prev().line;
            c.isPublic = !memberPrivate;
            consume(TT::LParen, "Expected '(' after constructor name");
            if (!check(TT::RParen)) {
                do {
                    FuncStmt::Param p;
                    if (check(TT::Ident) && peek().lexeme == "mut" && peek(1).type == TT::Ampersand) { advance(); advance(); p.isRef = true; p.isMutRef = true; }
                    else if (check(TT::Ampersand)) { advance(); p.isRef = true; }
                    p.typeAnnot = parseTypeNameT(p.typeArgs);
                    p.name      = parseName("Expected parameter name");
                    if (match(TT::Eq)) p.defaultExpr = expr();
                    c.params.push_back(move(p));
                } while (match(TT::Comma));
            }
            consume(TT::RParen, "Expected ')' after constructor parameters");
            if (match(TT::Colon)) {
                if (check(TT::Ident) && peek().lexeme == "this") {  advance(); }
                else consume(TT::KwBase, "Expected 'base' in constructor initializer");
                c.hasBaseCall = true;
                consume(TT::LParen, "Expected '(' after base");
                if (!check(TT::RParen)) {
                    do { c.baseArgs.push_back(expr()); } while (match(TT::Comma));
                }
                consume(TT::RParen, "Expected ')'");
            }
            if (match(TT::Eq)) {
                if (!(check(TT::Ident) && peek().lexeme == "default"))
                    consume(TT::KwDefault, "Expected 'default' after '='");
                else advance();
                consume(TT::Semi, "Expected ';' after '= default'");
                c.isDefault = true;
            } else if (match(TT::Semi)) {
                c.isNative = true;
            } else {
                c.body = blockBody();
            }
            c.isNative = c.isNative || ctorIsNative;
            s->ctors.push_back(move(c));
            continue;
        }
        if (check(TT::Tilde)) {
            advance();
            if (check(TT::Ident)) advance();
            auto dtor = make_unique<DtorDecl>();
            dtor->line     = prev().line;
            dtor->isPublic = !memberPrivate;
            consume(TT::LParen, "Expected '(' in destructor");
            consume(TT::RParen, "Expected ')' in destructor");
            dtor->body = blockBody();
            s->dtor = move(dtor);
            continue;
        }
        const bool isConst = (check(TT::Ident) && peek().lexeme == "constexpr") || (check(TT::KwStatic) && peek(1).lexeme == "constexpr");
        s->members.push_back(parseClassMemberWith(move(memberAttrs), memberPublic, memberPrivate));
        if (isConst) { ClassMember& m = s->members.back(); if (m.method) m.method->isConstexpr = true; else { m.isConstexpr = true; m.isReadonly = true; } }
        if (memberInternal) s->members.back().isInternal = true;
    }
    consume(TT::RBrace, "Expected '}' to close class");
    match(TT::Semi);
    if (s->ctors.empty() && !s->isStaticClass && !s->isAbstract && !s->isNative) {
        CtorDecl c;
        c.line     = s->line;
        c.isPublic = true;
        c.isDefault = true;
        s->ctors.push_back(move(c));
    }
    return s;
}

unique_ptr<Stmt> Parser::interfaceDecl() {
    auto s = make_unique<InterfaceDeclStmt>();
    s->line = prev().line;
    s->name = consume(TT::Ident, "Expected interface name").lexeme;
    logDecl("interface", prev());
    if (match(TT::Lt)) {
        do {
            s->typeParams.push_back(consume(TT::Ident, "Expected type parameter name").lexeme);
        } while (match(TT::Comma));
        consume(TT::Gt, "Expected '>' after type parameters");
    }
    if (match(TT::Colon)) {
        do { s->baseInterfaces.push_back(parseBaseTypeName()); }
        while (match(TT::Comma));
    }
    consume(TT::LBrace, "Expected '{' after interface name");
    while (!check(TT::RBrace) && !atEnd()) {
        InterfaceDeclStmt::Method m;
        m.line = peek().line;
        if (!match(TT::KwFn)) failAt(peek(), "GS0004", "Interface methods are declared with 'fn'", "Write: fn name(params) -> type;", "'fn'");
        { Token nt = peek(); m.name = parseName("Expected interface method name"); logDecl("imethod", nt, m.name); }
        consume(TT::LParen, "Expected '(' after method name");
        if (!check(TT::RParen)) {
            do {
                FuncStmt::Param p;
                if (check(TT::Ident) && peek().lexeme == "mut" && peek(1).type == TT::Ampersand) { advance(); advance(); p.isRef = true; p.isMutRef = true; }
                else if (check(TT::Ampersand)) { advance(); p.isRef = true; }
                if (check(TT::Ident) && peek(1).type == TT::Colon) { p.name = parseName("Expected parameter name"); advance(); p.typeAnnot = parseTypeNameT(p.typeArgs); }   // name: type
                else { p.typeAnnot = parseTypeNameT(p.typeArgs); p.name = parseName("Expected parameter name"); }                                              // type name
                m.params.push_back(move(p));
            } while (match(TT::Comma));
        }
        consume(TT::RParen, "Expected ')'");
        if (match(TT::Arrow)) { m.returnType = parseTypeName(); m.returnTypeArgs = lastTypeArgs_; } else m.returnType = "void";
        consume(TT::Semi, "Expected ';' after interface method signature");
        s->methods.push_back(move(m));
    }
    consume(TT::RBrace, "Expected '}' to close interface");
    match(TT::Semi);
    return s;
}

ClassMember Parser::parseClassMember() {
    AttributeList attrs = parseAttributes();
    bool memberPublic = false, memberPrivate = false;
    if      (match(TT::KwPublic))    memberPublic  = true;
    else if (match(TT::KwPrivate))   memberPrivate = true;
    else if (match(TT::KwProtected)) memberPrivate = true;
    else if (match(TT::KwInternal))  memberPublic = true;
    return parseClassMemberWith(move(attrs), memberPublic, memberPrivate);
}

ClassMember Parser::parseClassMemberWith(AttributeList attrs, bool memberPublic, bool memberPrivate) {
    pendingAsync_ = false;
    bool isPublic    = memberPublic && !memberPrivate;
    bool isStatic    = false;
    bool isOverride  = false;
    bool isAbstract  = false;
    bool isFinal     = false;
    bool isNative    = false;
    bool isReadonly  = false;

    while (true) {
        if (check(TT::Ident) && peek().lexeme == "constexpr") { advance(); isStatic = true; }   // class constant / method
        else if (match(TT::KwStatic))   isStatic   = true;
        else if (match(TT::KwOverride)) isOverride = true;
        else if (match(TT::KwAbstract)) isAbstract = true;
        else if (match(TT::KwFinal))    isFinal    = true;
        else if (match(TT::KwNative))   isNative   = true;
        else if (match(TT::KwReadonly)) isReadonly = true;
        else if (match(TT::KwVirtual))  {  }
        else if (check(TT::Ident) && peek().lexeme == "async" && peek(1).type != TT::LParen && peek(1).type != TT::Eq
                 && peek(1).type != TT::Semi && peek(1).type != TT::Dot && peek(1).type != TT::Comma) { advance(); pendingAsync_ = true; }
        else break;
    }


    string typeName;
    vector<string> memberTypeArgs;
    size_t savedCur = cur_;
    bool   hasType  = false;
    bool   fnStyle  = match(TT::KwFn);                      // methods are declared `fn name(params) -> type`
    if (fnStyle) hasType = true;
    else if (tokStartsType(peek().type)) try {
        typeName = parseTypeName(); memberTypeArgs = lastTypeArgs_;
        hasType  = true;
    } catch (...) {
        cur_ = savedCur;
    }

    if (!hasType)
        failAt(peek(), "GS0004", "Expected a class member declaration", "Declare a field, method or property, e.g. 'public int Count;'.", "class member");

    string memberName;
    int memberDeclIdx = -1;
    if (check(TT::Ident) && peek().lexeme == "operator") {
        advance();
        if (check(TT::LBracket)) {
            advance();
            consume(TT::RBracket, "Expected ']' after 'operator['");
            if (check(TT::Eq)) {
                advance();
                memberName = "operatorIndexSet";
            } else {
                memberName = "operatorIndexGet";
            }
        } else {
        static const unordered_map<TT, string> opNames = {
            {TT::Plus, "Add"}, {TT::Minus, "Sub"}, {TT::Star, "Mul"}, {TT::Slash, "Div"},
            {TT::Percent, "Mod"}, {TT::EqEq, "Eq"}, {TT::BangEq, "Ne"},
            {TT::Lt, "Lt"}, {TT::Le, "Le"}, {TT::Gt, "Gt"}, {TT::Ge, "Ge"},
        };
        auto it = opNames.find(peek().type);
        if (it == opNames.end())
            failAt(peek(), "GS0004", "Unsupported operator overload '" + peek().lexeme + "'");
        memberName = "operator" + it->second;
        advance();
        }
    } else {
        Token nameTok = peek();
        memberName = parseName("Expected member name after type");
        declLog.push_back({"field", memberName, nameTok.line, nameTok.col, isPublic, isStatic});
        memberDeclIdx = (int)declLog.size() - 1;
    }

    // Method-level generics: `T identity<T>(T value)` / `<K, V>`.
    vector<string> methodTypeParams;
    if (check(TT::Lt) && peek(1).type == TT::Ident) {
        advance();
        do {
            methodTypeParams.push_back(consume(TT::Ident, "Expected type parameter name").lexeme);
        } while (match(TT::Comma));
        consume(TT::Gt, "Expected '>' after method type parameters");
        if (!check(TT::LParen))
            failAt(peek(), "GS0002", "Expected '(' after method type parameters", "Write the parameter list: T Name<T>(T value) { ... }", "'('");
    }

    if (fnStyle) {                                           // the return type follows the parameter list: look ahead for `-> Type`
        if (!check(TT::LParen)) failAt(peek(), "GS0002", "Expected '(' after the function name", "Write: fn name(params) -> type { ... }", "'('");
        size_t save = cur_; int depth = 0;
        do { if (check(TT::LParen)) depth++; else if (check(TT::RParen)) depth--; advance(); } while (depth > 0 && !atEnd());
        if (match(TT::Arrow)) { typeName = parseTypeName(); memberTypeArgs = lastTypeArgs_; } else typeName = "void";
        retType_ = typeName; retArgs_ = memberTypeArgs;
        cur_ = save;
    }

    if (check(TT::LBrace)) {
        if (peek(1).type == TT::KwGet || peek(1).type == TT::KwSet
            || (peek(1).type == TT::Ident && (peek(1).lexeme == "get" || peek(1).lexeme == "set")))
        {
            ClassMember m;
            m.kind       = ClassMember::Kind::Property;
            m.isPublic   = isPublic;
            m.isStatic   = isStatic;
            m.attrs      = move(attrs);
            m.property   = parseProperty(typeName, memberName);
            m.isNative   = isNative;
            if (memberDeclIdx >= 0) declLog[memberDeclIdx].kind = "property";
            return m;
        }
    }

    if (check(TT::LParen)) {
        if (!fnStyle)
            failAt(peek(), "GS0004", "Methods are declared with 'fn'", "Write: fn " + memberName + "(params) -> " + typeName + " { ... }", "'fn'");
        if (match(TT::KwOverride)) isOverride = true;
        if (memberDeclIdx >= 0) declLog[memberDeclIdx].kind = "method";
        ClassMember m = parseMethod(isPublic, isStatic, isOverride, move(attrs), typeName, memberName);
        if (m.method) m.method->typeParams = methodTypeParams;
        if (m.method) m.method->returnTypeArgs = memberTypeArgs;
        m.isAbstract = isAbstract;
        m.isFinal    = isFinal;
        if (m.method) m.method->isNative = isNative;
        return m;
    }

    ClassMember fm = parseField(isPublic, isStatic, move(attrs), typeName, memberName);
    fm.isReadonly = isReadonly;
    fm.isNative   = isNative;
    fm.fieldTypeArgs = memberTypeArgs;
    return fm;
}

ClassMember Parser::parseField(bool isPublic, bool isStatic, AttributeList attrs,
                                const string& typeName, const string& firstName)
{
    if (typeName == "var") failAfterPrev("GS0007", "'var' is not supported in G#. Use 'let' for type inference.", "Write  let name = value;");
    ClassMember m;
    m.kind      = ClassMember::Kind::Field;
    m.isPublic  = isPublic;
    m.isStatic  = isStatic;
    m.attrs     = move(attrs);
    m.fieldName = firstName;
    m.fieldType = typeName;

    if (match(TT::Eq))
        m.fieldInit = expr();

    consume(TT::Semi, "Expected ';' after field declaration");
    return m;
}

ClassMember Parser::parseMethod(bool isPublic, bool isStatic, bool isOverride,
                                 AttributeList attrs, const string& retType, const string& name)
{
    auto fn    = make_unique<FuncStmt>();
    fn->line   = prev().line;
    fn->name   = name;
    fn->returnType = retType;
    fn->attrs  = attrs;
    fn->isAsync = pendingAsync_; pendingAsync_ = false;

    consume(TT::LParen, "Expected '(' in method declaration");
    if (!check(TT::RParen)) {
        do {
            FuncStmt::Param p;
            if (check(TT::Ident) && peek().lexeme == "mut" && peek(1).type == TT::Ampersand) { advance(); advance(); p.isRef = true; p.isMutRef = true; }
            else if (check(TT::Ampersand)) { advance(); p.isRef = true; }
            if (match(TT::KwConst)) p.isConst = true;
            if (atRemovedVar()) rejectVar();
            {
                auto isTypeKwTT = [](TT tt) {
                    return (tt==TT::KwInt||tt==TT::KwInt8||tt==TT::KwInt16
                          ||tt==TT::KwInt32||tt==TT::KwUInt||tt==TT::KwUInt8
                          ||tt==TT::KwUInt16||tt==TT::KwUInt32||tt==TT::KwUInt64
                          ||tt==TT::KwFloat||tt==TT::KwFloat32||tt==TT::KwDouble||tt==TT::KwLong
                          ||tt==TT::KwBool||tt==TT::KwChar||tt==TT::KwString
                          ||tt==TT::KwCString||tt==TT::KwVoid||tt==TT::KwByte||tt==TT::KwShort||tt==TT::KwBoolean||tt==TT::Ident);
                };
                TT tt = peek().type;
                TT nx = peek(1).type;
                size_t arrIdx = 1;
                arrIdx = skipGenericLookahead(arrIdx);
                while (peek(arrIdx).type == TT::LBracket && peek(arrIdx+1).type == TT::RBracket) arrIdx += 2;
                if (peek(arrIdx).type == TT::Question) arrIdx++;   // Type? suffix: still a type before the name check
                TT afterType = peek(arrIdx).type;
                bool isTypeKw = (isTypeKwTT(tt) && tt != TT::Ident)
                              || (tt == TT::Ident && isNameLikeTT(afterType));
                bool nextIsName = isNameLikeTT(afterType);
                if (isTypeKw && nextIsName) {
                    p.typeAnnot = parseTypeNameT(p.typeArgs);
                    p.name = parseName("Expected parameter name");
                } else if (tt==TT::KwThis && isTypeKwTT(nx)) {
                    advance();
                    p.typeAnnot = parseTypeNameT(p.typeArgs);
                    p.name = parseName("Expected parameter name");
                } else {
                    p.name = parseName("Expected parameter name");
                    if (match(TT::Colon)) {
                        if (check(TT::Ampersand)) { advance(); p.isRef = true; }
                        p.typeAnnot = parseTypeNameT(p.typeArgs);
                    } else {
                        TT nt = peek().type;
                        bool followedByType = isTypeKwTT(nt) && nt != TT::Ident;
                        bool followedByIdent = (nt == TT::Ident);
                        (void)followedByType; (void)followedByIdent;
                    }
                }
            }
            if (match(TT::Eq)) {
                p.defaultExpr = expr();
            } else if (!fn->params.empty() && fn->params.back().defaultExpr) {
                failAt(peek(), "GS0004", "Parameter '" + p.name + "' must have a default value", "It follows a parameter that has a default value.");
            }
            fn->params.push_back(move(p));
        } while (match(TT::Comma));
    }
    consume(TT::RParen, "Expected ')'");
    if (match(TT::Arrow)) { parseTypeName(); }                 // `-> Type`: already read by the look-ahead in parseClassMemberWith

    if (match(TT::KwOverride)) isOverride = true;

    if (match(TT::Semi)) {
        ClassMember m;
        m.kind       = ClassMember::Kind::Method;
        m.isPublic   = isPublic;
        m.isStatic   = isStatic;
        m.isOverride = isOverride;
        m.attrs      = move(attrs);
        m.method     = move(fn);
        return m;
    }

    {
        bool savedYield = sawYield_; int savedAsync = asyncDepth_;
        sawYield_ = false; asyncDepth_ = fn->isAsync ? 1 : 0;
        fn->body = blockBody();
        fn->isGenerator = sawYield_;
        sawYield_ = savedYield; asyncDepth_ = savedAsync;
    }

    ClassMember m;
    m.kind       = ClassMember::Kind::Method;
    m.isPublic   = isPublic;
    m.isStatic   = isStatic;
    m.isOverride = isOverride;
    m.attrs      = move(attrs);
    m.method     = move(fn);
    return m;
}


unique_ptr<PropertyDecl> Parser::parseProperty(const string& typeName, const string& propName) {
    auto p = make_unique<PropertyDecl>();
    p->typeName      = typeName;
    p->name          = propName;
    p->backingField  = "__" + propName + "_backing";

    consume(TT::LBrace, "Expected '{' for property");

    while (!check(TT::RBrace) && !atEnd()) {
        bool accessorPrivate = false;
        if (check(TT::KwPrivate))    { advance(); accessorPrivate = true; }
        else if (check(TT::KwPublic)){ advance();  }

        bool isGet = check(TT::KwGet) || (check(TT::Ident) && peek().lexeme == "get");
        bool isSet = check(TT::KwSet) || (check(TT::Ident) && peek().lexeme == "set");

        if (!isGet && !isSet)
            failAt(peek(), "GS0002", "Expected 'get' or 'set' in property", "A property body is { get; set; }.", "get / set");

        advance();

        if (match(TT::Semi)) {
            if (isGet) { p->hasGet = true; p->autoGet = true; }
            if (isSet) { p->hasSet = true; p->autoSet = true; }
        } else {
            auto body = blockBody();
            if (isGet) { p->hasGet = true; p->getBody = move(body); }
            if (isSet) { p->hasSet = true; p->setBody = move(body); }
        }
        (void)accessorPrivate;
    }

    consume(TT::RBrace, "Expected '}' to close property");
    if (match(TT::Eq)) {
        if (!p->autoGet && !p->autoSet)
            failAt(peek(), "GS0004", "Property '" + propName + "' has a custom get/set body", "An initializer requires an auto-implemented property ({ get; set; }).");
        p->initializer = expr();
    }
    match(TT::Semi);
    return p;
}

unique_ptr<Stmt> Parser::extensionDecl() {
    auto s = make_unique<ExtensionStmt>();
    s->line = prev().line;
    s->targetType = parseTypeName();
    consume(TT::LBrace, "Expected '{' after extension type");

    while (!check(TT::RBrace) && !atEnd()) {
        ClassMember m = parseClassMember();
        s->methods.push_back(move(m));
    }
    consume(TT::RBrace, "Expected '}' to close extension");
    match(TT::Semi);
    return s;
}

unique_ptr<Stmt> Parser::funcDecl(AttributeList attrs) {
    consume(TT::KwFn, "Expected 'fn'");
    auto fn    = make_unique<FuncStmt>();
    fn->line   = prev().line;
    fn->attrs  = move(attrs);

    if (check(TT::KwMain)) { advance(); fn->name = "main"; fn->isMain = true; }
    else fn->name = parseName("Expected function name after 'fn'");
    if (match(TT::Lt)) {                                          // fn first<T>(...): generic function
        do { fn->typeParams.push_back(consume(TT::Ident, "Expected type parameter name").lexeme); } while (match(TT::Comma));
        consume(TT::Gt, "Expected '>' after the type parameters");
    }

    consume(TT::LParen, "Expected '('");
    if (!check(TT::RParen)) {
        do {
            FuncStmt::Param p;
            if (check(TT::Ident) && peek().lexeme == "mut" && peek(1).type == TT::Ampersand) { advance(); advance(); p.isRef = true; p.isMutRef = true; }
            else if (check(TT::Ampersand)) { advance(); p.isRef = true; }
            if (match(TT::KwConst)) p.isConst = true;
            if (atRemovedVar()) rejectVar();
            {
                auto isTypeKwTT = [](TT tt) {
                    return (tt==TT::KwInt||tt==TT::KwInt8||tt==TT::KwInt16
                          ||tt==TT::KwInt32||tt==TT::KwUInt||tt==TT::KwUInt8
                          ||tt==TT::KwUInt16||tt==TT::KwUInt32||tt==TT::KwUInt64
                          ||tt==TT::KwFloat||tt==TT::KwFloat32||tt==TT::KwDouble||tt==TT::KwLong
                          ||tt==TT::KwBool||tt==TT::KwChar||tt==TT::KwString
                          ||tt==TT::KwCString||tt==TT::KwVoid||tt==TT::KwByte||tt==TT::KwShort||tt==TT::KwBoolean||tt==TT::Ident);
                };
                TT tt = peek().type;
                TT nx = peek(1).type;
                size_t arrIdx = 1;
                arrIdx = skipGenericLookahead(arrIdx);
                while (peek(arrIdx).type == TT::LBracket && peek(arrIdx+1).type == TT::RBracket) arrIdx += 2;
                if (peek(arrIdx).type == TT::Question) arrIdx++;   // Type? suffix: still a type before the name check
                TT afterType = peek(arrIdx).type;
                bool isTypeKw = (isTypeKwTT(tt) && tt != TT::Ident)
                              || (tt == TT::Ident && isNameLikeTT(afterType));
                bool nextIsName = isNameLikeTT(afterType);
                if ((isTypeKw && nextIsName) || tt == TT::LParen) {   // LParen: tuple type
                    p.typeAnnot = parseTypeNameT(p.typeArgs);
                    p.name = parseName("Expected parameter name");
                } else if (tt==TT::KwThis && isTypeKwTT(nx)) {
                    advance();
                    p.typeAnnot = parseTypeNameT(p.typeArgs);
                    p.name = parseName("Expected parameter name");
                } else {
                    p.name = parseName("Expected parameter name");
                    if (match(TT::Colon)) {
                        if (check(TT::Ampersand)) { advance(); p.isRef = true; }
                        p.typeAnnot = parseTypeNameT(p.typeArgs);
                    }
                }
            }
            if (match(TT::Eq)) p.defaultExpr = expr();
            else if (!fn->params.empty() && fn->params.back().defaultExpr)
                failAt(peek(), "GS0004", "Parameter '" + p.name + "' must have a default value", "It follows a parameter that has a default value.");
            fn->params.push_back(move(p));
        } while (match(TT::Comma));
    }
    consume(TT::RParen, "Expected ')'");
    if (match(TT::Arrow)) { fn->returnType = parseTypeName(); fn->returnTypeArgs = lastTypeArgs_; }
    retType_ = fn->returnType; retArgs_ = fn->returnTypeArgs;
    fn->typeConstraints.assign(fn->typeParams.size(), "");
    while (check(TT::Ident) && peek().lexeme == "where") {       // fn f<T>(..) -> R where T : Shape
        advance();
        string tp = consume(TT::Ident, "Expected type parameter name after 'where'").lexeme;
        consume(TT::Colon, "Expected ':' in where-clause");
        string want = parseTypeName();
        for (size_t i = 0; i < fn->typeParams.size(); ++i) if (fn->typeParams[i] == tp) fn->typeConstraints[i] = want;
    }
    fn->body = blockBody();
    return fn;
}

unique_ptr<Stmt> Parser::funcDeclLegacy() {
    bool isMain = check(TT::KwMain);
    advance();
    auto fn    = make_unique<FuncStmt>();
    fn->line   = prev().line;
    fn->isMain = isMain;
    fn->name   = isMain ? "main" : parseName("Expected function name");

    consume(TT::LParen, "Expected '('");
    if (!check(TT::RParen)) {
        do {
            FuncStmt::Param p;
            p.name = parseName("Expected param name");
            fn->params.push_back(move(p));
        } while (match(TT::Comma));
    }
    consume(TT::RParen, "Expected ')'");
    fn->body = blockBody();
    return fn;
}

unique_ptr<Stmt> Parser::varDecl(bool needSemi) {
    bool isConst = (prev().type == TT::KwConst);
    auto s  = make_unique<VarStmt>();
    s->line = prev().line;
    s->isConst = isConst;
    s->name = parseName("Expected variable name");

    if (match(TT::Colon)) s->typeAnnot = parseTypeNameT(s->typeArgs);
    if (match(TT::Eq))    s->init = expr();
    else                { s->init = make_unique<NullExpr>(); s->hasInit = false; }

    if (needSemi) consume(TT::Semi, "Expected ';'");
    return s;
}


unique_ptr<Stmt> Parser::stmt() {
    // `await x;` outside an async method: parse it as the await expression so sema can say what is wrong (GS0303)
    if (check(TT::Ident) && peek().lexeme == "await" && peek(1).line == peek().line
        && (peek(1).type == TT::Ident || peek(1).type == TT::KwNew || peek(1).type == TT::KwThis))
        return exprStmt();
    if (check(TT::Ident) && peek().lexeme == "lock" && peek(1).type == TT::LParen) {
        // lock (e) body   ==>   { var $lockN = e; <enter $lockN>; <on scope exit: leave $lockN> body }
        int line = peek().line;
        advance(); advance();
        auto target = expr();
        consume(TT::RParen, "Expected ')' after the lock target");
        lockDepth_++;
        auto body = stmt();
        lockDepth_--;
        string tmp = "$lock" + to_string(lockCounter_++);
        auto v = make_unique<VarStmt>(); v->line = line; v->name = tmp; v->init = move(target);
        auto enter = make_unique<LockOpStmt>(); enter->line = line; enter->var = tmp; enter->enter = true;
        auto leave = make_unique<LockOpStmt>(); leave->line = line; leave->var = tmp; leave->enter = false;
        auto fin = make_unique<BlockStmt>(); fin->line = line; fin->body.push_back(move(leave));
        auto tr = make_unique<ScopeExitStmt>(); tr->line = line; tr->body = move(body); tr->onExit = move(fin);
        auto blk = make_unique<BlockStmt>(); blk->line = line;
        blk->body.push_back(move(v)); blk->body.push_back(move(enter)); blk->body.push_back(move(tr));
        return blk;
    }
    if (check(TT::Ident) && peek().lexeme == "yield" && (peek(1).type == TT::KwReturn || peek(1).type == TT::KwBreak)) {
        if (lockDepth_ > 0)
            failAt(peek(), "GS0308", "'yield' cannot be used inside a lock statement",
                   "The lock would stay held while other coroutines run.");
        auto y = make_unique<YieldStmt>(); y->line = peek().line; y->col = peek().col;
        advance();
        if (match(TT::KwBreak)) y->isBreak = true;
        else { advance(); y->val = expr(); }
        consume(TT::Semi, "Expected ';' after yield");
        sawYield_ = true;
        return y;
    }
    if (check(TT::Ident) && peek().lexeme == "constexpr") return constexprDecl();
    if (match(TT::KwIf))       return ifStmt();
    if (match(TT::KwWhile))    return whileStmt();
    if (match(TT::KwFor))      return forStmt();
    if (match(TT::KwReturn))   return retStmt();
    if (check(TT::KwThrow) || check(TT::KwTry))
        failAt(peek(), "GS0006", "'" + peek().lexeme + "' is not part of G#: there are no exceptions",
               "Return a Result<T, E> (Ok(value) / Err(error)) and match on it; panic(message) stops the program on a programming error.", "Result");
    if (match(TT::KwBreak))    { consume(TT::Semi, "Expected ';'"); return make_unique<BreakStmt>(); }
    if (match(TT::KwContinue)) { consume(TT::Semi, "Expected ';'"); return make_unique<ContinueStmt>(); }
    if (match(TT::LBrace))     { auto b = make_unique<BlockStmt>(); b->body = blockRest(); return b; }
    if (atRemovedVar()) rejectVar();
    if (auto d = destructure()) return d;
    if (match(TT::KwConst) || match(TT::KwLet)) return varDecl();
    if (looksLikeTupleDecl()) {
        int ln = peek().line, col = peek().col;
        string typeName = parseTypeName(); vector<string> targs = lastTypeArgs_;
        auto vs = make_unique<VarStmt>(); vs->line = ln; vs->col = col;
        vs->name = parseName("Expected variable name");
        vs->typeAnnot = typeName; vs->typeArgs = targs;
        if (match(TT::Eq)) vs->init = tupleAs(expr(), typeName, targs);
        else { vs->init = make_unique<NullExpr>(); vs->hasInit = false; }
        consume(TT::Semi, "Expected ';' after variable declaration");
        return vs;
    }
    if ((check(TT::Ident) && peek().lexeme == "mut" && peek(1).type == TT::Ampersand) || check(TT::Ampersand)) {   // local reference
        bool isMut = check(TT::Ident); Token first = peek();
        if (isMut) advance();
        advance();                                                          // '&'
        string typeName = parseTypeName(); vector<string> targs = lastTypeArgs_;
        auto vs = make_unique<VarStmt>(); vs->line = first.line; vs->col = first.col;
        vs->name = parseName("Expected a name for the reference");
        vs->typeAnnot = typeName; vs->typeArgs = targs; vs->isRef = true; vs->isMutRef = isMut; vs->isConst = !isMut;
        consume(TT::Eq, "A reference must be bound where it is declared");
        vs->init = expr();
        consume(TT::Semi, "Expected ';' after the reference declaration");
        return vs;
    }
    if (check(TT::KwUnsafe))   failAt(peek(), "GS0004", "'unsafe' blocks and _asm_ have been removed from G#");

    {
        TT tt = peek().type;
        bool isTypeKw = (tt==TT::KwInt||tt==TT::KwInt8||tt==TT::KwInt16
                      ||tt==TT::KwInt32||tt==TT::KwUInt||tt==TT::KwUInt8
                      ||tt==TT::KwUInt16||tt==TT::KwUInt32||tt==TT::KwUInt64
                      ||tt==TT::KwFloat||tt==TT::KwFloat32||tt==TT::KwDouble||tt==TT::KwLong
                      ||tt==TT::KwBool||tt==TT::KwChar||tt==TT::KwString
                      ||tt==TT::KwCString||tt==TT::KwVoid||tt==TT::KwByte||tt==TT::KwShort||tt==TT::KwBoolean);
        bool isIdentType = (tt == TT::Ident);
        size_t idx = 1;
        idx = skipGenericLookahead(idx);
        while (peek(idx).type == TT::Dot && isNameLikeTT(peek(idx+1).type)) idx += 2;
        while (peek(idx).type == TT::LBracket && peek(idx+1).type == TT::RBracket) idx += 2;
        if (peek(idx).type == TT::Question) idx++;   // Type? suffix: still a type before the name/'='/';' check
        bool nextIsName = isNameLikeTT(peek(idx).type);
        bool followedByEqOrSemi = (peek(idx+1).type == TT::Eq || peek(idx+1).type == TT::Semi
                                   || (isIdentType && peek(idx+1).type == TT::LBrace));          // `Vector3 v{1, 2, 3};`
        if ((isTypeKw || isIdentType) && nextIsName && followedByEqOrSemi && !(peek().lexeme == "match" && peek(1).type == TT::Ident)) {
            int tyCol = peek().col;
            string typeName = parseTypeName(); vector<string> typeNameArgs = lastTypeArgs_;
            auto vs = make_unique<VarStmt>();
            vs->line = prev().line; vs->col = tyCol;
            vs->name = parseName("Expected variable name");
            vs->typeAnnot = typeName; vs->typeArgs = typeNameArgs;
            if (match(TT::Eq)) vs->init = expr();
            else if (check(TT::LBrace)) {                                  // brace initialisation of a struct: Type name{...};
                auto e = make_unique<StructLitExpr>(); e->typeName = typeName; e->line = vs->line;
                advance();
                if (!check(TT::RBrace)) {
                    do {
                        if (check(TT::Ident) && peek(1).type == TT::Colon) { e->fieldNames.push_back(peek().lexeme); advance(); advance(); }
                        else e->fieldNames.push_back("");
                        e->values.push_back(expr());
                    } while (match(TT::Comma));
                }
                consume(TT::RBrace, "Expected '}' in struct initialiser");
                vs->init = move(e);
            }
            else             { vs->init = make_unique<NullExpr>(); vs->hasInit = false; }
            consume(TT::Semi, "Expected ';'");
            return vs;
        }
    }

    return exprStmt();
}

// `constexpr fn f(..) -> T {}`, `constexpr int N = e;`, `constexpr N = e;`
unique_ptr<Stmt> Parser::constexprDecl() {
    int ln = peek().line, col = peek().col;
    advance();
    if (check(TT::KwFn)) { auto f = funcDecl({}); static_cast<FuncStmt*>(f.get())->isConstexpr = true; return f; }
    auto v = make_unique<VarStmt>(); v->line = ln; v->col = col; v->isConstexpr = true; v->isConst = true;
    if (peek(1).type != TT::Eq) v->typeAnnot = parseTypeName();
    v->name = parseName("Expected constant name");
    consume(TT::Eq, "A constexpr needs a value");
    v->init = expr();
    consume(TT::Semi, "Expected ';'");
    return v;
}

unique_ptr<Stmt> Parser::ifStmt() {
    auto s  = make_unique<IfStmt>();
    s->line = prev().line;
    if (check(TT::Ident) && peek().lexeme == "constexpr") { advance(); s->isConstexpr = true; }
    consume(TT::LParen, "Expected '('");
    s->cond = expr();
    consume(TT::RParen, "Expected ')'");
    s->then_ = stmt();
    if (match(TT::KwElse)) s->else_ = stmt();
    else if (check(TT::Ident) && peek().lexeme == "elif" && peek(1).type == TT::LParen) {   // `elif (c) ...` == `else if (c) ...`
        advance();
        s->else_ = ifStmt();
    }
    return s;
}

unique_ptr<Stmt> Parser::whileStmt() {
    auto s  = make_unique<WhileStmt>();
    s->line = prev().line;
    consume(TT::LParen, "Expected '('");
    s->cond = expr();
    consume(TT::RParen, "Expected ')'");
    s->body = stmt();
    return s;
}

unique_ptr<Stmt> Parser::forStmt() {
    int ln = prev().line;
    consume(TT::LParen, "Expected '('");

    {
        bool looksLikeRangeOrEach = false;
        if (atRemovedVar()) rejectVar();
        size_t savedCur = cur_;

        if (check(TT::KwLet) && isNameLikeTT(peek(1).type) && peek(2).type == TT::KwIn) {
            looksLikeRangeOrEach = true;
        }
        else if (isTypeStartTT(peek().type)) {
            size_t idx = 1;
            idx = skipGenericLookahead(idx);
            if (peek(idx).type == TT::Question) idx++;   // Type? suffix in a foreach's declared type
            if (isNameLikeTT(peek(idx).type) && peek(idx + 1).type == TT::KwIn)
                looksLikeRangeOrEach = true;
        }
        else if (isNameLikeTT(peek().type) && peek(1).type == TT::KwIn) {
            looksLikeRangeOrEach = true;
        }
        else if (check(TT::LParen)) {                              // for ((int, int) p in xs)
            int depth = 0; size_t i = 0;
            for (; i < 64; ++i) { TT t = peek((int)i).type; if (t == TT::LParen) ++depth; else if (t == TT::RParen && --depth == 0) break; else if (t == TT::Semi) break; }
            looksLikeRangeOrEach = depth == 0 && isNameLikeTT(peek((int)i + 1).type) && peek((int)i + 2).type == TT::KwIn;
        }

        if (looksLikeRangeOrEach) {
            string varType;
            if (match(TT::KwLet)) {
                varType = "";
            } else {
                size_t idx = 1;
                idx = skipGenericLookahead(idx);
                if (peek(idx).type == TT::Question) idx++;   // Type? suffix in a foreach's declared type
                if (check(TT::LParen) || (isTypeStartTT(peek().type) && isNameLikeTT(peek(idx).type) && peek(idx + 1).type == TT::KwIn))
                    varType = parseTypeCanon();
            }
            string varName = parseName("Expected iteration variable name");
            consume(TT::KwIn, "Expected 'in' in range-for");

            auto startExpr = expr();

            if (check(TT::DotDot) || check(TT::DotDotEq)) {
                bool inclusive = (peek().type == TT::DotDotEq);
                advance();
                auto endExpr = expr();
                unique_ptr<Expr> stepExpr;
                if (match(TT::KwStep)) stepExpr = expr();
                consume(TT::RParen, "Expected ')'");
                auto s    = make_unique<ForRangeStmt>();
                s->line      = ln;
                s->var       = varName;
                s->varType   = varType;
                s->start     = move(startExpr);
                s->end       = move(endExpr);
                s->inclusive = inclusive;
                s->step      = move(stepExpr);
                s->body      = stmt();
                return s;
            } else {
                consume(TT::RParen, "Expected ')'");
                auto s    = make_unique<ForEachStmt>();
                s->line      = ln;
                s->var       = varName;
                s->varType   = varType;
                s->iterable  = move(startExpr);
                s->body      = stmt();
                return s;
            }
        }
    }

    auto s  = make_unique<ForStmt>();
    s->line = ln;

    if (!check(TT::Semi)) {
        if (match(TT::KwConst) || match(TT::KwLet)) {
            s->init = varDecl(false);
        } else {
            TT tt = peek().type;
            bool isTypeKw = (tt==TT::KwInt||tt==TT::KwInt8||tt==TT::KwInt16
                          ||tt==TT::KwInt32||tt==TT::KwUInt||tt==TT::KwUInt8
                          ||tt==TT::KwUInt16||tt==TT::KwUInt32||tt==TT::KwUInt64
                          ||tt==TT::KwFloat||tt==TT::KwFloat32||tt==TT::KwDouble||tt==TT::KwLong
                          ||tt==TT::KwBool||tt==TT::KwChar||tt==TT::KwString
                          ||tt==TT::KwCString||tt==TT::KwVoid||tt==TT::KwByte||tt==TT::KwShort||tt==TT::KwBoolean);
            bool isIdentType = (tt == TT::Ident);
            size_t idx = 1;
            idx = skipGenericLookahead(idx);
        while (peek(idx).type == TT::LBracket && peek(idx+1).type == TT::RBracket) idx += 2;
        if (peek(idx).type == TT::Question) idx++;   // Type? suffix: still a type before the name/'='/';' check
            bool nextIsName = isNameLikeTT(peek(idx).type);
            bool followedByEqOrSemi = (peek(idx+1).type == TT::Eq || peek(idx+1).type == TT::Semi);
            if ((isTypeKw || isIdentType) && nextIsName && followedByEqOrSemi) {
                int tyCol = peek().col;
                string typeName = parseTypeName(); vector<string> typeNameArgs = lastTypeArgs_;
                auto vs = make_unique<VarStmt>();
                vs->line = prev().line; vs->col = tyCol;
                vs->name = parseName("Expected variable name");
                vs->typeAnnot = typeName; vs->typeArgs = typeNameArgs;
                if (match(TT::Eq)) vs->init = expr();
                else             { vs->init = make_unique<NullExpr>(); vs->hasInit = false; }
                s->init = move(vs);
            } else {
                s->init = exprStmt(false);
            }
        }
    }
    consume(TT::Semi, "Expected ';' after for-init");
    if (!check(TT::Semi)) s->cond = expr();
    consume(TT::Semi, "Expected ';' after for-condition");
    if (!check(TT::RParen)) s->incr = expr();
    consume(TT::RParen, "Expected ')'");
    s->body = stmt();
    return s;
}

unique_ptr<Stmt> Parser::retStmt() {
    auto s  = make_unique<ReturnStmt>();
    s->line = prev().line;
    if (!check(TT::Semi)) s->val = tupleAs(expr(), retType_, retArgs_);
    consume(TT::Semi, "Expected ';'");
    return s;
}

unique_ptr<Stmt> Parser::exprStmt(bool needSemi) {
    auto e = expr();
    if (needSemi) { if (dynamic_cast<MatchExpr*>(e.get())) match(TT::Semi); else consume(TT::Semi, "Expected ';'"); }   // a match statement ends with its '}'
    auto s = make_unique<ExprStmt>(); s->expr = move(e);
    return s;
}

vector<unique_ptr<Stmt>> Parser::blockBody() {
    consume(TT::LBrace, "Expected '{'");
    return blockRest();
}

vector<unique_ptr<Stmt>> Parser::blockRest() {
    vector<unique_ptr<Stmt>> body;
    while (!check(TT::RBrace) && !atEnd()) {
        auto s = decl(false);
        if (auto* b = dynamic_cast<BlockStmt*>(s.get())) if (b->splice) { for (auto& x : b->body) body.push_back(move(x)); continue; }
        body.push_back(move(s));
    }
    consume(TT::RBrace, "Expected '}'");
    return body;
}

unique_ptr<Expr> Parser::expr() {
    int sl = peek().line, sc = peek().col;
    auto r = assign();
    if (r && r->col == 0) { r->col = sc; if (r->line == 0) r->line = sl; }
    return r;
}

unique_ptr<Expr> Parser::assign() {
    auto e  = ternary();
    TT  aop = peek().type;
    if (aop == TT::Eq || aop == TT::PlusEq  || aop == TT::MinusEq
                      || aop == TT::StarEq   || aop == TT::SlashEq
                      || aop == TT::PercentEq)
    {
        advance();
        auto v = assign();
        if (!isLVal(e.get()))
            throw SyntaxError("GS0006", "Invalid assignment target", prev().line, prev().col, (int)prev().lexeme.size(),
                              "Only variables, fields, array elements and properties can be assigned to.");
        auto a = make_unique<AssignExpr>();
        a->op = aop; a->target = move(e); a->val = move(v);
        return a;
    }
    return e;
}

bool Parser::exprHasRootSafeNav(const Expr* e) {
    if (auto* fe = dynamic_cast<const FieldExpr*>(e))
        return fe->isSafeNav || exprHasRootSafeNav(fe->obj.get());
    if (auto* ce = dynamic_cast<const CallExpr*>(e))
        return exprHasRootSafeNav(ce->callee.get());
    if (auto* ie = dynamic_cast<const IndexExpr*>(e))
        return exprHasRootSafeNav(ie->arr.get());
    if (auto* pe = dynamic_cast<const PostfixExpr*>(e))
        return exprHasRootSafeNav(pe->target.get());
    return false;
}

unique_ptr<Expr> Parser::ternary() {
    auto e = orExpr();
    if (exprHasRootSafeNav(e.get())) {
        consume(TT::Colon, "Expected ':' after '?.' (null-coalescing operator requires a fallback)");
        auto nc = make_unique<NullCoalesceExpr>();
        nc->line  = e->line;
        nc->chain = move(e);
        if (check(TT::LBrace)) {
            nc->fallbackIsBlock = true;
            nc->fallbackBlock = blockBody();
        } else {
            nc->fallbackExpr = ternary();
        }
        return nc;
    }
    if (match(TT::Question)) {
        auto t = make_unique<TernaryExpr>();
        t->line     = prev().line;
        t->cond     = move(e);
        t->thenExpr = expr();
        consume(TT::Colon, "Expected ':' in ternary expression");
        t->elseExpr = ternary();
        return t;
    }
    return e;
}

unique_ptr<Expr> Parser::orExpr() {
    auto e = andExpr();
    while (match(TT::OrOr)) {
        auto r = andExpr();
        auto b = make_unique<BinaryExpr>(); b->op = TT::OrOr; b->l = move(e); b->r = move(r);
        e = move(b);
    }
    return e;
}

unique_ptr<Expr> Parser::andExpr() {
    auto e = bitOrExpr();
    while (match(TT::AndAnd)) {
        auto r = bitOrExpr();
        auto b = make_unique<BinaryExpr>(); b->op = TT::AndAnd; b->l = move(e); b->r = move(r);
        e = move(b);
    }
    return e;
}

unique_ptr<Expr> Parser::bitOrExpr() {
    auto e = bitXorExpr();
    while (match(TT::Pipe)) {
        auto r = bitXorExpr();
        auto b = make_unique<BinaryExpr>(); b->op = TT::Pipe; b->l = move(e); b->r = move(r);
        e = move(b);
    }
    return e;
}

unique_ptr<Expr> Parser::bitXorExpr() {
    auto e = bitAndExpr();
    while (match(TT::Caret)) {
        auto r = bitAndExpr();
        auto b = make_unique<BinaryExpr>(); b->op = TT::Caret; b->l = move(e); b->r = move(r);
        e = move(b);
    }
    return e;
}

unique_ptr<Expr> Parser::bitAndExpr() {
    auto e = eqExpr();
    while (check(TT::Ampersand)) {
        advance();
        auto r = eqExpr();
        auto b = make_unique<BinaryExpr>(); b->op = TT::Ampersand; b->l = move(e); b->r = move(r);
        e = move(b);
    }
    return e;
}

unique_ptr<Expr> Parser::eqExpr() {
    auto e = inExpr();
    while (matchAny({TT::EqEq, TT::BangEq})) {
        auto op = prev().type;
        auto r  = inExpr();
        auto b  = make_unique<BinaryExpr>(); b->op = op; b->l = move(e); b->r = move(r);
        e = move(b);
    }
    return e;
}

unique_ptr<Expr> Parser::inExpr() {
    auto e = cmpExpr();
    while (match(TT::KwIn)) {
        auto r = cmpExpr();
        auto b = make_unique<BinaryExpr>(); b->op = TT::KwIn; b->l = move(e); b->r = move(r);
        e = move(b);
    }
    return e;
}

unique_ptr<Expr> Parser::cmpExpr() {
    auto e = shiftExpr();
    while (matchAny({TT::Lt, TT::Le, TT::Gt, TT::Ge})) {
        auto op = prev().type;
        auto r  = shiftExpr();
        auto b  = make_unique<BinaryExpr>(); b->op = op; b->l = move(e); b->r = move(r);
        e = move(b);
    }
    return e;
}

unique_ptr<Expr> Parser::shiftExpr() {
    auto e = addExpr();
    while (matchAny({TT::ShiftL, TT::ShiftR, TT::UShiftR})) {
        auto op = prev().type;
        auto r  = addExpr();
        auto b  = make_unique<BinaryExpr>(); b->op = op; b->l = move(e); b->r = move(r);
        e = move(b);
    }
    return e;
}

unique_ptr<Expr> Parser::addExpr() {
    auto e = mulExpr();
    while (matchAny({TT::Plus, TT::Minus})) {
        auto op = prev().type;
        auto r  = mulExpr();
        auto b  = make_unique<BinaryExpr>(); b->op = op; b->l = move(e); b->r = move(r);
        e = move(b);
    }
    return e;
}

unique_ptr<Expr> Parser::mulExpr() {
    auto e = unaryExpr();
    while (matchAny({TT::Star, TT::Slash, TT::Percent})) {
        auto op = prev().type;
        auto r  = unaryExpr();
        auto b  = make_unique<BinaryExpr>(); b->op = op; b->l = move(e); b->r = move(r);
        e = move(b);
    }
    return e;
}

unique_ptr<Expr> Parser::unaryExpr() {
    int sl = peek().line, sc = peek().col;
    auto r = unaryExprImpl();
    if (r && r->col == 0) { r->col = sc; if (r->line == 0) r->line = sl; }
    return r;
}
unique_ptr<Expr> Parser::unaryExprImpl() {
    if (check(TT::Ident) && peek().lexeme == "await"
        && (asyncDepth_ > 0 || (peek(1).line == peek().line
                                && (peek(1).type == TT::Ident || peek(1).type == TT::KwNew || peek(1).type == TT::KwThis)))) {
        if (lockDepth_ > 0)
            failAt(peek(), "GS0308", "'await' cannot be used inside a lock statement",
                   "The lock would stay held while this thread does other work. Finish the locked section first, then await.");
        auto a = make_unique<AwaitExpr>(); a->line = peek().line; a->col = peek().col;
        advance();
        a->operand = unaryExpr();
        return a;
    }
    if (matchAny({TT::PlusPlus, TT::MinusMinus})) {
        auto op = prev().type;
        auto r  = unaryExpr();
        auto u  = make_unique<UnaryExpr>(); u->op = op; u->right = move(r);
        return u;
    }
    if (match(TT::Bang)) {
        auto u = make_unique<UnaryExpr>(); u->op = TT::Bang; u->right = unaryExpr();
        return u;
    }
    if (match(TT::Minus)) {
        auto u = make_unique<UnaryExpr>(); u->op = TT::Minus; u->right = unaryExpr();
        return u;
    }
    if (match(TT::Tilde)) {
        auto u = make_unique<UnaryExpr>(); u->op = TT::Tilde; u->right = unaryExpr();
        return u;
    }
    if (check(TT::Ident) && peek().lexeme == "mut" && peek(1).type == TT::Ampersand) {   // `mut &x`: pass by mutable reference
        Token mutTok = peek(); advance(); advance();
        auto a = make_unique<AddrOfExpr>(); a->line = mutTok.line; a->col = mutTok.col; a->isMut = true;
        a->operand = unaryExpr();
        return a;
    }
    if (match(TT::Ampersand)) {                                                          // `&x`: pass by readonly reference
        auto a = make_unique<AddrOfExpr>(); a->line = prev().line; a->col = prev().col;
        a->operand = unaryExpr();
        return a;
    }
    if (check(TT::Star)) {
        failAt(peek(), "GS0006", "'*x' is not valid in G#: the VM has no pointer dereference",
               "", "References are handled by the VM. Pass '&x' (readonly) or 'mut &x' (mutable) and use the parameter by name.");
    }
    if (match(TT::KwSizeof)) {
        consume(TT::LParen, "Expected '(' after sizeof");
        auto s = make_unique<SizeofExpr>(); s->line = prev().line;
        s->typeName = parseTypeName();
        consume(TT::RParen, "Expected ')'");
        return s;
    }
    if (match(TT::KwCast)) {
        consume(TT::Lt, "Expected '<' after cast");
        string t = parseTypeName();
        consume(TT::Gt, "Expected '>'");
        consume(TT::LParen, "Expected '('");
        auto op = expr();
        consume(TT::RParen, "Expected ')'");
        auto c = make_unique<CastExpr>(); c->targetType = t; c->operand = move(op);
        return c;
    }
    if (check(TT::Lt) && tokStartsType(peek(1).type)) {
        size_t saved = cur_;
        try {
            advance();
            string t = parseTypeName();
            if (check(TT::Gt)) {
                advance();
                auto op = unaryExpr();
                auto c  = make_unique<AngleCastExpr>(); c->targetType = t; c->operand = move(op);
                return c;
            }
            cur_ = saved;
        } catch (...) {
            cur_ = saved;
        }
    }
    if (check(TT::KwThrow))
        failAt(peek(), "GS0006", "'throw' is not part of G#: there are no exceptions",
               "Return a Result<T, E> (Ok(value) / Err(error)) and match on it; panic(message) stops the program on a programming error.", "Result");
    if (check(TT::LParen)) {
        TT tt1 = peek(1).type;
        bool isPrimTypeKw = (tt1==TT::KwInt||tt1==TT::KwInt8||tt1==TT::KwInt16
                          ||tt1==TT::KwInt32||tt1==TT::KwUInt||tt1==TT::KwUInt8
                          ||tt1==TT::KwUInt16||tt1==TT::KwUInt32||tt1==TT::KwUInt64
                          ||tt1==TT::KwFloat||tt1==TT::KwFloat32||tt1==TT::KwDouble||tt1==TT::KwLong
                          ||tt1==TT::KwBool||tt1==TT::KwChar||tt1==TT::KwString
                          ||tt1==TT::KwCString||tt1==TT::KwByte||tt1==TT::KwShort||tt1==TT::KwBoolean);
        bool isIdentType = (tt1 == TT::Ident);
        if (isPrimTypeKw || isIdentType) {
            size_t saved = cur_;
            advance();
            string t = parseTypeName();
            if (check(TT::RParen)) {
                advance();
                bool safeToCast = isPrimTypeKw;
                if (isIdentType) {
                    TT after = peek().type;
                    safeToCast = (after==TT::Ident || after==TT::KwThis || after==TT::KwNew
                               || after==TT::KwTrue || after==TT::KwFalse || after==TT::KwNull
                               || after==TT::Number || after==TT::String || after==TT::Bang
                               || after==TT::LParen);
                }
                if (safeToCast) {
                    auto op = unaryExpr();
                    auto c = make_unique<CastExpr>(); c->targetType = t; c->operand = move(op);
                    return c;
                }
            }
            cur_ = saved;
        }
    }
    return postfixExpr();
}

unique_ptr<Expr> Parser::postfixExpr() {
    int sl = peek().line, sc = peek().col;
    auto r = postfixExprImpl();
    if (r && r->col == 0) { r->col = sc; if (r->line == 0) r->line = sl; }
    return r;
}
unique_ptr<Expr> Parser::postfixExprImpl() {
    auto e = primaryExpr();
    for (;;) {
        if (matchAny({TT::PlusPlus, TT::MinusMinus})) {
            auto p = make_unique<PostfixExpr>(); p->op = prev().type; p->target = move(e);
            e = move(p);
        } else if (match(TT::Dot)) {
            string field = parseName("Expected field/method name after '.'");
            auto f = make_unique<FieldExpr>(); f->obj = move(e); f->field = field;
            f->line = prev().line; f->nameCol = prev().col;
            e = move(f);
        } else if (match(TT::QDot)) {
            string field = parseName("Expected field/method name after '?.'");
            auto f = make_unique<FieldExpr>(); f->obj = move(e); f->field = field; f->isSafeNav = true;
            f->line = prev().line; f->nameCol = prev().col;
            e = move(f);
        } else if (match(TT::Arrow)) {
            failAt(prev(), "GS0006", "'->' is not valid in G#: there are no pointers", "", "Use '.' to access members.");
            string field = parseName("Expected field name after '->'");
            auto deref = make_unique<DerefExpr>(); deref->operand = move(e);
            auto fe    = make_unique<FieldExpr>(); fe->obj = move(deref); fe->field = field;
            fe->line = prev().line;
            e = move(fe);
        } else if (match(TT::LBracket)) {
            auto idx = expr();
            consume(TT::RBracket, "Expected ']'");
            auto ie = make_unique<IndexExpr>(); ie->arr = move(e); ie->idx = move(idx);
            e = move(ie);
        } else if (check(TT::Lt) && tokStartsType(peek(1).type) && (dynamic_cast<FieldExpr*>(e.get()) || dynamic_cast<VarExpr*>(e.get())) && [&]() {
            // Explicit generic call: obj.method<int, String>(...). Speculatively
            // parse a type-argument list; it only counts if it is closed by '>'
            // and immediately followed by '('. Otherwise '<' is less-than.
            size_t saved = cur_;
            bool ok = false;
            vector<string> targs;
            int ltLine = peek().line, ltCol = peek().col;
            try {
                advance();
                targs.push_back(parseTypeCanon());
                while (match(TT::Comma)) targs.push_back(parseTypeCanon());
                ok = check(TT::Gt) && peek(1).type == TT::LParen;
            } catch (...) { ok = false; }
            if (!ok) { cur_ = saved; return false; }
            advance();
            pendingTypeArgs_ = move(targs);
            pendingTypeArgLine_ = ltLine; pendingTypeArgCol_ = ltCol;
            return true;
        }()) {
            // type arguments are erased, except for [TypeArgs] methods (handled when the call is built)
        } else if (match(TT::LParen)) {
            auto ce = make_unique<CallExpr>(); ce->callee = move(e); ce->line = ce->callee ? ce->callee->line : 0; ce->col = ce->callee ? ce->callee->col : 0;
            if (!check(TT::RParen)) {
                do {
                    string argName;
                    if (isNameLikeTT(peek().type) && peek(1).type == TT::Colon) {
                        argName = advance().lexeme; advance();
                    }
                    ce->argNames.push_back(argName);
                    ce->args.push_back(expr());
                } while (match(TT::Comma));
            }
            consume(TT::RParen, "Expected ')'");
            if (!pendingTypeArgs_.empty()) {
                ce->typeArgs = pendingTypeArgs_;
                ce->typeArgLine = pendingTypeArgLine_; ce->typeArgCol = pendingTypeArgCol_;
                string mname;
                if (auto* cf = dynamic_cast<FieldExpr*>(ce->callee.get())) mname = cf->field;
                else if (auto* cv = dynamic_cast<VarExpr*>(ce->callee.get())) mname = cv->name;
                if (typeArgMethods_.count(mname)) {
                    for (auto& ta : pendingTypeArgs_) {
                        auto se = make_unique<StrExpr>(); se->v = ta; se->line = ce->line;
                        ce->argNames.push_back("");
                        ce->args.push_back(move(se));
                    }
                }
                pendingTypeArgs_.clear();
            }
            e = move(ce);
        } else if (match(TT::Bang)) {
            auto na = make_unique<NullAssertExpr>(); na->operand = move(e); na->line = na->operand->line;
            e = move(na);
        } else if (check(TT::KwAs)) {
            advance();
            auto as = make_unique<AsExpr>(); as->operand = move(e);
            as->line = as->operand->line;
            as->targetType = parseTypeName();
            e = move(as);
        } else if (check(TT::KwInstanceof)) {
            int iln = e->line;
            advance();
            string typeName = parseTypeName(); vector<string> typeNameArgs = lastTypeArgs_;
            auto ce = make_unique<CallExpr>(); ce->line = iln;
            auto v  = make_unique<VarExpr>(); v->name = "__gs_is_instance_of"; v->line = iln;
            ce->callee = move(v);
            auto typeStr = make_unique<StrExpr>(); typeStr->v = typeName; typeStr->line = iln;
            ce->args.push_back(move(e)); ce->argNames.push_back("");
            ce->args.push_back(move(typeStr)); ce->argNames.push_back("");
            e = move(ce);
        } else {
            break;
        }
    }
    return e;
}

unique_ptr<Expr> Parser::primaryExpr() {
    int ln = peek().line;
    int lc = peek().col;

    if (check(TT::Ident) && peek().lexeme == "match") {            // match subject { Ok(v) => expr, Err(e) => { ... }, _ => expr }
        TT n1 = peek(1).type;
        if (n1 != TT::Eq && n1 != TT::Dot && n1 != TT::Semi && n1 != TT::Comma && n1 != TT::RParen && n1 != TT::ColonColon && n1 != TT::LBracket
            && n1 != TT::PlusEq && n1 != TT::MinusEq && n1 != TT::PlusPlus && n1 != TT::MinusMinus) {
            advance();
            auto m = make_unique<MatchExpr>(); m->line = ln; m->col = lc;
            noStructLit_++; m->subject = expr(); noStructLit_--;
            consume(TT::LBrace, "Expected '{' after the match subject");
            while (!check(TT::RBrace) && !atEnd()) {
                MatchExpr::Arm arm; arm.line = peek().line;
                string first = consume(TT::Ident, "Expected a pattern (Variant(names) or _)").lexeme;
                if (first == "_") arm.wildcard = true;
                else {
                    if (match(TT::Dot)) { arm.enumName = first; arm.variant = consume(TT::Ident, "Expected a variant name").lexeme; }
                    else arm.variant = first;
                    if (match(TT::LParen)) {
                        if (!check(TT::RParen)) do { arm.binds.push_back(parseName("Expected a binding name")); } while (match(TT::Comma));
                        consume(TT::RParen, "Expected ')' after the pattern");
                    }
                }
                consume(TT::FatArrow, "Expected '=>' after the pattern");
                if (check(TT::LBrace)) { arm.isBlock = true; arm.block = blockBody(); }
                else arm.value = expr();
                bool wasBlock = arm.isBlock;
                m->arms.push_back(move(arm));
                if (!match(TT::Comma) && !wasBlock) break;
            }
            consume(TT::RBrace, "Expected '}' to close the match");
            return m;
        }
    }

    if (check(TT::Number)) {
        auto e = make_unique<NumExpr>(); e->v = peek().number; e->isFloatLiteral = peek().isFloatLiteral; e->isChar = peek().isCharLiteral; e->line = ln; e->col = lc;
        advance(); return e;
    }
    if (check(TT::String)) {
        auto e = make_unique<StrExpr>(); e->v = peek().lexeme; e->line = ln; e->col = lc;
        advance(); return e;
    }
    if (check(TT::RawString)) {
        auto e = make_unique<RawStrExpr>(); e->v = peek().lexeme; e->line = ln;
        advance(); return e;
    }
    if (match(TT::KwTrue))  { auto e = make_unique<BoolExpr>(); e->v = true;  e->line = ln; return e; }
    if (match(TT::KwFalse)) { auto e = make_unique<BoolExpr>(); e->v = false; e->line = ln; return e; }
    if (check(TT::KwNull))
        failAt(peek(), "GS0005", "G# has no null", "Use Optional<T> for a value that may be absent, or an explicit flag / empty value.", "'null'");
    if (match(TT::KwNullptr)) {                                  // nullptr: only for raw pointers
        auto e = make_unique<NullExpr>(); e->line = ln; return e;
    }
    if (match(TT::KwThis)) {
        auto e = make_unique<ThisExpr>(); e->line = ln; return e;
    }

    if (check(TT::LBrace)) {
        auto e = make_unique<DictLitExpr>(); e->line = ln;
        advance();
        if (!check(TT::RBrace)) {
            do {
                auto k = expr();
                consume(TT::Colon, "Expected ':' between key and value in dictionary literal");
                auto v = expr();
                e->keys.push_back(move(k));
                e->values.push_back(move(v));
            } while (match(TT::Comma));
        }
        consume(TT::RBrace, "Expected '}' in dictionary literal");
        return e;
    }

    if (check(TT::LParen)) {
        size_t saved = cur_;
        bool isLambda = false;
        vector<FuncStmt::Param> lambdaParams;
        const bool lambdaPossible = peek(1).type == TT::RParen || tokStartsName(peek(1).type);
        if (lambdaPossible) try {
            advance();
            if (!check(TT::RParen)) {
                do {
                    FuncStmt::Param p;
                    p.name = parseName("Expected lambda parameter name");
                    lambdaParams.push_back(move(p));
                } while (match(TT::Comma));
            }
            if (check(TT::RParen) && peek(1).type == TT::FatArrow) {
                advance();
                advance();
                isLambda = true;
            }
        } catch (...) {  }
        if (isLambda) {
            auto lam = make_unique<LambdaExpr>();
            lam->line = ln;
            lam->params = move(lambdaParams);
            if (check(TT::LBrace)) lam->blockBody = blockBody();
            else                   lam->exprBody = expr();
            return lam;
        }
        cur_ = saved;
    }

    if (match(TT::LParen)) {
        auto e = expr();
        if (check(TT::Comma)) {
            auto tup = make_unique<TupleLitExpr>(); tup->line = ln;
            tup->elems.push_back(move(e));
            while (match(TT::Comma)) tup->elems.push_back(expr());
            consume(TT::RParen, "Expected ')' to close tuple literal");
            useTuple(tup->elems.size(), ln);
            return tup;
        }
        consume(TT::RParen, "Expected ')'");
        return e;
    }

    if (match(TT::LBracket)) {
        auto e = make_unique<ArrLitExpr>(); e->line = ln;
        if (!check(TT::RBracket)) {
            do { e->elems.push_back(expr()); } while (match(TT::Comma));
        }
        consume(TT::RBracket, "Expected ']'");
        return e;
    }

    if (match(TT::KwNew)) {
        {
            TT tt = peek().type;
            bool isTypeKw = (tt==TT::KwInt||tt==TT::KwInt8||tt==TT::KwInt16
                          ||tt==TT::KwInt32||tt==TT::KwUInt||tt==TT::KwUInt8
                          ||tt==TT::KwUInt16||tt==TT::KwUInt32||tt==TT::KwUInt64
                          ||tt==TT::KwFloat||tt==TT::KwFloat32||tt==TT::KwDouble||tt==TT::KwLong
                          ||tt==TT::KwBool||tt==TT::KwChar||tt==TT::KwString
                          ||tt==TT::KwCString||tt==TT::KwByte||tt==TT::KwShort||tt==TT::KwBoolean||tt==TT::Ident);
            size_t afterGeneric = skipGenericLookahead(1);
            if (peek((int)afterGeneric).type == TT::Question) afterGeneric++;   // new Foo?[5]: nullable element type
            bool isArr = isTypeKw && peek((int)afterGeneric).type == TT::LBracket;
            if (isArr) {
                auto e = make_unique<NewArrayExpr>(); e->line = ln;
                e->elemType = parseTypeName(); e->elemTypeArgs = lastTypeArgs_;
                consume(TT::LBracket, "Expected '[' after type in array allocation");
                e->size = expr();
                consume(TT::RBracket, "Expected ']' after array size");
                return e;
            }
        }

        auto e = make_unique<NewExpr>(); e->line = ln;
        e->typeName = consume(TT::Ident, "Expected type name after 'new'").lexeme;
        while (check(TT::Dot) && peek(1).type == TT::Ident) {
            advance();
            e->typeName += "$" + consume(TT::Ident, "Expected identifier after '.'").lexeme;
        }
        if (match(TT::Lt)) {
            do {
                e->typeArgs.push_back(parseTypeCanon());
            } while (match(TT::Comma));
            consume(TT::Gt, "Expected '>' after type arguments");
        }
        if (check(TT::LBrace)) {
            auto lit = make_unique<StructLitExpr>(); lit->typeName = e->typeName; lit->line = ln;
            lit->viaNew = true;
            advance();
            if (!check(TT::RBrace)) {
                do {
                    bool isSoftKw = check(TT::KwBase) || check(TT::KwDefault) || check(TT::KwSealed)
                                  || check(TT::KwInterface) || check(TT::KwNative) || check(TT::KwIn)
                                  || check(TT::KwStep) || check(TT::KwLong);
                    if ((check(TT::Ident) || isSoftKw) && peek(1).type == TT::Colon) {
                        lit->fieldNames.push_back(peek().lexeme);
                        advance(); advance();
                    } else {
                        lit->fieldNames.push_back("");
                    }
                    lit->values.push_back(expr());
                } while (match(TT::Comma));
            }
            consume(TT::RBrace, "Expected '}' in object literal");
            return lit;
        }
        if (match(TT::LParen)) {
            if (!check(TT::RParen)) {
                do {
                    string argName;
                    if (isNameLikeTT(peek().type) && peek(1).type == TT::Colon) {
                        argName = advance().lexeme; advance();
                    }
                    e->argNames.push_back(argName);
                    e->args.push_back(expr());
                } while (match(TT::Comma));
            }
            consume(TT::RParen, "Expected ')'");
        }
        return e;
    }

    if (check(TT::Intrinsic)) {
        auto e = make_unique<IntrinsicExpr>(); e->name = peek().lexeme; e->line = ln;
        advance();
        if (match(TT::LParen)) {
            if (!check(TT::RParen))
                do { e->args.push_back(expr()); } while (match(TT::Comma));
            consume(TT::RParen, "Expected ')'");
        }
        return e;
    }

    if (check(TT::InterpString)) {
        Token tok = advance();
        const string& raw = tok.lexeme;
        size_t i = 0;
        unique_ptr<Expr> result;

        auto appendStr = [&](const string& s) {
            if (s.empty()) return;
            auto se = make_unique<StrExpr>(); se->v = s; se->line = tok.line;
            if (!result) { result = move(se); return; }
            auto b = make_unique<BinaryExpr>(); b->op = TT::Plus; b->line = tok.line;
            b->l = move(result); b->r = move(se);
            result = move(b);
        };
        auto appendExpr = [&](unique_ptr<Expr> e) {
            auto c = make_unique<CallExpr>(); c->line = tok.line;
            auto v = make_unique<VarExpr>(); v->name = "str"; v->line = tok.line;
            c->callee = move(v); c->args.push_back(move(e)); c->argNames.push_back("");
            if (!result) { result = move(c); return; }
            auto b = make_unique<BinaryExpr>(); b->op = TT::Plus; b->line = tok.line;
            b->l = move(result); b->r = move(c);
            result = move(b);
        };

        string seg;
        while (i < raw.size()) {
            if (raw[i] == '{' && i + 1 < raw.size() && raw[i+1] == '{') {
                seg += '{'; i += 2; continue;
            }
            if (raw[i] == '}' && i + 1 < raw.size() && raw[i+1] == '}') {
                seg += '}'; i += 2; continue;
            }
            if (raw[i] == '{') {
                appendStr(seg); seg.clear(); i++;
                int depth = 1; size_t exprStart = i;
                while (i < raw.size() && depth > 0) {
                    if (raw[i] == '{') depth++;
                    else if (raw[i] == '}') { if (--depth == 0) break; }
                    i++;
                }
                string exprSrc = raw.substr(exprStart, i - exprStart);
                i++;
                Lexer el(exprSrc); auto etoks = el.tokenize();
                Parser ep(move(etoks)); auto e2 = ep.parseExpr();
                appendExpr(move(e2));
            } else if (raw[i] == '\\') {
                i++;
                uint32_t cp = 0; bool rawByte = false; string err, hint;
                if (!gsDecodeEscape(raw, i, cp, rawByte, err, hint))
                    throw SyntaxError("GS0010", err, tok.line, tok.col, 2, hint);
                if (rawByte) seg += (char)cp; else gsAppendUtf8(seg, cp);
            } else {
                seg += raw[i++];
            }
        }
        appendStr(seg);
        if (!result) { auto se = make_unique<StrExpr>(); se->v = ""; se->line = tok.line; result = move(se); }
        result->line = tok.line;
        return result;
    }
    bool isSoftKeyword = check(TT::KwBase) || check(TT::KwDefault) || check(TT::KwSealed)
                       || check(TT::KwInterface) || check(TT::KwNative) || check(TT::KwIn)
                       || check(TT::KwStep) || check(TT::KwLong);
    if (check(TT::Ident) || check(TT::KwMain) || isSoftKeyword) {
        string name = peek().lexeme; advance();

        if (check(TT::ColonColon)) {
            advance();
            string member = parseName("Expected member name after '::'");
            auto ns = make_unique<NamespacedExpr>(); ns->ns = name; ns->member = member;
            ns->line = ln;
            return ns;
        }

        if (check(TT::LBrace) && !noStructLit_) {
            auto e = make_unique<StructLitExpr>(); e->typeName = name; e->line = ln;
            advance();
            if (!check(TT::RBrace)) {
                do {
                    if ((check(TT::Ident) || isSoftKeyword) && peek(1).type == TT::Colon) {
                        e->fieldNames.push_back(peek().lexeme);
                        advance(); advance();
                    } else {
                        e->fieldNames.push_back("");
                    }
                    e->values.push_back(expr());
                } while (match(TT::Comma));
            }
            consume(TT::RBrace, "Expected '}' in struct literal");
            return e;
        }

        auto e = make_unique<VarExpr>(); e->name = name; e->line = ln; e->col = lc;
        return e;
    }

    if (match(TT::KwValue)) {
        auto e = make_unique<VarExpr>(); e->name = "value"; e->line = ln;
        return e;
    }

    failAt(peek(), "GS0005", "Unexpected token " + describeToken(peek()), "Expected an expression here.", "expression");
}

