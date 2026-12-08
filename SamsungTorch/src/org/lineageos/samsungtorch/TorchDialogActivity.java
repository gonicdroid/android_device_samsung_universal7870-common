/*
 * Copyright (C) 2026 The LineageOS Project
 *
 * SPDX-License-Identifier: Apache-2.0
 */

package org.lineageos.samsungtorch;

import android.app.Activity;
import android.app.AlertDialog;
import android.os.Bundle;
import android.view.LayoutInflater;
import android.view.View;
import android.widget.SeekBar;
import android.widget.Switch;
import android.widget.TextView;

public class TorchDialogActivity extends Activity implements TorchController.StateListener {
    private TorchController mController;
    private AlertDialog mDialog;

    private TextView mRearLabel;
    private SeekBar mRearSeekBar;
    private View mFrontSection;
    private Switch mFrontSwitch;
    private TextView mFrontLabel;
    private SeekBar mFrontSeekBar;
    private boolean mUpdatingUi = false;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        mController = TorchController.getInstance(this);

        View view = LayoutInflater.from(this).inflate(R.layout.dialog_torch_control, null);
        mRearLabel = view.findViewById(R.id.rear_brightness_label);
        mRearSeekBar = view.findViewById(R.id.rear_brightness_seekbar);
        mFrontSection = view.findViewById(R.id.front_torch_section);
        mFrontSwitch = view.findViewById(R.id.front_torch_switch);
        mFrontLabel = view.findViewById(R.id.front_brightness_label);
        mFrontSeekBar = view.findViewById(R.id.front_brightness_seekbar);

        mRearSeekBar.setMax(TorchController.REAR_LEVEL_MAX - TorchController.REAR_LEVEL_MIN);
        mRearSeekBar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
            @Override
            public void onProgressChanged(SeekBar seekBar, int progress, boolean fromUser) {
                int level = progress + TorchController.REAR_LEVEL_MIN;
                updateRearLabel(level);
                if (fromUser) {
                    mController.setRearLevel(level);
                }
            }

            @Override
            public void onStartTrackingTouch(SeekBar seekBar) {}

            @Override
            public void onStopTrackingTouch(SeekBar seekBar) {}
        });

        if (TorchController.hasFrontFlash()) {
            mFrontSection.setVisibility(View.VISIBLE);
            mFrontSeekBar.setMax(TorchController.FRONT_LEVEL_MAX - TorchController.FRONT_LEVEL_MIN);
            mFrontSwitch.setOnCheckedChangeListener((buttonView, isChecked) -> {
                if (!mUpdatingUi && !mController.isCameraInUse()) {
                    mController.setFrontTorchOn(isChecked);
                }
            });
            mFrontSeekBar.setOnSeekBarChangeListener(new SeekBar.OnSeekBarChangeListener() {
                @Override
                public void onProgressChanged(SeekBar seekBar, int progress, boolean fromUser) {
                    int level = progress + TorchController.FRONT_LEVEL_MIN;
                    updateFrontLabel(level);
                    if (fromUser) {
                        mController.setFrontLevel(level);
                    }
                }

                @Override
                public void onStartTrackingTouch(SeekBar seekBar) {}

                @Override
                public void onStopTrackingTouch(SeekBar seekBar) {}
            });
        } else {
            mFrontSection.setVisibility(View.GONE);
        }

        syncUiFromController();

        mDialog = new AlertDialog.Builder(this, android.R.style.Theme_DeviceDefault_Dialog_Alert)
                .setTitle(R.string.torch_dialog_title)
                .setView(view)
                .setPositiveButton(android.R.string.ok, (d, which) -> finish())
                .setOnCancelListener(d -> finish())
                .setOnDismissListener(d -> finish())
                .create();
        mDialog.show();
    }

    @Override
    protected void onStart() {
        super.onStart();
        mController.addListener(this);
        syncUiFromController();
    }

    @Override
    protected void onStop() {
        mController.removeListener(this);
        super.onStop();
    }

    @Override
    protected void onDestroy() {
        if (mDialog != null && mDialog.isShowing()) {
            mDialog.dismiss();
        }
        super.onDestroy();
    }

    @Override
    public void onTorchStateChanged() {
        runOnUiThread(this::syncUiFromController);
    }

    private void syncUiFromController() {
        mUpdatingUi = true;
        int rearLevel = mController.getRearLevel();
        mRearSeekBar.setProgress(rearLevel - TorchController.REAR_LEVEL_MIN);
        updateRearLabel(rearLevel);

        if (TorchController.hasFrontFlash()) {
            boolean camBusy = mController.isCameraInUse();
            mFrontSwitch.setEnabled(!camBusy);
            mFrontSeekBar.setEnabled(!camBusy);
            mFrontSwitch.setChecked(mController.isFrontTorchOn());
            int frontLevel = mController.getFrontLevel();
            mFrontSeekBar.setProgress(frontLevel - TorchController.FRONT_LEVEL_MIN);
            updateFrontLabel(frontLevel);
        }
        mUpdatingUi = false;
    }

    private void updateRearLabel(int level) {
        mRearLabel.setText(getString(R.string.rear_brightness_label,
                level, TorchController.REAR_LEVEL_MAX));
    }

    private void updateFrontLabel(int level) {
        mFrontLabel.setText(getString(R.string.front_brightness_label,
                level, TorchController.FRONT_LEVEL_MAX));
    }
}
