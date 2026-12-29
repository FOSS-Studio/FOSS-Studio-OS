# SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
.RECIPEPREFIX = >
CXX ?= g++
BUILD ?= build
SAN ?=
CXXFLAGS := -std=c++17 -O2 -g -fno-exceptions -fno-rtti -Wall -Wextra -Werror -MMD -MP $(SAN) -I.
OBJ := $(BUILD)/bar.o $(BUILD)/text.o
LIB := $(BUILD)/dds_client.o $(BUILD)/dds_msg.o $(BUILD)/applink.o $(BUILD)/appsd_msg.o

all: $(BUILD)/systemui

$(BUILD)/systemui: main.cpp $(OBJ) $(LIB)
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@

test: $(BUILD)/test_bar $(BUILD)/systemui
> ./$(BUILD)/test_bar

$(BUILD)/dds_%.o: ../dds/%.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -c $< -o $@
$(BUILD)/appsd_msg.o: ../appsd/msg.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -c $< -o $@
$(BUILD)/text.o $(BUILD)/applink.o: $(BUILD)/%.o: ../launcher/%.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -c $< -o $@
$(BUILD)/bar.o: bar.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/test_bar: tests/test_bar.cpp ../launcher/tests/check.h $(OBJ)
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@

clean:
> rm -rf $(BUILD)

-include $(wildcard $(BUILD)/*.d)
.PHONY: all test clean
