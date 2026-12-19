# SPDX-License-Identifier: GPL-2.0-only
#
#   $(call opt_bool,NAME,DEFAULT)
#   $(call opt_enum,NAME,DEFAULT,VALUES)
#   $(call opt_range,NAME,DEFAULT,MIN,MAX)
#
# Arguments are stripped, so the table can be aligned.
#
# The value of an option comes from, in order of priority:
#   1. the make command line
#   2. the CONF file (build.conf by default)
#   3. the default given in the declaration
#
# The compiler flags of an option are taken from FLAG_<NAME>_<value> if
# that variable exists, otherwise from FLAG_<NAME> (which may be empty).
# They are appended to CONFIG_CFLAGS in declaration order.

CONF ?= build.conf

empty :=
space := $(empty) $(empty)

OPTIONS :=
CONFIG_CFLAGS :=

opt_register = $(eval OPTIONS += $(1)) $(eval OPT_KIND_$(1) := $(2)) $(eval OPT_DEFAULT_$(1) := $(3))

opt_bool  = $(call opt_register,$(strip $(1)),bool,$(strip $(2))) \
            $(eval OPT_VALUES_$(strip $(1)) := true false)
opt_enum  = $(call opt_register,$(strip $(1)),enum,$(strip $(2))) \
            $(eval OPT_VALUES_$(strip $(1)) := $(strip $(3)))
opt_range = $(call opt_register,$(strip $(1)),range,$(strip $(2))) \
            $(eval OPT_MIN_$(strip $(1)) := $(strip $(3))) \
            $(eval OPT_MAX_$(strip $(1)) := $(strip $(4)))

# Validation, one macro per kind. $(1) is the option name.
opt_use_list = $(subst $(space), or ,$(OPT_VALUES_$(1)))

opt_check_bool  = $(if $(filter $($(1)),$(OPT_VALUES_$(1))),,$(error $(1) not valid: $($(1)). Use $(opt_use_list)))
opt_check_enum  = $(if $(filter $($(1)),$(OPT_VALUES_$(1))),,$(error $(1) not valid: $($(1)). Use $(opt_use_list)))
opt_check_range = $(intcmp $($(1)),$(OPT_MIN_$(1)),$(error $(1) must be in range $(OPT_MIN_$(1))..$(OPT_MAX_$(1))))\
                  $(intcmp $($(1)),$(OPT_MAX_$(1)),,,$(error $(1) must be in range $(OPT_MIN_$(1))..$(OPT_MAX_$(1))))

# Reads the last 'NAME = value' line of $(CONF), if any.
conf_get = $(shell sed -n 's/^[[:space:]]*$(1)[[:space:]]*=[[:space:]]*\([^#[:space:]]*\).*/\1/p' $(CONF) 2>/dev/null | tail -n 1)

# A value already set on the command line wins: make ignores the := below.
opt_set_conf    = $(if $(2),$(eval $(1) := $(2)))
opt_set_default = $(eval $(1) ?= $(OPT_DEFAULT_$(1)))

opt_flags       = $(if $(filter undefined,$(origin FLAG_$(1)_$($(1)))),$(FLAG_$(1)),$(FLAG_$(1)_$($(1))))
opt_add_flags   = $(if $(2),$(eval CONFIG_CFLAGS += $(2)))

opt_resolve_one = $(call opt_set_conf,$(1),$(call conf_get,$(1))) \
                  $(call opt_set_default,$(1)) \
                  $(call opt_check_$(OPT_KIND_$(1)),$(1)) \
                  $(call opt_add_flags,$(1),$(call opt_flags,$(1)))

# Call once, after all the options have been declared.
opt_resolve = $(foreach o,$(OPTIONS),$(call opt_resolve_one,$(o)))

# Anything in $(CONF) that is not a declared option is ignored, with a warning.
opt_warn_unknown = $(foreach k,$(filter-out $(OPTIONS),$(shell sed -n 's/^[[:space:]]*\([^\#=[:space:]][^=[:space:]]*\)[[:space:]]*=.*/\1/p' $(CONF) 2>/dev/null)),$(warning $(CONF): unknown option '$(k)', ignored))

opt_allowed_bool = $(call opt_use_list,$(1))
opt_allowed_enum = $(call opt_use_list,$(1))
opt_allowed_range = $(OPT_MIN_$(1))..$(OPT_MAX_$(1))
opt_allowed = $(call opt_allowed_$(OPT_KIND_$(1)),$(1))

opt_help = $(eval OPT_HELP_$(strip $(1)) := $(strip $(2)))
