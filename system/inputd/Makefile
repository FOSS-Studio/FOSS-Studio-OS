# SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
.RECIPEPREFIX = >
CXX ?= g++
BUILD ?= build
SAN ?=
CXXFLAGS := -std=c++17 -O2 -g -fno-exceptions -fno-rtti -Wall -Wextra -Werror -MMD -MP $(SAN) -I. -I../dds

# O formato das mensagens e o mesmo do DDS: o inputd usa o msg.cpp de la.
LIB_OBJ := $(BUILD)/msg.o $(BUILD)/evtrack.o $(BUILD)/inputd.o
TESTS := $(BUILD)/test_evtrack $(BUILD)/test_inputd

all: $(BUILD)/inputd

$(BUILD)/inputd: main.cpp $(LIB_OBJ)
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@

test: $(TESTS)
> for t in $(TESTS); do ./$$t || exit 1; done

$(BUILD)/msg.o: ../dds/msg.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -c $< -o $@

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
