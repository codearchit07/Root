#pragma once
// Borrow tracker: static (compile-time) object management. It follows OBJECTS, not variable names:
//   Player p = new Player(); Player p2 = p;   ->  p and p2 name the same abstract object, so
//   mut &p.Hp and mut &p2.Hp are two mutable borrows of the same memory.
// A memory location is (abstract object id, field/element path). Borrow rules:
//     existing \ new   |  &  | mut &
//     none             | ok  |  ok
//     &                | ok  |  rejected
//     mut &            | rej |  rejected
// Different fields (p.Health / p.Armor) or different array elements are different locations.
#include "gs_ast.h"
#include <map>

namespace gsborrow {
using Path = vector<string>;

struct Loc {
    int  obj{0};
    Path path;
    int  via{-1};            // id of the reference variable this location was reached through (a reborrow of its own borrow is fine)
};

struct Borrow {
    Loc    loc;
    bool   isMut{false};
    int    line{0}, col{0}, span{0};
    string text;             // source spelling of the borrowed place, e.g. "player.Health"
    int    scope{0};         // the block / call scope that ends this borrow
    int    owner{-1};        // reference variable id that holds the borrow (-1: lives only for one call)
};

inline bool pathsOverlap(const Path& a, const Path& b) {
    size_t n = std::min(a.size(), b.size());
    for (size_t i = 0; i < n; ++i)
        if (a[i] != b[i] && a[i] != "[*]" && b[i] != "[*]") return false;
    return true;                                   // equal, or one is a prefix of the other (whole object vs one of its fields)
}

class Tracker {
    int next_{0}, nextScope_{0};
    std::map<std::pair<int, string>, int> derived_;     // (root object, "a.b") -> object reached through that field path
    vector<Borrow> active_;
    static string join(const Path& p, size_t n) { string s; for (size_t i = 0; i < n; ++i) { if (i) s += "."; s += p[i]; } return s; }
public:
    int fresh() { return ++next_; }
    int newScope() { return ++nextScope_; }

    // the object that lives at root.path (created on first use, then stable)
    int derive(int root, const Path& path) {
        auto key = std::make_pair(root, join(path, path.size()));
        auto it = derived_.find(key);
        if (it != derived_.end()) return it->second;
        return derived_[key] = fresh();
    }
    // rewrite (root, path) so a path that crosses a known derived object starts at that object
    Loc norm(int root, Path path) const {
        for (;;) {
            bool moved = false;
            for (size_t k = path.size() > 0 ? path.size() - 1 : 0; k >= 1; --k) {
                auto it = derived_.find({root, join(path, k)});
                if (it != derived_.end()) { root = it->second; path.erase(path.begin(), path.begin() + k); moved = true; break; }
            }
            if (!moved) break;
        }
        return Loc{root, path, -1};
    }

    const vector<Borrow>& active() const { return active_; }
    // first active borrow that conflicts with taking `isMut` at `loc` (nullptr: allowed)
    const Borrow* conflict(const Loc& loc, bool isMut) const {
        for (auto& b : active_) {
            if (b.loc.obj != loc.obj || !pathsOverlap(b.loc.path, loc.path)) continue;
            if (loc.via >= 0 && b.owner == loc.via) continue;             // reborrow through the reference itself
            if (b.isMut || isMut) return &b;
        }
        return nullptr;
    }
    void add(Borrow b) { active_.push_back(std::move(b)); }
    void release(int scope) {
        vector<Borrow> keep;
        for (auto& b : active_) if (b.scope != scope) keep.push_back(b);
        active_.swap(keep);
    }
};
} // namespace gsborrow
