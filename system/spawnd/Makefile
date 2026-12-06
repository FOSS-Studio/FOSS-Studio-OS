# SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
.RECIPEPREFIX = >
CXX ?= g++
BUILD ?= build
SAN ?=
SDK := ../../sdk/app/lib
CXXFLAGS := -std=c++17 -O2 -g -fno-exceptions -fno-rtti -Wall -Wextra -Werror -MMD -MP $(SAN) -I. -I$(SDK)
# Os arquivos do sdk/app compilam sem -I.: o spawn.h daqui tem o nome do <spawn.h> do POSIX.
SDKFLAGS := -std=c++17 -O2 -g -fno-exceptions -fno-rtti -Wall -Wextra -Werror -MMD -MP $(SAN) -I$(SDK)
SDK_OBJ := $(BUILD)/sdk_registry.o $(BUILD)/sdk_manifest.o $(BUILD)/sdk_manifest_text.o

LIB_OBJ := $(BUILD)/msg.o $(BUILD)/spawn.o $(BUILD)/applimits.o $(BUILD)/launch.o $(BUILD)/server.o $(BUILD)/lookup.o $(SDK_OBJ)
TESTS := $(BUILD)/test_msg $(BUILD)/test_spawn $(BUILD)/test_applimits $(BUILD)/test_launch $(BUILD)/test_server $(BUILD)/test_lookup

all: $(LIB_OBJ)

test: $(TESTS)
> for t in $(TESTS); do ./$$t || exit 1; done

$(BUILD)/%.o: %.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/sdk_%.o: $(SDK)/%.cpp
> mkdir -p $(dir $@)
> $(CXX) $(SDKFLAGS) -c $< -o $@

$(BUILD)/test_%: tests/test_%.cpp $(LIB_OBJ)
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@

clean:
> rm -rf $(BUILD)

-include $(wildcard $(BUILD)/*.d)
.PHONY: all test clean
