TARGET := iphone:clang:latest:14.0
ARCHS = arm64 arm64e

include $(THEOS)/makefiles/common.mk

APPLICATION_NAME = DynamicIsland11

DynamicIsland11_FILES = main.m AppDelegate.m SettingsViewController.m
DynamicIsland11_FRAMEWORKS = UIKit Foundation
DynamicIsland11_CFLAGS = -fobjc-arc -Wno-deprecated-declarations
# Linux: igual ao tweak principal, o clang precisa de -fuse-ld=lld
# para linkar Mach-O; sem isto ele chama o GNU ld, que nao entende
# as flags Darwin (-dynamic, -dylib, -arch, -syslibroot, etc).
DynamicIsland11_LDFLAGS = -fuse-ld=lld

# Linux: o ld64.lld escreve cpusubtype 0 no slice arm64e; o
# lipo-fix.sh corrige para 2 antes do merge (mesmo fix do tweak
# principal). Sem isto o lipo recusa o binario universal.
TARGET_LIPO = $(abspath $(CURDIR)/../lipo-fix.sh)

include $(THEOS_MAKE_PATH)/application.mk
