// gsc: GScript compiler for the typed-register VM.
//   .gs --lex/parse--> AST --monomorphize--> --type (Expr::ty)--> --semantic/borrow/null checks--> typed IR --> .gsrc (typed bytecode)
// The previous register-VM pipeline (Value registers, generic opcodes, AOT, JIT) lives in old/ for reference.
#include "gs_lexer.h"
#include "gs_parser.h"
#include "gs_sema.h"
#include "gs_packages.h"
#include "gs_import_src.h"
#include "gs_lib_select.h"
#include "gs_match_lower.h"
#include "gs_infer.h"
#include "gs_generic_fn.h"
#include "gs_consteval.h"
#include "gs_prelude.h"
#include "gs_lower.h"
#include "gs_variadic.h"
#include "gs_mono.h"
#include "gs_typer.h"
#include "gs_tirgen.h"
#include "gs_tbytecode.h"
#include "gs_tvm.h"
#include "runtime/u_global_new.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <fstream>
#include <sstream>

static constexpr const char* GS_VERSION = "12.0.0";

static void printUsage(const char* prog) {
    fprintf(stderr,
        "GScript Compiler v%s (typed-register VM)\n"
        "Usage: %s [options] <file.gs>\n\n"
        "Options:\n"
        "  -o <out.gsrc>    Output bytecode file (default: <file>.gsrc)\n"
        "  --run            Compile and run in-process (no .gsrc is written)\n"
        "  --module-dir <d> Directory to search for 'import'ed modules (default: ./module)\n"
        "  --project-root <d> Directory project-local 'import's resolve against (default: current directory)\n"
        "  --disassemble    Also write a human-readable listing of the typed bytecode\n"
        "  --disasm-out <f> Disassembly output path (default: <out.gsrc>.dis.txt)\n"
        "  --no-sema        Skip semantic analysis (not recommended)\n"
        "  -DNAME[=value]   Define a preprocessor macro (#if defined(NAME)); GS_VM is predefined\n"
        "  -v, --verbose    Verbose output\n"
        "  --version        Print version and exit\n"
        "  -h, --help       Print this help and exit\n"
        "Environment: GS_TYPER_STATS=1 prints the typer's coverage; GS_TYPER_VERBOSE=1 lists unresolved expressions.\n",
        GS_VERSION, prog);
}

int main(int argc, char** argv) {
    string inputPath, outputPath, moduleDir = "./module", disasmOutputPath, projectRoot;
    bool verbose = false, enableSema = true, disassemble = false, runNow = false;

    for (int i = 1; i < argc; ++i) {
        string a = argv[i];
        auto needArg = [&](const char* opt) -> bool { if (i + 1 >= argc) { fprintf(stderr, "error: %s requires an argument\n", opt); return false; } return true; };
        if (a == "-h" || a == "--help") { printUsage(argv[0]); return 0; }
        if (a == "--version") { printf("gsc %s\n", GS_VERSION); return 0; }
        if (a == "-v" || a == "--verbose") { verbose = true; continue; }
        if (a == "--no-sema") { enableSema = false; continue; }
        if (a == "--run") { runNow = true; continue; }
        if (a == "--disassemble") { disassemble = true; continue; }
        if (a.size() > 2 && a.compare(0, 2, "-D") == 0) {                      // -DNAME or -DNAME=value
            string d = a.substr(2); auto eq = d.find('=');
            gspp::define(eq == string::npos ? d : d.substr(0, eq), eq == string::npos ? "1" : d.substr(eq + 1));
            continue;
        }
        if (a == "--disasm-out")   { if (!needArg("--disasm-out"))   return 3; disasmOutputPath = argv[++i]; disassemble = true; continue; }
        if (a == "--module-dir")   { if (!needArg("--module-dir"))   return 3; moduleDir = argv[++i]; continue; }
        if (a == "--project-root") { if (!needArg("--project-root")) return 3; projectRoot = argv[++i]; continue; }
        if (a == "-o")             { if (!needArg("-o"))             return 3; outputPath = argv[++i]; continue; }
        if (!a.empty() && a[0] == '-') { fprintf(stderr, "error: unknown option '%s' (see --help)\n", a.c_str()); return 3; }
        if (!inputPath.empty()) { fprintf(stderr, "error: multiple input files not supported\n"); return 3; }
        inputPath = a;
    }
    if (inputPath.empty()) { printUsage(argv[0]); return 3; }
    if (outputPath.empty()) {
        outputPath = inputPath;
        auto dot = outputPath.rfind('.');
        if (dot != string::npos) outputPath = outputPath.substr(0, dot);
        outputPath += ".gsrc";
    }
    if (projectRoot.empty()) projectRoot = ".";
    gspp::define("GS_VM");

    std::ifstream f(inputPath);
    if (!f) { fprintf(stderr, "error: cannot open '%s'\n", inputPath.c_str()); return 3; }
    std::stringstream ss; ss << f.rdbuf();

    try {
        if (verbose) fprintf(stderr, "[gsc] parsing '%s'...\n", inputPath.c_str());
        Lexer lex(ss.str());
        auto tokens = lex.tokenize();
        // library sources (List<T>, ...) are only read: their generics are instantiated into this program
        std::deque<vector<unique_ptr<Stmt>>> libUnits;
        std::deque<string> libSrcs;
        vector<vector<Token>> sources{ tokens };
        gsCollectImportedUnits(tokens, moduleDir, projectRoot, inputPath, sources, libSrcs);
        string moved;                                  // identifiers of variadic copies taken from libraries
        sources = Variadics(sources).runAll({}, &moved);   // expands <T...> across all files
        Parser parser(sources[0]);
        auto stmts = parser.parseProgram();
        for (size_t u = 1; u < sources.size(); ++u) { Parser mp(sources[u]); libUnits.push_back(mp.parseProgram()); }

        if (verbose) fprintf(stderr, "[gsc] monomorphizing generics...\n");
        {   // lower `match` (user program and library units) now that every data enum is registered
            MatchLowerer ml;
            auto needs = [](const string& s) { return s.find("match") != string::npos || s.find(" in ") != string::npos || s.find("= [") != string::npos || s.find("= {") != string::npos; };   // match / for-in / list literals
            bool qualified = ss.str().find("Result.") != string::npos;
            for (auto& de : gsDataEnums()) qualified = qualified || ss.str().find(de.first + ".") != string::npos;
            if (qualified || needs(ss.str()) || !gsTupleEmitted().empty()) stmts = ml.lower(stmts);
            for (size_t u = 0; u < libUnits.size() && u < libSrcs.size(); ++u)
                if (needs(libSrcs[u])) libUnits[u] = ml.lower(libUnits[u]);
        }
        gsAddPrelude(moduleDir, ss.str(), stmts);      // after lowering: its rewrite clones the program
        gsAddNatives(moduleDir, ss.str(), stmts);
        if (ss.str().find("new ") != string::npos && ss.str().find('[') != string::npos)
            gsDefaultObjects(stmts, gsParsePrelude(moduleDir, "Array.gs"));
        bool hasExt = false;
        for (auto& s : stmts) hasExt = hasExt || dynamic_cast<const ExtensionStmt*>(s.get()) != nullptr;
        bool hasGenericFn = false;
        for (auto& s : stmts) {
            if (auto* f = dynamic_cast<const FuncStmt*>(s.get())) hasGenericFn |= !f->typeParams.empty();
            else if (auto* c = dynamic_cast<const ClassDeclStmt*>(s.get())) for (auto& m : c->members) hasGenericFn |= m.method && !m.method->typeParams.empty();
        }
        for (auto& u : libUnits) for (auto& s : u)                  // library generic statics used as Class.Method(..)
            if (auto* c = dynamic_cast<const ClassDeclStmt*>(s.get()))
                if (ss.str().find(c->name + ".") != string::npos)
                    for (auto& m : c->members) hasGenericFn |= m.method && !m.method->typeParams.empty();
        bool ctad = false;                              // `new C(args)` on a generic class of this program
        for (auto& s : stmts) if (auto* c = dynamic_cast<const ClassDeclStmt*>(s.get()))
            ctad = ctad || (!c->typeParams.empty() && ss.str().find("new " + c->name.substr(0, c->name.find("__")) + "(") != string::npos);
        if (hasGenericFn || ctad || hasExt || !gsTupleEmitted().empty()) gsInferTypes(stmts, libUnits);   // f(5), (a, b)
        GenericFnPass gp;
        if (hasGenericFn || GenericFnPass::mentionsExplicitGenericCall(ss.str())) gp.run(stmts, libUnits);   // f<T>(..) / Cls.M<T>(..) instances
        vector<const Stmt*> libSel = gsSelectLibrary(ss.str() + "\n" + moved, libUnits, libSrcs);   // library classes/functions this program uses
        vector<unique_ptr<Stmt>> libProg;
        {
            Monomorphizer mono; for (auto& u : libUnits) mono.addTemplates(u); mono.run(stmts);
            if (gp.deferred()) {                     // f<T>(..) inside a generic class: T is concrete now
                auto late = gp.resolveLate(stmts);
                mono.run(late);
                for (auto& f : late) stmts.push_back(std::move(f));
            }
            AstCloner same([](TypeRef&) {});
            for (auto* s : libSel) libProg.push_back(same.stmt(s));
            mono.run(libProg);                       // generics used inside the library code
        }

        {   // constexpr / if constexpr / static_assert / type traits
            bool need = ConstEval::needed(ss.str());
            for (auto& s : stmts) if (auto* c = dynamic_cast<const ClassDeclStmt*>(s.get())) need = need || c->name == "Math__";
            for (auto& src : libSrcs) need = need || src.find("constexpr") != string::npos;
            if (need) { ConstEval ce; ce.run(stmts, libProg); }
        }

        if (verbose) fprintf(stderr, "[gsc] typing expressions...\n");
        Typer ty;
        for (auto& u : libUnits) ty.addUnit(u);
        ty.addUnit(libProg);
        ty.run(stmts);
        for (auto& s : libProg) ty.runExtra(s.get());
        if (getenv("GS_TYPER_STATS")) {
            fprintf(stderr, "TYPER typed %d / %d expressions\n", ty.typed, ty.total);
            for (auto& [k, v] : ty.unresolved) fprintf(stderr, "TYPER unresolved %-10s %d\n", k.c_str(), v);
        }

        if (enableSema) {
            if (verbose) fprintf(stderr, "[gsc] running semantic analysis...\n");
            SemanticAnalyser sema;
            sema.setModuleSearchDir(moduleDir);
            sema.setProjectRoot(projectRoot);
            sema.run(stmts);
        }

        if (verbose) fprintf(stderr, "[gsc] generating typed bytecode...\n");
        TirGen gen;
        vector<const Stmt*> libPtrs; for (auto& s : libProg) libPtrs.push_back(s.get());
        TProgram prog = gen.compile(stmts, libPtrs);

        if (runNow) { TVM vm(prog); return vm.run(); }

        if (verbose) fprintf(stderr, "[gsc] writing '%s'...\n", outputPath.c_str());
        gstbc::save(prog, outputPath);
        if (verbose) fprintf(stderr, "[gsc] done (%zu functions)\n", prog.funcs.size());
        if (disassemble) {
            string path = disasmOutputPath.empty() ? (outputPath + ".dis.txt") : disasmOutputPath;
            std::ofstream df(path);
            if (!df) { fprintf(stderr, "error: could not write disassembly to '%s'\n", path.c_str()); return 4; }
            df << gstbc::disassemble(prog, inputPath);
        }
        return 0;
    } catch (const SemanticError& e) {
        std::stringstream srcStream(ss.str());
        vector<string> sourceLines; string lineBuf;
        while (std::getline(srcStream, lineBuf)) sourceLines.push_back(lineBuf);
        for (auto& d : e.diags) fprintf(stderr, "%s\n", d.toRichString(inputPath, sourceLines).c_str());
        fprintf(stderr, "%s\n", gsPaint(string("Compilation failed: semantic analysis found ") + to_string(e.diags.size()) + string(" error(s)"), "\x1b[1;31m").c_str());
        return 1;
    } catch (const SyntaxError& e) {
        std::stringstream srcStream(ss.str());
        vector<string> sourceLines; string lineBuf;
        while (std::getline(srcStream, lineBuf)) sourceLines.push_back(lineBuf);
        Diagnostic d{DiagLevel::Error, e.line, e.msg};
        d.code = e.code; d.col = e.col; d.spanLen = e.span;
        d.expected = e.expected; d.found = e.found; d.hint = e.hint;
        fprintf(stderr, "%s\n", d.toRichString(inputPath, sourceLines).c_str());
        fprintf(stderr, "%s\n", gsPaint("Compilation failed: syntax error", "\x1b[1;31m").c_str());
        return 1;
    } catch (const exception& e) {
        fprintf(stderr, "Error: %s\n", e.what());
        return 1;
    }
}
