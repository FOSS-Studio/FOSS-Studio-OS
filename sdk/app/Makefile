# SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
.RECIPEPREFIX = >
CROSS ?=
CXX := $(CROSS)g++
BUILD := build
CXXFLAGS := -std=c++17 -O2 -fno-exceptions -fno-rtti \
  -Wall -Wextra -Werror -MMD -MP -ffile-prefix-map=$(CURDIR)=.

LIB_OBJ := $(BUILD)/lib/sha256.o $(BUILD)/lib/manifest_text.o $(BUILD)/lib/manifest.o $(BUILD)/lib/package.o
TESTS := $(BUILD)/test_sha256 $(BUILD)/test_manifest_text $(BUILD)/test_manifest_keys $(BUILD)/test_manifest_sections $(BUILD)/test_manifest_permissions $(BUILD)/test_manifest_actions $(BUILD)/test_package $(BUILD)/test_package_index

all: $(LIB_OBJ)

test: $(TESTS)
> for t in $(TESTS); do ./$$t || exit 1; done

$(BUILD)/lib/%.o: lib/%.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/test_%: tests/test_%.cpp $(LIB_OBJ)
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -Ilib $(filter %.cpp %.o,$^) -o $@

clean:
> rm -rf $(BUILD)

-include $(wildcard $(BUILD)/*.d $(BUILD)/lib/*.d)
.PHONY: all test clean
