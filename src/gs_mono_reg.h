#pragma once
// Names of monomorphized instances per template (filled by Monomorphizer, read by sema / codegen for the few
// places that special-case a library class by name, e.g. `List<int> x = [1, 2];`).
#include <set>
#include <string>
#include <map>
inline std::map<std::string, std::set<std::string>>& gsMonoInstances() { static std::map<std::string, std::set<std::string>> m; return m; }
// "Class.method_int": generic method instances added by GenericFnPass (sema only sees the library's templates).
inline std::set<std::string>& gsGenericInstances() { static std::set<std::string> s; return s; }
inline bool gsIsInstanceOf(const std::string& name, const std::string& tmpl) {
    auto it = gsMonoInstances().find(tmpl);
    return it != gsMonoInstances().end() && it->second.count(name);
}
