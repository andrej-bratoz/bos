# Which programs there are, and the settings from their optional app.mk files
# (see docs/PROGRAMS.md). Included by the top-level Makefile and by user/Makefile.
#
# For each folder <f> in user/apps: <f>_NAME, <f>_EXCLUDE, <f>_INCLUDE and <f>_FLAGS.

APP_FOLDERS := $(notdir $(patsubst %/,%,$(wildcard $(ROOT_DIR)/user/apps/*/)))

define READ_APP
APP_NAME    :=
APP_EXCLUDE :=
APP_INCLUDE :=
APP_FLAGS   :=
-include $(ROOT_DIR)/user/apps/$(1)/app.mk
$(1)_NAME    := $$(shell echo '$$(or $$(strip $$(APP_NAME)),$(1))' | tr a-z A-Z)
$(1)_EXCLUDE := $$(APP_EXCLUDE)
$(1)_INCLUDE := $$(APP_INCLUDE)
$(1)_FLAGS   := $$(APP_FLAGS)
endef
$(foreach app,$(APP_FOLDERS),$(eval $(call READ_APP,$(app))))

# SETUP for the program SETUP.ELF
APP_NAMES := $(foreach app,$(APP_FOLDERS),$($(app)_NAME))
