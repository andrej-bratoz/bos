# Tests of the sys library (user/libex/sys). TEST_LIBS compiles all of
# its .c and .cpp files into this test, like APP_LIBS does for a program.
# Programs get the UTF-8 codec from common.lib; a test lists it.
TEST_LIBS    := sys
TEST_SOURCES := common/base/utf8.c
