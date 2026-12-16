package net.too1.oneui.mobile;

import android.app.Activity;
import android.app.AlertDialog;
import android.os.Handler;
import android.util.Log;

/**
 * Main-thread recovery for an Android rendering surface. The application and
 * service queues survive. A successful bind alone does not prove we can draw.
 */
final class SurfaceRecovery {
    private static final int[] DELAYS_MS = {80, 200, 500, 1000, 1800};
    private static final String TAG = "OneUiSurface";
    private final Activity owner;
    private final Handler main;
    private final Runnable bind;
    private final Runnable retry = this::retryNow;
    private boolean resumed, waiting;
    private int failures;
    private AlertDialog prompt;

    SurfaceRecovery(Activity owner, Handler main, Runnable bind) {
        this.owner = owner;
        this.main = main;
        this.bind = bind;
    }

    void failed(String stage) {
        if (waiting) return;
        waiting = true;
        ++failures;
        Log.w(TAG, stage + " failed, attempt=" + failures);
        if (!active()) return;
        if (failures <= DELAYS_MS.length) {
            main.postDelayed(retry, DELAYS_MS[failures - 1]);
        } else {
            // The canvas itself is unavailable. Use a separate system window
            // only after the automatic attempts, never overlay an active page.
            prompt = new AlertDialog.Builder(owner)
                .setMessage("页面加载失败")
                .setPositiveButton("重试", (dialog, which) -> {
                    prompt = null;
                    failures = 0;
                    main.post(retry);
                })
                .setNegativeButton("返回", (dialog, which) -> owner.finish())
                .setCancelable(false)
                .show();
        }
    }

    void resume() {
        resumed = true;
        if (waiting) {
            failures = 0;
            main.removeCallbacks(retry);
            main.post(retry);
        }
    }

    void pause() {
        resumed = false;
        cancel();
    }

    void binding() {
        cancel();
        waiting = false;
    }

    void drawn() {
        if (failures == 0) return;
        Log.i(TAG, "draw recovered after " + failures + " failures");
        failures = 0;
    }

    void reset() {
        binding();
        failures = 0;
    }

    private boolean active() {
        return resumed && !owner.isFinishing() && !owner.isDestroyed();
    }

    private void retryNow() {
        if (waiting && active()) bind.run();
    }

    private void cancel() {
        main.removeCallbacks(retry);
        if (prompt != null) {
            prompt.dismiss();
            prompt = null;
        }
    }
}
