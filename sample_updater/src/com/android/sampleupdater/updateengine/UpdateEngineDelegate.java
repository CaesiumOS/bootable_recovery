package com.android.sampleupdater.updateengine;

import android.annotation.TargetApi;
import android.os.Build;
import android.os.UpdateEngine;
import android.os.UpdateEngineCallback;
import android.util.Log;

import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.Deque;
import java.util.List;

/**
 * A delegate for async {@link UpdateEngine}. This is to solve the problem that the {@link UpdateEngine}
 * has a {@link UpdateEngine#bind(UpdateEngineCallback)} method but not unbind() method, so if we
 * create multiple instances of update engine and bind with different callbacks, the callbacks
 * cannot be un-registered, causing memory leaks.
 *
 * {@link UpdateEngineDelegate} is supposed to be a singleton.
 */
@TargetApi(Build.VERSION_CODES.N)
public class UpdateEngineDelegate extends UpdateEngineCallback {

    public static final UpdateEngineDelegate INSTANCE = new UpdateEngineDelegate(new UpdateEngine());

    public static final int STATUS_UNKNOWN = -1;

    private final UpdateEngine mUpdateEngine;

    private int mStatus;
    private float mPercent;
    private boolean mBound;

    private final Object mLockObject;
    private final Deque<UpdateEngineCallback> mUpdateEngineCallbacks;


    UpdateEngineDelegate(UpdateEngine updateEngine) {
        this.mUpdateEngine = updateEngine;
        mLockObject = new Object();
        mBound = false;
        mUpdateEngineCallbacks = new ArrayDeque<>();
        mStatus = STATUS_UNKNOWN;
        mPercent = 0.0f;
    }

    public void bind(UpdateEngineCallback callback) {
        synchronized (mLockObject) {
            mUpdateEngineCallbacks.add(callback);
            if (!mBound) {
                mBound = true;
                try {
                    mUpdateEngine.bind(this);
                } catch (NullPointerException e) {
                    Log.d("UpdateEngineDelegate", "Can't access UpdateEngine, " +
                            "please run app as a system or run '# setenforce Permissive' on a device");
                    throw e;
                }
            }
            // If we already know the status, we should callback immediately since the caller is expected
            // to wait for status change.
            if (mStatus != STATUS_UNKNOWN) {
                callback.onStatusUpdate(mStatus, mPercent);
            }
        }
    }

    public void unbind(UpdateEngineCallback callback) {
        synchronized (mLockObject) {
            mUpdateEngineCallbacks.remove(callback);
        }
    }

    public int getStatus() {
        synchronized (mLockObject) {
            return mStatus;
        }
    }

    public float getProgress() {
        synchronized (mLockObject) {
            return mPercent;
        }
    }

    public void applyPayload(String url, long offset, long size, String[] headerKeyValuePairs) {
        Log.i("UpdateEngineDelegate", "applyPayload()");
        mUpdateEngine.applyPayload(url, offset, size, headerKeyValuePairs);
    }

    public void cancel() {
        Log.i("UpdateEngineDelegate", "cancel()");
        mUpdateEngine.cancel();
    }

    public void resetStatus() {
        Log.i("UpdateEngineDelegate", "resetStatus()");
        mUpdateEngine.resetStatus();
    }

//    public boolean verifyPayloadMetadata(String payloadMetadataFilename) {
//        Log.i("UpdateEngineDelegate", "verifyPayloadMetadata()");
//        return updateEngine.verifyPayloadMetadata(payloadMetadataFilename); // Android P+
//    }

    @Override
    public void onStatusUpdate(int status, float percent) {
        List<UpdateEngineCallback> callbacks;
        synchronized (mLockObject) {
            mStatus = status;
            mPercent = percent;
            callbacks = new ArrayList<>(mUpdateEngineCallbacks);
        }
        callbacks.forEach(cb -> cb.onStatusUpdate(status, percent));
    }

    @Override
    public void onPayloadApplicationComplete(int errorCode) {
        List<UpdateEngineCallback> callbacks;
        synchronized (mLockObject) {
            callbacks = new ArrayList<>(mUpdateEngineCallbacks);
        }
        callbacks.forEach(cb -> cb.onPayloadApplicationComplete(errorCode));
    }

}
