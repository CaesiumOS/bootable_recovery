#!/usr/bin/env python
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
Parses a legacy care_map.txt in plain text format; converts it into the proto
buf message; and writes the raw string to the output file.

Usage: care_map_generator [-v] legacy_care_map output_file

"""

import argparse
import logging
import sys

import care_map_pb2


def GenerateCareMapProtoFromLegacyFormat(lines):
  """Constructs a care map proto message from the lines of the input file."""

  # Expected format of the legacy care_map.txt:
  # system
  # care map ranges of system
  # [vendor]
  # ...
  assert len(lines) in [2, 4, 6], "Unexpected line count {}".format(len(lines))

  care_map_proto = care_map_pb2.CareMap()
  index = 0
  while index < len(lines):
    info = care_map_proto.partitions.add()
    info.name = lines[index]
    info.ranges = lines[index + 1]

    logging.info("Adding '%s': '%s' to care map", info.name, info.ranges)
    index += 2

  return care_map_proto


def main(argv):
  parser = argparse.ArgumentParser(
      description=__doc__,
      formatter_class=argparse.RawDescriptionHelpFormatter)
  parser.add_argument("legacy_care_map",
                      help="Path to the legacy care_map file in plain text"
                           " format.")
  parser.add_argument("output_file",
                      help="Path to output file to write the proto buf raw"
                           " string.")
  parser.add_argument("--raw_string", "-s", action="store_true",
                      help="Interprets the input care_map as raw string instead"
                           " of a file path.")
  parser.add_argument("--verbose", "-v", action="store_true")

  args = parser.parse_args(argv)

  logging_format = '%(filename)s %(levelname)s: %(message)s'
  logging.basicConfig(level=logging.INFO if args.verbose else logging.WARNING,
                      format=logging_format)

  # Reads the bytes of the care_map in plain text.
  if args.raw_string:
    content = args.legacy_care_map
  else:
    with open(args.legacy_care_map, 'r') as legacy_care_map:
      content = legacy_care_map.read()

  lines = content.rstrip().splitlines()
  with open(args.output_file, 'w') as output:
    care_map_proto = GenerateCareMapProtoFromLegacyFormat(lines)
    output.write(care_map_proto.SerializeToString())


if __name__ == '__main__':
  main(sys.argv[1:])
