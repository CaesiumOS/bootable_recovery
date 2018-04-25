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
Given a OTA package file, produces update config JSON file. The config file
is used by SystemUpdaterSample app, and expected to be stored in a device.

To support streaming A/B (seamless) update, OTA package file must be an
uncompressed (ZIP_STORED) zip file.

Usage example:
  $ python tools/gen_update.config.py \
    --install_type=STREAMING \
    ota-build-001.zip \
    my-config-001.json
"""

import argparse
import json
import os.path
import zipfile


class GenUpdateConfig(object): # pylint: disable=too-few-public-methods
    """
    A class that generates update configuration file from an OTA package.
    Currently supports only A/B (seamless) OTA packages.

    TODO: add non-A/B packages support.
    """

    INSTALL_TYPE_STREAMING = 'STREAMING'
    INSTALL_TYPE_NON_STREAMING = 'NON_STREAMING'
    METADATA_NAME = 'META-INF/com/android/metadata'

    def __init__(self, package, out, ota_source_prefix, install_type):
        self.package = package
        self.out = out
        self.ota_source = ota_source_prefix
        self.install_type = install_type
        self.streaming_required = (
            # payload.bin and payload_properties.txt must exist.
            'payload.bin',
            'payload_properties.txt',
        )
        self.streaming_optional = (
            # care_map.txt is available only if dm-verity is enabled.
            'care_map.txt',
            # compatibility.zip is available only if target supports Treble.
            'compatibility.zip',
        )

    def run(self):
        """generate config"""
        streaming_metadata = None
        if self.install_type == GenUpdateConfig.INSTALL_TYPE_STREAMING:
            streaming_metadata = self._gen_streaming_metadata()

        config = {
            '__': '*** Generated using tools/gen_update_config.py ***',
            'name': self.install_type[0] + ' ' + os.path.basename(self.package)[:-4],
            'url': os.path.join(self.ota_source, os.path.basename(self.package)),
            'streaming_metadata': streaming_metadata,
            'install_type': self.install_type,
        }

        with open(self.out, 'w') as out:
            json.dump(config, out, indent=4, separators=(',', ': '), sort_keys=True)
            print('Config is written to ' + out.name)

    def _gen_streaming_metadata(self):
        """Open zip file and get metadata for files required for streaming update."""
        with zipfile.ZipFile(self.package, 'r') as package_zip:
            property_files = self._get_property_files(package_zip)

            metadata = {
                'property_files': property_files
            }

        return metadata

    def _get_property_files(self, zip_file):
        """Constructs the property-files list."""

        def compute_entry_offset_size(name):
            """Computes the zip entry offset and size."""
            info = zip_file.getinfo(name)
            offset = info.header_offset + len(info.FileHeader())
            size = info.file_size
            return {
                'filename': os.path.basename(name),
                'offset': offset,
                'size': size,
            }

        property_files = []
        for entry in self.streaming_required:
            property_files.append(compute_entry_offset_size(entry))
        for entry in self.streaming_optional:
            if entry in zip_file.namelist():
                property_files.append(compute_entry_offset_size(entry))

        # 'META-INF/com/android/metadata' is required
        property_files.append(compute_entry_offset_size(GenUpdateConfig.METADATA_NAME))

        return property_files


def main(): # pylint: disable=missing-docstring
    type_choices = [
        GenUpdateConfig.INSTALL_TYPE_STREAMING,
        GenUpdateConfig.INSTALL_TYPE_NON_STREAMING]
    parser = argparse.ArgumentParser(description='''Generates OTA update configuration JSON file.
            OTA package is expected to be downloaded from ota_source/<package filename>.''')
    parser.add_argument('--install_type',
                        type=str,
                        default=GenUpdateConfig.INSTALL_TYPE_NON_STREAMING,
                        choices=type_choices,
                        help='A/B update installation type')
    parser.add_argument('--ota_source',
                        type=str,
                        default='file:///data/sample-ota-packages/',
                        help='OTA packages source prefix, package filename will be appended to it')
    parser.add_argument('package',
                        type=str,
                        help='OTA package zip file')
    parser.add_argument('out',
                        type=str,
                        help='Update configuration JSON file')
    args = parser.parse_args()

    if not args.out.endswith('.json'):
        print('out must be a json file')
        exit(-1)

    gen = GenUpdateConfig(
        package=args.package,
        out=args.out,
        ota_source_prefix=args.ota_source,
        install_type=args.install_type)
    gen.run()


if __name__ == '__main__':
    main()
