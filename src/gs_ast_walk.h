#pragma once
// Generic AST traversal helpers shared by the static passes (borrow checker, null checker, reference lowering).
#include "gs_ast.h"
#include <functional>

namespace gsast {
using ExprFn = std::function<void(unique_ptr<Expr>&)>;
using StmtFn = std::function<void(unique_ptr<Stmt>&)>;

// Calls fe / fs for every DIRECT child expression / statement slot of e, in evaluation order.
inline void children(Expr* e, const ExprFn& fe, const StmtFn& fs) {
    auto E = [&](unique_ptr<Expr>& p) { if (p) fe(p); };
    auto L = [&](vector<unique_ptr<Expr>>& v) { for (auto& p : v) if (p) fe(p); };
    auto S = [&](vector<unique_ptr<Stmt>>& v) { for (auto& p : v) if (p) fs(p); };
    if      (auto* x = dynamic_cast<TernaryExpr*>(e))   { E(x->cond); E(x->thenExpr); E(x->elseExpr); }
    else if (auto* x = dynamic_cast<UnaryExpr*>(e))     { E(x->right); }
    else if (auto* x = dynamic_cast<BinaryExpr*>(e))    { E(x->l); E(x->r); }
    else if (auto* x = dynamic_cast<AssignExpr*>(e))    { E(x->val); E(x->target); }
    else if (auto* x = dynamic_cast<PostfixExpr*>(e))   { E(x->target); }
    else if (auto* x = dynamic_cast<CallExpr*>(e))      { E(x->callee); L(x->args); }
    else if (auto* x = dynamic_cast<FieldExpr*>(e))     { E(x->obj); }
    else if (auto* x = dynamic_cast<NullCoalesceExpr*>(e)) { E(x->chain); E(x->fallbackExpr); S(x->fallbackBlock); }
    else if (auto* x = dynamic_cast<IndexExpr*>(e))     { E(x->arr); E(x->idx); }
    else if (auto* x = dynamic_cast<ArrLitExpr*>(e))    { L(x->elems); }
    else if (auto* x = dynamic_cast<TupleLitExpr*>(e))  { L(x->elems); }
    else if (auto* x = dynamic_cast<DictLitExpr*>(e))   { L(x->keys); L(x->values); }
    else if (auto* x = dynamic_cast<NewExpr*>(e))       { L(x->args); }
    else if (auto* x = dynamic_cast<NewArrayExpr*>(e))  { E(x->size); }
    else if (auto* x = dynamic_cast<StructLitExpr*>(e)) { L(x->values); }
    else if (auto* x = dynamic_cast<IntrinsicExpr*>(e)) { L(x->args); }
    else if (auto* x = dynamic_cast<AddrOfExpr*>(e))    { E(x->operand); }
    else if (auto* x = dynamic_cast<DerefExpr*>(e))     { E(x->operand); }
    else if (auto* x = dynamic_cast<CastExpr*>(e))      { E(x->operand); }
    else if (auto* x = dynamic_cast<AngleCastExpr*>(e)) { E(x->operand); }
    else if (auto* x = dynamic_cast<NullAssertExpr*>(e)) { E(x->operand); }
    else if (auto* x = dynamic_cast<AwaitExpr*>(e))     { E(x->operand); }
    else if (auto* x = dynamic_cast<AsExpr*>(e))        { E(x->operand); }
    else if (auto* x = dynamic_cast<LambdaExpr*>(e))    { E(x->exprBody); S(x->blockBody); }
}

inline void children(Stmt* s, const ExprFn& fe, const StmtFn& fs) {
    auto E = [&](unique_ptr<Expr>& p) { if (p) fe(p); };
    auto S1 = [&](unique_ptr<Stmt>& p) { if (p) fs(p); };
    if      (auto* x = dynamic_cast<ExprStmt*>(s))    { E(x->expr); }
    else if (auto* x = dynamic_cast<VarStmt*>(s))     { E(x->init); }
    else if (auto* x = dynamic_cast<BlockStmt*>(s))   { for (auto& p : x->body) S1(p); }
    else if (auto* x = dynamic_cast<IfStmt*>(s))      { E(x->cond); S1(x->then_); S1(x->else_); }
    else if (auto* x = dynamic_cast<WhileStmt*>(s))   { E(x->cond); S1(x->body); }
    else if (auto* x = dynamic_cast<ForStmt*>(s))     { S1(x->init); E(x->cond); E(x->incr); S1(x->body); }
    else if (auto* x = dynamic_cast<YieldStmt*>(s))   { E(x->val); }
    else if (auto* x = dynamic_cast<ReturnStmt*>(s))  { E(x->val); }
    else if (auto* x = dynamic_cast<PrintStmt*>(s))   { E(x->val); }
    else if (auto* x = dynamic_cast<ScopeExitStmt*>(s)) { S1(x->body); S1(x->onExit); }
    else if (auto* x = dynamic_cast<ForRangeStmt*>(s)) { E(x->start); E(x->end); E(x->step); S1(x->body); }
    else if (auto* x = dynamic_cast<ForEachStmt*>(s))  { E(x->iterable); S1(x->body); }
}

// One executable unit: a function / method / constructor / accessor body (or the loose top-level statements).
struct Unit {
    string cls, name, retType;
    vector<FuncStmt::Param>* params{nullptr};
    vector<unique_ptr<Stmt>>* body{nullptr};
    bool isStatic{false}, isCtor{false}, topLevel{false};
    ClassDeclStmt* classDecl{nullptr};
};

inline void forEachUnit(vector<unique_ptr<Stmt>>& stmts, const std::function<void(Unit&)>& f) {
    auto fromMember = [&](ClassDeclStmt* c, ClassMember& m) {
        if (m.kind == ClassMember::Kind::Method && m.method) {
            Unit u; u.cls = c->name; u.name = m.method->name; u.retType = m.method->returnType;
            u.params = &m.method->params; u.body = &m.method->body; u.isStatic = m.isStatic; u.classDecl = c; f(u);
        } else if (m.kind == ClassMember::Kind::Property && m.property) {
            if (m.property->hasGet) { Unit u; u.cls = c->name; u.name = m.property->name + ".get"; u.body = &m.property->getBody; u.isStatic = m.isStatic; u.classDecl = c; f(u); }
            if (m.property->hasSet) { Unit u; u.cls = c->name; u.name = m.property->name + ".set"; u.body = &m.property->setBody; u.isStatic = m.isStatic; u.classDecl = c; f(u); }
        }
    };
    bool loose = false;
    for (auto& s : stmts) {
        if (auto* fn = dynamic_cast<FuncStmt*>(s.get())) {
            Unit u; u.name = fn->name; u.retType = fn->returnType; u.params = &fn->params; u.body = &fn->body; u.isStatic = true; f(u);
        } else if (auto* c = dynamic_cast<ClassDeclStmt*>(s.get())) {
            for (auto& m : c->members) fromMember(c, m);
            for (auto& ct : c->ctors) { Unit u; u.cls = c->name; u.name = c->name + "::<ctor>"; u.params = &ct.params; u.body = &ct.body; u.isCtor = true; u.classDecl = c; f(u); }
            if (c->dtor) { Unit u; u.cls = c->name; u.name = c->name + "::<dtor>"; u.body = &c->dtor->body; u.classDecl = c; f(u); }
            if (c->hasStaticInit) { Unit u; u.cls = c->name; u.name = c->name + "::<static>"; u.body = &c->staticInitStmts; u.isStatic = true; u.classDecl = c; f(u); }
        } else if (auto* ex = dynamic_cast<ExtensionStmt*>(s.get())) {
            for (auto& m : ex->methods) if (m.method) {
                Unit u; u.cls = ex->targetType; u.name = m.method->name; u.params = &m.method->params; u.body = &m.method->body; u.isStatic = true; f(u);
            }
        } else if (dynamic_cast<StructDeclStmt*>(s.get()) || dynamic_cast<InterfaceDeclStmt*>(s.get()) || dynamic_cast<EnumDeclStmt*>(s.get())
                   || dynamic_cast<PackageStmt*>(s.get()) || dynamic_cast<ImportStmt*>(s.get()) || dynamic_cast<UseWildcardStmt*>(s.get())
                   || dynamic_cast<DelegateDeclStmt*>(s.get())) {
        } else loose = true;
    }
    if (loose) { Unit u; u.name = "<top>"; u.body = &stmts; u.topLevel = true; u.isStatic = true; f(u); }
}
} // namespace gsast
