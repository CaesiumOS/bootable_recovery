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

package com.example.android.systemupdatersample.services;

import android.app.IntentService;
import android.content.Context;
import android.content.Intent;
import android.os.Bundle;
import android.os.Handler;
import android.os.ResultReceiver;
import android.util.Log;

import com.example.android.systemupdatersample.PayloadSpec;
import com.example.android.systemupdatersample.UpdateConfig;
import com.example.android.systemupdatersample.util.FileDownloader;
import com.example.android.systemupdatersample.util.PackageFiles;
import com.example.android.systemupdatersample.util.PayloadSpecs;
import com.example.android.systemupdatersample.util.UpdateConfigs;
import com.google.common.collect.ImmutableSet;

import java.io.File;
import java.io.IOException;
import java.nio.file.Paths;
import java.util.Arrays;

/**
 * This IntentService will download/extract the necessary files from the package zip
 * without downloading the whole package. And it constructs {@link PayloadSpec}.
 * All this work required to install streaming A/B updates.
 *
 * PrepareStreamingService runs on it's own thread. It will notify activity
 * using interface {@link UpdateResultCallback} when update is ready to install.
 */
public class PrepareStreamingService extends IntentService {

    /**
     * UpdateResultCallback codes.
     */
    public static final int RESULT_CODE_SUCCESS = 0;

    /**
     * Extra params that will be sent from Activity to IntentService.
     */
    private static final String EXTRA_PARAM_CONFIG = "config";
    private static final String EXTRA_PARAM_RESULT_RECEIVER = "result-receiver";

    /**
     * The files that should be downloaded before streaming.
     */
    private static final ImmutableSet<String> PRE_STREAMING_FILES =
            ImmutableSet.of(
                PackageFiles.CARE_MAP_FILE_NAME,
                PackageFiles.COMPATIBILITY_ZIP_FILE_NAME,
                PackageFiles.METADATA_FILE_NAME,
                PackageFiles.PAYLOAD_PROPERTIES_FILE_NAME
            );

    /**
     * Starts PrepareStreamingService.
     *
     * @param context application context
     * @param config update config
     * @param resultCallback callback that will be called when the update is prepared
     */
    public static void startService(Context context,
                                    UpdateConfig config,
                                    UpdateResultCallback resultCallback) {
        Log.d("MainActivity", "Starting PrepareStreamingService");
        ResultReceiver receiver = new MyResultReceiver(new Handler(), resultCallback);
        Intent intent = new Intent(context, PrepareStreamingService.class);
        intent.putExtra(EXTRA_PARAM_CONFIG, config);
        intent.putExtra(EXTRA_PARAM_RESULT_RECEIVER, receiver);
        context.startService(intent);
    }

    public PrepareStreamingService() {
        super("PrepareStreamingService");
    }

    @Override
    protected void onHandleIntent(Intent intent) {
        Log.d("UpdateIntentService", "on handle intent");
        UpdateConfig config = intent.getParcelableExtra(EXTRA_PARAM_CONFIG);
        ResultReceiver resultReceiver = intent.getParcelableExtra(EXTRA_PARAM_RESULT_RECEIVER);

        new File(PackageFiles.UPDATE_ENGINE_OTA_DIR_PATH).mkdirs();
        downloadPreStreamingFiles(config, PackageFiles.UPDATE_ENGINE_OTA_DIR_PATH);

        UpdateConfig.InnerFile payloadFile = UpdateConfigs.getPayloadInnerFile(config);
        File propertyFile = UpdateConfigs.getPayloadPropertyFile(config);

        PayloadSpec spec;
        try {
            spec = PayloadSpecs.forStreaming(config.getUrl(),
                    payloadFile.getOffset(),
                    payloadFile.getSize(),
                    propertyFile
            );
        } catch (IOException e) {
            Log.e("PrepareStreamingService", "Can't parse payload spec for streaming", e);
            throw new RuntimeException(e);
        }

        resultReceiver.send(RESULT_CODE_SUCCESS, MyResultReceiver.createBundle(spec));
    }

    /**
     * Downloads files defined in {@link UpdateConfig#getStreamingMetadata()}
     * and exists in {@code PRE_STREAMING_FILES}, and put them
     * in directory {@code dir}.
     */
    private static void downloadPreStreamingFiles(final UpdateConfig config, final String dir) {
        Log.d("PrepareStreamingService", "downloading files to " + dir);
        Arrays
                .stream(config.getStreamingMetadata().getPropertyFiles())
                .filter(p -> PRE_STREAMING_FILES.contains(p.getFilename()))
                .forEach(p -> {
                    Log.d("PrepareStreamingService", "Downloading file " + p.getFilename());
                    File out = Paths
                            .get(dir, p.getFilename())
                            .toFile();
                    FileDownloader downloader =
                            new FileDownloader(config.getUrl(), p.getOffset(), p.getSize(), out);
                    try {
                        downloader.download();
                    } catch (IOException e) {
                        Log.e("PrepareStreamingService",
                                "Can't download file " + p.getFilename(),
                                e);
                        throw new RuntimeException(e);
                    }
                });
    }

    /**
     * This interface is used to send results from {@link PrepareStreamingService} to
     * {@code MainActivity}.
     */
    public interface UpdateResultCallback {

        /**
         * Invoked when files are downloaded and payload spec is constructed.
         *
         * @param resultCode result code, values are defined in {@link PrepareStreamingService}
         * @param payloadSpec prepared payload spec for streaming update
         */
        void onReceiveResult(int resultCode, PayloadSpec payloadSpec);
    }

    private static class MyResultReceiver extends ResultReceiver {

        private static final String BUNDLE_PARAM_PAYLOAD_SPEC = "payload-spec";

        static Bundle createBundle(PayloadSpec payloadSpec) {
            Bundle b = new Bundle();
            b.putSerializable(BUNDLE_PARAM_PAYLOAD_SPEC, payloadSpec);
            return b;
        }

        private UpdateResultCallback mUpdateResultCallback;

        MyResultReceiver(Handler handler, UpdateResultCallback updateResultCallback) {
            super(handler);
            this.mUpdateResultCallback = updateResultCallback;
        }

        @Override
        protected void onReceiveResult(int resultCode, Bundle resultData) {
            PayloadSpec payloadSpec =
                    (PayloadSpec) resultData.getSerializable(BUNDLE_PARAM_PAYLOAD_SPEC);
            mUpdateResultCallback.onReceiveResult(resultCode, payloadSpec);
        }
    }

}
