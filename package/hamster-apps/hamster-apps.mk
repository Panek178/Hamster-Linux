################################################################################
#
# hamster-apps
#
################################################################################

HAMSTER_APPS_VERSION = 2.0
HAMSTER_APPS_SITE = $(BR2_EXTERNAL_HAMSTEROS_PATH)/package/hamster-apps/src
HAMSTER_APPS_SITE_METHOD = local
HAMSTER_APPS_LICENSE = GPL-2.0
HAMSTER_APPS_DEPENDENCIES = twin

HAMSTER_APPS_MEDIA_SRCS = cli.c cp437.c draw.c fileio.c hfm.c img.c main.c media.c term.c video.c
HAMSTER_APPS_MEDIA_CFLAGS = $(TARGET_CFLAGS) -Os -std=gnu99
HAMSTER_APPS_MEDIA_LIBS = -lm

ifeq ($(BR2_PACKAGE_HAMSTER_APPS_MP4),y)
HAMSTER_APPS_DEPENDENCIES += ffmpeg
HAMSTER_APPS_MEDIA_CFLAGS += -DHAVE_FFMPEG
HAMSTER_APPS_MEDIA_LIBS = -lavformat -lavcodec -lavutil -lm
endif

define HAMSTER_APPS_BUILD_CMDS
	cd $(@D)/media && $(TARGET_CC) $(HAMSTER_APPS_MEDIA_CFLAGS) $(TARGET_LDFLAGS) \
		-o hamster-media $(HAMSTER_APPS_MEDIA_SRCS) $(HAMSTER_APPS_MEDIA_LIBS)
	$(TARGET_CC) $(TARGET_CFLAGS) -Os -std=gnu99 $(TARGET_LDFLAGS) \
		-o $(@D)/setbg/hamster-setbg $(@D)/setbg/setbg.c $(@D)/media/cp437.c -lTw
	# klient gpm bez biblioteki C (surowe wywolania systemowe i386)
	$(TARGET_CC) -Os -nostdlib -static -fno-pic -fno-pie -no-pie -ffreestanding \
		-fno-stack-protector -fno-asynchronous-unwind-tables \
		-o $(@D)/gpm-report/hamster-gpm-report $(@D)/gpm-report/gpm-report.c
endef

define HAMSTER_APPS_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/media/hamster-media $(TARGET_DIR)/usr/bin/hamster-media
	ln -sf hamster-media $(TARGET_DIR)/usr/bin/media
	ln -sf hamster-media $(TARGET_DIR)/usr/bin/draw
	ln -sf hamster-media $(TARGET_DIR)/usr/bin/hfm
	$(INSTALL) -D -m 0755 $(@D)/setbg/hamster-setbg $(TARGET_DIR)/usr/local/bin/hamster-setbg
	$(INSTALL) -D -m 0755 $(@D)/gpm-report/hamster-gpm-report $(TARGET_DIR)/usr/local/sbin/hamster-gpm-report
	# zrodla na plycie (LGPL FFmpeg: mozliwosc ponownego zlinkowania)
	mkdir -p $(TARGET_DIR)/usr/share/hamster/src
	cp -r $(@D)/media $(@D)/setbg $(@D)/gpm-report $(TARGET_DIR)/usr/share/hamster/src/
	rm -f $(TARGET_DIR)/usr/share/hamster/src/media/hamster-media \
		$(TARGET_DIR)/usr/share/hamster/src/setbg/hamster-setbg \
		$(TARGET_DIR)/usr/share/hamster/src/gpm-report/hamster-gpm-report \
		$(TARGET_DIR)/usr/share/hamster/src/*/*.o
endef

$(eval $(generic-package))
