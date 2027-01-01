# SPDX-License-Identifier: GPL-2.0-only

$(call opt_enum,  FONT,         vga,  vga 8x8)
$(call opt_help,  FONT, Font used by the framebuffer console)
$(call opt_enum,  HFMT,         A,    A a)
$(call opt_help,  HFMT, Hex format used by numfmt)
$(call opt_range, MAX_CPUS,     16,   2,24)
$(call opt_help,  MAX_CPUS, Number of maximum software supported CPUs)
$(call opt_bool,  FPA_SELFTEST, false)
$(call opt_help,  FPA_SELFTEST, Enables fpa_selftest)
$(call opt_bool,  IPI_TEST, false)
$(call opt_help,  IPI_TEST, Enables ipi_selftest)
$(call opt_range, IPI_TEST_PANIC, 0, 0, 13)
$(call opt_help,  IPI_TEST_PANIC, Selects which panic scenario to force (0 means no panic))
$(call opt_bool,  MEMBLOCK_DEBUG, false)
$(call opt_help,  MEMBLOCK_DEBUG, Enables VERBOSE_MEMBLOCK_OUTPUT)
$(call opt_bool,  LOCK_STATS, false)
$(call opt_help,  LOCK_STATS, Adds statistics to locks)
$(call opt_bool,  BUDDY_STRESS, false)
$(call opt_help,  BUDDY_STRESS, Enables buddy_smp_test)
$(call opt_bool,  SLUB_STRESS, false)
$(call opt_help,  SLUB_STRESS, Enables slub_smp_test)
$(call opt_bool,  PCI_DEBUG, false)
$(call opt_help,  PCI_DEBUG, Enables pci_print_dev during pci_init)
$(call opt_bool,  TSC_LOG, false)
$(call opt_help,  TSC_LOG, Enables printf during tsc_sync_check)
$(call opt_requires_cmp,IPI_TEST,true,MAX_CPUS,2,ge)
$(call opt_requires,BUDDY_STRESS,true,LOCK_STATS,true)
$(call opt_requires,SLUB_STRESS,true,LOCK_STATS,true)

# Flags, per value (FLAG_<NAME>_<value>) or for any value (FLAG_<NAME>)
FLAG_FONT_vga := -DFONT_SELECTION=0
FLAG_FONT_8x8 := -DFONT_SELECTION=1
FLAG_HFMT_A := -DSTANDARD_HEX_FMT="'A'"
FLAG_HFMT_a := -DSTANDARD_HEX_FMT="'a'"
FLAG_MAX_CPUS = -DMAX_SUPPORTED_CPUS=$(MAX_CPUS)
FLAG_FPA_SELFTEST_true := -DFPA_SELFTEST
FLAG_IPI_TEST_true := -DIPI_TEST
FLAG_IPI_TEST_PANIC = -DIPI_TEST_PANIC=$(IPI_TEST_PANIC)
FLAG_MEMBLOCK_DEBUG_true := -DVERBOSE_MEMBLOCK_OUTPUT
FLAG_LOCK_STATS_true := -DLOCK_STATS
FLAG_BUDDY_STRESS_true := -DBUDDY_STRESS_TEST
FLAG_SLUB_STRESS_true := -DSLUB_STRESS_TEST

$(call opt_warn_unknown)
$(call opt_resolve)
$(call opt_check_reqs)

CONFIG = $(foreach o,$(OPTIONS),$($(o)))

.PHONY: FORCE help
.config.stamp: FORCE
	@echo '$(CONFIG)' | cmp -s - $@ || echo '$(CONFIG)' > $@

help:
	@$(foreach s,$(OPTIONS),printf '%-14s: %-7s (DEFAULT: %s) (%s)\n' $(s) $($(s)) $(OPT_DEFAULT_$(s)) "$(call opt_allowed,$(s))"; printf '	%s\n' "$(OPT_HELP_$(s))";)
