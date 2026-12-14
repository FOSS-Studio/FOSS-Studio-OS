# SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
.RECIPEPREFIX = >
CXX ?= g++
BUILD ?= build
SAN ?=
CXXFLAGS := -std=c++17 -O2 -g -fno-exceptions -fno-rtti -ftree-vectorize -Wall -Wextra -Werror -MMD -MP $(SAN) -I.

LIB_OBJ := $(BUILD)/msg.o $(BUILD)/core.o $(BUILD)/ctl.o $(BUILD)/uidtab.o $(BUILD)/memfd_alloc.o $(BUILD)/server.o $(BUILD)/scene.o $(BUILD)/mapped_alloc.o $(BUILD)/compositor.o $(BUILD)/fbout.o $(BUILD)/ddsd.o
TESTS := $(BUILD)/test_msg $(BUILD)/test_core $(BUILD)/test_buffers $(BUILD)/test_lifecycle $(BUILD)/test_server $(BUILD)/test_ctl $(BUILD)/test_uids $(BUILD)/test_blend $(BUILD)/test_scene $(BUILD)/test_compositor $(BUILD)/test_mapped $(BUILD)/test_fbout $(BUILD)/test_ddsd

all: $(LIB_OBJ) $(BUILD)/dds

$(BUILD)/dds: main.cpp $(LIB_OBJ)
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@

test: $(TESTS)
> for t in $(TESTS); do ./$$t || exit 1; done

$(BUILD)/%.o: %.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/test_%: tests/test_%.cpp $(LIB_OBJ)
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@

clean:
> rm -rf $(BUILD)

-include $(wildcard $(BUILD)/*.d)
.PHONY: all test clean
