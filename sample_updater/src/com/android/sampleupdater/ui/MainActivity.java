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

package com.android.sampleupdater.ui;

import android.app.Activity;
import android.app.AlertDialog;
import android.os.Build;
import android.os.Bundle;
import android.os.UpdateEngine;
import android.os.UpdateEngineCallback;
import android.util.Log;
import android.view.View;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.ProgressBar;
import android.widget.Spinner;
import android.widget.TextView;

import com.android.sampleupdater.PayloadSpec;
import com.android.sampleupdater.R;
import com.android.sampleupdater.UpdateConfig;
import com.android.sampleupdater.util.PayloadSpecs;
import com.android.sampleupdater.util.UpdateConfigs;
import com.android.sampleupdater.util.UpdateEngineErrorCodes;
import com.android.sampleupdater.util.UpdateEngineStatuses;

import java.io.IOException;
import java.util.List;
import java.util.concurrent.atomic.AtomicInteger;

/**
 * Sample app activity that demonstrates {@code update_engine} capabilities.
 */
public class MainActivity extends Activity {

    private TextView mTextViewBuild;
    private Spinner mSpinnerConfigs;
    private Button mButtonReload;
    private Button mButtonApplyConfig;
    private Button mButtonStop;
    private Button mButtonReset;
    private ProgressBar mProgressBar;
    private TextView mTextViewStatus;
    private TextView mTextViewLogs;

    private List<UpdateConfig> mConfigs;
    private AtomicInteger mUpdateEngineStatus =
            new AtomicInteger(UpdateEngine.UpdateStatusConstants.IDLE);
    private UpdateEngine mUpdateEngine = new UpdateEngine();

    private UpdateEngineCallbackImpl mUpdateEngineCallback = new UpdateEngineCallbackImpl();


    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        setContentView(R.layout.activity_main);

        this.mTextViewBuild = findViewById(R.id.textViewBuild);
        this.mSpinnerConfigs = findViewById(R.id.spinnerConfigs);
        this.mButtonReload = findViewById(R.id.buttonReload);
        this.mButtonApplyConfig = findViewById(R.id.buttonApplyConfig);
        this.mButtonStop = findViewById(R.id.buttonStop);
        this.mButtonReset = findViewById(R.id.buttonReset);
        this.mProgressBar = findViewById(R.id.progressBar);
        this.mTextViewStatus = findViewById(R.id.textViewStatus);
        this.mTextViewLogs = findViewById(R.id.textViewLogs);

        this.mUpdateEngine.bind(mUpdateEngineCallback);

        try {
            UpdateConfigs.createSampleUpdateConfig(getApplicationContext());
        } catch (IOException e) {
            Log.w("MainActivity", "Can't create default config", e);
        }

        uiReset();
        clearUiLogs();

        loadUpdateConfigs();
    }

    @Override
    protected void onDestroy() {
        this.mUpdateEngine.unbind();
        super.onDestroy();
    }

    /**
     * called when reload button is clicked
     */
    public void onReloadClick(View view) {
        Log.w("MainActivity", "onReloadClick clicked");
        loadUpdateConfigs();
    }

    /**
     * called when view config button is clicked
     */
    public void onViewConfigClick(View view) {
        AlertDialog.Builder dialog = new AlertDialog.Builder(this);
        UpdateConfig config = mConfigs.get(mSpinnerConfigs.getSelectedItemPosition());
        dialog.setTitle(config.getName());
        dialog.setMessage(config.getRawJson());
        dialog.setPositiveButton(" CLOSE ", (dialog1, id) -> dialog1.dismiss());
        dialog.create().show();
    }

    /**
     * called when apply button is clicked
     */
    public void onApplyConfigClick(View view) {
        new AlertDialog.Builder(this)
                .setTitle("Apply Update")
                .setMessage("Do you really want to apply this update?")
                .setIcon(android.R.drawable.ic_dialog_alert)
                .setPositiveButton(android.R.string.ok, (dialog, whichButton) -> {
                    clearUiLogs();
                    uiSetUpdating();
                    addUiLog("UI", "Sending apply update to the UpdateService");
                    UpdateConfig config = mConfigs.get(mSpinnerConfigs.getSelectedItemPosition());
                    applyUpdate(config);
                })
                .setNegativeButton(android.R.string.cancel, null).show();
    }

    /**
     * stop button clicked
     */
    public void onStopClick(View view) {
        new AlertDialog.Builder(this)
                .setTitle("Stop Update")
                .setMessage("Do you really want to cancel running update?")
                .setIcon(android.R.drawable.ic_dialog_alert)
                .setPositiveButton(android.R.string.ok, (dialog, whichButton) -> {
                    uiReset();
                    addUiLog("UI", "Stop update");
                    stopRunningUpdate();
                })
                .setNegativeButton(android.R.string.cancel, null).show();
    }

    /**
     * reset button clicked
     */
    public void onResetClick(View view) {
        new AlertDialog.Builder(this)
                .setTitle("Reset Update")
                .setMessage("Do you really want to cancel running update"
                        + " and restore old version?")
                .setIcon(android.R.drawable.ic_dialog_alert)
                .setPositiveButton(android.R.string.ok, (dialog, whichButton) -> {
                    uiReset();
                    addUiLog("UI", "Reset update");
                    resetUpdate();
                })
                .setNegativeButton(android.R.string.cancel, null).show();
    }

    /**
     * Invoked when anything changes. The value of {@code status} will
     * be one of the values from {@link UpdateEngine.UpdateStatusConstants},
     * and {@code percent} will be from {@code 0.0} to {@code 1.0}.
     */
    public void onStatusUpdate(int status, float percent) {
        mProgressBar.setProgress((int) (100 * percent));
        if (mUpdateEngineStatus.get() != status) {
            mUpdateEngineStatus.set(status);
            runOnUiThread(() -> {
                addUiLog("UpdateEngine", "Status update - status="
                        + UpdateEngineStatuses.getStatusText(status)
                        + "/" + status);
                setUiStatus(status);
            });
        }
    }

    /**
     * Invoked when the payload has been applied, whether successfully or
     * unsuccessfully. The value of {@code errorCode} will be one of the
     * values from {@link UpdateEngine.ErrorCodeConstants}.
     */
    public void onPayloadApplicationComplete(int errorCode) {
        runOnUiThread(() -> {
            final String state = UpdateEngineErrorCodes.isUpdateSucceeded(errorCode)
                    ? "SUCCESS"
                    : "FAILURE";
            addUiLog("UpdateService",
                    "Completed - errorCode="
                    + UpdateEngineErrorCodes.getCodeName(errorCode) + "/" + errorCode
                    + " " + state);
        });
    }

    /** reset ui */
    private void uiReset() {
        mTextViewBuild.setText(Build.DISPLAY);
        mSpinnerConfigs.setEnabled(true);
        mButtonReload.setEnabled(true);
        mButtonApplyConfig.setEnabled(true);
        mButtonStop.setEnabled(false);
        mButtonReset.setEnabled(false);
        mProgressBar.setProgress(0);
        mProgressBar.setEnabled(false);
        mProgressBar.setVisibility(ProgressBar.INVISIBLE);
        mTextViewStatus.setText(R.string.unknown);
    }

    /** set ui updating mode */
    private void uiSetUpdating() {
        mTextViewBuild.setText(Build.DISPLAY);
        mSpinnerConfigs.setEnabled(false);
        mButtonReload.setEnabled(false);
        mButtonApplyConfig.setEnabled(false);
        mButtonStop.setEnabled(true);
        mProgressBar.setEnabled(true);
        mButtonReset.setEnabled(true);
        mProgressBar.setVisibility(ProgressBar.VISIBLE);
    }

    private void clearUiLogs() {
        mTextViewLogs.setText("* Update configs are located under "
                + UpdateConfigs.getConfigsRoot(this) + "\n\n");
    }

    private void addUiLog(String tag, String msg) {
        mTextViewLogs.append("> " + tag + ": " + msg + "\n\n");
    }

    /**
     * loads json configurations from configs dir that is defined in {@link UpdateConfigs}.
     */
    private void loadUpdateConfigs() {
        mConfigs = UpdateConfigs.getUpdateConfigs(this);
        loadConfigsToSpinner(mConfigs);
    }

    /**
     * @param status update engine status code
     */
    private void setUiStatus(int status) {
        String statusText = UpdateEngineStatuses.getStatusText(status);
        mTextViewStatus.setText(statusText);
    }

    private void loadConfigsToSpinner(List<UpdateConfig> configs) {
        String[] spinnerArray = UpdateConfigs.configsToNames(configs);
        ArrayAdapter<String> spinnerArrayAdapter = new ArrayAdapter<String>(this,
                android.R.layout.simple_spinner_item,
                spinnerArray);
        spinnerArrayAdapter.setDropDownViewResource(android.R.layout
                .simple_spinner_dropdown_item);
        mSpinnerConfigs.setAdapter(spinnerArrayAdapter);
    }

    /**
     * Uses UpdateEngine to apply the update
     */
    private void applyUpdate(UpdateConfig config) {
        if (config.getInstallType() == UpdateConfig.TYPE_NON_STREAMING) {
            PayloadSpec payload;
            try {
                payload = PayloadSpecs.forNonStreaming(config.getUpdatePackageFile());
            } catch (IOException e) {
                Log.e("MainActivity", "Can't parse payload for non-streaming update", e);
                addUiLog("MainActivity", "Can't parse payload for non-streaming update. "
                        + e.getMessage());
                uiReset();
                return;
            }
            try {
                mUpdateEngine.applyPayload(
                        payload.getUrl(),
                        payload.getOffset(),
                        payload.getSize(),
                        payload.getProperties().toArray(new String[0]));
            } catch (Exception e) {
                Log.e("MainActivity", "Error when calling UpdateEngine.applyPayload()", e);
                addUiLog("UpdateEngine", e.getClass().getName() + " - " + e.getMessage());
            }
        } else {
            addUiLog("MainActivity", "Streaming update is not implemented yet");
        }
    }

    /**
     * Requests update engine to stop any ongoing update. If an update has been applied, leave it as
     * is.
     */
    private void stopRunningUpdate() {
        addUiLog("MainActivity", "stopRunningUpdate is not implemented");
    }

    /**
     * Resets update engine to IDLE state. Requests to cancel any onging update, or to revert if an
     * update has been applied.
     */
    private void resetUpdate() {
        addUiLog("MainActivity", "resetUpdate is not implemented");
    }


    /**
     * Helper class to delegate UpdateEngine callbacks to MainActivity
     */
    class UpdateEngineCallbackImpl extends UpdateEngineCallback {
        @Override
        public void onStatusUpdate(int status, float percent) {
            MainActivity.this.onStatusUpdate(status, percent);
        }

        @Override
        public void onPayloadApplicationComplete(int errorCode) {
            MainActivity.this.onPayloadApplicationComplete(errorCode);
        }
    }

}
