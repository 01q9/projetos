# TODO(bringup): inherit vendor blobs makefile once extracted:
# $(call inherit-product, vendor/samsung/a01q/a01q-vendor.mk)
PRODUCT_AAPT_CONFIG := normal
PRODUCT_AAPT_PREF_CONFIG := xhdpi
# 720x1560 panel (verify from running LOS22: wm size)
TARGET_SCREEN_WIDTH := 720
TARGET_SCREEN_HEIGHT := 1560
PRODUCT_PACKAGES += \
    android.hardware.audio@7.0-impl \
    android.hardware.graphics.composer@2.4-service \
    android.hardware.memtrack@1.0-service
# TODO: audit every HAL against LOS23 removals; legacy HIDL may need shims.
PRODUCT_COPY_FILES += \
    $(LOCAL_PATH)/rootdir/etc/fstab.qcom:$(TARGET_COPY_OUT_VENDOR)/etc/fstab.qcom
DEVICE_PACKAGE_OVERLAYS += $(LOCAL_PATH)/overlay
