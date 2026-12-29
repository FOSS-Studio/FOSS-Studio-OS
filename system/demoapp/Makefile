# SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
.RECIPEPREFIX = >
CXX ?= g++
BUILD ?= build
SAN ?=
CXXFLAGS := -std=c++17 -O2 -g -fno-exceptions -fno-rtti -Wall -Wextra -Werror -MMD -MP $(SAN) -I.
DDS_OBJ := $(BUILD)/dds_client.o $(BUILD)/dds_msg.o
DDSD_OBJ := $(addprefix $(BUILD)/dds_,core.o ctl.o uidtab.o memfd_alloc.o server.o scene.o mapped_alloc.o compositor.o fbout.o drmout.o ddsd.o input.o)

all: $(BUILD)/demoapp

$(BUILD)/demoapp: main.cpp $(BUILD)/demoapp.o $(BUILD)/field.o $(BUILD)/text.o $(DDS_OBJ)
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@

test: $(BUILD)/test_draw $(BUILD)/test_field $(BUILD)/test_e2e
> ./$(BUILD)/test_draw
> ./$(BUILD)/test_field
> DEMOAPP_BIN=$(BUILD)/demoapp ./$(BUILD)/test_e2e

$(BUILD)/dds_%.o: ../dds/%.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -c $< -o $@
$(BUILD)/%.o: %.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/text.o: ../launcher/text.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -c $< -o $@
$(BUILD)/test_field: tests/test_field.cpp ../launcher/tests/check.h $(BUILD)/field.o $(BUILD)/text.o
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@
$(BUILD)/test_draw: tests/test_draw.cpp ../launcher/tests/check.h $(BUILD)/demoapp.o
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@
$(BUILD)/test_e2e: tests/test_e2e.cpp ../launcher/tests/check.h $(BUILD)/demoapp $(DDS_OBJ) $(DDSD_OBJ)
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$(filter-out $(BUILD)/demoapp,$^)) -o $@

clean:
> rm -rf $(BUILD)

-include $(wildcard $(BUILD)/*.d)
.PHONY: all test clean
