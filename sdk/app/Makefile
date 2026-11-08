# SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
.RECIPEPREFIX = >
CROSS ?=
CXX := $(CROSS)g++
BUILD := build
CXXFLAGS := -std=c++17 -O2 -fno-exceptions -fno-rtti \
  -Wall -Wextra -Werror -MMD -MP -ffile-prefix-map=$(CURDIR)=.

LIB_OBJ := $(BUILD)/lib/sha256.o

all: $(LIB_OBJ)

test: $(BUILD)/test_sha256
> ./$(BUILD)/test_sha256

$(BUILD)/lib/%.o: lib/%.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/test_sha256: tests/test_sha256.cpp $(LIB_OBJ)
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -Ilib $^ -o $@

clean:
> rm -rf $(BUILD)

-include $(wildcard $(BUILD)/*.d $(BUILD)/lib/*.d)
.PHONY: all test clean
