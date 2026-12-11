# SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
.RECIPEPREFIX = >
CXX ?= g++
BUILD ?= build
SAN ?=
SDK := ../../sdk/app/lib
CXXFLAGS := -std=c++17 -O2 -g -fno-exceptions -fno-rtti -Wall -Wextra -Werror -MMD -MP $(SAN) -I. -I$(SDK)

SDK_OBJ := $(BUILD)/sdk_registry.o $(BUILD)/sdk_manifest.o $(BUILD)/sdk_manifest_text.o
LIB_OBJ := $(BUILD)/msg.o $(BUILD)/bg.o $(BUILD)/open.o $(BUILD)/plan.o $(BUILD)/core.o $(BUILD)/appreg.o $(BUILD)/spawnclient.o $(BUILD)/appserver.o $(BUILD)/daemon.o $(BUILD)/appctl.o $(BUILD)/sp_msg.o $(BUILD)/sp_lookup.o $(BUILD)/sp_launch.o $(BUILD)/sp_applimits.o $(SDK_OBJ)
TESTS := $(BUILD)/test_msg $(BUILD)/test_bg $(BUILD)/test_open $(BUILD)/test_plan $(BUILD)/test_core $(BUILD)/test_appreg $(BUILD)/test_spawnclient $(BUILD)/test_appserver $(BUILD)/test_daemon $(BUILD)/test_appctl

all: $(LIB_OBJ) $(BUILD)/appsd $(BUILD)/appctl

test: $(TESTS)
> for t in $(TESTS); do ./$$t || exit 1; done

$(BUILD)/%.o: %.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -c $< -o $@

# o formato do canal com o spawnd e o do spawnd; um so codigo para os dois lados
$(BUILD)/sp_%.o: ../spawnd/%.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/sdk_%.o: $(SDK)/%.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/appsd: main.cpp $(LIB_OBJ)
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@

# so precisa do formato das mensagens: binario pequeno
$(BUILD)/appctl: appctl_main.cpp $(BUILD)/appctl.o $(BUILD)/msg.o
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@

$(BUILD)/test_daemon: $(BUILD)/appsd

$(BUILD)/fixture.o: tests/fixture.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/test_appreg $(BUILD)/test_daemon: $(BUILD)/fixture.o

$(BUILD)/test_%: tests/test_%.cpp $(LIB_OBJ)
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@

clean:
> rm -rf $(BUILD)

-include $(wildcard $(BUILD)/*.d)
.PHONY: all test clean
