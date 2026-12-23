#pragma once
// Deep copy of the AST with a type-rewrite hook. Every place that names a type (annotations, new/cast/as/sizeof, catch,
// base lists, return types, ...) is passed through `rw`, so the same walker serves monomorphization (T -> int) and
// use-site rewriting (Box<int> -> Box_int). Sema-recorded fields (Expr::sty) are not copied.
#include "gs_ast.h"
#include "gs_typeref.h"
#include <functional>

class AstCloner {
public:
    using Rewrite = std::function<void(TypeRef&)>;
    explicit AstCloner(Rewrite rw = nullptr) : rw_(std::move(rw)) {}
    // optional statement hook (the `match` lowering): returns the replacement for a statement, or null to clone it normally
    std::function<unique_ptr<Stmt>(const Stmt*, const AstCloner&)> stmtHook;
    std::function<unique_ptr<Expr>(const Expr*, const AstCloner&)> exprHook;   // same for expressions (explicit generic calls)

    // -- type references -------------------------------------------------------------------------------------
    void ty(string& s) const {                       // canonical string
        if (!rw_ || s.empty()) return;
        TypeRef r = TypeRef::parse(s); rw_(r); s = r.str();
    }
    void ty(string& name, vector<string>& args) const {   // name (+suffix) and separate args
        if (!rw_ || name.empty()) return;
        TypeRef r = TypeRef::parse(name); r.args = args; rw_(r);
        name = r.base + r.suffix; args = r.args;
    }
    void tys(vector<string>& v) const { for (auto& s : v) ty(s); }

    // -- expressions -----------------------------------------------------------------------------------------
    unique_ptr<Expr> expr(const Expr* e) const {
        if (!e) return nullptr;
        if (exprHook) if (auto h = exprHook(e, *this)) { h->line = e->line; h->col = e->col; return h; }
        if (dynamic_cast<const MatchExpr*>(e)) throw runtime_error("line " + to_string(e->line) + ": `match` can be a statement, a variable initializer, a `return` value or the right side of `=`; assign it to a variable first");
        unique_ptr<Expr> out = expr_(e);
        if (!out) throw runtime_error("AstCloner: unhandled expression node");
        out->line = e->line; out->col = e->col;
        return out;
    }
    vector<unique_ptr<Expr>> exprs(const vector<unique_ptr<Expr>>& v) const {
        vector<unique_ptr<Expr>> r; r.reserve(v.size()); for (auto& e : v) r.push_back(expr(e.get())); return r;
    }

    // -- statements ------------------------------------------------------------------------------------------
    unique_ptr<Stmt> stmt(const Stmt* s) const {
        if (!s) return nullptr;
        if (stmtHook) if (auto h = stmtHook(s, *this)) { h->line = s->line; h->col = s->col; return h; }
        unique_ptr<Stmt> out = stmt_(s);
        if (!out) throw runtime_error("AstCloner: unhandled statement node");
        out->line = s->line; out->col = s->col;
        return out;
    }
    vector<unique_ptr<Stmt>> stmts(const vector<unique_ptr<Stmt>>& v) const {
        vector<unique_ptr<Stmt>> r; r.reserve(v.size());
        for (auto& s : v) {
            auto c = stmt(s.get());
            if (auto* b = dynamic_cast<BlockStmt*>(c.get())) if (b->splice) { for (auto& x : b->body) r.push_back(std::move(x)); continue; }
            r.push_back(std::move(c));
        }
        return r;
    }

    FuncStmt::Param param(const FuncStmt::Param& p) const {
        FuncStmt::Param q;
        q.name = p.name; q.typeAnnot = p.typeAnnot; q.typeArgs = p.typeArgs; q.isConst = p.isConst; q.isRef = p.isRef;
        q.isMutRef = p.isMutRef; q.isThisParam = p.isThisParam; q.defaultExpr = expr(p.defaultExpr.get());
        ty(q.typeAnnot, q.typeArgs);
        return q;
    }
    vector<FuncStmt::Param> params(const vector<FuncStmt::Param>& v) const {
        vector<FuncStmt::Param> r; for (auto& p : v) r.push_back(param(p)); return r;
    }
    unique_ptr<FuncStmt> func(const FuncStmt& f) const {
        auto n = make_unique<FuncStmt>();
        n->line = f.line; n->col = f.col;
        n->name = f.name; n->params = params(f.params); n->returnType = f.returnType; n->returnTypeArgs = f.returnTypeArgs;
        n->body = stmts(f.body); n->isConstexpr = f.isConstexpr; n->typeConstraints = f.typeConstraints; n->isMain = f.isMain; n->isExtern = f.isExtern; n->isNative = f.isNative;
        n->isAsync = f.isAsync; n->isGenerator = f.isGenerator; n->attrs = f.attrs;
        n->typeParams = f.typeParams;
        ty(n->returnType, n->returnTypeArgs);
        return n;
    }
    ClassMember member(const ClassMember& m) const {
        ClassMember n;
        n.kind = m.kind; n.isPublic = m.isPublic; n.isInternal = m.isInternal; n.isStatic = m.isStatic;
        n.isOverride = m.isOverride; n.isAbstract = m.isAbstract; n.isFinal = m.isFinal; n.isReadonly = m.isReadonly; n.isConstexpr = m.isConstexpr;
        n.isNative = m.isNative; n.attrs = m.attrs;
        n.fieldName = m.fieldName; n.fieldType = m.fieldType; n.fieldTypeArgs = m.fieldTypeArgs;
        ty(n.fieldType, n.fieldTypeArgs);
        n.fieldInit = expr(m.fieldInit.get());
        if (m.method) n.method = func(*m.method);
        if (m.property) {
            auto p = make_unique<PropertyDecl>(); const PropertyDecl& s = *m.property;
            p->name = s.name; p->typeName = s.typeName; p->hasGet = s.hasGet; p->hasSet = s.hasSet;
            p->autoGet = s.autoGet; p->autoSet = s.autoSet; p->backingField = s.backingField;
            p->getBody = stmts(s.getBody); p->setBody = stmts(s.setBody); p->initializer = expr(s.initializer.get());
            ty(p->typeName);
            n.property = move(p);
        }
        return n;
    }
    CtorDecl ctor(const CtorDecl& c) const {
        CtorDecl n;
        n.isPublic = c.isPublic; n.params = params(c.params); n.hasBaseCall = c.hasBaseCall; n.baseArgs = exprs(c.baseArgs);
        n.isDefault = c.isDefault; n.isNative = c.isNative; n.body = stmts(c.body); n.line = c.line;
        return n;
    }
    unique_ptr<ClassDeclStmt> classDecl(const ClassDeclStmt& c) const {
        auto n = make_unique<ClassDeclStmt>();
        n->line = c.line; n->col = c.col;
        n->name = c.name; n->baseClass = c.baseClass; n->interfaces = c.interfaces; n->baseList = c.baseList;
        n->baseListArgs = c.baseListArgs; n->attrs = c.attrs;
        n->isAbstract = c.isAbstract; n->isSealed = c.isSealed; n->isUnsafe = c.isUnsafe; n->isStaticClass = c.isStaticClass;
        n->isNative = c.isNative; n->isStruct = c.isStruct; n->visibility = c.visibility;
        n->typeParams = c.typeParams; n->typeConstraints = c.typeConstraints; n->ns = c.ns;
        n->hasStaticInit = c.hasStaticInit; n->staticInitStmts = stmts(c.staticInitStmts); n->staticInitPos = c.staticInitPos;
        for (auto& m : c.members) n->members.push_back(member(m));
        for (auto& k : c.ctors) n->ctors.push_back(ctor(k));
        if (c.dtor) { n->dtor = make_unique<DtorDecl>(); n->dtor->isPublic = c.dtor->isPublic; n->dtor->line = c.dtor->line; n->dtor->body = stmts(c.dtor->body); }
        ty(n->baseClass); tys(n->interfaces);
        for (size_t i = 0; i < n->baseList.size(); ++i) {
            if (i < n->baseListArgs.size()) ty(n->baseList[i], n->baseListArgs[i]); else ty(n->baseList[i]);
        }
        return n;
    }

private:
    Rewrite rw_;

    unique_ptr<Expr> expr_(const Expr* e) const {
        if (auto* x = dynamic_cast<const NumExpr*>(e))      { auto n = make_unique<NumExpr>(); n->v = x->v; n->isFloatLiteral = x->isFloatLiteral; n->isChar = x->isChar; n->wide = x->wide; n->exact = x->exact; return n; }
        if (auto* x = dynamic_cast<const StrExpr*>(e))      { auto n = make_unique<StrExpr>(); n->v = x->v; return n; }
        if (auto* x = dynamic_cast<const RawStrExpr*>(e))   { auto n = make_unique<RawStrExpr>(); n->v = x->v; return n; }
        if (auto* x = dynamic_cast<const BoolExpr*>(e))     { auto n = make_unique<BoolExpr>(); n->v = x->v; return n; }
        if (dynamic_cast<const NullExpr*>(e))               return make_unique<NullExpr>();
        if (auto* x = dynamic_cast<const NullptrExpr*>(e))  { auto n = make_unique<NullptrExpr>(); n->ptrType = x->ptrType; ty(n->ptrType); return n; }
        if (auto* x = dynamic_cast<const VarExpr*>(e))      { auto n = make_unique<VarExpr>(); n->name = x->name; return n; }
        if (dynamic_cast<const ThisExpr*>(e))               return make_unique<ThisExpr>();
        if (auto* x = dynamic_cast<const TernaryExpr*>(e))  { auto n = make_unique<TernaryExpr>(); n->cond = expr(x->cond.get()); n->thenExpr = expr(x->thenExpr.get()); n->elseExpr = expr(x->elseExpr.get()); return n; }
        if (auto* x = dynamic_cast<const UnaryExpr*>(e))    { auto n = make_unique<UnaryExpr>(); n->op = x->op; n->right = expr(x->right.get()); return n; }
        if (auto* x = dynamic_cast<const BinaryExpr*>(e))   { auto n = make_unique<BinaryExpr>(); n->op = x->op; n->l = expr(x->l.get()); n->r = expr(x->r.get()); return n; }
        if (auto* x = dynamic_cast<const AssignExpr*>(e))   { auto n = make_unique<AssignExpr>(); n->op = x->op; n->target = expr(x->target.get()); n->val = expr(x->val.get()); n->castTo = x->castTo; return n; }
        if (auto* x = dynamic_cast<const PostfixExpr*>(e))  { auto n = make_unique<PostfixExpr>(); n->op = x->op; n->target = expr(x->target.get()); return n; }
        if (auto* x = dynamic_cast<const CallExpr*>(e))     {
            auto n = make_unique<CallExpr>(); n->callee = expr(x->callee.get()); n->args = exprs(x->args); n->argNames = x->argNames;
            n->typeArgs = x->typeArgs; n->typeArgLine = x->typeArgLine; n->typeArgCol = x->typeArgCol; tys(n->typeArgs); return n; }
        if (auto* x = dynamic_cast<const FieldExpr*>(e))    { auto n = make_unique<FieldExpr>(); n->obj = expr(x->obj.get()); n->field = x->field; n->isSafeNav = x->isSafeNav; n->nameCol = x->nameCol; return n; }
        if (auto* x = dynamic_cast<const NullCoalesceExpr*>(e)) {
            auto n = make_unique<NullCoalesceExpr>(); n->chain = expr(x->chain.get()); n->fallbackExpr = expr(x->fallbackExpr.get());
            n->fallbackBlock = stmts(x->fallbackBlock); n->fallbackIsBlock = x->fallbackIsBlock; return n; }
        if (auto* x = dynamic_cast<const IndexExpr*>(e))    { auto n = make_unique<IndexExpr>(); n->arr = expr(x->arr.get()); n->idx = expr(x->idx.get()); return n; }
        if (auto* x = dynamic_cast<const ArrLitExpr*>(e))   { auto n = make_unique<ArrLitExpr>(); n->elems = exprs(x->elems); return n; }
        if (auto* x = dynamic_cast<const TupleLitExpr*>(e)) { auto n = make_unique<TupleLitExpr>(); n->elems = exprs(x->elems); return n; }
        if (auto* x = dynamic_cast<const DictLitExpr*>(e))  { auto n = make_unique<DictLitExpr>(); n->keys = exprs(x->keys); n->values = exprs(x->values); return n; }
        if (auto* x = dynamic_cast<const NewExpr*>(e))      {
            auto n = make_unique<NewExpr>(); n->typeName = x->typeName; n->args = exprs(x->args); n->argNames = x->argNames;
            n->typeArgs = x->typeArgs; ty(n->typeName, n->typeArgs); return n; }
        if (auto* x = dynamic_cast<const NewArrayExpr*>(e)) {
            auto n = make_unique<NewArrayExpr>(); n->elemType = x->elemType; n->elemTypeArgs = x->elemTypeArgs; n->size = expr(x->size.get());
            ty(n->elemType, n->elemTypeArgs); return n; }
        if (auto* x = dynamic_cast<const StructLitExpr*>(e)){
            auto n = make_unique<StructLitExpr>(); n->typeName = x->typeName; n->values = exprs(x->values); n->fieldNames = x->fieldNames;
            n->viaNew = x->viaNew; ty(n->typeName); return n; }
        if (auto* x = dynamic_cast<const IntrinsicExpr*>(e)){ auto n = make_unique<IntrinsicExpr>(); n->name = x->name; n->args = exprs(x->args); return n; }
        if (auto* x = dynamic_cast<const AddrOfExpr*>(e))   { auto n = make_unique<AddrOfExpr>(); n->operand = expr(x->operand.get()); n->isMut = x->isMut; return n; }
        if (auto* x = dynamic_cast<const RegValueExpr*>(e)) { auto n = make_unique<RegValueExpr>(); n->reg = x->reg; return n; }
        if (auto* x = dynamic_cast<const DerefExpr*>(e))    { auto n = make_unique<DerefExpr>(); n->operand = expr(x->operand.get()); return n; }
        if (auto* x = dynamic_cast<const CastExpr*>(e))     { auto n = make_unique<CastExpr>(); n->targetType = x->targetType; n->operand = expr(x->operand.get()); ty(n->targetType); return n; }
        if (auto* x = dynamic_cast<const AngleCastExpr*>(e)){ auto n = make_unique<AngleCastExpr>(); n->targetType = x->targetType; n->operand = expr(x->operand.get()); ty(n->targetType); return n; }
        if (auto* x = dynamic_cast<const SizeofExpr*>(e))   { auto n = make_unique<SizeofExpr>(); n->typeName = x->typeName; ty(n->typeName); return n; }
        if (auto* x = dynamic_cast<const CStringExpr*>(e))  { auto n = make_unique<CStringExpr>(); n->v = x->v; return n; }
        if (auto* x = dynamic_cast<const NullAssertExpr*>(e)){ auto n = make_unique<NullAssertExpr>(); n->operand = expr(x->operand.get()); return n; }
        if (auto* x = dynamic_cast<const AwaitExpr*>(e))    { auto n = make_unique<AwaitExpr>(); n->operand = expr(x->operand.get()); return n; }
        if (auto* x = dynamic_cast<const AsExpr*>(e))       { auto n = make_unique<AsExpr>(); n->operand = expr(x->operand.get()); n->targetType = x->targetType; ty(n->targetType); return n; }
        if (auto* x = dynamic_cast<const NamespacedExpr*>(e)){ auto n = make_unique<NamespacedExpr>(); n->ns = x->ns; n->member = x->member; return n; }
        if (auto* x = dynamic_cast<const LambdaExpr*>(e))   { auto n = make_unique<LambdaExpr>(); n->params = params(x->params); n->exprBody = expr(x->exprBody.get()); n->blockBody = stmts(x->blockBody); return n; }
        return nullptr;
    }

    unique_ptr<Stmt> stmt_(const Stmt* s) const {
        if (auto* x = dynamic_cast<const ExprStmt*>(s))     { auto n = make_unique<ExprStmt>(); n->expr = expr(x->expr.get()); return n; }
        if (auto* x = dynamic_cast<const VarStmt*>(s))      {
            auto n = make_unique<VarStmt>(); n->isConstexpr = x->isConstexpr; n->name = x->name; n->typeAnnot = x->typeAnnot; n->typeArgs = x->typeArgs; n->init = expr(x->init.get());
            n->isConst = x->isConst; n->castInit = x->castInit; n->isRef = x->isRef; n->isMutRef = x->isMutRef; n->hasInit = x->hasInit;
            ty(n->typeAnnot, n->typeArgs); return n; }
        if (auto* x = dynamic_cast<const BlockStmt*>(s))    { auto n = make_unique<BlockStmt>(); n->body = stmts(x->body); return n; }
        if (auto* x = dynamic_cast<const IfStmt*>(s))       { auto n = make_unique<IfStmt>(); n->cond = expr(x->cond.get()); n->then_ = stmt(x->then_.get()); n->else_ = stmt(x->else_.get()); n->isConstexpr = x->isConstexpr; return n; }
        if (auto* x = dynamic_cast<const WhileStmt*>(s))    { auto n = make_unique<WhileStmt>(); n->cond = expr(x->cond.get()); n->body = stmt(x->body.get()); return n; }
        if (auto* x = dynamic_cast<const ForStmt*>(s))      { auto n = make_unique<ForStmt>(); n->init = stmt(x->init.get()); n->cond = expr(x->cond.get()); n->incr = expr(x->incr.get()); n->body = stmt(x->body.get()); return n; }
        if (dynamic_cast<const BreakStmt*>(s))              return make_unique<BreakStmt>();
        if (dynamic_cast<const ContinueStmt*>(s))           return make_unique<ContinueStmt>();
        if (auto* x = dynamic_cast<const LockOpStmt*>(s))   { auto n = make_unique<LockOpStmt>(); n->var = x->var; n->enter = x->enter; return n; }
        if (auto* x = dynamic_cast<const YieldStmt*>(s))    { auto n = make_unique<YieldStmt>(); n->val = expr(x->val.get()); n->isBreak = x->isBreak; return n; }
        if (auto* x = dynamic_cast<const ReturnStmt*>(s))   { auto n = make_unique<ReturnStmt>(); n->val = expr(x->val.get()); return n; }
        if (auto* x = dynamic_cast<const ScopeExitStmt*>(s)) { auto n = make_unique<ScopeExitStmt>(); n->body = stmt(x->body.get()); n->onExit = stmt(x->onExit.get()); return n; }
        if (auto* x = dynamic_cast<const FuncStmt*>(s))     return func(*x);
        if (auto* x = dynamic_cast<const ClassDeclStmt*>(s))return classDecl(*x);
        if (auto* x = dynamic_cast<const DelegateDeclStmt*>(s)) { auto n = make_unique<DelegateDeclStmt>(); n->name = x->name; n->returnType = x->returnType; n->params = params(x->params); ty(n->returnType); return n; }
        if (auto* x = dynamic_cast<const StructDeclStmt*>(s)) { auto n = make_unique<StructDeclStmt>(); n->name = x->name; n->fields = x->fields; for (auto& f : n->fields) ty(f.typeName); return n; }
        if (auto* x = dynamic_cast<const InterfaceDeclStmt*>(s)) {
            auto n = make_unique<InterfaceDeclStmt>(); n->name = x->name; n->typeParams = x->typeParams; n->baseInterfaces = x->baseInterfaces;
            for (auto& m : x->methods) { InterfaceDeclStmt::Method k; k.name = m.name; k.params = params(m.params); k.returnType = m.returnType; k.returnTypeArgs = m.returnTypeArgs; k.line = m.line; ty(k.returnType, k.returnTypeArgs); n->methods.push_back(move(k)); }
            tys(n->baseInterfaces); return n; }
        if (auto* x = dynamic_cast<const ExtensionStmt*>(s)){ auto n = make_unique<ExtensionStmt>(); n->targetType = x->targetType; for (auto& m : x->methods) n->methods.push_back(member(m)); ty(n->targetType); return n; }
        if (auto* x = dynamic_cast<const ForRangeStmt*>(s)) {
            auto n = make_unique<ForRangeStmt>(); n->var = x->var; n->varType = x->varType; n->start = expr(x->start.get()); n->end = expr(x->end.get());
            n->inclusive = x->inclusive; n->step = expr(x->step.get()); n->body = stmt(x->body.get()); ty(n->varType); return n; }
        if (auto* x = dynamic_cast<const ForEachStmt*>(s))  {
            auto n = make_unique<ForEachStmt>(); n->var = x->var; n->varType = x->varType; n->iterable = expr(x->iterable.get()); n->body = stmt(x->body.get()); n->viaIterator = stmt(x->viaIterator.get()); ty(n->varType); return n; }
        if (auto* x = dynamic_cast<const PrintStmt*>(s))    { auto n = make_unique<PrintStmt>(); n->val = expr(x->val.get()); return n; }
        if (auto* x = dynamic_cast<const PackageStmt*>(s))  { auto n = make_unique<PackageStmt>(); n->name = x->name; return n; }
        if (auto* x = dynamic_cast<const ImportStmt*>(s))   { auto n = make_unique<ImportStmt>(); n->ns = x->ns; n->automatic = x->automatic; return n; }
        if (auto* x = dynamic_cast<const UseWildcardStmt*>(s)) { auto n = make_unique<UseWildcardStmt>(); n->alias = x->alias; return n; }
        if (auto* x = dynamic_cast<const EnumDeclStmt*>(s)) { auto n = make_unique<EnumDeclStmt>(); n->name = x->name; n->isPublic = x->isPublic; n->isNative = x->isNative; n->enumerators = x->enumerators; return n; }
        return nullptr;
    }
};
