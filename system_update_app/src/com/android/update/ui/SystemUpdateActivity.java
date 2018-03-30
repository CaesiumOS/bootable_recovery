package com.android.update.ui;

import android.app.Activity;
import android.os.UpdateEngine;
import android.os.UpdateEngineCallback;

/** Main update activity. */
public class SystemUpdateActivity extends Activity {

  private UpdateEngine updateEngine;
  private UpdateEngineCallbackImpl updateEngineCallbackImpl = new UpdateEngineCallbackImpl(this);

  @Override
  public void onResume() {
    super.onResume();
    updateEngine = new UpdateEngine();
    updateEngine.bind(updateEngineCallbackImpl);
  }

  @Override
  public void onPause() {
    updateEngine.unbind();
    super.onPause();
  }

  void onStatusUpdate(int i, float v) {
    // Handle update engine status update
  }

  void onPayloadApplicationComplete(int i) {
    // Handle apply payload completion
  }

  private static class UpdateEngineCallbackImpl extends UpdateEngineCallback {

    private final SystemUpdateActivity activity;

    public UpdateEngineCallbackImpl(SystemUpdateActivity activity) {
      this.activity = activity;
    }

    @Override
    public void onStatusUpdate(int i, float v) {
      activity.onStatusUpdate(i, v);
    }

    @Override
    public void onPayloadApplicationComplete(int i) {
      activity.onPayloadApplicationComplete(i);
    }
  }
}
