# Unit tests, built for Linux and run there. Every folder in test/ but support/
# is one test program; its test.mk names the files from the rest of the tree
# that it tests. Invoked by the top-level Makefile; see docs/TESTING.md.
#
#   make test                   build and run all
#   make test T=fat             only test/fat
#   make test T=fat F=rename    only its tests with "rename" in the name

ROOT_DIR  ?= $(abspath ..)
BUILD_DIR ?= $(ROOT_DIR)/_build
HOST_CXX  ?= g++
HOST_CC   ?= gcc
OUT       := $(BUILD_DIR)/test

# Sanitizers turn a memory error or undefined behaviour into a failed test.
SANITIZE := -fsanitize=address,undefined -fno-sanitize-recover=all
COMMON   := -g -O1 -Wall -Wextra -fno-omit-frame-pointer $(SANITIZE) -MMD -MP \
            -I$(ROOT_DIR)/test/support -I$(ROOT_DIR)/kernel -I$(ROOT_DIR)/common \
            -I$(ROOT_DIR)/include -DBOS_HOST_TEST
CXXFLAGS := -std=c++20 $(COMMON)
CFLAGS   := -std=gnu11 $(COMMON)

ALL_TESTS := $(filter-out support,$(notdir $(patsubst %/,%,$(wildcard $(ROOT_DIR)/test/*/))))
TESTS     := $(or $(T),$(ALL_TESTS))
$(if $(filter-out $(ALL_TESTS),$(TESTS)),$(error No test folder test/$(filter-out $(ALL_TESTS),$(TESTS))))

# test/<name>/*.cpp plus the TEST_SOURCES of its test.mk, as objects.
obj = $(patsubst $(ROOT_DIR)/%,$(OUT)/obj/%.o,$(1))
define READ_TEST
TEST_SOURCES :=
-include $(ROOT_DIR)/test/$(1)/test.mk
test_$(1)_OBJS := $$(call obj,$$(wildcard $(ROOT_DIR)/test/$(1)/*.cpp $(ROOT_DIR)/test/$(1)/*.c) \
                              $$(addprefix $(ROOT_DIR)/,$$(TEST_SOURCES)))
endef
$(foreach t,$(TESTS),$(eval $(call READ_TEST,$(t))))

# The fakes go into an archive: the linker takes one only if nothing else has it.
MAIN_OBJ  := $(call obj,$(ROOT_DIR)/test/support/main.cpp)
FAKE_OBJS := $(call obj,$(filter-out %/main.cpp,$(wildcard $(ROOT_DIR)/test/support/*.cpp)))
FAKES     := $(OUT)/fakes.lib

.PHONY: run build
run: build
	@failed=; for t in $(TESTS); do \
		echo "$$t:"; \
		$(OUT)/$$t $(F) || failed="$$failed $$t"; \
	done; \
	if [ -n "$$failed" ]; then echo "FAILED:$$failed"; exit 1; fi; \
	echo "All tests passed."

build: $(TESTS:%=$(OUT)/%)

define LINK_TEST
$(OUT)/$(1): $$(test_$(1)_OBJS) $(MAIN_OBJ) $(FAKES)
	$(HOST_CXX) $(SANITIZE) -o $$@ $$(test_$(1)_OBJS) $(MAIN_OBJ) $(FAKES)
endef
$(foreach t,$(TESTS),$(eval $(call LINK_TEST,$(t))))

$(FAKES): $(FAKE_OBJS)
	@mkdir -p $(dir $@)
	rm -f $@
	ar rcs $@ $^

$(OUT)/obj/%.cpp.o: $(ROOT_DIR)/%.cpp
	@mkdir -p $(dir $@)
	$(HOST_CXX) $(CXXFLAGS) -c $< -o $@

$(OUT)/obj/%.c.o: $(ROOT_DIR)/%.c
	@mkdir -p $(dir $@)
	$(HOST_CC) $(CFLAGS) -c $< -o $@

-include $(shell find $(OUT)/obj -name '*.d' 2>/dev/null)
