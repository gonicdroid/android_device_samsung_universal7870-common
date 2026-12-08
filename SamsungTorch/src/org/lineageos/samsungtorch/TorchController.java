/*
 * Copyright (C) 2026 The LineageOS Project
 *
 * SPDX-License-Identifier: Apache-2.0
 */

package org.lineageos.samsungtorch;

import android.content.ComponentName;
import android.content.Context;
import android.content.SharedPreferences;
import android.hardware.camera2.CameraAccessException;
import android.hardware.camera2.CameraCharacteristics;
import android.hardware.camera2.CameraManager;
import android.os.Handler;
import android.os.Looper;
import android.os.SystemProperties;
import android.service.quicksettings.TileService;
import android.util.Log;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.util.Set;
import java.util.concurrent.CopyOnWriteArraySet;

public final class TorchController {
    private static final String TAG = "SamsungTorch";

    private static final String PROP_FRONT_FLASH = "ro.boot.camera.front_flash";

    private static final String SYSFS_REAR_FLASH = "/sys/class/camera/flash/rear_flash";
    private static final String SYSFS_FRONT_FLASH = "/sys/class/camera/flash/front_flash";
    private static final String SYSFS_REAR_LEVEL = "/sys/class/camera/flash/rear_torch_level";
    private static final String SYSFS_FRONT_LEVEL = "/sys/class/camera/flash/front_torch_level";

    public static final int REAR_LEVEL_MIN = 1;
    public static final int REAR_LEVEL_MAX = 5;
    public static final int REAR_LEVEL_DEFAULT = 3;

    public static final int FRONT_LEVEL_MIN = 1;
    public static final int FRONT_LEVEL_MAX = 3;
    public static final int FRONT_LEVEL_DEFAULT = 2;

    private static final int[] REAR_LEGACY_VALUES = { 1001, 1002, 1004, 1006, 1009 };
    private static final int[] FRONT_SYSFS_VALUES = { 1001, 1002, 1004 };

    private static final String PREFS_NAME = "torch_prefs";
    private static final String PREF_REAR_LEVEL = "rear_torch_level";
    private static final String PREF_FRONT_LEVEL = "front_torch_level";

    public interface StateListener {
        void onTorchStateChanged();
    }

    private static TorchController sInstance;

    private final Context mAppContext;
    private final SharedPreferences mPrefs;
    private final CameraManager mCameraManager;
    private final Handler mMainHandler = new Handler(Looper.getMainLooper());
    private final Set<StateListener> mListeners = new CopyOnWriteArraySet<>();
    private final Set<String> mUnavailableCameras = new CopyOnWriteArraySet<>();

    private String mRearCameraId;
    private boolean mFrontTorchOn = false;
    private boolean mRearTorchOn = false;
    private boolean mRearTorchAvailable = true;
    private boolean mPendingFrontTorchOn = false;

    private TorchController(Context context) {
        Context deviceContext = context.createDeviceProtectedStorageContext();
        mAppContext = deviceContext.getApplicationContext() != null
                ? deviceContext.getApplicationContext() : deviceContext;
        mPrefs = deviceContext.getSharedPreferences(PREFS_NAME, Context.MODE_PRIVATE);
        mCameraManager = (CameraManager) context.getApplicationContext()
                .getSystemService(Context.CAMERA_SERVICE);

        if (mCameraManager != null) {
            mRearCameraId = findRearFlashCameraId();
            mCameraManager.registerAvailabilityCallback(mAvailabilityCallback, mMainHandler);
            mCameraManager.registerTorchCallback(mTorchCallback, mMainHandler);
        }
    }

    public static synchronized TorchController getInstance(Context context) {
        if (sInstance == null) {
            sInstance = new TorchController(context);
        }
        return sInstance;
    }

    public static boolean hasFrontFlash() {
        return SystemProperties.getBoolean(PROP_FRONT_FLASH, true);
    }

    public void addListener(StateListener listener) {
        mListeners.add(listener);
    }

    public void removeListener(StateListener listener) {
        mListeners.remove(listener);
    }

    public boolean isCameraInUse() {
        return !mUnavailableCameras.isEmpty() || !mRearTorchAvailable;
    }

    public int getRearLevel() {
        int level = mPrefs.getInt(PREF_REAR_LEVEL, REAR_LEVEL_DEFAULT);
        return clamp(level, REAR_LEVEL_MIN, REAR_LEVEL_MAX);
    }

    public void setRearLevel(int level) {
        int clamped = clamp(level, REAR_LEVEL_MIN, REAR_LEVEL_MAX);
        mPrefs.edit().putInt(PREF_REAR_LEVEL, clamped).apply();

        if (!writeSysfs(SYSFS_REAR_LEVEL, Integer.toString(clamped)) && mRearTorchOn) {
            writeSysfs(SYSFS_REAR_FLASH, Integer.toString(REAR_LEGACY_VALUES[clamped - 1]));
        }
        notifyListeners();
    }

    public int getFrontLevel() {
        int level = mPrefs.getInt(PREF_FRONT_LEVEL, FRONT_LEVEL_DEFAULT);
        return clamp(level, FRONT_LEVEL_MIN, FRONT_LEVEL_MAX);
    }

    public void setFrontLevel(int level) {
        int clamped = clamp(level, FRONT_LEVEL_MIN, FRONT_LEVEL_MAX);
        mPrefs.edit().putInt(PREF_FRONT_LEVEL, clamped).apply();

        if (!writeSysfs(SYSFS_FRONT_LEVEL, Integer.toString(clamped)) && mFrontTorchOn) {
            if (!writeSysfs(SYSFS_FRONT_FLASH, Integer.toString(FRONT_SYSFS_VALUES[clamped - 1]))) {
                writeSysfs(SYSFS_FRONT_FLASH, "1");
            }
        }
        notifyListeners();
    }

    public boolean isFrontTorchOn() {
        return mFrontTorchOn;
    }

    public boolean isRearTorchOn() {
        return mRearTorchOn;
    }

    public void setFrontTorchOn(boolean enable) {
        if (!hasFrontFlash()) {
            return;
        }
        if (enable) {
            if (isCameraInUse()) {
                return;
            }
            if (mRearTorchOn && mCameraManager != null && mRearCameraId != null) {
                try {
                    mPendingFrontTorchOn = true;
                    mCameraManager.setTorchMode(mRearCameraId, false);
                    return;
                } catch (CameraAccessException e) {
                    Log.w(TAG, "Failed to turn off rear torch before enabling front torch", e);
                    mPendingFrontTorchOn = false;
                }
            }
            enableFrontTorchInternal();
        } else {
            mPendingFrontTorchOn = false;
            writeSysfs(SYSFS_FRONT_FLASH, "0");
            mFrontTorchOn = false;
            notifyListeners();
        }
    }

    public void toggleFrontTorch() {
        setFrontTorchOn(!mFrontTorchOn);
    }

    public void restoreLevels() {
        writeSysfs(SYSFS_REAR_LEVEL, Integer.toString(getRearLevel()));
        if (hasFrontFlash()) {
            writeSysfs(SYSFS_FRONT_LEVEL, Integer.toString(getFrontLevel()));
        }
    }

    private void enableFrontTorchInternal() {
        if (isCameraInUse()) {
            return;
        }
        int level = getFrontLevel();
        boolean ok;
        if (writeSysfs(SYSFS_FRONT_LEVEL, Integer.toString(level))) {
            ok = writeSysfs(SYSFS_FRONT_FLASH,
                    Integer.toString(FRONT_SYSFS_VALUES[level - 1]));
        } else {
            ok = writeSysfs(SYSFS_FRONT_FLASH, "1");
        }
        mFrontTorchOn = ok;
        if (ok) {
            mRearTorchOn = false;
        }
        notifyListeners();
    }

    private String findRearFlashCameraId() {
        try {
            for (String id : mCameraManager.getCameraIdList()) {
                CameraCharacteristics c = mCameraManager.getCameraCharacteristics(id);
                Boolean flashAvailable = c.get(CameraCharacteristics.FLASH_INFO_AVAILABLE);
                Integer lensFacing = c.get(CameraCharacteristics.LENS_FACING);
                if (flashAvailable != null && flashAvailable
                        && lensFacing != null
                        && lensFacing == CameraCharacteristics.LENS_FACING_BACK) {
                    return id;
                }
            }
        } catch (CameraAccessException e) {
            Log.w(TAG, "Failed to inspect camera characteristics", e);
        }
        return null;
    }

    private void notifyListeners() {
        for (StateListener listener : mListeners) {
            listener.onTorchStateChanged();
        }
        TileService.requestListeningState(mAppContext,
                new ComponentName(mAppContext, TorchTileService.class));
    }

    private final CameraManager.AvailabilityCallback mAvailabilityCallback =
            new CameraManager.AvailabilityCallback() {
                @Override
                public void onCameraUnavailable(String cameraId) {
                    mUnavailableCameras.add(cameraId);
                    mPendingFrontTorchOn = false;
                    if (mFrontTorchOn) {
                        Log.i(TAG, "Camera " + cameraId + " opened, turning off front torch");
                        setFrontTorchOn(false);
                    } else {
                        notifyListeners();
                    }
                }

                @Override
                public void onCameraAvailable(String cameraId) {
                    mUnavailableCameras.remove(cameraId);
                    notifyListeners();
                }
            };

    private final CameraManager.TorchCallback mTorchCallback =
            new CameraManager.TorchCallback() {
                @Override
                public void onTorchModeChanged(String cameraId, boolean enabled) {
                    if (mRearCameraId == null || mRearCameraId.equals(cameraId)) {
                        mRearTorchAvailable = true;
                        mRearTorchOn = enabled;
                        if (enabled) {
                            mPendingFrontTorchOn = false;
                            if (mFrontTorchOn) {
                                mFrontTorchOn = false;
                            }
                        } else if (mPendingFrontTorchOn) {
                            mPendingFrontTorchOn = false;
                            enableFrontTorchInternal();
                            return;
                        }
                        notifyListeners();
                    }
                }

                @Override
                public void onTorchModeUnavailable(String cameraId) {
                    if (mRearCameraId == null || mRearCameraId.equals(cameraId)) {
                        mRearTorchAvailable = false;
                        mRearTorchOn = false;
                        mPendingFrontTorchOn = false;
                        if (mFrontTorchOn) {
                            setFrontTorchOn(false);
                        } else {
                            notifyListeners();
                        }
                    }
                }
            };

    private static int clamp(int val, int min, int max) {
        return Math.max(min, Math.min(max, val));
    }

    private static boolean writeSysfs(String path, String value) {
        File file = new File(path);
        if (!file.exists()) {
            return false;
        }
        try (FileOutputStream fos = new FileOutputStream(file)) {
            fos.write(value.getBytes(StandardCharsets.UTF_8));
            fos.flush();
            return true;
        } catch (IOException e) {
            Log.w(TAG, "Failed to write '" + value + "' to " + path, e);
            return false;
        }
    }
}
