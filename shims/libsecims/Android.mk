LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)
LOCAL_SRC_FILES := libsecims_shim.cpp
LOCAL_MODULE := libsecims_shim
LOCAL_MODULE_TAGS := optional
LOCAL_MULTILIB := 32
LOCAL_CFLAGS += -fvisibility=default
LOCAL_LDFLAGS += -Wl,-z,global
include $(BUILD_SHARED_LIBRARY)
