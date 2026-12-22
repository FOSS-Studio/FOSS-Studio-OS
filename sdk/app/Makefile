# SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
.RECIPEPREFIX = >
CROSS ?=
CXX ?= $(CROSS)g++
CC ?= $(CROSS)gcc
APP_LDFLAGS ?=
BUILD := build
MC := third_party/monocypher-4.0.2
ZS := third_party/zstd-1.5.7
CXXFLAGS := -std=c++17 -O2 -fno-exceptions -fno-rtti \
  -Wall -Wextra -Werror -MMD -MP -ffile-prefix-map=$(CURDIR)=. \
  -I$(MC) -I$(MC)/optional -I$(ZS)/lib
CXXFLAGS += $(CXXFLAGS_EXTRA)
CFLAGS := -O2 -MMD -MP -ffile-prefix-map=$(CURDIR)=. -I$(MC)
ZFLAGS := -O2 -DZSTD_DISABLE_ASM -MMD -MP -ffile-prefix-map=$(CURDIR)=. \
  -I$(ZS)/lib -I$(ZS)/lib/common

ZDEC_SRC := $(wildcard $(ZS)/lib/common/*.c) $(wildcard $(ZS)/lib/decompress/*.c)
ZCOMP_SRC := $(wildcard $(ZS)/lib/compress/*.c)
ZDEC_OBJ := $(patsubst $(ZS)/%.c,$(BUILD)/zstd/%.o,$(ZDEC_SRC))
ZCOMP_OBJ := $(patsubst $(ZS)/%.c,$(BUILD)/zstd/%.o,$(ZCOMP_SRC))

LIB_OBJ := $(BUILD)/lib/sha256.o $(BUILD)/lib/manifest_text.o $(BUILD)/lib/manifest.o \
  $(BUILD)/lib/package.o $(BUILD)/lib/verify.o $(BUILD)/lib/chunk.o $(BUILD)/lib/frame.o $(BUILD)/lib/keyfile.o $(BUILD)/lib/sysio.o $(BUILD)/lib/scan.o $(BUILD)/lib/output.o $(BUILD)/lib/registry.o $(BUILD)/lib/install.o $(BUILD)/lib/remove.o \
  $(BUILD)/third_party/monocypher.o $(BUILD)/third_party/monocypher-ed25519.o \
  $(ZDEC_OBJ)
TESTS := $(BUILD)/test_sha256 $(BUILD)/test_manifest_text $(BUILD)/test_manifest_keys \
  $(BUILD)/test_manifest_sections $(BUILD)/test_manifest_permissions \
  $(BUILD)/test_manifest_actions $(BUILD)/test_package $(BUILD)/test_package_index \
  $(BUILD)/test_verify $(BUILD)/test_chunks $(BUILD)/test_keyfile $(BUILD)/test_sysio $(BUILD)/test_scan $(BUILD)/test_build $(BUILD)/test_output $(BUILD)/test_registry $(BUILD)/test_install

all: $(LIB_OBJ) $(BUILD)/app

# so a biblioteca (os objetos): quem linka o instalador em outro programa (system/installd) usa este alvo
lib: $(LIB_OBJ)

# a biblioteca mais o que os testes de quem usa o instalador precisam para montar pacotes
testlib: $(LIB_OBJ) $(BUILD)/lib/build.o $(ZCOMP_OBJ)

test: $(TESTS) $(BUILD)/app
> for t in $(TESTS); do ./$$t || exit 1; done
> sh tests/e2e_keygen.sh $(BUILD)/app
> sh tests/e2e_pack.sh $(BUILD)/app
> sh tests/e2e_verify.sh $(BUILD)/app
> sh tests/e2e_manage.sh $(BUILD)/app

$(BUILD)/lib/%.o: lib/%.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/third_party/monocypher.o: $(MC)/monocypher.c
> mkdir -p $(dir $@)
> $(CC) $(CFLAGS) -c $< -o $@

$(BUILD)/third_party/monocypher-ed25519.o: $(MC)/optional/monocypher-ed25519.c
> mkdir -p $(dir $@)
> $(CC) $(CFLAGS) -I$(MC)/optional -c $< -o $@

# zstd: sem -Werror, sem assembly
$(BUILD)/zstd/%.o: $(ZS)/%.c
> mkdir -p $(dir $@)
> $(CC) $(ZFLAGS) -c $< -o $@

# o teste de chunks precisa do lado de compressao para montar pacotes
$(BUILD)/test_chunks: tests/test_chunks.cpp $(LIB_OBJ) $(ZCOMP_OBJ)
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -Ilib $(filter %.cpp %.o,$^) -o $@

$(BUILD)/test_%: tests/test_%.cpp $(LIB_OBJ)
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -Ilib $(filter %.cpp %.o,$^) -o $@

$(BUILD)/app: tool/app.cpp $(LIB_OBJ) $(BUILD)/lib/build.o $(ZCOMP_OBJ)
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -Ilib $(filter %.cpp %.o,$^) -o $@ $(APP_LDFLAGS)

$(BUILD)/test_build: tests/test_build.cpp $(LIB_OBJ) $(BUILD)/lib/build.o $(ZCOMP_OBJ)
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -Ilib $(filter %.cpp %.o,$^) -o $@

$(BUILD)/test_install: tests/test_install.cpp $(LIB_OBJ) $(BUILD)/lib/build.o $(ZCOMP_OBJ)
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -Ilib $(filter %.cpp %.o,$^) -o $@

clean:
> rm -rf $(BUILD)

-include $(shell find $(BUILD) -name '*.d' 2>/dev/null)
.PHONY: all lib testlib test clean
