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
OPT_REQS :=
CONFIG_CFLAGS :=

opt_register = $(eval OPTIONS += $(1)) $(eval OPT_KIND_$(1) := $(2)) $(eval OPT_DEFAULT_$(1) := $(3))

opt_bool  = $(call opt_register,$(strip $(1)),bool,$(strip $(2))) \
            $(eval OPT_VALUES_$(strip $(1)) := true false)
opt_enum  = $(call opt_register,$(strip $(1)),enum,$(strip $(2))) \
            $(eval OPT_VALUES_$(strip $(1)) := $(strip $(3)))
opt_range = $(call opt_register,$(strip $(1)),range,$(strip $(2))) \
            $(eval OPT_MIN_$(strip $(1)) := $(strip $(3))) \
            $(eval OPT_MAX_$(strip $(1)) := $(strip $(4)))

opt_req_add = $(eval OPT_REQS += $(strip $(1))) \
                $(eval OPT_REQS_$(strip $(1))_IF := $(strip $(2))) \
                $(eval OPT_REQS_$(strip $(1))_IFVALS := $(strip $(3))) \
                $(eval OPT_REQS_$(strip $(1))_DEP := $(strip $(4))) \
                $(eval OPT_REQS_$(strip $(1))_DEPVALS := $(strip $(5))) \
                $(eval OPT_REQS_$(strip $(1))_OP := $(strip $(6)))
opt_req_check_name = $(if $(filter $(1),$(OPTIONS)),,$(error $(1) not found in OPTIONS ($(OPTIONS))))
opt_req_filter_val = $(filter-out $(OPT_VALUES_$(1)),$(2))
opt_req_filter_err = $(error Invalid val for $(1): $(call opt_req_filter_val,$(1),$(2)))
opt_req_filter_kind_err = $(error $(OPT_REQS_$(1)_OP) requires a range, but $(OPT_REQS_$(1)_DEP) is $(OPT_KIND_$(OPT_REQS_$(1)_DEP)))
opt_req_check_val = $(if $(filter range,$(OPT_KIND_$(1))),,$(if $(call opt_req_filter_val,$(1),$(2)),$(call opt_req_filter_err,$(1),$(2))))
opt_req_check_op = $(if $(filter $(1),$(OPT_OPS)),,$(error $(1) not found in OPS ($(OPT_OPS))))
opt_req_check_kind = $(if $(filter-out in,$(OPT_REQS_$(1)_OP)),$(if $(filter-out range,$(OPT_KIND_$(OPT_REQS_$(1)_DEP))),$(call opt_req_filter_kind_err,$(1))))
opt_req_validate = $(call opt_req_check_name,$(OPT_REQS_$(1)_IF)) \
                    $(call opt_req_check_name,$(OPT_REQS_$(1)_DEP)) \
                    $(call opt_req_check_op,$(OPT_REQS_$(1)_OP)) \
                    $(call opt_req_check_kind,$(1)) \
                    $(call opt_req_check_val,$(OPT_REQS_$(1)_IF),$(OPT_REQS_$(1)_IFVALS)) \
                    $(call opt_req_check_val,$(OPT_REQS_$(1)_DEP),$(OPT_REQS_$(1)_DEPVALS))
opt_requires = $(call opt_req_add,$(words $(OPT_REQS)),$(1),$(2),$(3),$(4),in)
opt_requires_cmp = $(call opt_req_add,$(words $(OPT_REQS)),$(1),$(2),$(3),$(4),$(5))

OPT_OPSYM_lt := <
OPT_OPSYM_le := <=
OPT_OPSYM_eq := ==
OPT_OPSYM_ge := >=
OPT_OPSYM_gt := >
OPT_OPS := in lt le eq ge gt

opt_req_ifval = $($(OPT_REQS_$(1)_IF))
opt_req_dep = $($(OPT_REQS_$(1)_DEP))
opt_req_depvals = $(if $(filter in,$(OPT_REQS_$(1)_OP)),$(subst $(space), or ,$(OPT_REQS_$(1)_DEPVALS)),$(OPT_OPSYM_$(OPT_REQS_$(1)_OP)) $(OPT_REQS_$(1)_DEPVALS))
opt_req_active = $(filter $(call opt_req_ifval,$(1)),$(OPT_REQS_$(1)_IFVALS))
opt_req_met_in = $(filter $(call opt_req_dep,$(1)),$(OPT_REQS_$(1)_DEPVALS))
opt_req_met_lt = $(intcmp $(call opt_req_dep,$(1)),$(OPT_REQS_$(1)_DEPVALS),ok,,)
opt_req_met_le = $(intcmp $(call opt_req_dep,$(1)),$(OPT_REQS_$(1)_DEPVALS),ok,ok,)
opt_req_met_eq = $(intcmp $(call opt_req_dep,$(1)),$(OPT_REQS_$(1)_DEPVALS),,ok,)
opt_req_met_ge = $(intcmp $(call opt_req_dep,$(1)),$(OPT_REQS_$(1)_DEPVALS),,ok,ok)
opt_req_met_gt = $(intcmp $(call opt_req_dep,$(1)),$(OPT_REQS_$(1)_DEPVALS),,,ok)
opt_req_met = $(call opt_req_met_$(OPT_REQS_$(1)_OP),$(1))
opt_req_msg = $(OPT_REQS_$(1)_IF)=$(call opt_req_ifval,$(1)) requires $(OPT_REQS_$(1)_DEP) to be $(call opt_req_depvals,$(1)) (is $(call opt_req_dep,$(1)))
opt_check_req = $(if $(call opt_req_active,$(1)),$(if $(call opt_req_met,$(1)),,$(error $(call opt_req_msg,$(1)))))
opt_check_reqs = $(foreach n,$(OPT_REQS),$(call opt_req_validate,$(n))) $(foreach n,$(OPT_REQS),$(call opt_check_req,$(n)))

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
