
#pragma once
#include "gs_types.h"
#include <map>

struct Expr { int line{0}; int col{0}; mutable string sty; /* sema's (lenient) type string */ mutable string ty; /* precise canonical type from the typer: i32 i64 f64 bool String Foo i32[] ... ('?' = unresolved) */ virtual ~Expr() = default; };
struct Stmt { int line{0}; int col{0}; virtual ~Stmt() = default; };

struct Attribute {
    string       name;
    vector<string> args;
    bool         bracketed{true};
};
using AttributeList = vector<Attribute>;

struct NumExpr      : Expr {
    double v{0};
    bool   isFloatLiteral{false};
    bool   isChar{false};          // a char literal 'x' (type char, not int)
    string wide;                   // "i64" / "u32" / "u64": a folded constexpr value, held exactly in `exact`
    long long exact{0};
};
struct StrExpr      : Expr { string v; };
struct RawStrExpr   : Expr { string v; };
struct BoolExpr     : Expr { bool v{false}; };
struct NullExpr     : Expr {};
struct NullptrExpr  : Expr { string ptrType; };
struct VarExpr      : Expr { string name; };
struct ThisExpr     : Expr {};

struct TernaryExpr  : Expr {
    unique_ptr<Expr> cond, thenExpr, elseExpr;
};

struct UnaryExpr    : Expr { TT op; unique_ptr<Expr> right; };
struct BinaryExpr   : Expr { TT op; unique_ptr<Expr> l, r; mutable const struct FuncStmt* contains{nullptr}; };   // contains: set by the typer for `x in obj`
struct AssignExpr   : Expr { TT op; unique_ptr<Expr> target, val; string castTo; };   // castTo: set by sema when a char is stored into a number
struct PostfixExpr  : Expr { TT op; unique_ptr<Expr> target; };
struct FuncStmt;
struct CallExpr     : Expr {
    mutable const FuncStmt* target{nullptr};   // callee resolved by the typer (null for builtins / delegates / unresolved)
    unique_ptr<Expr> callee;
    vector<unique_ptr<Expr>> args;
    vector<string> argNames;
    // Explicit method type arguments: obj.M<int, String>(...). Position of the '<'.
    vector<string> typeArgs;
    int typeArgLine{0}, typeArgCol{0};
};
struct FieldExpr    : Expr { unique_ptr<Expr> obj; string field; bool isSafeNav{false}; int nameCol{0}; };   // nameCol: column of the member name

struct NullCoalesceExpr : Expr {
    unique_ptr<Expr> chain;
    unique_ptr<Expr> fallbackExpr;
    vector<unique_ptr<Stmt>> fallbackBlock;
    bool fallbackIsBlock{false};
};
struct IndexExpr    : Expr { unique_ptr<Expr> arr; unique_ptr<Expr> idx; mutable int tupleItem{-1}; mutable const FuncStmt* getter{nullptr}; mutable const FuncStmt* setter{nullptr}; /* class indexers: Get / Set, set by the typer */ };
struct ArrLitExpr   : Expr { vector<unique_ptr<Expr>> elems; };
struct TupleLitExpr : Expr { vector<unique_ptr<Expr>> elems; mutable vector<string> elemTypes; /* from the inference pass */ };

struct DictLitExpr : Expr {
    vector<unique_ptr<Expr>> keys;
    vector<unique_ptr<Expr>> values;
};

struct NewExpr      : Expr {
    string typeName;
    vector<unique_ptr<Expr>> args;
    vector<string> argNames;
    vector<string> typeArgs;
};

struct NewArrayExpr : Expr {
    string           elemType;
    vector<string>   elemTypeArgs;
    unique_ptr<Expr> size;
};

struct StructLitExpr : Expr {
    string typeName;
    vector<unique_ptr<Expr>> values;
    vector<string>           fieldNames;
    bool                     viaNew{false};
};

struct IntrinsicExpr : Expr { string name; vector<unique_ptr<Expr>> args; };
struct AddrOfExpr    : Expr { unique_ptr<Expr> operand; bool isMut{false}; };
struct RegValueExpr  : Expr { uint16_t reg{0}; };       // codegen-internal: an already-computed register
struct DerefExpr     : Expr { unique_ptr<Expr> operand; };

struct CastExpr      : Expr { string targetType; unique_ptr<Expr> operand; };

struct AngleCastExpr : Expr { string targetType; unique_ptr<Expr> operand; };

struct SizeofExpr    : Expr { string typeName; };
struct CStringExpr   : Expr { string v; };

struct NullAssertExpr : Expr { unique_ptr<Expr> operand; };

// `await e` (only inside an `async` method)
struct AwaitExpr : Expr { unique_ptr<Expr> operand; };

struct AsExpr        : Expr { unique_ptr<Expr> operand; string targetType; };

struct NamespacedExpr : Expr {
    string ns;
    string member;
};

struct ExprStmt     : Stmt { unique_ptr<Expr> expr; };

struct VarStmt      : Stmt {
    string           name;
    string           typeAnnot;
    vector<string>   typeArgs;      // type arguments written on the declared type: Box<int> x
    unique_ptr<Expr> init;
    bool             isConst{false};
    bool             castInit{false};   // set by sema: a char value initialises a number (convert it)
    bool             isRef{false};      // `&T x = &place;` / `mut &T x = mut &place;`: a local reference (compile-time alias of the place)
    bool             isMutRef{false};
    bool             isConstexpr{false};
    bool             hasInit{true};     // false: `T x;` (the parser then stores a NullExpr placeholder as init)
};

struct BlockStmt    : Stmt { vector<unique_ptr<Stmt>> body; bool splice{false}; /* lowering: the statements belong to the enclosing block */ };

struct IfStmt       : Stmt {
    unique_ptr<Expr> cond;
    unique_ptr<Stmt> then_;
    unique_ptr<Stmt> else_;
    bool isConstexpr{false};
};

struct WhileStmt    : Stmt { unique_ptr<Expr> cond; unique_ptr<Stmt> body; };

struct ForStmt      : Stmt {
    unique_ptr<Stmt> init;
    unique_ptr<Expr> cond, incr;
    unique_ptr<Stmt> body;
};

struct BreakStmt    : Stmt {};
// `yield return e;` / `yield break;` (only inside a method whose body is a coroutine/iterator)
// Produced by the parser's lowering of `lock (e) { ... }` (see Parser::stmt): enter/leave the monitor of the object in
// the hidden local `var`.
struct LockOpStmt   : Stmt { string var; bool enter{true}; };
struct YieldStmt    : Stmt { unique_ptr<Expr> val; bool isBreak{false}; };
struct ContinueStmt : Stmt {};
struct ReturnStmt   : Stmt { unique_ptr<Expr> val; };
// Runs `onExit` whenever `body` is left (normal end, return, break, continue). Used by the lock statement.
struct ScopeExitStmt : Stmt {
    unique_ptr<Stmt> body;
    unique_ptr<Stmt> onExit;
};


struct FuncStmt : Stmt {
    struct Param {
        string name;
        string typeAnnot;
        vector<string> typeArgs;    // type arguments on the parameter type: Box<int> b
        bool   isConst{false};
        bool   isRef{false};       // `&T x`: readonly reference
        bool   isMutRef{false};    // `mut &T x`: mutable reference (copy-in / copy-out by the VM)
        bool   isThisParam{false};
        unique_ptr<Expr> defaultExpr;
    };
    string                   name;
    vector<Param>            params;
    string                   returnType;
    vector<string>           returnTypeArgs;   // Box<int> Make() -> {"int"}
    vector<unique_ptr<Stmt>> body;
    bool                     isMain{false};
    bool                     isConstexpr{false};
    vector<string>           typeConstraints;      // `where T : X`, parallel to typeParams
    bool                     isExtern{false};
    bool                     isNative{false};
    bool                     isAsync{false};       // `async` modifier: returns a Task / Task<T>
    bool                     isGenerator{false};   // body contains `yield`: returns an IEnumerator
    AttributeList             attrs;
    // Method-level generics: `T identity<T>(T v)`. Type arguments are erased
    // (same as class-level generics), so this is only used by sema to treat
    // T as a known type inside the method.
    vector<string>           typeParams;

    vector<string> paramNames() const {
        vector<string> r;
        for (auto& p : params) r.push_back(p.name);
        return r;
    }
};

struct LambdaExpr : Expr {
    vector<FuncStmt::Param>  params;
    unique_ptr<Expr>         exprBody;
    vector<unique_ptr<Stmt>> blockBody;
};

struct DelegateDeclStmt : Stmt {
    string        name;
    string        returnType;
    vector<FuncStmt::Param> params;
};

struct StructDeclStmt : Stmt {
    string name;
    struct Field { string name; string typeName; };
    vector<Field> fields;
};

struct PropertyDecl {
    string           name;
    string           typeName;
    bool             hasGet{false}, hasSet{false};
    bool             autoGet{false}, autoSet{false};
    vector<unique_ptr<Stmt>> getBody, setBody;
    string           backingField;
    unique_ptr<Expr> initializer;
};

struct ClassMember {
    enum class Kind { Field, Method, Property };
    Kind             kind;
    bool             isPublic{false};
    bool             isInternal{false};   // `internal`: visible to classes of the same package only (isPublic is also set so it is registered)
    bool             isStatic{false};
    bool             isOverride{false};
    bool             isAbstract{false};
    bool             isFinal{false};
    bool             isReadonly{false};
    bool             isConstexpr{false};
    bool             isNative{false};    // `native` modifier on a field / property (methods carry it on FuncStmt)
    AttributeList    attrs;

    string           fieldName;
    string           fieldType;
    vector<string>   fieldTypeArgs;   // Box<int> f; -> {"int"}
    unique_ptr<Expr> fieldInit;

    unique_ptr<FuncStmt> method;


    unique_ptr<PropertyDecl> property;
};

struct DtorDecl;
struct CtorDecl {
    bool                      isPublic{true};
    vector<FuncStmt::Param>   params;
    bool                      hasBaseCall{false};
    vector<unique_ptr<Expr>>  baseArgs;
    bool                      isDefault{false};
    bool                      isNative{false};
    vector<unique_ptr<Stmt>>  body;
    int                       line{0};
};

enum class ClassVisibility { Default, Public, Private, Protected, Internal };

struct ClassDeclStmt : Stmt {
    string               name;
    string               baseClass;
    vector<string>        interfaces;
    vector<string>        baseList;
    vector<vector<string>> baseListArgs;   // type arguments written on each base: Iterator<T> -> {"T"}
    vector<ClassMember>  members;
    vector<CtorDecl>     ctors;
    unique_ptr<DtorDecl> dtor;
    AttributeList        attrs;
    bool                  isAbstract{false};
    bool                  isSealed{false};
    bool                  isUnsafe{false};
    bool                  isStaticClass{false};
    bool                  isNative{false};
    bool                  isStruct{false};      // `struct`: a value type (copied on assignment, never null, no `new`)
    ClassVisibility       visibility{ClassVisibility::Default};
    vector<string>        typeParams;
    vector<string>        typeConstraints;
    string                ns;
    bool                     hasStaticInit{false};
    vector<unique_ptr<Stmt>> staticInitStmts;
    vector<int>              staticInitPos;      // parallel to staticInitStmts: number of members declared before that static block
};

struct InterfaceDeclStmt : Stmt {
    struct Method {
        string                   name;
        vector<FuncStmt::Param>  params;
        string                   returnType;
        vector<string>           returnTypeArgs;
        int                      line{0};
    };
    string          name;
    vector<string>  typeParams;
    vector<string>  baseInterfaces;
    vector<Method>  methods;
};

inline void resolveClassHierarchy(vector<unique_ptr<Stmt>>& stmts) {
    unordered_set<string> ifaceNames;
    for (auto& s : stmts)
        if (auto* iface = dynamic_cast<const InterfaceDeclStmt*>(s.get()))
            ifaceNames.insert(iface->name);

    for (auto& s : stmts) {
        auto* cls = dynamic_cast<ClassDeclStmt*>(s.get());
        if (!cls || cls->baseList.empty()) continue;
        for (auto& name : cls->baseList) {
            if (ifaceNames.count(name)) cls->interfaces.push_back(name);
            else if (cls->baseClass.empty()) cls->baseClass = name;
            else cls->interfaces.push_back(name);
        }
    }
}

struct ExtensionStmt : Stmt {
    string               targetType;
    vector<ClassMember>  methods;
};

struct ForRangeStmt : Stmt {
    string              var;
    string              varType;
    unique_ptr<Expr>    start;
    unique_ptr<Expr>    end;
    bool                inclusive;
    unique_ptr<Expr>    step;
    unique_ptr<Stmt>    body;
};

struct ForEachStmt : Stmt {
    string              var;
    string              varType;
    unique_ptr<Expr>    iterable;
    unique_ptr<Stmt>    body;
    unique_ptr<Stmt>    viaIterator;   // lowering: the same loop written with Iterator()/HasNext()/Next(); the backend uses it when the iterable is not an array
};

struct PrintStmt : Stmt { unique_ptr<Expr> val; };

struct PackageStmt : Stmt { string name; };

struct ImportStmt : Stmt { string ns; bool automatic{false}; };  // `automatic`: synthesized from `package ns;` (a package always imports its own siblings)  // `import a.b;` — a whole package (folder)

struct UseWildcardStmt : Stmt { string alias; };

struct EnumDeclStmt : Stmt {
    string name;
    bool   isPublic{false};
    bool   isNative{false};
    struct Enumerator {
        string  name;
        bool    hasValue{false};
        int64_t value{0};
    };
    vector<Enumerator> enumerators;
};

struct DtorDecl {
    bool                     isPublic{true};
    vector<unique_ptr<Stmt>> body;
    int                      line{0};
};



// ---- data-carrying enums (lowered to tagged generic classes by the parser; the registry drives `match` and variant calls)
struct GsDataEnum { string name; bool noDiscard{false}, generic{false}; struct V { string name; int payload; }; vector<V> variants; };
// Tuple arities whose generated class (Tuple2..Tuple4) has already been added to a program.
inline std::map<int, bool>& gsTupleEmitted() { static std::map<int, bool> m; return m; }
inline bool gsIsTupleType(const string& t) {                                  // TupleN, TupleN<..>, TupleN_..
    size_t i = 5;
    if (t.compare(0, 5, "Tuple") != 0) return false;
    while (i < t.size() && isdigit((unsigned char)t[i])) ++i;
    return i > 5 && (i == t.size() || t[i] == '_' || t[i] == '<');
}
inline std::map<string, GsDataEnum>& gsDataEnums() { static std::map<string, GsDataEnum> m; return m; }
inline std::map<string, vector<string>>& gsVariantOwners() { static std::map<string, vector<string>> m; return m; }   // variant name -> enums declaring it

// `match subject { Pattern => value, ... }`; removed by the lowering pass (gs_match_lower.h) before the typer
struct MatchExpr : Expr {
    unique_ptr<Expr> subject;
    struct Arm {
        string enumName;                 // `Result.Ok(v)` qualifier, empty when unqualified
        string variant;                  // empty for `_`
        vector<string> binds;            // bound payload names (`_` ignores one)
        bool wildcard{false};
        unique_ptr<Expr> value;          // `=> expr`
        vector<unique_ptr<Stmt>> block;  // `=> { ... }`
        bool isBlock{false};
        int line{0};
    };
    vector<Arm> arms;
};
