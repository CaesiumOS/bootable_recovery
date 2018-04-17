/*
 * Copyright (C) 2008 The Android Open Source Project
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

import static org.junit.Assert.*;

import android.content.Context;
import android.support.test.InstrumentationRegistry;
import android.support.test.runner.AndroidJUnit4;
import android.test.suitebuilder.annotation.SmallTest;

import com.android.sampleupdater.UpdateConfig;
import com.android.sampleupdater.util.UpdateConfigs;

import org.junit.Before;
import org.junit.Rule;
import org.junit.Test;
import org.junit.runner.RunWith;
import org.junit.rules.ExpectedException;

import java.io.File;
import java.io.IOException;

/**
 * You can run this entire test case with:
 *   adb shell am instrument -w com.android.sampleupdater.tests/android.support.test.runner.AndroidJUnitRunner -c com.android.sampleupdater.util.UpdateConfigsTest
 */
@RunWith(AndroidJUnit4.class)
@SmallTest
public class UpdateConfigsTest {

    Context mContext;

    @Rule
    public final ExpectedException thrown = ExpectedException.none();

    @Before
    public void setUp() throws Exception {
        mContext = InstrumentationRegistry.getTargetContext();
    }

    @Test
    public void createSampleUpdateConfig_works() throws Exception {
        File sampleConfigFile = new File(
                UpdateConfigs.getConfigsRoot(mContext) + "/" + UpdateConfigs.DEFAULT_CONFIG_FILE);
        sampleConfigFile.delete();
        UpdateConfigs.createSampleUpdateConfig(mContext);
        assertTrue("sample config is created", sampleConfigFile.exists());
    }


}
