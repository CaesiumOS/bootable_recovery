Android Recovery USB Config
========================================

This directory contains the init scripts for config USB.

USB Configfs
----------------------------------------

```
on boot
    ...
    setprop sys.usb.controller "a800000.dwc3"
    setprop sys.usb.ffs.ready 1
    setprop sys.usb.configfs 1
```

USB Accessory
----------------------------------------

```
on boot
    ...
    setprop sys.usb.configfs 0
```
