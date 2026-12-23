# GScript v12 Makefile: typed-register VM only (the previous register VM, AOT and JIT are in old/ and are not built)
CXX      = g++
CXXFLAGS = -std=c++17 -O3 -DNDEBUG -Wall -Wextra -Wno-unused-parameter -Isrc
LDFLAGS  = -ldl

SRC    = src
# parser + the static passes (borrow / null checking); every target that links the parser links these
PARSER = $(SRC)/gs_parser.cpp $(SRC)/gs_borrow_check.cpp $(SRC)/gs_borrow_lower.cpp $(SRC)/gs_null_check.cpp

.PHONY: all clean test test-typed test-regression

all: gsc gsvm

# Compiler: .gs -> .gsrc (typed-register bytecode)
gsc: $(SRC)/gsc_main.cpp $(PARSER) $(SRC)/*.h $(SRC)/runtime/*.h
	$(CXX) $(CXXFLAGS) -o gsc $(SRC)/gsc_main.cpp $(PARSER) $(LDFLAGS)

# VM: loads and runs a .gsrc file
gsvm: $(SRC)/gsvm_main.cpp $(SRC)/*.h $(SRC)/runtime/*.h
	$(CXX) $(CXXFLAGS) -o gsvm $(SRC)/gsvm_main.cpp $(LDFLAGS)

# tests/typed: the typed backend's own tests (must all pass).  tests/regression: the language-semantics suite carried over from
# the previous VM; it shows how much of the language the typed backend covers so far (failures there are expected for now).
test: test-typed test-regression
test-typed: all
	bash tests/typed/run.sh
test-regression: all
	-bash tests/regression/run.sh

clean:
	rm -f gsc gsvm
