package ch.plum.kcd2;

import android.app.Service;
import android.content.Intent;
import android.os.IBinder;

/**
 * Lives in the :game process with stopWithTask="false" so swiping the app out of
 * Recents immediately tears down the native D3D12/vkd3d/AAudio process cleanly
 * without ever requiring Force Stop before the next launch.
 */
public class GameTaskService extends Service {
    @Override public IBinder onBind(Intent intent) { return null; }

    @Override public int onStartCommand(Intent intent, int flags, int startId) {
        return START_NOT_STICKY;
    }

    @Override public void onTaskRemoved(Intent rootIntent) {
        stopSelf();
        android.os.Process.killProcess(android.os.Process.myPid());
    }
}
