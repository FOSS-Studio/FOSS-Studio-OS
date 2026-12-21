# SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
.RECIPEPREFIX = >
CXX ?= g++
BUILD ?= build
SAN ?=
DDS := ../dds
CXXFLAGS := -std=c++17 -O2 -g -fno-exceptions -fno-rtti -Wall -Wextra -Werror -MMD -MP $(SAN) -I.
DDS_OBJ := $(BUILD)/dds_uidtab.o

LIB_OBJ := $(BUILD)/services.o $(BUILD)/initfs.o $(BUILD)/cgtree.o $(BUILD)/start.o $(BUILD)/supervisor.o $(BUILD)/splash_draw.o $(BUILD)/prepare.o $(BUILD)/tables.o $(BUILD)/boot.o $(DDS_OBJ)
TESTS := $(BUILD)/test_services $(BUILD)/test_cgtree $(BUILD)/test_start $(BUILD)/test_supervisor $(BUILD)/test_splash_draw $(BUILD)/test_prepare $(BUILD)/test_tables $(BUILD)/test_loop $(BUILD)/test_initfs

all: $(LIB_OBJ) $(BUILD)/init

# o splash.h (gerado por tools/png2header) mora em tools/
$(BUILD)/splash_data.o: splash_data.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -I../../tools -c $< -o $@

$(BUILD)/init: main.cpp $(BUILD)/splash_data.o $(LIB_OBJ)
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) $(LDFLAGS) $(filter %.cpp %.o,$^) -o $@

test: $(TESTS) $(BUILD)/init
> for t in $(TESTS); do ./$$t || exit 1; done

$(BUILD)/%.o: %.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/dds_%.o: $(DDS)/%.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/test_%: tests/test_%.cpp $(LIB_OBJ)
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@

clean:
> rm -rf $(BUILD)

-include $(wildcard $(BUILD)/*.d)
.PHONY: all test clean
