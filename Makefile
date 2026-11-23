export CC = gcc
export CX = g++
export LD = ld
export ROOT_DIR = 		$(CURDIR)
export BUILD_DIR = 		$(ROOT_DIR)/_build
export LINKER_FILE = 	$(ROOT_DIR)/linker.ld

SUBDIRS = kernel
.PHONY: all $(SUBDIRS)
all: $(SUBDIRS)
$(SUBDIRS):
	$(MAKE) -C $@

clean: $(addprefix clean-, $(SUBDIRS))
clean-%:
	$(MAKE) -C $* clean