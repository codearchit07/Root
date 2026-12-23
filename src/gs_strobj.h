#pragma once
// A garbage-collected string for the typed VM: Value{type=VT::String, obj=StrObj*}. Strings are immutable, so a Value copy just
// shares the object; the collector frees it once no frame slot, pool entry or heap object refers to it any more.
#include "gs_types.h"

struct StrObj : GCObject {
    string s;
    explicit StrObj(string v) : s(move(v)) {}
    size_t gcSize() const override { return sizeof(StrObj) + s.capacity(); }
};
