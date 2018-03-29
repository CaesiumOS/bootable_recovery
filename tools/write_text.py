#!/usr/bin/python
# -*- coding: utf-8 -*-

from PIL import Image, ImageDraw, ImageFont
import os.path
import re
import xml.etree.ElementTree
import arabic_reshaper
from bidi.algorithm import get_display

font_dict = {"am" : "DroidSansFallbackFull.ttf",
             "ar" : "DroidSansFallbackFull.ttf",
             #"bn" : "NotoSansBengali-Bold.ttf",
             "bn" : "FreeSans.ttf",
             #"fa" : "NotoSansArabic-Bold.ttf",
             #"gu" : "NotoSansGujarati-Bold.ttf",
             #"hi" : "NotoSansDevanagari-Bold.ttf",
             #"hy" : "NotoSansArmenian-Bold.ttf",
             #"iw" : "NotoSansHebrew-Bold.ttf",
             #"ja" : "NotoSansCJK-Bold.ttc",
             #"ka" : "NotoSansGeorgian-Bold.ttf",
             #"km" : "NotoSansKhmer-Bold.ttf",
             #"kn" : "NotoSansKannada-Bold.ttf",
             #"ko" : "NotoSansCJK-Bold.ttc",
             #"lo" : "NotoSansLao-Bold.ttf",
             #"ml" : "NotoSansMalayalam-Bold.ttf",
             #"my" : "NotoSansMyanmar-Bold.ttf",
             #"ne" : "NotoSansDevanagari-Bold.ttf",
             #"pa" : "NotoSansGurmukhi-Bold.ttf",
             #"si" : "NotoSansSinhala-Bold.ttf",
             #"ta" : "NotoSansTamil-Bold.ttf",
             #"te" : "NotoSansTelugu-Bold.ttf",
             #"th" : "NotoSansThai-Bold.ttf",
             #"ur" : "NotoSansArabic-Bold.ttf",
             #"zh" : "NotoSansCJK-Bold.ttc",
             "default" : "DroidSansMono.ttf",
             }

class ImageGenerator(object):
  def __init__(self, font_size, image_width, font_dir):
    self.font_size = font_size
    self.image_width = image_width

    self.font_dir = font_dir

    default_font_file = os.path.join(font_dir, font_dict["default"])
    self.default_font = ImageFont.truetype(default_font_file, self.font_size,
                                           encoding="utf-8")
    self.font = None

    self.font = None
    self.image = None
    self.image_draw = None

    self.max_width = 0
    self.offset_y = 0

  @staticmethod
  def EncodeTextInfo(width, height, locale):
    """ Encode the info of the text image

    According to minui/resources.cpp, the width, height and locale of the text
    image is decoded as:
      int w = (row[1] << 8) | row[0];
      int h = (row[3] << 8) | row[2];
      __unused int len = row[4];
      char* loc = reinterpret_cast<char*>(&row[5]);
    """

    assert width < (1 << 16), ("Oversized text width: "
                                      "{}".format(width))
    assert height < (1 << 16), ("Oversized text height: "
                                      "{}".format(height))
    info = [width & 0xff, width >> 8, height & 0xff, height >> 8, len(locale)]
    for c in locale:
      info.append(ord(c))

    return info

  def WrapText(self, text, limit, locale):
    """ Wrap a unicode string according to the line width

    Args:
      text: the string to wrap
      limit: maximum number of pixels per line
      locale: the language of the string

    Returns:
      A list of strings with |limit| pixels at max per line.
    """

    ideogram = locale in ["ja", "ko", "zh"]
    if locale in ["ar", "fa", "ur"]:
      text = arabic_reshaper.reshape(text)
    text = get_display(text)

    lines = []
    current_line = ""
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
    """Initialize the font and image draw object.

    The image file is a 1 channel png file with 8 bit_depth.
    """
    self.image = Image.new('L', (self.image_width, 20000))
    self.image_draw = ImageDraw.Draw(self.image)

  def ResizeImageHeight(self, width, height):
    """Resize the image file to (width, height)

    Create a new image with (width, height) and paste the old image in. This
    avoids the resample of the image.resize(). It is useful to truncate the
    unused margins of the final image.
    """
    new_image = Image.new('L', (width, height))
    new_image.paste(self.image)
    self.image = new_image
    self.image_draw = ImageDraw.Draw(self.image)

  def CreateImage(self, text_dict, image_name):
    """Create a image file with the texts in text_dict.

    Args:
      text_dict: a dictionary from locale to text
      image_name: the path to save the created image file
    """

    for locale, text in sorted(text_dict.items()):
      self.DrawImageForLocale(locale + " " + text, locale)

    self.ResizeImageHeight(self.max_width, self.offset_y)
    self.image.save(image_name)

  def DrawImageForLocale(self, text, locale):
    """ Convert the unicode string into a image.

    For a given string and its locale, use the image library to render the text
    and draw it on self.image. Also encode its weight, height, locale as pixels
    one line above the drawed text image.

    Update the max_width and offset_y.
    """

    if locale in font_dict:
      font_file = os.path.join(self.font_dir, font_dict[locale])
      self.font = ImageFont.truetype(font_file, self.font_size,
                                     encoding="utf-8")
    else:
      self.font = self.default_font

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

    # encode the info one line before the drawed text image.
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


def CheckFontsDir(font_dir):
  for font_file in font_dict.values():
    font_path = os.path.join(font_dir, font_file)
    assert os.path.isfile(font_path), ("invalid font file: {}".format(
        font_path))


#font_path = "/usr/share/fonts/truetype/wqy/wqy-zenhei.ttc"
#font_path = "RobotoMono-Regular.ttf"
#font_path = "fonts/NotoSans-Bold.ttf"

res_dir = "recovery_l10n/res/"
texts_dict = GenerateTextDict(res_dir)

def FindScriptForSubtags(path):
  script_dict = {}

  f = open(path, "r")
  section = {}
  for line in f.readlines():
    if line.strip() == "%%" and section:
      if "Subtag" in section:
        subtag = section["Subtag"]
        if len(subtag) == 2 and "Suppress-Script" in section:
          script_dict[subtag] = section["Suppress-Script"]

      section = {}
    elif ":" in line:
      pair = line.split(":")
      if len(pair) == 2:
        section[pair[0]] = pair[1].strip()

  return script_dict


def ConstructFontDict(path):
  font_dict = {}

  xml_root = xml.etree.ElementTree.parse(path).getroot()
  for family in xml_root.findall("family"):
    lang = family.get("lang")
    variant = family.get("variant")
    if lang and variant == "compact":
      font_dict[lang[4:]] = family[0].text
    elif lang and not lang[4:] in font_dict:
      font_dict[lang[4:]] = family[0].text

  return font_dict


script_dict = FindScriptForSubtags("language-subtag-registry.txt")

font_dict = ConstructFontDict("fonts.xml")

for locale in sorted(texts_dict["recovery_installing"].keys()):
  if locale in script_dict:
    font = script_dict[locale]
    if font in font_dict:
      print('put("{}", "{}");'.format(locale, font_dict[font]))
      continue

  if locale == "zh":
    print('put("{}", "{}");'.format(locale, "NotoSansCJK-Regular.ttc"))









font_dir = "/usr/local/google/home/xunchang/aosp/bootable/recovery/tools/fonts/"
#CheckFontsDir(font_dir)

#for key, text_dict in texts_dict.items():
#  image_name = key + ".png"
#
#  img_generator = ImageGenerator(52, 1400, font_dir)
#  img_generator.InitImageDraw()
#  img_generator.CreateImage(text_dict, image_name)
