##### CWirc for HexChat - build settings ######################################
# CWirc (c) Pierre-Philippe Coupard ; changed by Steve Thielemann KX4XD - 2026. GNU GPL
# Defaults install everything for the current user, no root needed :
#   - the plugin goes into HexChat's per-user addons directory, so HexChat
#     loads it automatically at startup
#   - the frontend and extensions go under ~/.local
#
# For a system-wide install, use for example :
#   sudo make install PREFIX=/usr/local \
#        PLUGIN_INSTALL_DIRECTORY=/usr/lib/x86_64-linux-gnu/hexchat/plugins
################################################################################

TARGET_OS?=LINUX
PREFIX?=$(HOME)/.local
PLUGIN_INSTALL_DIRECTORY?=$(HOME)/.config/hexchat/addons
FRONTEND_INSTALL_DIRECTORY?=$(PREFIX)/bin
CWIRC_EXTENSIONS_DIRECTORY?=$(PREFIX)/lib/cwirc/extensions
EXTRA_LDFLAGS?=

################################################################################

VERSION=2.2.0

# Windows is built with CMake and MSVC instead : see README.windows

PLUGIN=cwirc.so
FRONTEND=cwirc_frontend
PRACTICE=practice/cw_practice

RM=/bin/rm
CP=/bin/cp
MKDIR=/bin/mkdir
TAR=tar
PWD=pwd
CC=gcc
STRIP=strip

SRC=src
OBJ=obj
GEN=$(OBJ)/gen

XCHAT_PLUGIN_INCLUDE_PATH=hexchat

CFLAGS:=$(CFLAGS) -Wall -Wstrict-prototypes -O2 -D$(TARGET_OS)
INCS=-I$(GEN) -I$(SRC) -I$(XCHAT_PLUGIN_INCLUDE_PATH)
GTK_CFLAGS=`pkg-config --cflags gtk+-3.0`
LDFLAGS:=$(LDFLAGS) -lm ${EXTRA_LDFLAGS}
ALSA_LDFLAGS=`pkg-config --libs alsa`
GTK_LDFLAGS=`pkg-config --libs gtk+-3.0`

# Portable core, plus the POSIX platform layer
PLUGIN_SRCS=		$(SRC)/plugin.c					\
			$(SRC)/grid.c					\
			$(SRC)/propagation.c				\
			$(SRC)/cwframe.c				\
			$(SRC)/posix/ipc_sysv.c				\
			$(SRC)/posix/platform_posix.c

FRONTEND_SRCS=		$(SRC)/frontend.c				\
			$(SRC)/io.c					\
			$(SRC)/keyer.c					\
			$(SRC)/grid.c					\
			$(SRC)/propagation.c				\
			$(SRC)/cwsound.c				\
			$(SRC)/cwdecoder.c				\
			$(SRC)/cwframe.c				\
			$(SRC)/rcfile.c					\
			$(SRC)/extension.c				\
			$(SRC)/posix/ipc_sysv.c				\
			$(SRC)/posix/platform_posix.c			\
			$(SRC)/posix/sound_alsa.c			\
			$(SRC)/posix/serial_posix.c			\
			$(SRC)/posix/timer_posix.c			\
			$(SRC)/posix/usbkey_evdev.c			\
			$(SRC)/posix/gui_gtk.c			\
			$(SRC)/xpm.c

PRACTICE_SRCS=		practice/cw_practice.c				\
			$(SRC)/posix/ipc_sysv.c				\
			$(SRC)/posix/platform_posix.c

PLUGIN_OBJS=$(patsubst %.c,$(OBJ)/shared/%.o,$(PLUGIN_SRCS))
FRONTEND_OBJS=$(patsubst %.c,$(OBJ)/%.o,$(FRONTEND_SRCS))
PRACTICE_OBJS=$(patsubst %.c,$(OBJ)/%.o,$(PRACTICE_SRCS))
GENERATED=$(GEN)/common.h $(GEN)/sounder_down.h $(GEN)/sounder_up.h

all:	\
			$(PLUGIN) 					\
			$(FRONTEND)					\
			$(PRACTICE)

install:	\
			$(PLUGIN)					\
			$(FRONTEND)					\
			$(PRACTICE)
			$(MKDIR) -p $(PLUGIN_INSTALL_DIRECTORY)
			$(MKDIR) -p $(CWIRC_EXTENSIONS_DIRECTORY)
			$(CP) $(PLUGIN) $(PLUGIN_INSTALL_DIRECTORY)
			$(MKDIR) -p $(FRONTEND_INSTALL_DIRECTORY)
			$(CP) $(FRONTEND) $(FRONTEND_INSTALL_DIRECTORY)
			$(CP) $(PRACTICE) $(CWIRC_EXTENSIONS_DIRECTORY)/

uninstall:
			$(RM) -f $(PLUGIN_INSTALL_DIRECTORY)/$(PLUGIN)
			$(RM) -f $(FRONTEND_INSTALL_DIRECTORY)/$(FRONTEND)
			$(RM) -f $(CWIRC_EXTENSIONS_DIRECTORY)/cw_practice

$(PLUGIN):		$(PLUGIN_OBJS)
			$(CC) -shared -o $@ $(PLUGIN_OBJS) $(LDFLAGS)
			$(STRIP) $@

$(FRONTEND):		$(FRONTEND_OBJS)
			$(CC) -o $@ $(FRONTEND_OBJS) $(GTK_LDFLAGS) $(ALSA_LDFLAGS) $(LDFLAGS)
			$(STRIP) $@

$(PRACTICE):		$(PRACTICE_OBJS)
			$(CC) -o $@ $(PRACTICE_OBJS) $(LDFLAGS)

# Plugin objects are position independent and hidden by default : only the
# hexchat_plugin_* entry points are exported
$(OBJ)/shared/%.o:	%.c $(GENERATED)
			@$(MKDIR) -p $(dir $@)
			$(CC) $(CPPFLAGS) $(CFLAGS) $(INCS) -fPIC -fvisibility=hidden -MMD -MP -c -o $@ $<

$(OBJ)/$(SRC)/posix/gui_gtk.o:	$(SRC)/posix/gui_gtk.c $(GENERATED)
			@$(MKDIR) -p $(dir $@)
			$(CC) $(CPPFLAGS) $(CFLAGS) $(INCS) -I$(SRC)/res $(GTK_CFLAGS) -MMD -MP -c -o $@ $<

$(OBJ)/%.o:		%.c $(GENERATED)
			@$(MKDIR) -p $(dir $@)
			$(CC) $(CPPFLAGS) $(CFLAGS) $(INCS) -MMD -MP -c -o $@ $<

-include $(PLUGIN_OBJS:.o=.d) $(FRONTEND_OBJS:.o=.d) $(PRACTICE_OBJS:.o=.d)

$(GEN)/sounder_down.h:	$(SRC)/res/sounder_down.wav $(OBJ)/mksndinclude
			$(OBJ)/mksndinclude sounder_down $< > $@

$(GEN)/sounder_up.h:	$(SRC)/res/sounder_up.wav $(OBJ)/mksndinclude
			$(OBJ)/mksndinclude sounder_up $< > $@

$(OBJ)/mksndinclude:	$(SRC)/mksndinclude.c $(SRC)/types.h
			@$(MKDIR) -p $(GEN)
			$(CC) $(CPPFLAGS) $(CFLAGS) -I$(SRC) -o $@ $<

$(GEN)/common.h:	Makefile $(SRC)/common.h.in
			@$(MKDIR) -p $(GEN)
			sed -e 's|@VERSION@|$(VERSION)|' \
			    -e 's|@FRONTEND@|$(FRONTEND)|' \
			    -e 's|@FRONTEND_PATH@|$(FRONTEND_INSTALL_DIRECTORY)/$(FRONTEND)|' \
			    -e 's|@EXTENSIONS_DIR@|$(CWIRC_EXTENSIONS_DIRECTORY)|' \
			    $(SRC)/common.h.in > $@

clean:
			$(RM) -f $(FRONTEND)
			$(RM) -f $(PRACTICE)
			$(RM) -f *.so
			$(RM) -rf $(OBJ)
			$(RM) -rf release

########## RELEASE ONLY SECTION ################################################
SRCFILES=	COPYING Changelog Makefile CMakeLists.txt README.md MANUAL LISEZMOI	\
		RELEASE_NOTES README.linux README.windows README.usbkey FRAME_FORMAT.md installer/cwirc.iss	\
		schematics/rs232_key_connection.jpg			\
		schematics/cw_oscillator.jpg				\
		src hexchat/hexchat-plugin.h practice/cw_practice.c	\
		debian udev/70-cwirc-usbkey.rules ci/build-deb.sh	\
		rpm/cwirc.spec rpm/rpmmacros

release:	source_release debian_release rpm_release

source_release:	release/cwirc-$(VERSION).tar.gz

release/cwirc-$(VERSION).tar.gz:
		$(MKDIR) -p release/cwirc-$(VERSION)
		$(CP) --parents -a $(SRCFILES) release/cwirc-$(VERSION)
		$(TAR) -C release -cvzf $@ cwirc-$(VERSION)
		$(RM) -r release/cwirc-$(VERSION)

debian_release: release/cwirc-$(VERSION).tar.gz
		$(MKDIR) -p release/debian
		$(TAR) -C release/debian -zxf $<
		(cd release/debian/cwirc-$(VERSION) &&			\
			dpkg-buildpackage -rfakeroot)
		$(RM) -rf release/debian/cwirc-$(VERSION)

rpm_release:	release/cwirc-$(VERSION).tar.gz
		$(MKDIR) -p release/rpm/RPM/BUILD
		$(MKDIR) -p release/rpm/RPM/RPMS
		$(MKDIR) -p release/rpm/RPM/SOURCES
		$(MKDIR) -p release/rpm/RPM/SPECS
		$(MKDIR) -p release/rpm/RPM/SRPMS
		(if [ -f ~/.rpmmacros ];then				\
		   $(CP) -a ~/.rpmmacros release/rpm/RPM;		\
		 fi)
		$(CP) rpm/rpmmacros ~/.rpmmacros
		(RPMTOPDIR=`cd release/rpm/RPM && $(PWD)`;		\
		 echo "%_topdir $$RPMTOPDIR" >> ~/.rpmmacros)
		$(CP) release/cwirc-$(VERSION).tar.gz release/rpm/RPM/SOURCES
		$(CP) rpm/cwirc.spec release/rpm/RPM/SPECS
		rpm -ba release/rpm/RPM/SPECS/cwirc.spec
		$(CP) release/rpm/RPM/RPMS/*/*.rpm release/rpm
		$(CP) release/rpm/RPM/SRPMS/*.src.rpm release/rpm
		$(RM) ~/.rpmmacros
		(if [ -f release/rpm/RPM/.rpmmacros ];then		\
		   $(CP) -a release/rpm/RPM/.rpmmacros ~;		\
		 fi)
		$(RM) -rf release/rpm/RPM
################################################################################
