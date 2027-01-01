# SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
# libcomponents.so.1: a interface dos apps (ADR-0006). Para o aparelho: CC e CXX do aarch64.
.RECIPEPREFIX = >
CXX ?= g++
CC ?= gcc
BUILD ?= build_test
CFLAGS := -O2 -g -Wall -fPIC -MMD -MP
CXXFLAGS := -std=c++17 -O2 -g -Wall -Wextra -fPIC -MMD -MP
DDS_OBJ := $(addprefix $(BUILD)/dds_,client.o msg.o)
DDSD_OBJ := $(addprefix $(BUILD)/dds_,core.o ctl.o uidtab.o memfd_alloc.o server.o scene.o mapped_alloc.o compositor.o fbout.o drmout.o ddsd.o bootanim.o input.o)
CAPI_OBJ := $(patsubst %.cpp,$(BUILD)/%.o,$(wildcard *CAPI.cpp))
LIB := $(BUILD)/libcomponents.so.1
DEMO := $(BUILD)/components-demo
AJUSTES := $(BUILD)/ajustes

all: $(LIB) $(DEMO) $(AJUSTES)

$(LIB): $(BUILD)/render.o $(DDS_OBJ) $(CAPI_OBJ) components.map
> $(CXX) -shared -Wl,-soname,libcomponents.so.1 -Wl,--version-script=components.map -Wl,--no-undefined-version -Wl,-z,defs $(filter %.o,$^) -lm -o $@

# o app de prova e em C e so enxerga o que a biblioteca exporta
$(DEMO): ../demo/main.c $(LIB)
> $(CC) -O2 -g -Wall -Wextra -Werror -I. $< $(LIB) -Wl,-rpath,/system/framework -Wl,--allow-shlib-undefined -o $@

$(AJUSTES): ../../ajustes/main.c $(LIB)
> $(CC) -O2 -g -Wall -Wextra -Werror -I. $< $(LIB) -Wl,-rpath,/system/framework -Wl,--allow-shlib-undefined -o $@

test: all $(BUILD)/test_render $(BUILD)/test_window $(BUILD)/test_demo
> python3 -B tests/abi.py $(LIB)
> ./$(BUILD)/test_render
> ./$(BUILD)/test_window
> LD_LIBRARY_PATH=$(BUILD) DEMO_BIN=$(DEMO) ./$(BUILD)/test_demo

$(BUILD)/render.o: ../../render/render.c
> mkdir -p $(BUILD)
> $(CC) $(CFLAGS) -c $< -o $@
$(BUILD)/dds_%.o: ../../dds/%.cpp
> mkdir -p $(BUILD)
> $(CXX) $(CXXFLAGS) -c $< -o $@
$(BUILD)/%CAPI.o: %CAPI.cpp
> mkdir -p $(BUILD)
> $(CXX) $(CXXFLAGS) -c $< -o $@
$(BUILD)/test_render: tests/test_render.cpp $(BUILD)/render.o
> $(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -lm -o $@
$(BUILD)/test_window: tests/test_window.cpp $(BUILD)/render.o $(DDS_OBJ) $(DDSD_OBJ)
> $(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -lm -o $@
$(BUILD)/test_demo: tests/test_demo.cpp $(DDS_OBJ) $(DDSD_OBJ)
> mkdir -p $(BUILD)
> $(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@

clean:
> rm -rf $(BUILD)

-include $(wildcard $(BUILD)/*.d)
.PHONY: all test clean
