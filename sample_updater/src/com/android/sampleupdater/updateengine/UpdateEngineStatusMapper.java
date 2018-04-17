package com.android.sampleupdater.updateengine;

import java.util.HashMap;
import java.util.Map;

/**
 * Update status code from the update engine. Values must agree with the
 * ones in system/update_engine/client_library/include/update_engine/update_status.h.
 */
public class UpdateEngineStatusMapper {

    private static Map<Integer, String> statusMap = new HashMap<>();

    static {
        statusMap.put(0, "IDLE");
        statusMap.put(1, "CHECKING_FOR_UPDATE");
        statusMap.put(2, "UPDATE_AVAILABLE");
        statusMap.put(3, "DOWNLOADING");
        statusMap.put(4, "VERIFYING");
        statusMap.put(5, "FINALIZING");
        statusMap.put(6, "UPDATED_NEED_REBOOT");
        statusMap.put(7, "REPORTING_ERROR_EVENT");
        statusMap.put(8, "ATTEMPTING_ROLLBACK");
        statusMap.put(9, "DISABLED");
    }

    public static String getStatusText(int status) {
        return statusMap.get(status);
    }

}
