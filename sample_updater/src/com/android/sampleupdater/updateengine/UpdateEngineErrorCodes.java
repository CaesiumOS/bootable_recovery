package com.android.sampleupdater.updateengine;

import java.util.Arrays;
import java.util.HashMap;
import java.util.HashSet;
import java.util.Set;

/**
 * Completion code from the update engine. The original codes are defined
 * system/update_engine/common/error_code.h.
 *
 */
public final class UpdateEngineErrorCodes {

    public static final int UNKNOWN = -1;
    public static final int SUCCESS = 0;
    public static final int ERROR = 1;
    public static final int FILESYSTEM_COPIER_ERROR = 4;
    public static final int POST_INSTALL_RUNNER_ERROR = 5;
    public static final int PAYLOAD_MISMATCHED_TYPE_ERROR = 6;
    public static final int INSTALL_DEVICE_OPEN_ERROR = 7;
    public static final int KERNEL_DEVICE_OPEN_ERROR = 8;
    public static final int DOWNLOAD_TRANSFER_ERROR = 9;
    public static final int PAYLOAD_HASH_MISMATCH_ERROR = 10;
    public static final int PAYLOAD_SIZE_MISMATCH_ERROR = 11;
    public static final int DOWNLOAD_PAYLOAD_VERIFICATION_ERROR = 12;
    public static final int USER_CANCELLED = 48;
    public static final int UPDATED_BUT_NOT_ACTIVE = 52;

    private static final HashMap<Integer, String> map = new HashMap<>();

    static {
        map.put(-1, "UNKNOWN");
        map.put(0, "SUCCESS");
        map.put(1, "ERROR");
        map.put(4, "FILESYSTEM_COPIER_ERROR");
        map.put(5, "POST_INSTALL_RUNNER_ERROR");
        map.put(6, "PAYLOAD_MISMATCHED_TYPE_ERROR");
        map.put(7, "INSTALL_DEVICE_OPEN_ERROR");
        map.put(8, "KERNEL_DEVICE_OPEN_ERROR");
        map.put(9, "DOWNLOAD_TRANSFER_ERROR");
        map.put(10, "PAYLOAD_HASH_MISMATCH_ERROR");
        map.put(11, "PAYLOAD_SIZE_MISMATCH_ERROR");
        map.put(12, "DOWNLOAD_PAYLOAD_VERIFICATION_ERROR");
        map.put(20, "DOWNLOAD_STATE_INITIALIZATION_ERROR");
        map.put(48, "USER_CANCELLED");
        map.put(52, "UPDATED_BUT_NOT_ACTIVE");
    }

    /**
     * Completion codes returned by update engine indicating that the update was successfully applied.
     */
    private static final Set<Integer> SUCCEEDED_COMPLETION_CODES =
            new HashSet<Integer>(Arrays.asList(
                    SUCCESS,
                    // UPDATED_BUT_NOT_ACTIVE is returned when the payload is successfully applied but the
                    // device won't switch to the new slot after the next boot.
                    UPDATED_BUT_NOT_ACTIVE));

    public static boolean isUpdateSucceeded(int completionCode) {
        return SUCCEEDED_COMPLETION_CODES.contains(completionCode);
    }

    public static String getCodeName(int completionCode) {
        return map.get(completionCode);
    }

    private UpdateEngineErrorCodes() {}
}
