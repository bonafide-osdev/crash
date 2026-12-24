MODULE_NAME = crash
C_CODE = main.c
ASM_CODE =
CLEAN =
ALL_TARGETS =

LDOPTS = $(STAGING)/lib/libvfs.a $(STAGING)/lib/libudp.a $(STAGING)/lib/libcon.a $(STAGING)/lib/libauth.a $(STAGING)/lib/libthing.a
ALL_OBJS = $(STAGING)/lib/libvfs.a $(STAGING)/lib/libudp.a $(STAGING)/lib/libcon.a $(STAGING)/lib/libauth.a $(STAGING)/lib/libthing.a

include $(BUILD_HELPERS)/Makefile.user
