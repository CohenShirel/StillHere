################################################################################
#
# stillhere
#
################################################################################

# Built from the repository this file lives in (board/ is the BR2_EXTERNAL tree).
STILLHERE_VERSION = 1.0
STILLHERE_SITE = $(BR2_EXTERNAL_STILLHERE_PATH)/..
STILLHERE_SITE_METHOD = local
STILLHERE_DEPENDENCIES = libgpiod

# The local method copies the whole directory. Objects built on the PC and the PC's own
# paths (config.mk) must not come along, and the recordings are large.
STILLHERE_OVERRIDE_SRCDIR_RSYNC_EXCLUSIONS = \
	--exclude build --exclude config.mk --exclude recordings --exclude docs

define STILLHERE_BUILD_CMDS
	$(MAKE) -C $(@D) PI_CC="$(TARGET_CC)" pi
endef

define STILLHERE_INSTALL_TARGET_CMDS
	$(INSTALL) -D -m 0755 $(@D)/build/pi/stillhere \
		$(TARGET_DIR)/usr/bin/stillhere
	$(INSTALL) -D -m 0755 $(@D)/build/pi/stillhere-supervisor \
		$(TARGET_DIR)/usr/bin/stillhere-supervisor
	$(INSTALL) -D -m 0644 $(STILLHERE_PKGDIR)/stillhere-modules.conf \
		$(TARGET_DIR)/etc/modules-load.d/stillhere.conf
	$(INSTALL) -d -m 0755 $(TARGET_DIR)/root/stillhere
endef

define STILLHERE_INSTALL_INIT_SYSV
	$(INSTALL) -D -m 0755 $(STILLHERE_PKGDIR)/S99stillhere \
		$(TARGET_DIR)/etc/init.d/S99stillhere
endef

$(eval $(generic-package))
