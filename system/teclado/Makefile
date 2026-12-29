# SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
.RECIPEPREFIX = >
CXX ?= g++
BUILD ?= build
SAN ?=
CXXFLAGS := -std=c++17 -O2 -g -fno-exceptions -fno-rtti -Wall -Wextra -Werror -MMD -MP $(SAN) -I.
OBJ := $(BUILD)/keyboard.o $(BUILD)/text.o
DDS_OBJ := $(BUILD)/dds_client.o $(BUILD)/dds_msg.o
DDSD_OBJ := $(addprefix $(BUILD)/dds_,core.o ctl.o uidtab.o memfd_alloc.o server.o scene.o mapped_alloc.o compositor.o fbout.o drmout.o ddsd.o input.o)

all: $(BUILD)/teclado

$(BUILD)/teclado: main.cpp $(OBJ) $(DDS_OBJ)
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@

test: $(BUILD)/test_keyboard $(BUILD)/test_e2e $(BUILD)/teclado
> ./$(BUILD)/test_keyboard
> TECLADO_BIN=$(BUILD)/teclado ./$(BUILD)/test_e2e

$(BUILD)/text.o: ../launcher/text.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -c $< -o $@
$(BUILD)/dds_%.o: ../dds/%.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -c $< -o $@
$(BUILD)/%.o: %.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/test_keyboard: tests/test_keyboard.cpp ../launcher/tests/check.h $(OBJ)
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@

$(BUILD)/test_e2e: tests/test_e2e.cpp ../launcher/tests/check.h $(OBJ) $(DDS_OBJ) $(DDSD_OBJ)
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -pthread $(filter %.cpp %.o,$^) -o $@

clean:
> rm -rf $(BUILD)

-include $(wildcard $(BUILD)/*.d)
.PHONY: all test clean
