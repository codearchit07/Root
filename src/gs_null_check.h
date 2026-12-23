#pragma once
// Compile-time null checking: a member access, call or index on a value that may be null is an error (GS0240)
// unless it is written null-safely (`x?.m`, `x!.m`, `x ?? y`), guarded by a null check (`if (x != null)`, `x != null && x.m`,
// early `return`/`throw` on null) or placed inside a `try` block. Not a runtime feature.
#include "gs_ast.h"
struct Diagnostic;
namespace gsnull {
void check(const vector<unique_ptr<Stmt>>& stmts, vector<Diagnostic>& out);
}
