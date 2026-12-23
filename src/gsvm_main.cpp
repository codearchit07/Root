// gsvm: runs a typed-register bytecode file produced by gsc.
#include "gs_tbytecode.h"
#include "gs_tvm.h"
#include <cstdio>
#include <cstring>

int main(int argc, char** argv) {
    if (argc != 2 || !strcmp(argv[1], "-h") || !strcmp(argv[1], "--help")) {
        fprintf(stderr, "GScript VM (typed registers)\nUsage: %s <file.gsrc>\n", argv[0]);
        return argc == 2 ? 0 : 3;
    }
    try {
        TProgram prog = gstbc::load(argv[1]);
        TVM vm(prog);
        return vm.run();
    } catch (const std::exception& e) {
        fprintf(stderr, "Runtime error: %s\n", e.what());
        return 1;
    }
}
