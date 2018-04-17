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

package com.android.sampleupdater.util;

import android.content.Context;
import android.util.Log;

import com.android.sampleupdater.R;
import com.android.sampleupdater.UpdateConfig;

import java.io.BufferedReader;
import java.io.File;
import java.io.FileWriter;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.io.Reader;
import java.io.Writer;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Paths;
import java.util.ArrayList;
import java.util.List;

/**
 * Utility class for working with json update configurations.
 */
public final class UpdateConfigs {
    public static final String UPDATE_CONFIGS_ROOT = "sample-updater-configs/";
    public static final String DEFAULT_CONFIG_FILE = "sample_update.json";

    private UpdateConfigs() { }

    /**
     * Create a sample config file under configsRoot directory
     *
     * @param context
     * @throws IOException
     */
    public static void createSampleUpdateConfig(Context context) throws IOException {
        String root = getConfigsRoot(context);
        if (new File(root).mkdir()) {
            Log.i("UpdateConfigs", "Sample update configs root created " + root);
        } else {
            Log.w("UpdateConfigs", "Can't create configs root " + root);
        }

        String sampleConfigPath = Paths.get(root, DEFAULT_CONFIG_FILE).toString();

        InputStream stream = context.getResources().openRawResource(R.raw.sample_update);
        Writer writer = new FileWriter(sampleConfigPath);
        char[] buffer = new char[1024];
        Reader reader = new BufferedReader(new InputStreamReader(stream));
        int n;
        while ((n = reader.read(buffer)) != -1) {
            writer.write(buffer, 0, n);
        }
        stream.close();
        writer.close();
        Log.i("UpdateConfigs", "Sample config is written to " + sampleConfigPath);
    }

    /**
     * Get list of UpdateConfig from directory configsRoot.
     * Returns false if some json files can't be parsed.
     *
     * @return true if all json files parsed successfully
     */
    public static List<UpdateConfig> getUpdateConfigs(Context context) {
        File root = new File(getConfigsRoot(context));
        ArrayList<UpdateConfig> configs = new ArrayList<>();
        for (final File f : root.listFiles()) {
            if (!f.isDirectory() && f.getName().endsWith(".json")) {
                try {
                    String json = new String(Files.readAllBytes(f.toPath()),
                            StandardCharsets.UTF_8);
                    configs.add(UpdateConfig.fromJson(json));
                } catch (Exception e) {
                    throw new RuntimeException(
                            "Can't read/parse config file " + f.getName(), e);
                }
            }
        }
        return configs;
    }

    /**
     * @param list - update configs
     * @return list of names
     */
    public static String[] configsToNames(List<UpdateConfig> list) {
        return list.stream().map(UpdateConfig::getName).toArray(String[]::new);
    }

    /**
     * @param context app context
     * @return configs root directory
     */
    public static String getConfigsRoot(Context context) {
        return Paths.get(context.getFilesDir().toString(),
                UPDATE_CONFIGS_ROOT).toString();
    }

}
