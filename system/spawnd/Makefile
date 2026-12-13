# SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
.RECIPEPREFIX = >
CXX ?= g++
BUILD ?= build
SAN ?=
SDK := ../../sdk/app/lib
CXXFLAGS := -std=c++17 -O2 -g -fno-exceptions -fno-rtti -Wall -Wextra -Werror -MMD -MP $(SAN) -I. -I$(SDK)
SDK_OBJ := $(BUILD)/sdk_registry.o $(BUILD)/sdk_manifest.o $(BUILD)/sdk_manifest_text.o

LIB_OBJ := $(BUILD)/msg.o $(BUILD)/appspawn.o $(BUILD)/applimits.o $(BUILD)/launch.o $(BUILD)/server.o $(BUILD)/lookup.o $(BUILD)/child.o $(BUILD)/seccomp_filter.o $(BUILD)/child_real.o $(BUILD)/cgroup.o $(BUILD)/spawnapp.o $(BUILD)/backend.o $(BUILD)/daemon.o $(SDK_OBJ)
TESTS := $(BUILD)/test_msg $(BUILD)/test_appspawn $(BUILD)/test_applimits $(BUILD)/test_launch $(BUILD)/test_server $(BUILD)/test_lookup $(BUILD)/test_child $(BUILD)/test_seccomp $(BUILD)/test_child_real $(BUILD)/test_cgroup $(BUILD)/test_spawnapp $(BUILD)/test_backend $(BUILD)/test_daemon

all: $(LIB_OBJ) $(BUILD)/spawnd

test: $(TESTS)
> for t in $(TESTS); do ./$$t || exit 1; done

$(BUILD)/%.o: %.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/sdk_%.o: $(SDK)/%.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/spawnd: main.cpp $(LIB_OBJ)
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@

$(BUILD)/test_daemon: $(BUILD)/spawnd

$(BUILD)/test_%: tests/test_%.cpp $(LIB_OBJ)
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@

clean:
> rm -rf $(BUILD)

-include $(wildcard $(BUILD)/*.d)
.PHONY: all test clean
