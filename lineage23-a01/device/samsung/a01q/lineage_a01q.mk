# LineageOS 23 (Android 16) unofficial - Samsung Galaxy A01 SM-A015M (a01q)
# STATUS: initial adaptation skeleton, UNTESTED, does not build a bootable ROM yet.
$(call inherit-product, $(SRC_TARGET_DIR)/product/core_64_bit.mk)
$(call inherit-product, $(SRC_TARGET_DIR)/product/full_base_telephony.mk)
$(call inherit-product, vendor/lineage/config/common_full_phone.mk)
$(call inherit-product, device/samsung/a01q/device.mk)

PRODUCT_NAME := lineage_a01q
PRODUCT_DEVICE := a01q
PRODUCT_BRAND := samsung
PRODUCT_MODEL := SM-A015M
PRODUCT_MANUFACTURER := samsung
PRODUCT_GMS_CLIENTID_BASE := android-samsung
