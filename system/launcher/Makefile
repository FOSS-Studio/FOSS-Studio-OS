# SPDX-License-Identifier: LicenseRef-FOSSStudio-TBD
.RECIPEPREFIX = >
CXX ?= g++
BUILD ?= build
SAN ?=
CXXFLAGS := -std=c++17 -O2 -g -fno-exceptions -fno-rtti -Wall -Wextra -Werror -MMD -MP $(SAN) -I.
# msg.h existe no dds e no appsd: cada objeto e compilado do proprio diretorio, com nome diferente
OBJ := $(BUILD)/grid.o $(BUILD)/gesture.o $(BUILD)/text.o $(BUILD)/view.o $(BUILD)/applink.o
DDS_OBJ := $(BUILD)/dds_client.o $(BUILD)/dds_msg.o
DDSD_OBJ := $(addprefix $(BUILD)/dds_,core.o ctl.o uidtab.o memfd_alloc.o server.o scene.o mapped_alloc.o compositor.o fbout.o drmout.o ddsd.o input.o)
APPSD_OBJ := $(BUILD)/appsd_msg.o
UNIT := $(BUILD)/test_grid $(BUILD)/test_gesture $(BUILD)/test_text $(BUILD)/test_view $(BUILD)/test_applink
TESTS := $(UNIT) $(BUILD)/test_e2e

all: $(BUILD)/launcher

$(BUILD)/launcher: launcher.cpp $(OBJ) $(DDS_OBJ) $(APPSD_OBJ)
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@

# o teste de ponta a ponta roda o executavel: o caminho dele e passado ao teste
test: $(TESTS)
> for t in $(UNIT); do ./$$t || exit 1; done
> LAUNCHER_BIN=$(BUILD)/launcher ./$(BUILD)/test_e2e

$(BUILD)/dds_%.o: ../dds/%.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -c $< -o $@
$(BUILD)/appsd_msg.o: ../appsd/msg.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -c $< -o $@
$(BUILD)/%.o: %.cpp
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD)/test_e2e: tests/test_e2e.cpp tests/check.h $(OBJ) $(APPSD_OBJ) $(DDS_OBJ) $(DDSD_OBJ) $(BUILD)/launcher
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@

$(BUILD)/test_%: tests/test_%.cpp tests/check.h $(OBJ) $(APPSD_OBJ)
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@

# devhost: o DDS e o launcher como processos comuns, tela numa janela X11 (precisa de -lX11; fora do `all`)
$(BUILD)/devhost: devhost.cpp fakeappsd.h $(OBJ) $(APPSD_OBJ) $(DDS_OBJ) $(DDSD_OBJ)
> mkdir -p $(dir $@)
> $(CXX) $(CXXFLAGS) $(filter %.cpp %.o,$^) -o $@ -lX11

# confere sem X (e, se houver xvfb-run, com X de mentira): o launcher aparece na tela do DDS
test-devhost: $(BUILD)/devhost $(BUILD)/launcher
> $(BUILD)/devhost --headless --check --seconds 8 --launcher $(BUILD)/launcher
> if command -v xvfb-run >/dev/null 2>&1; then xvfb-run -a $(BUILD)/devhost --check --seconds 8 --tap-cell 1 --launcher $(BUILD)/launcher; fi

clean:
> rm -rf $(BUILD)

-include $(wildcard $(BUILD)/*.d)
.PHONY: all test test-devhost clean
