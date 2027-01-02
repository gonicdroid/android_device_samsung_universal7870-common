#!/bin/bash
# Script to apply required system patches for Samsung universal7870-common

PATCHES_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT_DIR="$(cd "${PATCHES_DIR}/../../../../" && pwd)"

apply_patch() {
    local target_dir="$1"
    local patch_file="$2"
    local patch_name="$(basename "${patch_file}")"

    if [ ! -d "${ROOT_DIR}/${target_dir}" ]; then
        echo "universal7870: Target directory ${target_dir} not found, skipping ${patch_name}"
        return 0
    fi

    # Check if patch is already applied
    if git -C "${ROOT_DIR}/${target_dir}" apply --reverse --check --ignore-whitespace "${patch_file}" >/dev/null 2>&1; then
        echo "universal7870: Patch ${patch_name} already applied to ${target_dir}."
    elif git -C "${ROOT_DIR}/${target_dir}" apply --check --ignore-whitespace "${patch_file}" >/dev/null 2>&1; then
        echo "universal7870: Applying patch ${patch_name} to ${target_dir}..."
        git -C "${ROOT_DIR}/${target_dir}" apply --ignore-whitespace "${patch_file}"
        if [ $? -eq 0 ]; then
            echo "universal7870: Successfully applied ${patch_name} to ${target_dir}."
        else
            echo "universal7870: Failed to apply ${patch_name} to ${target_dir}!"
        fi
    else
        echo "universal7870: Warning: patch ${patch_name} does not apply cleanly to ${target_dir} (might be already applied with modifications)."
    fi
}

echo "=== Checking universal7870 device tree patches ==="
apply_patch "packages/modules/Bluetooth" "${PATCHES_DIR}/0002-packages-modules-Bluetooth-dynamic-sco-wbs-nbs.patch"
apply_patch "packages/apps/AudioFX" "${PATCHES_DIR}/0003-packages-apps-AudioFX-disable-speaker-by-default.patch"
apply_patch "hardware/interfaces" "${PATCHES_DIR}/0004-hardware-interfaces-bluetooth-fm-hci-passthrough.patch"
apply_patch "frameworks/base" "${PATCHES_DIR}/0005-frameworks-base-allow-microg-user-builds.patch"
apply_patch "frameworks/base" "${PATCHES_DIR}/0006-frameworks-base-force-show-navbar.patch"
apply_patch "packages/apps/Settings" "${PATCHES_DIR}/0007-packages-apps-Settings-legacy-network-scan-fallback.patch"
apply_patch "packages/providers/MediaProvider" "${PATCHES_DIR}/0008-packages-providers-MediaProvider-fix-arm32-jni-types.patch"
echo "=================================================="
