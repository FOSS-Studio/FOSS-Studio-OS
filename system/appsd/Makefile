# SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
.RECIPEPREFIX = >
CXX ?= g++
BUILD ?= build
SAN ?=
CXXFLAGS := -std=c++17 -O2 -g -fno-exceptions -fno-rtti -Wall -Wextra -Werror -MMD -MP $(SAN) -I.

LIB_OBJ := $(BUILD)/msg.o $(BUILD)/bg.o $(BUILD)/open.o $(BUILD)/plan.o $(BUILD)/core.o $(BUILD)/sp_msg.o
TESTS := $(BUILD)/test_msg $(BUILD)/test_bg $(BUILD)/test_open $(BUILD)/test_plan $(BUILD)/test_core

all: $(LIB_OBJ)

test: $(TESTS)
> for t in $(TESTS); do ./$$t || exit 1; done

$(BUILD)/%.o: %.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -c $< -o $@

# o formato do canal com o spawnd e o do spawnd; um so codigo para os dois lados
$(BUILD)/sp_%.o: ../spawnd/%.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/test_%: tests/test_%.cpp $(LIB_OBJ)
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@

clean:
> rm -rf $(BUILD)

-include $(wildcard $(BUILD)/*.d)
.PHONY: all test clean
