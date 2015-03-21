The Recovery Image
==================

Quick turn-around testing
-------------------------

    mm -j
    m ramdisk-nodeps
    m recoveryimage-nodeps
    adb reboot bootloader
    fastboot boot $ANDROID_PRODUCT_OUT/recovery.img 

