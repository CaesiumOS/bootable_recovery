#!/usr/bin/env python3

import argparse
import json
import os
import zipfile


class GenUpdateConfig:
    '''
    A class that generates update configuration file from an OTA image.
    OTA image must be an uncompressed zip file.
    '''

    TYPE_STREAMING = 'STREAMING'
    TYPE_NON_STREAMING = 'NON_STREAMING'
    METADATA_NAME = 'META-INF/com/android/metadata'

    def __init__(self, image, out, type=TYPE_NON_STREAMING, ota_root='/data/ota-builds'):
        self.image = image
        self.out = out
        self.type = type
        self.ota_root = ota_root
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
        streaming_metadata = None
        if self.type == GenUpdateConfig.TYPE_STREAMING:
            streaming_metadata = self.gen_streaming_metadata()

        config = {
            '__': '*** Generated using utility/gen-update-config.py ***',
            'name': '%s %s' % (self.type[0], os.path.basename(self.image)[:-4]),
            'url': 'file://' + os.path.join(self.ota_root, os.path.basename(self.image)),
            'streaming_metadata': streaming_metadata,
            'type': self.type,
        }

        with open(self.out, 'w') as f:
            json.dump(config, f, indent=4, separators=(',', ': '), sort_keys=True)
            print('Config is written to %s' % f.name)

    def gen_streaming_metadata(self):
        '''
        open zip file and get meta-data for files required for streaming update
        '''
        with zipfile.ZipFile(self.image, 'r') as z:
            property_files = self._get_property_files(z)

            metadata = {
                'property_files': property_files
            }

        return metadata

    def _get_property_files(self, zip_file):
        """Constructs the property-files string per request."""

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

        tokens = []
        for entry in self.streaming_required:
            tokens.append(compute_entry_offset_size(entry))
        for entry in self.streaming_optional:
            if entry in zip_file.namelist():
                tokens.append(compute_entry_offset_size(entry))

        # 'META-INF/com/android/metadata' is required
        tokens.append(compute_entry_offset_size(GenUpdateConfig.METADATA_NAME))

        return tokens

    @staticmethod
    def main():
        parser = argparse.ArgumentParser(description='Generates OTA update configuration JSON file')
        parser.add_argument('--type', type=str, default=GenUpdateConfig.TYPE_NON_STREAMING,
                            choices=[GenUpdateConfig.TYPE_STREAMING, GenUpdateConfig.TYPE_NON_STREAMING],
                            help='Update installation type')
        parser.add_argument('--ota_root', type=str, default='/data/ota-builds/',
                            help='OTA builds root on the device')
        parser.add_argument('image', type=str,
                            help='OTA image zip file (uncompressed)')
        parser.add_argument('out', type=str,
                            help='Update configuration JSON file')
        args = parser.parse_args()

        if not args.out.endswith('.json'):
            print('out must be a json file')
            exit(-1)

        GenUpdateConfig(args.image, args.out, type=args.type, ota_root=args.ota_root).run()


if __name__ == '__main__':
    GenUpdateConfig.main()
