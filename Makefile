MODULE_NAME = crash
C_CODE = main.c
ASM_CODE =
CLEAN =
ALL_TARGETS = terminal

LDOPTS = $(STAGING)/lib/libvfs.a $(STAGING)/lib/libudp.a $(STAGING)/lib/libcon.a $(STAGING)/lib/libauth.a $(STAGING)/lib/libthing.a $(STAGING)/lib/libdevmgr.a
ALL_OBJS = $(STAGING)/lib/libvfs.a $(STAGING)/lib/libudp.a $(STAGING)/lib/libcon.a $(STAGING)/lib/libauth.a $(STAGING)/lib/libthing.a $(STAGING)/lib/libdevmgr.a

include $(BUILD_HELPERS)/Makefile.user

terminal:
	$(Q)$(MAKE) -C terminal all

install: install-terminal
install-terminal: all
	@mkdir -p $(DESTDIR)/progs
	@cp terminal/terminal.bin $(DESTDIR)/progs/

.PHONY: terminal install-terminal
