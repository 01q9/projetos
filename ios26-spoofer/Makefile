TARGET := iphone:clang:latest:14.0
ARCHS = arm64 arm64e
DEBUG = 0
FINALPACKAGE = 1
THEOS_PACKAGE_SCHEME = rootless

include $(THEOS)/makefiles/common.mk

TWEAK_NAME = iOS26Spoofer

iOS26Spoofer_FILES = Tweak.x
iOS26Spoofer_CFLAGS = -fobjc-arc -Wno-deprecated-declarations -fno-ptrauth-calls -fno-ptrauth-returns
iOS26Spoofer_FRAMEWORKS = UIKit Foundation
iOS26Spoofer_LDFLAGS = -F$(THEOS)/vendor/lib -fuse-ld=lld

# Mesmo fix do DynamicIsland11: ld64.lld escreve cpusubtype 0 na
# fatia arm64e; o lipo-fix.sh corrige para 2 antes do merge.
TARGET_LIPO = $(THEOS_PROJECT_DIR)/lipo-fix.sh

include $(THEOS_MAKE_PATH)/tweak.mk

# Permissões 755/644 no staging (umask 0007 gerava 770/660, ilegível
# para o usuário mobile). O fix-deb.py no build.sh é a garantia final.
after-stage::
	@find "$(THEOS_STAGING_DIR)" -type d -exec chmod 755 {} +
	@find "$(THEOS_STAGING_DIR)" -type f -name "*.dylib" -exec chmod 755 {} +
	@find "$(THEOS_STAGING_DIR)" -type f -name "*.plist" -exec chmod 644 {} +
