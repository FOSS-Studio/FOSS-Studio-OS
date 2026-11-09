# SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
.RECIPEPREFIX = >
CROSS ?=
CXX := $(CROSS)g++
CC := $(CROSS)gcc
BUILD := build
MC := third_party/monocypher-4.0.2
CXXFLAGS := -std=c++17 -O2 -fno-exceptions -fno-rtti \
  -Wall -Wextra -Werror -MMD -MP -ffile-prefix-map=$(CURDIR)=. \
  -I$(MC) -I$(MC)/optional
CFLAGS := -O2 -MMD -MP -ffile-prefix-map=$(CURDIR)=. -I$(MC)

LIB_OBJ := $(BUILD)/lib/sha256.o $(BUILD)/lib/manifest_text.o $(BUILD)/lib/manifest.o \
  $(BUILD)/lib/package.o $(BUILD)/lib/verify.o \
  $(BUILD)/third_party/monocypher.o $(BUILD)/third_party/monocypher-ed25519.o
TESTS := $(BUILD)/test_sha256 $(BUILD)/test_manifest_text $(BUILD)/test_manifest_keys \
  $(BUILD)/test_manifest_sections $(BUILD)/test_manifest_permissions \
  $(BUILD)/test_manifest_actions $(BUILD)/test_package $(BUILD)/test_package_index \
  $(BUILD)/test_verify

all: $(LIB_OBJ)

test: $(TESTS)
> for t in $(TESTS); do ./$$t || exit 1; done

$(BUILD)/lib/%.o: lib/%.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/third_party/monocypher.o: $(MC)/monocypher.c
> mkdir -p $(dir $@)
> $(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/third_party/monocypher-ed25519.o: $(MC)/optional/monocypher-ed25519.c
> mkdir -p $(dir $@)
> $(CC) $(CFLAGS) -I$(MC)/optional -c $< -o $@

$(BUILD)/test_%: tests/test_%.cpp $(LIB_OBJ)
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -Ilib $(filter %.cpp %.o,$^) -o $@

clean:
> rm -rf $(BUILD)

-include $(wildcard $(BUILD)/*.d $(BUILD)/lib/*.d $(BUILD)/third_party/*.d)
.PHONY: all test clean
