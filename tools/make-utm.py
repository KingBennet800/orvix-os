#!/usr/bin/env python3
"""Pack the disk image as a machine for UTM and UTM SE, all settings made.

  tools/make-utm.py build/orvix.img build/Orvix-for-UTM.zip

A .utm is a folder: config.plist, and the disk in Data. The keys are those
of UTM's own configuration version 4. Everything is what UTM would choose
for a PC of 1996 by itself, but for the network card.

The zip is not called .utm.zip: an iPad can save that as plain .utm, and
then it is neither a zip to Files nor a machine to UTM.
"""
import plistlib
import sys
import time
import uuid
import zipfile


def config():
    return {
        "Backend": "QEMU",
        "ConfigurationVersion": 4,
        "Information": {
            "Name": "Orvix", "IconCustom": False,
            "UUID": str(uuid.uuid4()).upper()},
        "System": {
            "Architecture": "i386", "Target": "pc", "CPU": "default",
            "CPUFlagsAdd": [], "CPUFlagsRemove": [], "CPUCount": 1,
            "ForceMulticore": False, "MemorySize": 256, "JITCacheSize": 0},
        "QEMU": {
            "DebugLog": False, "UEFIBoot": False, "RNGDevice": False,
            "BalloonDevice": False, "TPMDevice": False, "Hypervisor": False,
            "RTCLocalTime": True, "PS2Controller": False,
            "AdditionalArguments": []},
        "Input": {
            "UsbBusSupport": "2.0", "UsbSharing": False,
            "MaximumUsbShare": 3},
        "Sharing": {
            "DirectoryShareMode": "None", "DirectoryShareReadOnly": False,
            "ClipboardSharing": False},
        "Display": [{
            "Hardware": "cirrus-vga", "DynamicResolution": False,
            "UpscalingFilter": "Linear", "DownscalingFilter": "Linear",
            "NativeResolution": False}],
        "Drive": [{
            "ImageName": "orvix.img", "ImageType": "Disk",
            "Interface": "IDE", "InterfaceVersion": 1, "ReadOnly": False,
            "Identifier": str(uuid.uuid4()).upper()}],
        "Network": [{
            "Mode": "Emulated", "Hardware": "e1000",
            "MacAddress": "52:54:00:%02X:%02X:%02X" % tuple(
                uuid.uuid4().bytes[:3]),
            "IsolateFromHost": False, "PortForward": []}],
        "Serial": [],
        "Sound": [{"Hardware": "intel-hda"}],
    }


def main():
    if len(sys.argv) != 3:
        sys.exit(__doc__)
    with zipfile.ZipFile(sys.argv[2], "w", zipfile.ZIP_DEFLATED) as z:
        info = zipfile.ZipInfo("Orvix.utm/config.plist",
                               time.localtime()[:6])
        info.external_attr = 0o100644 << 16
        info.compress_type = zipfile.ZIP_DEFLATED
        z.writestr(info, plistlib.dumps(config()))
        z.write(sys.argv[1], "Orvix.utm/Data/orvix.img")
    print(f"  {sys.argv[2]}")


if __name__ == "__main__":
    main()
