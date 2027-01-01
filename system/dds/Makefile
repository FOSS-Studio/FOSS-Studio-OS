# SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
.RECIPEPREFIX = >
CXX ?= g++
BUILD ?= build
SAN ?=
CXXFLAGS := -std=c++17 -O2 -g -fno-exceptions -fno-rtti -ftree-vectorize -pthread -Wall -Wextra -Werror -MMD -MP $(SAN) -I.

LIB_OBJ := $(BUILD)/msg.o $(BUILD)/core.o $(BUILD)/ctl.o $(BUILD)/uidtab.o $(BUILD)/memfd_alloc.o $(BUILD)/server.o $(BUILD)/scene.o $(BUILD)/mapped_alloc.o $(BUILD)/compositor.o $(BUILD)/fbout.o $(BUILD)/drmout.o $(BUILD)/ddsd.o $(BUILD)/input.o $(BUILD)/bootanim.o
CLIENT_OBJ := $(BUILD)/client.o $(BUILD)/demo.o
TESTS := $(BUILD)/test_msg $(BUILD)/test_core $(BUILD)/test_buffers $(BUILD)/test_lifecycle $(BUILD)/test_server $(BUILD)/test_ctl $(BUILD)/test_uids $(BUILD)/test_blend $(BUILD)/test_scene $(BUILD)/test_compositor $(BUILD)/test_mapped $(BUILD)/test_fbout $(BUILD)/test_ddsd $(BUILD)/test_client $(BUILD)/test_input $(BUILD)/test_bootanim

all: $(LIB_OBJ) $(CLIENT_OBJ) $(BUILD)/dds $(BUILD)/ddsdemo

# app de prova: so precisa do formato das mensagens e da biblioteca cliente
$(BUILD)/ddsdemo: demo_main.cpp $(CLIENT_OBJ) $(BUILD)/msg.o
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@

$(BUILD)/dds: main.cpp $(LIB_OBJ)
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@

# dds com o compositor na GPU: precisa do Mesa (tools/gl-bundle.sh); fora do "all"
$(BUILD)/dds-gl: main.cpp glcomp.cpp $(LIB_OBJ:$(BUILD)/%.o=%.cpp)
> mkdir -p $(dir $@)
> $(CXX) $(filter-out -fno-rtti,$(CXXFLAGS)) -fno-rtti -DDDS_GL $(filter %.cpp,$^) -o $@ -lgbm -lEGL -lGLESv2

test: $(TESTS)
> for t in $(TESTS); do ./$$t || exit 1; done

$(BUILD)/%.o: %.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/test_%: tests/test_%.cpp $(LIB_OBJ) $(CLIENT_OBJ)
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@

clean:
> rm -rf $(BUILD)

-include $(wildcard $(BUILD)/*.d)
.PHONY: all test clean
