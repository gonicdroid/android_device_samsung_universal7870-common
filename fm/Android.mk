#
# Copyright (C) 2026 The LineageOS Project
#
# SPDX-License-Identifier: Apache-2.0
#

ifeq ($(BOARD_HAVE_BCM_FM),true)

LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)

LOCAL_SRC_FILES := \
    fmr_brcm.cpp \
    ../../../../packages/apps/FMRadio/jni/fmr/fmr_core.cpp \
    ../../../../packages/apps/FMRadio/jni/fmr/fmr_err.cpp \
    ../../../../packages/apps/FMRadio/jni/fmr/libfm_jni.cpp

LOCAL_C_INCLUDES := \
    packages/apps/FMRadio/jni/fmr \
    frameworks/base/include/media

LOCAL_HEADER_LIBRARIES := jni_headers

LOCAL_SHARED_LIBRARIES := \
    libcutils \
    libdl \
    libmedia \
    liblog

LOCAL_REQUIRED_MODULES := libfmcust

LOCAL_MODULE := libfmjni
LOCAL_MODULE_TAGS := optional

include $(BUILD_SHARED_LIBRARY)

include $(CLEAR_VARS)

LOCAL_SRC_FILES := fm_cust.cpp

LOCAL_C_INCLUDES := \
    packages/apps/FMRadio/jni/fmr

LOCAL_HEADER_LIBRARIES := jni_headers

LOCAL_SHARED_LIBRARIES := \
    liblog

LOCAL_MODULE := libfmcust
LOCAL_MODULE_TAGS := optional

include $(BUILD_SHARED_LIBRARY)

endif
