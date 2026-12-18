LOCAL_PATH := $(call my-dir)

include $(CLEAR_VARS)
LOCAL_MODULE := example
LOCAL_SRC_FILES := example.cpp
LOCAL_CPPFLAGS := -std=c++17 -O2 -Wall
LOCAL_LDLIBS := -llog
include $(BUILD_SHARED_LIBRARY)
