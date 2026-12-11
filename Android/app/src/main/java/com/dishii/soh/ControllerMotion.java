package com.dishii.soh;

import android.content.Context;
import android.hardware.Sensor;
import android.hardware.SensorEvent;
import android.hardware.SensorEventListener;
import android.hardware.SensorManager;
import android.hardware.input.InputManager;
import android.os.Build;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemClock;
import android.view.InputDevice;
import java.util.HashMap;
import java.util.Map;

/** Bridges Android controller IMUs that SDL cannot see, including split input devices. */
final class ControllerMotion implements InputManager.InputDeviceListener {
    private final InputManager inputs;
    private final Handler handler = new Handler(Looper.getMainLooper());
    private final Map<String, Motion> motion = new HashMap<>();
    private boolean active;

    ControllerMotion(Context context) {
        inputs = (InputManager) context.getSystemService(Context.INPUT_SERVICE);
    }

    private static boolean buttons(InputDevice d) {
        return d.supportsSource(InputDevice.SOURCE_GAMEPAD) || d.supportsSource(InputDevice.SOURCE_JOYSTICK);
    }

    synchronized void resume() {
        if (Build.VERSION.SDK_INT < 31 || active) return;
        active = true;
        inputs.registerInputDeviceListener(this, handler);
        refresh();
    }

    synchronized void pause() {
        if (!active) return;
        active = false;
        inputs.unregisterInputDeviceListener(this);
        clear();
    }

    private void clear() {
        for (Motion m : motion.values()) m.manager.unregisterListener(m);
        motion.clear();
    }

    private synchronized void refresh() {
        if (!active || Build.VERSION.SDK_INT < 31) return;
        clear();
        int[] ids = InputDevice.getDeviceIds();
        for (int id : ids) {
            InputDevice pad = InputDevice.getDevice(id);
            if (pad == null || !buttons(pad)) continue;
            int samePads = 0;
            InputDevice sibling = null;
            int siblings = 0;
            for (int otherId : ids) {
                InputDevice other = InputDevice.getDevice(otherId);
                if (other == null || !pad.getName().equals(other.getName())) continue;
                if (buttons(other)) samePads++;
                else if (other.getSensorManager().getDefaultSensor(Sensor.TYPE_GYROSCOPE) != null) {
                    sibling = other;
                    siblings++;
                }
            }
            // SDL identifies this bridge by name. Never guess between identical controllers.
            if (samePads != 1) continue;
            InputDevice source = pad;
            if (pad.getSensorManager().getDefaultSensor(Sensor.TYPE_GYROSCOPE) == null) {
                if (siblings != 1) continue;
                source = sibling;
            }
            Motion m = new Motion(source, source.getId() != pad.getId());
            if (m.manager.registerListener(m, m.sensor, 5000, handler)) {
                motion.put(pad.getName(), m);
                android.util.Log.i("ControllerMotion", "Controller motion attached; split=" + m.split);
            }
        }
    }

    synchronized boolean has(String name) {
        return motion.containsKey(name);
    }

    synchronized float[] read(String name) {
        Motion m = motion.get(name);
        if (m == null) return null;
        // A connected but stalled controller must not silently switch to handheld motion.
        if (m.sample == null || SystemClock.elapsedRealtimeNanos() - m.timestamp > 250000000L)
            return null;
        return m.sample.clone();
    }

    public void onInputDeviceAdded(int id) { refresh(); }
    public void onInputDeviceRemoved(int id) { refresh(); }
    public void onInputDeviceChanged(int id) { refresh(); }

    private final class Motion implements SensorEventListener {
        final SensorManager manager;
        final Sensor sensor;
        final boolean split;
        final boolean nintendo;
        float[] sample;
        long timestamp;
        Motion(InputDevice source, boolean split) {
            manager = source.getSensorManager();
            sensor = manager.getDefaultSensor(Sensor.TYPE_GYROSCOPE);
            this.split = split;
            nintendo = source.getVendorId() == 0x057e;
        }
        public void onSensorChanged(SensorEvent event) {
            synchronized (ControllerMotion.this) {
                float x = event.values[0], y = event.values[1], z = event.values[2];
                // Nintendo split IMUs expose sideways axes; normalize pitch/yaw to controller space.
                sample = nintendo ? (split ? new float[]{-y, x, z} : new float[]{-x, -y, z})
                                  : new float[]{x, y, z};
                timestamp = event.timestamp;
            }
        }
        public void onAccuracyChanged(Sensor sensor, int accuracy) {}
    }
}
