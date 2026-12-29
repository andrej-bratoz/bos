# Which programs and libraries there are, and the settings from their optional
# app.mk and lib.mk files (see docs/PROGRAMS.md). Included by the top-level
# Makefile and by user/Makefile.
#
# For each folder <f> in user/apps:  app_<f>_NAME, _EXCLUDE, _INCLUDE, _FLAGS, _LIBS.
# For each folder <f> in user/libex:  lib_<f>_NAME, _EXCLUDE, _INCLUDE, _FLAGS.
# Names are in lower case: setup for setup.exe, gui for gui.lib.

APP_FOLDERS := $(notdir $(patsubst %/,%,$(wildcard $(ROOT_DIR)/user/apps/*/)))
LIB_FOLDERS := $(notdir $(patsubst %/,%,$(wildcard $(ROOT_DIR)/user/libex/*/)))

to_lower = $(shell echo '$(strip $(1))' | tr A-Z a-z)

define READ_APP
APP_NAME    :=
APP_EXCLUDE :=
APP_INCLUDE :=
APP_FLAGS   :=
APP_LIBS    :=
-include $(ROOT_DIR)/user/apps/$(1)/app.mk
app_$(1)_NAME    := $$(call to_lower,$$(or $$(strip $$(APP_NAME)),$(1)))
app_$(1)_EXCLUDE := $$(APP_EXCLUDE)
app_$(1)_INCLUDE := $$(APP_INCLUDE)
app_$(1)_FLAGS   := $$(APP_FLAGS)
app_$(1)_LIBS    := $$(call to_lower,$$(APP_LIBS))
endef
$(foreach f,$(APP_FOLDERS),$(eval $(call READ_APP,$(f))))

define READ_LIB
LIB_NAME    :=
LIB_EXCLUDE :=
LIB_INCLUDE :=
LIB_FLAGS   :=
-include $(ROOT_DIR)/user/libex/$(1)/lib.mk
lib_$(1)_NAME    := $$(call to_lower,$$(or $$(strip $$(LIB_NAME)),$(1)))
lib_$(1)_EXCLUDE := $$(LIB_EXCLUDE)
lib_$(1)_INCLUDE := $$(LIB_INCLUDE)
lib_$(1)_FLAGS   := $$(LIB_FLAGS)
endef
$(foreach f,$(LIB_FOLDERS),$(eval $(call READ_LIB,$(f))))

APP_NAMES := $(foreach f,$(APP_FOLDERS),$(app_$(f)_NAME))
LIB_NAMES := $(foreach f,$(LIB_FOLDERS),$(lib_$(f)_NAME))
