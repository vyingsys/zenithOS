# SPDX-License-Identifier: GPL-2.0-only

$(call opt_enum,  FONT,         vga,  vga 8x8)
$(call opt_enum,  HFMT,         A,    A a)
$(call opt_range, MAX_CPUS,     16,   2,24)
$(call opt_bool,  FPA_SELFTEST, false)

# Flags, per value (FLAG_<NAME>_<value>) or for any value (FLAG_<NAME>)
FLAG_FONT_vga := -DFONT_SELECTION=0
FLAG_FONT_8x8 := -DFONT_SELECTION=1
FLAG_HFMT_A := -DSTANDARD_HEX_FMT="'A'"
FLAG_HFMT_a := -DSTANDARD_HEX_FMT="'a'"
FLAG_MAX_CPUS = -DMAX_SUPPORTED_CPUS=$(MAX_CPUS)
FLAG_FPA_SELFTEST_true := -DFPA_SELFTEST

$(call opt_warn_unknown)
$(call opt_resolve)

CONFIG = $(foreach o,$(OPTIONS),$($(o)))

.PHONY: FORCE
.config.stamp: FORCE
	@echo '$(CONFIG)' | cmp -s - $@ || echo '$(CONFIG)' > $@