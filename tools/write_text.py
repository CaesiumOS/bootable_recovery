#!/usr/bin/python
# -*- coding: utf-8 -*-

from PIL import Image, ImageDraw, ImageFont
import os.path
import string

#  int w = (row[1] << 8) | row[0];
#  int h = (row[3] << 8) | row[2];
#  __unused int len = row[4];
#  char* loc = reinterpret_cast<char*>(&row[5]);

locales = [
           "en-US",
           "af",
           "am",
           "zh-CN",
           "ar-BH",
           "ar-DZ",
           "ar-EG",
           "ar-IQ",
           "ar-JO",
           "ar-KW",
           "ar-LB",
           "ar-LY",
           "ar-MA",
           "ar-OM",
           "ar-QA",
           "ar-SA",
           "ar-SY",
           "ar-TN",
           "ar-YE",
           "ba-RU",
           "be-BY",
           "bg-BG",
           "bn-BD",
           "bn-IN",
           "bo-CN",
           "br-FR",
           "ca-ES",
           "co-FR",
           "cs-CZ",
           "cy-GB",
           "da-DK",
           "de-AT",
           "zh-HK", ]


class ImageGenerator(object):

  def __init__(self, font_size, image_width, font_name):
    self.font_size = font_size
    self.image_width = image_width
    self.font_path = font_name

    self.font = None
    self.image = None
    self.image_draw = None

  @staticmethod
  def EncodeTextSize(text_size):
    assert text_size[0] < (1 << 16), ("Oversized text width: "
                                      "{}".format(text_size[0]))
    assert text_size[1] < (1 << 16), ("Oversized text height: "
                                      "{}".format(text_size[0]))
    return (text_size[0] & 0xff, text_size[0] >> 8, text_size[1] & 0xff,
            text_size[1] >> 8)

  def WrapText(self, text):
    lines = []
    while text:
      end_index = 1
      while (end_index <= len(text) and
             self.image_draw.textsize(text[:end_index], self.font)[0] <
             self.image_width):
        end_index += 1

      # should have at least one char
      assert end_index > 1
      lines.append(text[:end_index - 1])
      text = text[end_index - 1:]

    return lines

  def InitImageDraw(self):
      assert os.path.isfile(self.font_path), ("invalid font file: {}".format(
          self.font_path))
      self.font = ImageFont.truetype(font_path, self.font_size,
                                     encoding="utf-8")

      self.image = Image.new('L', (self.image_width, 500))
      self.image_draw = ImageDraw.Draw(self.image)

  def CreateImageFromText(self, text):
    y = 1
    text_width = 0
    for line in self.WrapText(text):
      self.image_draw.text((0, y), line, font=self.font, fill="white")
      text_size = self.image_draw.textsize(line, self.font)
      text_width = max(text_width, text_size[0])

      #img.putpixel((5, y - 1), len(locales[counter]))
      #for index, char in enumerate(locales[counter]):
      #  img.putpixel((index + 6, y - 1), ord(char))

      y += text_size[1]

    for index, pixel in enumerate(self.EncodeTextSize((text_width, y))):
      self.image.putpixel((index, 0), pixel)
    self.image.putpixel((4, 0), len(locales[0]))
    for index, char in enumerate(locales[0]):
      self.image.putpixel((index + 5, 0), ord(char))


    self.image.save('pil_text.png')


text = "abcdefghijklmnOPQRSTUVWXYZ"

font_path = "RobotoMono-Regular.ttf"
#font_path = "/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc"
img_generator = ImageGenerator(50, 300, font_path)
img_generator.InitImageDraw()
img_generator.CreateImageFromText(text)

#CreateImageFromText(text, 50, 300, font_path)
