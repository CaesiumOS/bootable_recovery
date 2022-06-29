// Copyright 2022, The Android Open Source Project
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

import com.android.recovery.tools.*;
import com.code_intelligence.jazzer.api.FuzzedDataProvider;
import java.awt.FontFormatException;
import java.io.IOException;

public class RecoveryImageGeneratorFuzzer {

    final static String[] VALIDARGS = new String[] {
        "recovery_erasing",
        "output_filename",
        "bootable/recovery/tools/recovery_l10n/res/",
        "$OUT/system/fonts/",
        "400"
    };

    public static void fuzzerTestOneInput(FuzzedDataProvider data) {   
        String textName = data.consumeBoolean() ? VALIDARGS[0] : data.consumeString(Integer.MAX_VALUE);
        String outputFile = data.consumeBoolean() ? VALIDARGS[1] : data.consumeString(Integer.MAX_VALUE);
        String resourceDir = data.consumeBoolean() ? VALIDARGS[2] : data.consumeString(Integer.MAX_VALUE);
        String fontDir = data.consumeBoolean() ? VALIDARGS[3] : data.consumeString(Integer.MAX_VALUE);
        String imageWidth = ""; 
        switch (data.consumeInt(0, 2)) {
            case 0:
                imageWidth = VALIDARGS[4];
            case 1:
                imageWidth = data.consumeString(Integer.MAX_VALUE);
            case 2:
                imageWidth = String.valueOf(data.consumeInt());
        };

        String[] arguments = new String [] {
            "--text_name=" + textName,
            "--output_file=" + outputFile,
            "--resource_dir=" + resourceDir,
            "--font_dir=" + fontDir,
            "--image_width=" + imageWidth
            };
        
        try{
            ImageGenerator.main(arguments);
        } catch (ImageGenerator.LocalizedStringNotFoundException | IOException | 
            FontFormatException | IllegalArgumentException | NegativeArraySizeException e) {}
    }
}