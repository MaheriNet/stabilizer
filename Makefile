# Stabilizer - Copyright (c) 2026 Kourosh Maheri. SPDX-License-Identifier: MIT
# Stabilizer build
#   make                    -> QNX build with qcc (requires: source ~/qnx800/qnxsdp-env.sh)
#   make ARCH=x86_64        -> QNX x86_64 target (default: aarch64le)
#   make HOST=1             -> native Linux build with gcc (for quick logic testing)
#   make test               -> scenario tests on the host (with vs without Stabilizer)

ARCH ?= aarch64le

ifeq ($(HOST),1)
CC      = gcc
CFLAGS  = -Wall -Wextra -O2
OUTDIR  = build/host
else
CC      = qcc
CFLAGS  = -Vgcc_nto$(ARCH) -Wall -O2
OUTDIR  = build/$(ARCH)
endif

LDFLAGS =

LAYERS = observation:trace_reader \
         calibration:baseline \
         prediction:quantum_interface \
         prevention:load_shedding \
         decision:override_handler \
         actuation:process_manager \
         verification:feedback_loop

layer = $(word 1,$(subst :, ,$1))
src   = src/$(call layer,$1)/$(word 2,$(subst :, ,$1)).c
bin   = $(OUTDIR)/stabilizer-$(call layer,$1)

TARGETS = $(foreach l,$(LAYERS),$(call bin,$l))

# QNX Screen GUI apps and the QNX message-passing CLI (QNX builds only)
ifneq ($(HOST),1)
TARGETS += $(OUTDIR)/stabilizer-demo $(OUTDIR)/stabilizer-term $(OUTDIR)/stabilizer $(OUTDIR)/stabilizer-shot
endif

all: $(TARGETS)

$(OUTDIR)/stabilizer-demo: src/gui/demo.c src/gui/draw.h src/gui/font9x15.h src/common/stabilizer.h src/common/stabilizer_ipc.h | $(OUTDIR)
	$(CC) $(CFLAGS) -Isrc/common -o $@ $< -lscreen -lm

$(OUTDIR)/stabilizer-shot: src/tools/screenshot.c | $(OUTDIR)
	$(CC) $(CFLAGS) -o $@ $< -lscreen

$(OUTDIR)/stabilizer: src/cli/stabilizer.c src/common/stabilizer_ipc.h | $(OUTDIR)
	$(CC) $(CFLAGS) -Isrc/common -o $@ $<

$(OUTDIR)/stabilizer-term: src/gui/terminal.c src/gui/font9x15.h src/common/stabilizer.h src/common/stabilizer_ipc.h | $(OUTDIR)
	$(CC) $(CFLAGS) -Isrc/common -o $@ $< -lscreen

define LAYER_RULE
$(call bin,$1): $(call src,$1) src/common/stabilizer.h | $(OUTDIR)
	$$(CC) $$(CFLAGS) -Isrc/common -o $$@ $$< $$(LDFLAGS)
endef
$(foreach l,$(LAYERS),$(eval $(call LAYER_RULE,$l)))

$(OUTDIR):
	mkdir -p $@

# Scenario tests run on the host (QNX headers replaced by tests/stubs).
test: build/host/test_scenarios
	build/host/test_scenarios

build/host/test_scenarios: tests/test_scenarios.c src/gui/demo.c src/gui/incidents.h src/gui/draw.h src/common/stabilizer_ipc.h
	mkdir -p build/host
	gcc -Wall -Wextra -O1 -Itests/stubs -Isrc/common -Isrc/gui -o $@ $< -lm -lpthread

clean:
	rm -rf build/host build/aarch64le build/x86_64

.PHONY: all clean test
