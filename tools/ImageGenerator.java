import java.awt.Color;
import java.awt.Font;
import java.awt.FontMetrics;
import java.awt.Graphics2D;
import java.awt.RenderingHints;

import java.awt.image.BufferedImage;
import java.io.File;
import java.io.FilenameFilter;
import java.io.IOException;
import java.util.ArrayList;
import java.util.Arrays;
import javax.imageio.ImageIO;
import java.util.List;

import javax.xml.parsers.DocumentBuilder;
import javax.xml.parsers.DocumentBuilderFactory;

import org.w3c.dom.Document;
import org.w3c.dom.NodeList;
import org.w3c.dom.Node;


import java.util.Map;
import java.util.TreeMap;

public class ImageGenerator {
  private static final String recoveryInstalling = "recovery_installing";
  private static final String recoveryErasing = "recovery_erasing";


  private static final String recoveryInstallingSecurity = "recovery_installing_security";

  // The map locale to the font files are extracted from frameworks/base/data/fonts/fonts.xml
  // and the language-subtag-registry found in:
  // https://www.iana.org/assignments/language-subtag-registry/language-subtag-registry
  private static final String defaultFontFile = "Roboto-Regular.ttf";
  private static final Map<String, String> fontMap = new TreeMap<>() {{
    put("am", "NotoSansEthiopic-Regular.ttf");
    put("ar", "NotoNaskhArabicUI-Regular.ttf");
    put("bn", "NotoSansBengaliUI-Regular.ttf");
    put("fa", "NotoNaskhArabicUI-Regular.ttf");
    put("gu", "NotoSansGujaratiUI-Regular.ttf");
    put("hi", "NotoSansDevanagariUI-Regular.ttf");
    put("hy", "NotoSansArmenian-Regular.ttf");
    put("iw", "NotoSansHebrew-Regular.ttf");
    put("ja", "NotoSansCJK-Regular.ttc");
    put("ka", "NotoSansGeorgian-Regular.ttf");
    put("ko", "NotoSansCJK-Regular.ttc");
    put("km", "NotoSansKhmerUI-Regular.ttf");
    put("kn", "NotoSansKannadaUI-Regular.ttf");
    put("lo", "NotoSansLaoUI-Regular.ttf");
    put("ml", "NotoSansMalayalamUI-Regular.ttf");
    put("mr", "NotoSansDevanagariUI-Regular.ttf");
    put("my", "NotoSansMyanmarUI-Regular.ttf");
    put("ne", "NotoSansDevanagariUI-Regular.ttf");
    put("pa", "NotoSansGurmukhiUI-Regular.ttf");
    put("si", "NotoSansSinhala-Regular.ttf");
    put("ta", "NotoSansTamilUI-Regular.ttf");
    put("te", "NotoSansTeluguUI-Regular.ttf");
    put("th", "NotoSansThaiUI-Regular.ttf");
    put("ur", "NotoNaskhArabicUI-Regular.ttf");
    put("zh", "NotoSansCJK-Regular.ttc");
  }};

  private static final String resourcePath =
    "/usr/local/google/home/xunchang/aosp/bootable/recovery/tools/recovery_l10n/res/";

  private BufferedImage bufferedImage;
  private Graphics2D graphics;

  private float fontSize = 0;
  // The max width in pixels of the text for all locales. It's useful to resize the image in the
  // end.
  private int maxTextWidth = 0;
  // The current vertical offset to draw the next text.
  private int y = 0;

  // Initialize the image with width, height and the font with textSize.
  public ImageGenerator(int width, int height, int textSize) {
    bufferedImage = new BufferedImage(width, height, BufferedImage.TYPE_BYTE_GRAY);

    graphics = bufferedImage.createGraphics();
    graphics.setColor(Color.WHITE);
    graphics.setRenderingHint(RenderingHints.KEY_TEXT_ANTIALIASING,
        RenderingHints.VALUE_TEXT_ANTIALIAS_GASP);

    fontSize = textSize;
  }

  // Return the translated text for |textName| that is embedded in the xml resource file |textFile|.
  // e.g. "보안 업데이트 설치 중" is "recovery_installing_security" in korean.
  private static String getTextString(File textFile, String textName) {
    try {
      DocumentBuilderFactory builder = DocumentBuilderFactory.newInstance();
      DocumentBuilder db = builder.newDocumentBuilder();

      Document doc = db.parse(textFile);
      doc.getDocumentElement().normalize();

      NodeList nodeList = doc.getElementsByTagName("string");
      for (int i = 0; i < nodeList.getLength(); i++) {
        Node node = nodeList.item(i);
        String name = node.getAttributes().getNamedItem("name").getNodeValue();
        if (name.equals(textName)) {
          return node.getTextContent();
        }
      }

    } catch (Exception e) {
      e.printStackTrace();
      System.exit(1);
    }

    System.out.println("Failed to read the translated text in " + textFile.getPath());
    return "";
  }

  // Iterate over the resource files values-XX/strings.xml and collect translated text.
  private static Map<String, String> readTextXmls(String resourcePath) {
    File resourceDir = new File(resourcePath);
    assert resourceDir.isDirectory();

    String[] nameList = resourceDir.list(new FilenameFilter() {
      @Override
      public boolean accept(File file, String name) {
        return name.matches("values-[A-Za-z]{2}.*");
      }
    });

    Map<String, String> result = new TreeMap<>();
    for (String name : nameList) {
      String childPath = name + "/strings.xml";
      File textFile = new File(resourcePath, childPath);
      String text = getTextString(textFile, recoveryInstallingSecurity);

      //TODO check text not empty
      String locale = name.substring(7, 9);
      result.put(locale, text.substring(1, text.length() - 1));
    }

    return result;
  }

  // Set the font used to draw the given text according to fontMap.
  private boolean setFont(String locale) {
    try {
      File fontFile;
      if (fontMap.containsKey(locale)) {
        fontFile = new File("fonts", fontMap.get(locale));
      } else {
        fontFile = new File("fonts", defaultFontFile);
      }

      Font font = Font.createFont(Font.TRUETYPE_FONT, fontFile).deriveFont(fontSize);
      graphics.setFont(font);
    } catch (Exception e) {
      e.printStackTrace();
      return false;
    }

    return true;
  }

  // Encode the information of the text image for |locale|.
  // According to minui/resources.cpp, the width, height and locale of the text image is decoded as:
  //    int w = (row[1] << 8) | row[0];
  //    int h = (row[3] << 8) | row[2];
  //    __unused int len = row[4];
  //    char* loc = reinterpret_cast<char*>(&row[5]);
  private List<Integer> encodeTextInfo(int width, int height, String locale) {
    List<Integer> info = new ArrayList<>(Arrays.asList(width & 0xff, width >> 8,
        height & 0xff, height >> 8, locale.length()));

    byte[] localeBytes = locale.getBytes();
    for (byte b: localeBytes) {
      info.add((int)b);
    }
    info.add(0);

    return info;
  }

  // Truncate the image to |width| * |height|, starting from the top left corner.
  private static BufferedImage resize(BufferedImage image, int width, int height) {
    BufferedImage resizedImage = new BufferedImage(width, height, BufferedImage.TYPE_BYTE_GRAY);
    Graphics2D graphic = resizedImage.createGraphics();
    graphic.drawImage(image, 0, 0,null);
    graphic.dispose();

    return resizedImage;
  }

  // Draw the text string on the image for given locale.
  private void drawText(String text, String locale) {
    int currentTextWidth = 0; // The max width in pixels for the current text image.
    int lineHeight = graphics.getFontMetrics().getHeight();
    int startYOffset = y;

    FontMetrics fontMetrics = graphics.getFontMetrics();
    List<String> textList = wrapText(fontMetrics, text, bufferedImage.getWidth(), locale);
    for (String line : textList) {
      int lineWidth = fontMetrics.stringWidth(line);
      currentTextWidth = Math.max(currentTextWidth, lineWidth);

      // Draw the text centric with respect to the text boundary for current locale. It won't affect
      // the text with only one line. e.g. The japanese becomes:
      // セキュリティ アップデートをインストールし
      //              ています
      int baseLine = y + lineHeight - fontMetrics.getDescent() + 1;
      graphics.drawString(line, (currentTextWidth - lineWidth) / 2, baseLine);

      // Reserve one pixel for cushion and the space to encode the image info.
      y += lineHeight + 1;
    }

    List<Integer> info = encodeTextInfo(currentTextWidth, y - startYOffset - 1, locale);
    for (int i = 0; i < info.size(); i++) {
      int pixel[] = {info.get(i)};
      bufferedImage.getRaster().setPixel(i, startYOffset, pixel);
    }

    maxTextWidth = Math.max(maxTextWidth, currentTextWidth);
  }

  // One character is a word for CJK.
  private List<String> wrapTextByCharacters(FontMetrics metrics, String text, int maxWidth) {
    List<String> wrappedText = new ArrayList<>();

    int start = 0;
    for (int end = 1; end < text.length(); end++) {
      if (metrics.stringWidth(text.substring(start, end)) >= maxWidth) {
        assert (end - 1 > start);
        wrappedText.add(text.substring(start, end - 1));
        start = end - 1;
      }
    }

    if (start < text.length()) {
      wrappedText.add(text.substring(start));
    }

    return wrappedText;
  }

  // Words are separated by spaces for other languages.
  private List<String> wrapTextByWords(FontMetrics metrics, String text, int maxWidth) {
    List<String> wrappedText = new ArrayList<>();

    String split[] = text.split(" ");
    String current = "";
    for (String word : split) {
      if (metrics.stringWidth(current.concat(word)) >= maxWidth) {
        wrappedText.add(current);
        current = word;
      } else {
        if (!current.isEmpty()) {
          current = current.concat(" ");
        }
        current = current.concat(word);
      }
    }

    if (!current.isEmpty()) {
      wrappedText.add(current);
    }

    return wrappedText;
  }

  // Wrap the texts with |maxWidth| pixels per line.
  private List<String> wrapText(FontMetrics metrics, String text, int maxWidth,
      String locale) {
    int width = graphics.getFontMetrics().stringWidth(text);
    if (width <= bufferedImage.getWidth()) {
      return new ArrayList<>(Arrays.asList(text));
    }

    if (locale.equals("ja") || locale.equals("ko") || locale.equals("zh")) {
      return wrapTextByCharacters(metrics, text, maxWidth);
    }

    // TODO handle the right to left scripts (arabic/hebrew). Luckily they're all single lined now.
    return wrapTextByWords(metrics, text, maxWidth);
  }

  private void finishAndSaveImage(String outputPath) {
    graphics.dispose();
    bufferedImage = resize(bufferedImage, maxTextWidth, y);
    try {
      ImageIO.write(bufferedImage, "png", new File(outputPath));
    } catch (IOException e) {
      e.printStackTrace();
    }
  }

  public static void main(String[] args) {
    Map<String, String> textMap = readTextXmls(resourcePath);

    ImageGenerator imageGenerator = new ImageGenerator(1150, 10000, 56);
    for (String locale : textMap.keySet()) {
      if (!imageGenerator.setFont(locale)) {
        return;
      }

      String text = textMap.get(locale);
      imageGenerator.drawText(text, locale);
    }

    imageGenerator.finishAndSaveImage("output.png");
  }

}

