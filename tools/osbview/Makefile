# osbview: janela X11 para a tela de um QEMU (-vnc unix:...). `make test` roda os testes sem X.
CXX ?= g++
BUILD ?= build
SAN ?=
CXXFLAGS ?= -std=c++17 -O2 -g -Wall -Wextra -Werror -Wshadow -Wconversion-null -D_FORTIFY_SOURCE=2
CXXFLAGS += $(SAN)
.RECIPEPREFIX = >

CORE := $(BUILD)/rfb.o $(BUILD)/fit.o

all: $(BUILD)/osbview

$(BUILD)/%.o: %.cpp
> @mkdir -p $(BUILD)
> $(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/osbview: $(CORE) $(BUILD)/osbview.o
> $(CXX) $(CXXFLAGS) $^ -o $@ -lX11

$(BUILD)/test_%: tests/test_%.cpp $(CORE)
> @mkdir -p $(BUILD)
> $(CXX) $(CXXFLAGS) $< $(CORE) -o $@

test: $(BUILD)/test_rfb $(BUILD)/test_fit
> @for t in $^; do $$t || exit 1; done

clean:
> rm -rf $(BUILD)

.PHONY: all test clean
