#!/usr/bin/python
# -*- coding: utf-8 -*-

from PIL import Image, ImageDraw, ImageFont
import os.path
import re
import xml.etree.ElementTree

#  int w = (row[1] << 8) | row[0];
#  int h = (row[3] << 8) | row[2];
#  __unused int len = row[4];
#  char* loc = reinterpret_cast<char*>(&row[5]);

class ImageGenerator(object):
  def __init__(self, font_size, image_width, font_name):
    self.font_size = font_size
    self.image_width = image_width
    self.font_path = font_name

    self.font = None
    self.image = None
    self.image_draw = None

    self.max_width = 0
    self.offset_y = 0

  @staticmethod
  def EncodeTextInfo(width, height, locale):
    assert width < (1 << 16), ("Oversized text width: "
                                      "{}".format(width))
    assert height < (1 << 16), ("Oversized text height: "
                                      "{}".format(height))
    info = [width & 0xff, width >> 8, height & 0xff, height >> 8, len(locale)]
    for c in locale:
      info.append(ord(c))

    return info

  def WrapText(self, text, limit, locale):
    lines = []
    current_line = ""
    ideogram = locale in ["ja", "zh"]
    words = list(text) if ideogram else text.split()

    for word in words:
      word = word.replace("\\'", "")
      current_width, _ = (self.image_draw.textsize(current_line, self.font)
                          if current_line else (0, 0))
      word_width, _ = self.image_draw.textsize(word, self.font)
      if current_width + word_width >= limit:
        assert current_line, "Expect at least one word per line."
        lines.append(current_line)
        current_line = ""

      current_line += word
      if not ideogram:
        current_line += " "

    if current_line:
      lines.append(current_line)

    return lines

  def InitImageDraw(self):
      assert os.path.isfile(self.font_path), ("invalid font file: {}".format(
          self.font_path))
      self.font = ImageFont.truetype(font_path, self.font_size,
                                     encoding="utf-8")

      self.image = Image.new('L', (self.image_width, 20000))
      self.image_draw = ImageDraw.Draw(self.image)

  def ResizeImageHeight(self, width, height):
    new_image = Image.new('L', (width, height))
    new_image.paste(self.image)
    self.image = new_image
    self.image_draw = ImageDraw.Draw(self.image)

  def CreateImage(self, text_dict, image_name):
    for locale, text in sorted(text_dict.items()):
      self.DrawImageForLocale(text, locale)

    self.ResizeImageHeight(self.max_width, self.offset_y)
    self.image.save(image_name)

  def DrawImageForLocale(self, text, locale):
    y = self.offset_y + 1
    image_width = 0
    image_height = 0

    for line in self.WrapText(text, self.image_width, locale):
      line_width, line_height = self.image_draw.textsize(line, self.font)
      image_width = max(image_width, line_width)
      image_height += line_height

      self.image_draw.text(((image_width - line_width) / 2, y),
                           line, font=self.font, fill="white")
      y += line_height

    for index, pixel in enumerate(
        self.EncodeTextInfo(image_width, image_height, locale)):
      self.image.putpixel((index, self.offset_y), pixel)

    self.max_width = max(self.max_width, image_width)
    self.offset_y += (image_height + 1)


def GenerateTextDict(res_dir):
  assert os.path.isdir(res_dir)

  texts_dict = {"recovery_installing" : {}, "recovery_erasing" : {}, "recovery_no_command" : {},
               "recovery_error" : {}, "recovery_installing_security" : {} }

  for filename in sorted(os.listdir(res_dir)):
    if filename == "values-b+sr+Latn":
      locale = "sr-Latn"
    elif filename.startswith("values-"):
      locale = filename[7:9]
    else:
      continue

    xml_path = os.path.join(res_dir, filename, "strings.xml")
    xml_root = xml.etree.ElementTree.parse(xml_path).getroot()
    for string in xml_root.findall("string"):
      name = string.get("name")
      assert name in texts_dict.keys()

      texts_dict[name][locale] = unicode(string.text)[1:-1]

  return texts_dict

#font_path = "/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc"
font_path = "RobotoMono-Regular.ttf"

res_dir = "recovery_l10n/res/"
texts_dict = GenerateTextDict(res_dir)

for key, text_dict in texts_dict.items():
  image_name = key + ".png"

  img_generator = ImageGenerator(52, 1200, font_path)
  img_generator.InitImageDraw()
  img_generator.CreateImage(text_dict, image_name)
