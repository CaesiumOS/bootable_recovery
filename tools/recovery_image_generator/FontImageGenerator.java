/*
 * Copyright (C) 2018 The Android Open Source Project
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 */

package com.android.recovery_image_generator;

import java.awt.FontFormatException;
import java.awt.image.BufferedImage;
import java.awt.Color;
import java.awt.Font;
import java.awt.FontMetrics;
import java.awt.Graphics2D;
import java.awt.RenderingHints;

import java.io.File;
import java.io.IOException;
import java.util.ArrayList;
import java.util.List;
import javax.imageio.ImageIO;

/**
 * Command line tool to generate the font image for recovery mode.
 */
public class FontImageGenerator {
  private BufferedImage bufferedImage;
  private Graphics2D graphics;

  private List<Font> fontList;
  private float fontSize = 0;

  /**
   * Initialize the image with width, height and the font with textSize.
   */
  public FontImageGenerator(int width, int height, int textSize) {
    bufferedImage = new BufferedImage(width, height, BufferedImage.TYPE_BYTE_GRAY);

    graphics = bufferedImage.createGraphics();
    graphics.setColor(Color.WHITE);
    graphics.setRenderingHint(
        RenderingHints.KEY_TEXT_ANTIALIASING, RenderingHints.VALUE_TEXT_ANTIALIAS_GASP);

    fontList = new ArrayList<>();
    fontSize = textSize;
  }

  /**
   * Initialize fontList by loading the font files in nameList.
   * @param fontDir the directory that contains all ttf files
   * @param nameList the name of the ttf files to usepara
   */
  private void initializeFonts(String fontDir, String[] nameList)
      throws IOException, FontFormatException {
    for (String name : nameList) {
      File fontFile = new File(fontDir, name);
      Font font = Font.createFont(Font.TRUETYPE_FONT, fontFile).deriveFont(fontSize);
      fontList.add(font);
    }
  }

  /**
   * @param text the string to draw on canvas
   * @param lineSpaceAdjust the number of pixels to subtract between lines, which makes the font
   *   image more compact.
   *
   * @return false if the lineWidth varies between different fonts.
   */
  private boolean drawText(String text, int lineSpaceAdjust) {
    int y = 0;
    int lineWidth = 0;

    // Draw the text string with all the supported fonts, one font per line.
    for (Font font : fontList) {
      graphics.setFont(font);
      FontMetrics fontMetrics = graphics.getFontMetrics();
      int lineHeight = fontMetrics.getHeight();
      int baseLine = y + lineHeight - fontMetrics.getDescent() - lineSpaceAdjust;

      // Expect all the fonts produce the same line width.
      if (lineWidth == 0) {
        lineWidth = fontMetrics.stringWidth(text);
      } else if (lineWidth != fontMetrics.stringWidth(text)) {
        System.out.println("lineWidth is expected to be the same for all fonts");
        return false;
      }

      // Draw the text at vertical offset y and increment with line space.
      graphics.drawString(text, 0, baseLine);
      y += lineHeight - lineSpaceAdjust;
    }

    graphics.dispose();
    bufferedImage = resize(bufferedImage, lineWidth, y);

    return true;
  }

  /**
   * Truncate the image to |width| * |height|, starting from the top left corner.
   */
  private static BufferedImage resize(BufferedImage image, int width, int height) {
    BufferedImage resizedImage = new BufferedImage(width, height, BufferedImage.TYPE_BYTE_GRAY);
    Graphics2D graphic = resizedImage.createGraphics();
    graphic.drawImage(image, 0, 0, null);
    graphic.dispose();

    return resizedImage;
  }

  /**
   *  Save the generated font image in png format to outputPath
   */
  private boolean finishAndSaveImage(String outputPath) {
    try {
      ImageIO.write(bufferedImage, "png", new File(outputPath));
    } catch (Exception e) {
      System.out.println("Failed to save the generated image");
      e.printStackTrace();
      return false;
    }
    return true;
  }

  private static void printUsage() {
    System.out.println("Usage: Java FontImageGenerator font_dir output_file");
  }

  public static void main(String[] args) {
    if (args.length != 2) {
      System.out.println("Expect " + 2 + " arguments, got " + args.length);
      printUsage();
      return;
    }

    // The font image contains 96 characters from " " to "DEL".
    int begin = 32;
    int end = 127;
    StringBuilder fontBuilder = new StringBuilder();
    for (int cur = begin; cur <= end; cur++) {
      fontBuilder.append((char) cur);
    }
    String fontChars = fontBuilder.toString();

    // text size 36f and lineSpaceAdjust 6 work well on pixels, we can turn the size into a
    // parameter later.
    int textSize = 36;
    int lineSpaceAdjust = textSize / 6;

    // We are using mono fonts here since each character should occupy 1/96 of the final width.
    String nameList[] = { "RobotoMono-Regular.ttf", "RobotoMono-Bold.ttf" };

    // Reserve enough area for the canvas.
    FontImageGenerator fontImageGenerator = new FontImageGenerator(
        textSize * fontChars.length() * 2, textSize * nameList.length * 2, textSize);

    // We expect the fontDir contains all the font files specified in nameList.
    try {
      fontImageGenerator.initializeFonts(args[0], nameList);
    } catch (Exception e) {
      System.out.println("Failed to set the font files");
      e.printStackTrace();
      return;
    }

    if (!fontImageGenerator.drawText(fontChars, lineSpaceAdjust)) {
      return;
    } else if (!fontImageGenerator.finishAndSaveImage(args[1])) {
      return;
    }
  }
}
