# SPDX-License-Identifier: GPL-2.0-only
CONFIG_CFLAGS :=
CONF ?= build.conf
OPTIONS := FONT HFMT MAX_CPUS FPA_SELFTEST

conf_get  = $(shell sed -n 's/^[[:space:]]*$(1)[[:space:]]*=[[:space:]]*\([^#[:space:]]*\).*/\1/p' $(CONF) 2>/dev/null | tail -n 1)
conf_load = $(if $(2),$(eval $(1) := $(2)))
$(foreach o,$(OPTIONS),$(call conf_load,$(o),$(call conf_get,$(o))))
CONF_KEYS := $(shell sed -n 's/^[[:space:]]*\([^#=[:space:]][^=[:space:]]*\)[[:space:]]*=.*/\1/p' $(CONF) 2>/dev/null)
$(foreach k,$(filter-out $(OPTIONS),$(CONF_KEYS)),$(warning $(CONF): unknown option '$(k)', ignored))

FONT ?= vga
ifeq ($(FONT),vga)
    CONFIG_CFLAGS += -DFONT_SELECTION=0
else ifeq ($(FONT),8x8)
    CONFIG_CFLAGS += -DFONT_SELECTION=1
else
    $(error FONT not valid: $(FONT). Use vga or 8x8)
endif

HFMT ?= A
ifneq ($(filter $(HFMT),A a),)
    CONFIG_CFLAGS += -DSTANDARD_HEX_FMT="'$(HFMT)'"
else
    $(error HFMT not valid: $(HFMT). Use A or a)
endif

MAX_CPUS ?= 16
$(intcmp $(MAX_CPUS),1,$(error MAX_CPUS must be in range 1..24))
$(intcmp $(MAX_CPUS),24,,,$(error MAX_CPUS must be in range 1..24))
CONFIG_CFLAGS += -DMAX_SUPPORTED_CPUS=$(MAX_CPUS)

FPA_SELFTEST ?= false
ifeq ($(FPA_SELFTEST),true)
    CONFIG_CFLAGS += -DFPA_SELFTEST
else ifneq ($(FPA_SELFTEST),false)
    $(error FPA_SELFTEST not valid: $(FPA_SELFTEST). Use true or false)
endif

CONFIG = $(FONT) $(HFMT) $(MAX_CPUS) $(FPA_SELFTEST)

.PHONY: FORCE
.config.stamp: FORCE
	@echo '$(CONFIG)' | cmp -s - $@ || echo '$(CONFIG)' > $@
