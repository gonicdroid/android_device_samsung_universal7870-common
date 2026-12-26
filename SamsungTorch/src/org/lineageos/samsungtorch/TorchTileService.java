/*
 * Copyright (C) 2026 The LineageOS Project
 *
 * SPDX-License-Identifier: Apache-2.0
 */

package org.lineageos.samsungtorch;

import android.app.PendingIntent;
import android.content.Intent;
import android.service.quicksettings.Tile;
import android.service.quicksettings.TileService;

public class TorchTileService extends TileService implements TorchController.StateListener {
    private TorchController mController;

    @Override
    public void onCreate() {
        super.onCreate();
        mController = TorchController.getInstance(this);
    }

    @Override
    public void onStartListening() {
        super.onStartListening();
        mController.addListener(this);
        updateTile();
    }

    @Override
    public void onStopListening() {
        mController.removeListener(this);
        super.onStopListening();
    }

    @Override
    public void onClick() {
        super.onClick();
        if (TorchController.hasFrontFlash()) {
            if (mController.isCameraInUse()) {
                updateTile();
                return;
            }
            mController.toggleFrontTorch();
            updateTile();
        } else {
            Intent intent = new Intent(this, TorchDialogActivity.class);
            intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
            PendingIntent pendingIntent = PendingIntent.getActivity(
                    this, 0, intent, PendingIntent.FLAG_IMMUTABLE);
            startActivityAndCollapse(pendingIntent);
        }
    }

    @Override
    public void onTorchStateChanged() {
        updateTile();
    }

    private void updateTile() {
        Tile tile = getQsTile();
        if (tile == null) {
            return;
        }

        if (TorchController.hasFrontFlash()) {
            tile.setLabel(getString(R.string.front_torch_tile_label));
            if (mController.isCameraInUse()) {
                tile.setState(Tile.STATE_UNAVAILABLE);
                tile.setSubtitle(getString(R.string.tile_subtitle_camera_in_use));
            } else {
                boolean active = mController.isFrontTorchOn();
                tile.setState(active ? Tile.STATE_ACTIVE : Tile.STATE_INACTIVE);
                tile.setSubtitle(getString(
                        active ? R.string.tile_subtitle_on_level : R.string.tile_subtitle_off_level,
                        mController.getFrontLevel(), TorchController.FRONT_LEVEL_MAX));
            }
        } else {
            tile.setLabel(getString(R.string.torch_brightness_tile_label));
            tile.setState(mController.isRearTorchOn() ? Tile.STATE_ACTIVE : Tile.STATE_INACTIVE);
            tile.setSubtitle(getString(R.string.tile_subtitle_level_only,
                    mController.getRearLevel(), TorchController.REAR_LEVEL_MAX));
        }
        tile.updateTile();
    }
}
