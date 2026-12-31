# SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
.RECIPEPREFIX = >
CXX ?= g++
CC ?= gcc
BUILD ?= build
SAN ?=
SDKDIR := ../../sdk/app
SDK := $(SDKDIR)/lib
# a biblioteca do instalador e compilada pelo proprio Makefile dela, numa pasta nossa (caminho absoluto)
SDKBUILD := $(abspath $(BUILD))/sdk
CXXFLAGS := -std=c++17 -O2 -g -fno-exceptions -fno-rtti -Wall -Wextra -Werror -MMD -MP $(SAN) -I. -I$(SDK) -I$(SDKDIR)/third_party/monocypher-4.0.2 -I$(SDKDIR)/third_party/monocypher-4.0.2/optional

LIB_OBJ := $(BUILD)/msg.o $(BUILD)/decoder.o $(BUILD)/harden.o $(BUILD)/worker.o $(BUILD)/daemon.o $(BUILD)/instctl.o
TESTS := $(BUILD)/test_msg $(BUILD)/test_decoder $(BUILD)/test_harden $(BUILD)/test_worker $(BUILD)/test_daemon $(BUILD)/test_instctl
# todos os objetos do sdk (instalador, verificador, zstd de descompressao, monocypher)
SDKOBJS = $$(find $(SDKBUILD) -name '*.o' ! -name build.o ! -path '*/compress/*' | sort)
SDKTOBJS = $$(find $(SDKBUILD) -name '*.o' | sort)

all: $(BUILD)/installd $(BUILD)/instctl

test: $(TESTS)
> for t in $(TESTS); do ./$$t || exit 1; done

# O make do sdk roda sempre (so ele sabe o que mudou la); o carimbo so avanca se algum objeto mudou, e ai
# os programas daqui sao religados. Sem isso o installd ficava com a biblioteca do primeiro build.
$(SDKBUILD)/.built: FORCE
> $(MAKE) -C $(SDKDIR) lib BUILD=$(SDKBUILD) CXX="$(CXX)" CC="$(CC)" CXXFLAGS_EXTRA="$(SAN)"
> if [ ! -e $@ ] || [ -n "$$(find $(SDKBUILD) -name '*.o' -newer $@)" ]; then touch $@; fi

# so os testes precisam de build.o e da compressao (para montar pacotes)
$(SDKBUILD)/.tbuilt: $(SDKBUILD)/.built FORCE
> $(MAKE) -C $(SDKDIR) testlib BUILD=$(SDKBUILD) CXX="$(CXX)" CC="$(CC)" CXXFLAGS_EXTRA="$(SAN)"
> if [ ! -e $@ ] || [ -n "$$(find $(SDKBUILD) -name '*.o' -newer $@)" ]; then touch $@; fi

$(BUILD)/%.o: %.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/installd: main.cpp $(LIB_OBJ) $(SDKBUILD)/.built
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) main.cpp $(LIB_OBJ) $(SDKOBJS) -o $@

$(BUILD)/instctl: instctl_main.cpp $(BUILD)/instctl.o $(BUILD)/msg.o $(SDKBUILD)/.built
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) instctl_main.cpp $(BUILD)/instctl.o $(BUILD)/msg.o $(SDKOBJS) -o $@

$(BUILD)/test_%: tests/test_%.cpp $(LIB_OBJ) $(SDKBUILD)/.tbuilt
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) tests/test_$*.cpp $(LIB_OBJ) $(SDKTOBJS) -o $@

clean:
> rm -rf $(BUILD)

-include $(wildcard $(BUILD)/*.d)
FORCE:
.PHONY: all test clean FORCE
