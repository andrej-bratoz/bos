# Keyboard layouts: every file in kernel/drivers/input/layouts is tested, and
# that every character has a glyph in the console font.
TEST_SOURCES := kernel/drivers/input/kLayout.cpp kernel/drivers/input/kCompose.cpp \
                $(patsubst $(ROOT_DIR)/%,%,$(wildcard $(ROOT_DIR)/kernel/drivers/input/layouts/*.cpp)) \
                common/gfx/fonts/FontTerminus16.cpp common/base/utf8.c
