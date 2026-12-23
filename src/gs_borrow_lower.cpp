#include "gs_lexer.h"
#include "gs_parser.h"
#include "gs_sema.h"
#include "gs_borrow_check.h"
#include "gs_ast_walk.h"

namespace gsborrow {
namespace {

// copy of a simple place expression (variable / this / field chain / element with a literal or variable index)
unique_ptr<Expr> clonePlace(const Expr* e, int line, int col) {
    unique_ptr<Expr> out;
    if (auto* v = dynamic_cast<const VarExpr*>(e)) { auto c = make_unique<VarExpr>(); c->name = v->name; out = std::move(c); }
    else if (dynamic_cast<const ThisExpr*>(e)) out = make_unique<ThisExpr>();
    else if (auto* n = dynamic_cast<const NumExpr*>(e)) { auto c = make_unique<NumExpr>(); c->v = n->v; c->isFloatLiteral = n->isFloatLiteral; out = std::move(c); }
    else if (auto* f = dynamic_cast<const FieldExpr*>(e)) {
        auto o = clonePlace(f->obj.get(), line, col); if (!o) return nullptr;
        auto c = make_unique<FieldExpr>(); c->obj = std::move(o); c->field = f->field; c->isSafeNav = f->isSafeNav; c->nameCol = f->nameCol; out = std::move(c);
    } else if (auto* i = dynamic_cast<const IndexExpr*>(e)) {
        auto a = clonePlace(i->arr.get(), line, col), x = clonePlace(i->idx.get(), line, col);
        if (!a || !x) return nullptr;
        auto c = make_unique<IndexExpr>(); c->arr = std::move(a); c->idx = std::move(x); out = std::move(c);
    } else return nullptr;
    out->line = line; out->col = col;
    return out;
}

class Lowerer {
    vector<Diagnostic>& out_;
    vector<unordered_map<string, const Expr*>> scopes_;          // name -> place (nullptr: shadowed by an ordinary variable)
    vector<vector<unique_ptr<Expr>>> owned_;                     // keeps the alias places alive per scope
    const Expr* find(const string& n) const {
        for (int i = (int)scopes_.size() - 1; i >= 0; --i) { auto it = scopes_[i].find(n); if (it != scopes_[i].end()) return it->second; }
        return nullptr;
    }
    void push() { scopes_.emplace_back(); owned_.emplace_back(); }
    void pop()  { scopes_.pop_back(); owned_.pop_back(); }
    void shadow(const string& n) { scopes_.back()[n] = nullptr; }

    void subst(unique_ptr<Expr>& slot) {
        if (!slot) return;
        if (auto* v = dynamic_cast<VarExpr*>(slot.get())) {
            if (const Expr* place = find(v->name)) { auto c = clonePlace(place, v->line, v->col); if (c) slot = std::move(c); }
            return;
        }
        if (auto* l = dynamic_cast<LambdaExpr*>(slot.get())) {
            push(); for (auto& p : l->params) shadow(p.name);
            subst(l->exprBody); list(l->blockBody); pop(); return;
        }
        gsast::children(slot.get(), [&](unique_ptr<Expr>& c) { subst(c); }, [&](unique_ptr<Stmt>& s) { stmtSlot(s); });
    }

    void list(vector<unique_ptr<Stmt>>& v) { for (auto& s : v) stmtSlot(s); }

    void stmtSlot(unique_ptr<Stmt>& s) {
        if (!s) return;
        if (auto* vs = dynamic_cast<VarStmt*>(s.get())) {
            subst(vs->init);
            if (vs->isRef) {
                auto* ad = dynamic_cast<AddrOfExpr*>(vs->init.get());
                unique_ptr<Expr> place = ad ? clonePlace(ad->operand.get(), ad->line, ad->col) : nullptr;
                if (!place) {
                    Diagnostic d{DiagLevel::Error, vs->line, "A reference must borrow a variable, a field or an array element"};
                    d.code = "GS0230"; d.col = ad ? ad->col : vs->col; d.spanLen = 1;
                    d.hint = "Bind it to a simple place such as  mut &player.Health  or  &items[i]; the right-hand side may not contain calls.";
                    out_.push_back(std::move(d));
                    shadow(vs->name);
                } else {
                    scopes_.back()[vs->name] = place.get();
                    owned_.back().push_back(std::move(place));
                }
                auto b = make_unique<BlockStmt>(); b->line = vs->line; b->col = vs->col;    // the declaration itself generates no code
                s = std::move(b);
                return;
            }
            shadow(vs->name);
            return;
        }
        if (auto* b = dynamic_cast<BlockStmt*>(s.get())) { push(); list(b->body); pop(); return; }
        if (auto* f = dynamic_cast<ForStmt*>(s.get())) { push(); stmtSlot(f->init); subst(f->cond); subst(f->incr); stmtSlot(f->body); pop(); return; }
        if (auto* f = dynamic_cast<ForRangeStmt*>(s.get())) { subst(f->start); subst(f->end); subst(f->step); push(); shadow(f->var); stmtSlot(f->body); pop(); return; }
        if (auto* f = dynamic_cast<ForEachStmt*>(s.get())) { subst(f->iterable); push(); shadow(f->var); stmtSlot(f->body); pop(); return; }
        gsast::children(s.get(), [&](unique_ptr<Expr>& c) { subst(c); }, [&](unique_ptr<Stmt>& c) { stmtSlot(c); });
    }
public:
    explicit Lowerer(vector<Diagnostic>& out) : out_(out) {}
    void unit(gsast::Unit& u) {
        if (!u.body) return;
        scopes_.clear(); owned_.clear(); push();
        if (u.params) for (auto& p : *u.params) shadow(p.name);
        list(*u.body);
        pop();
    }
};
} // namespace

void lowerRefLocals(vector<unique_ptr<Stmt>>& stmts, vector<Diagnostic>& out) {
    Lowerer l(out);
    gsast::forEachUnit(stmts, [&](gsast::Unit& u) { l.unit(u); });
}
} // namespace gsborrow
