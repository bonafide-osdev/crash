MODULE_NAME = crash
C_CODE = main.c
CPP_CODE = 
ASM_CODE = 
CLEAN = 
ALL_TARGETS =
# crash links libvfs (svn r532), before libuser, which it uses
LDOPTS = $(STAGING)/lib/libvfs.a
ALL_OBJS = $(STAGING)/lib/libvfs.a

include $(BUILD_HELPERS)/Makefile.user
