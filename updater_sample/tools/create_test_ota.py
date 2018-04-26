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
Creates test OTA package that contains only text files.
All files are stored uncompressed (zipfile.ZIP_STORED) to support
streaming A/B (seamless) update.
"""

import argparse
import sys
import zipfile


class CreateTestOta(object): # pylint: disable=too-few-public-methods
    """
        A class that generates test OTA package
    """

    FILES = [
        ('payload.bin', 'PAYLOAD'),
        ('payload_properties.txt', 'PAYLOAD_PROPERTIES'),
        ('care_map.txt', 'CARE_MAP'),
        ('compatibility.zip', 'COMPATIBILITY'),
        ('META-INF/com/android/metadata', 'METADATA'),
    ]

    def __init__(self, package):
        self.package = package

    def run(self):
        """create the package"""
        with zipfile.ZipFile(self.package,
                             'w',
                             compression=zipfile.ZIP_DEFLATED,
                             allowZip64=True) as pkg_zip:
            for filename, data in CreateTestOta.FILES:
                pkg_zip.writestr(filename, data, zipfile.ZIP_STORED)
            bad_file = pkg_zip.testzip()
            if bad_file is not None:
                print(bad_file + ' is bad')
                sys.exit(1)
        print('Saved to ' + self.package)


def main(): # pylint: disable=missing-docstring
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument('package',
                        type=str,
                        help='OTA package zip file')
    args = parser.parse_args()

    CreateTestOta(args.package).run()


if __name__ == '__main__':
    main()
