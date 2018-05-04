#!/usr/bin/env python3
#
# Copyright (C) 2018 The Android Open Source Project
#
# Licensed under the Apache License, Version 2.0 (the "License");
# you may not use this file except in compliance with the License.
# You may obtain a copy of the License at
#
#      http://www.apache.org/licenses/LICENSE-2.0
#
# Unless required by applicable law or agreed to in writing, software
# distributed under the License is distributed on an "AS IS" BASIS,
# WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
# See the License for the specific language governing permissions and
# limitations under the License.

"""
Creates a test OTA update package zip file with valid payload.bin.

Add "$ANDROID_BUILD_TOP/build/tools/releasetools/" to $PYTHONPATH
to be able to import 'common' and 'ota_from_target_files'.

Add "$ANDROID_BUILD_TOP/out/host/linux-x86/bin" to $PATH,
and make sure 'otatools' are compiled:
  $ source build/envsetup.sh
  $ lunch aosp_marlin-userdebug
  $ m -j otatools

Example:  ./tools/create_test_ota.py my_test_ota_package.zip
"""

import argparse
import os
import sys
import zipfile

import common  # pylint: disable=import-error
from ota_from_target_files import (  # pylint: disable=import-error
    Payload, PayloadSigner, POSTINSTALL_CONFIG)


def construct_target_files(secondary=False):
    """Returns a target-files.zip file for generating OTA packages."""
    target_files = common.MakeTempFile(prefix='target_files-', suffix='.zip')
    with zipfile.ZipFile(target_files, 'w') as target_files_zip:
        # META/update_engine_config.txt
        target_files_zip.writestr(
            'META/update_engine_config.txt',
            "PAYLOAD_MAJOR_VERSION=2\nPAYLOAD_MINOR_VERSION=4\n")

        # META/postinstall_config.txt
        target_files_zip.writestr(
            POSTINSTALL_CONFIG,
            '\n'.join([
                "RUN_POSTINSTALL_system=true",
                "POSTINSTALL_PATH_system=system/bin/otapreopt_script",
                "FILESYSTEM_TYPE_system=ext4",
                "POSTINSTALL_OPTIONAL_system=true",
            ]))

        ab_partitions = [
            ('IMAGES', 'boot'),
            ('IMAGES', 'system'),
            ('IMAGES', 'vendor'),
            ('RADIO', 'bootloader'),
            ('RADIO', 'modem'),
        ]
        # META/ab_partitions.txt
        target_files_zip.writestr(
            'META/ab_partitions.txt',
            '\n'.join([partition[1] for partition in ab_partitions]))

        # Create dummy images for each of them.
        for path, partition in ab_partitions:
            target_files_zip.writestr(
                '{}/{}.img'.format(path, partition),
                os.urandom(len(partition)))

        # system_other shouldn't appear in META/ab_partitions.txt.
        if secondary:
            target_files_zip.writestr('IMAGES/system_other.img',
                                      os.urandom(len("system_other")))

    return target_files


def construct_ota_package(package_path):
    """Constructs zip package with valid payload at given `package_path`"""
    target_file = construct_target_files()
    payload = Payload()
    payload.Generate(target_file)

    payload_signer = PayloadSigner()
    payload.Sign(payload_signer)

    with zipfile.ZipFile(package_path, 'w') as zip_fp:
        # 'payload.bin', 'payload_properties.txt'
        payload.WriteToZip(zip_fp)

        # Other entries.
        entries = ['care_map.txt',
                   'compatibility.zip',
                   'META-INF/com/android/metadata']

        for entry in entries:
            zip_fp.writestr(
                entry, entry.replace('.', '-').upper(), zipfile.ZIP_STORED)


def get_android_build_top():
    """Returns the AOSP root directory."""
    # current file is expected to located at anywhere under AOSP.
    current_dir_parts = os.path.dirname(__file__).split('/')
    for i in reversed(range(len(current_dir_parts))):
        _dir = '/'.join(current_dir_parts[:i+1])
        if os.path.exists(os.path.join(_dir, 'build/make/envsetup.sh')):
            return _dir
    raise Exception('AOSP root not found')


def main():  # pylint: disable=missing-docstring
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('package',
                        type=str,
                        help='OTA package zip file')
    args = parser.parse_args()

    if not args.package.endswith('.zip'):
        print('package must be a zip file')
        sys.exit(1)

    aosp_root = get_android_build_top()

    common.OPTIONS.wipe_user_data = False
    common.OPTIONS.payload_signer = None
    common.OPTIONS.payload_signer_args = None
    common.OPTIONS.package_key = os.path.join(aosp_root, 'build/target/product/security/testkey')
    common.OPTIONS.key_passwords = {
        common.OPTIONS.package_key: None,
    }

    construct_ota_package(args.package)
    print('OTA package is generated at ' + args.package)


if __name__ == '__main__':
    main()
