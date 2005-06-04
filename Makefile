MODULE_NAME = crash
C_CODE = main.c
CPP_CODE = 
ASM_CODE = 
CLEAN = 
ALL_TARGETS =
# (libvfs, which crash uses, is linked with libc since svn r696)

include $(BUILD_HELPERS)/Makefile.user
