TARGET := iphone:clang:latest:14.0
ARCHS = arm64 arm64e
DEBUG = 0
FINALPACKAGE = 1
THEOS_PACKAGE_SCHEME = rootless

INSTALL_TARGET_PROCESSES = SpringBoard

include $(THEOS)/makefiles/common.mk

TWEAK_NAME = DynamicIsland11

DynamicIsland11_FILES = Tweak.x
DynamicIsland11_CFLAGS = -fobjc-arc -Wno-deprecated-declarations
DynamicIsland11_FRAMEWORKS = UIKit Foundation MediaPlayer
DynamicIsland11_LDFLAGS = -F$(THEOS)/vendor/lib -fuse-ld=lld
# Linux: o clang do sistema precisa de -fuse-ld=lld para linkar Mach-O;
# sem isto ele chama o GNU ld, que nao entende flags Darwin.

# Linux: o ld64.lld do LLVM 18 escreve cpusubtype 0 no dylib arm64e;
# o lipo-fix.sh corrige para 2 (CPU_SUBTYPE_ARM64E) antes do merge,
# senao o lipo recusa criar o binario universal arm64+arm64e.
TARGET_LIPO = $(THEOS_PROJECT_DIR)/lipo-fix.sh

include $(THEOS_MAKE_PATH)/tweak.mk

SUBPROJECTS += DynamicIsland11App
include $(THEOS_MAKE_PATH)/aggregate.mk

# v1.1.2 — permissões no staging: o build no Linux saía com 770/660
# (umask 0007) e o Ajustes, que roda como `mobile`, não conseguia ler
# o bundle de prefs (Permission denied) — o menu nunca aparecia.
# Diretórios e binários 755, plists 644, legíveis por todo mundo.
# (O fix-deb.py, rodado pelo build.sh depois do empacotamento, é a
# garantia final: ele corrige as permissões e volta os plists para
# XML, pois o Theos os converte para binário no internal-package.)
after-stage::
	@find "$(THEOS_STAGING_DIR)" -type d -exec chmod 755 {} +
	@find "$(THEOS_STAGING_DIR)" -type f -name "*.dylib" -exec chmod 755 {} +
	@find "$(THEOS_STAGING_DIR)" -type f -path "*.app/DynamicIsland11" -exec chmod 755 {} +
	@find "$(THEOS_STAGING_DIR)" -type f -name "*.plist" -exec chmod 644 {} +
	@find "$(THEOS_STAGING_DIR)" -type f -name "*.png" -exec chmod 644 {} +
