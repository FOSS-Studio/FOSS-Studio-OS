# SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
# Testes do framework no computador. Precisa de libpng-dev.
.RECIPEPREFIX = >
CXX ?= g++
CC ?= gcc
BUILD ?= build_test
CFLAGS := -O2 -g -Wall -MMD -MP
CXXFLAGS := -std=c++17 -O2 -g -Wall -Wextra -MMD -MP
LIBS := -lpng -lz
DDS_OBJ := $(addprefix $(BUILD)/dds_,client.o msg.o core.o ctl.o uidtab.o memfd_alloc.o server.o scene.o mapped_alloc.o compositor.o fbout.o drmout.o ddsd.o input.o)
CAPI_OBJ := $(patsubst %.cpp,$(BUILD)/%.o,$(wildcard *CAPI.cpp))

test: $(BUILD)/test_render $(BUILD)/test_window $(CAPI_OBJ)
> ./$(BUILD)/test_render
> ./$(BUILD)/test_window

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
> $(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) $(LIBS) -o $@
$(BUILD)/test_window: tests/test_window.cpp $(BUILD)/render.o $(DDS_OBJ)
> $(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) $(LIBS) -o $@

clean:
> rm -rf $(BUILD)

-include $(wildcard $(BUILD)/*.d)
.PHONY: test clean
