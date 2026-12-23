#pragma once
// Compile-time borrow checking (not a runtime feature). See gs_borrow_tracker.h for the rules.
#include "gs_ast.h"
struct Diagnostic;

namespace gsborrow {
// Reports GS0221-GS0227 into `out`. `structNames`: value types (copied on assignment, never aliased).
void check(const vector<unique_ptr<Stmt>>& stmts, const unordered_set<string>& structNames, vector<Diagnostic>& out);
// `mut &int h = mut &p.Health;` / `&int r = &x;` are compile-time aliases: every use of the name is replaced by the place.
void lowerRefLocals(vector<unique_ptr<Stmt>>& stmts, vector<Diagnostic>& out);
}
