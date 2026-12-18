#include <cstdlib>
#include <unistd.h>
#include <fcntl.h>
#include <thread>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <vector>
#include <jni.h>

constexpr const char* TARGET_PACKAGE = "jp.konami.pesam";
constexpr int TARGET_STAT_VALUE = 99; // القيمة المطلوبة للطاقات (99)

static bool shouldInject = false;

// البصمة الكاملة لطاقات Diego Forlán (26 طاقة بالترتيب الرسمي للعبة)
constexpr int32_t FORLAN_NORMAL[26] = {
    89, 84, 81, 82, 72, 70, 89, 72, 88, 89,
    80, 86, 89, 70, 76, 85, 79,
    48, 48, 57, 52,
    40, 40, 40, 40, 40
};

constexpr int32_t FORLAN_CURRENT[26] = {
    97, 88, 83, 84, 75, 72, 93, 74, 91, 92,
    86, 94, 92, 72, 78, 88, 85,
    49, 49, 59, 54,
    41, 41, 41, 41, 41
};

bool IsValidPlayerStatsBlock32(const int32_t* ptr) {
    for (int i = 0; i < 26; ++i) {
        if (ptr[i] < 40 || ptr[i] > 115) return false;
    }
    return true;
}

bool IsValidPlayerStatsBlock8(const uint8_t* ptr) {
    for (int i = 0; i < 26; ++i) {
        if (ptr[i] < 40 || ptr[i] > 115) return false;
    }
    return true;
}

void ScanAndModifyStats() {
    FILE* fp = fopen("/proc/self/maps", "r");
    if (!fp) return;

    char line[512];
    while (fgets(line, sizeof(line), fp)) {
        uintptr_t start = 0, end = 0;
        char perms[5] = {0};
        if (sscanf(line, "%lx-%lx %4s", &start, &end, perms) != 3) continue;

        if (perms[0] != 'r' || perms[1] != 'w' || perms[3] != 'p') continue;
        if (strstr(line, "/dev/") || strstr(line, "/system/") || strstr(line, ".so") || strstr(line, ".apk")) continue;

        size_t regionSize = end - start;
        if (regionSize < 1024 || regionSize > 64 * 1024 * 1024) continue;

        uint8_t* regionStart  = reinterpret_cast<uint8_t*>(start);
        uint8_t* regionLimit  = reinterpret_cast<uint8_t*>(end);
        uint8_t* regionEnd32  = regionLimit - sizeof(FORLAN_NORMAL);
        uint8_t* regionEnd8   = regionLimit - 26;

        // 1. البحث بصيغة int32 (4 بايت)
        for (uint8_t* p = regionStart; p <= regionEnd32; p += 4) {
            int32_t* iPtr = reinterpret_cast<int32_t*>(p);
            if (memcmp(iPtr, FORLAN_NORMAL, sizeof(FORLAN_NORMAL)) == 0 ||
                memcmp(iPtr, FORLAN_CURRENT, sizeof(FORLAN_CURRENT)) == 0) {
                
                uint8_t* scanMin = (p - 32768 > regionStart) ? (p - 32768) : regionStart;
                uint8_t* scanMax = (p + 32768 < regionEnd32) ? (p + 32768) : regionEnd32;

                for (uint8_t* sub = scanMin; sub <= scanMax; sub += 4) {
                    int32_t* subPtr = reinterpret_cast<int32_t*>(sub);
                    if (IsValidPlayerStatsBlock32(subPtr)) {
                        for (int k = 0; k < 26; ++k) {
                            subPtr[k] = TARGET_STAT_VALUE;
                        }
                        sub += (25 * 4);
                    }
                }
            }
        }

        // 2. البحث بصيغة uint8 (1 بايت)
        uint8_t normal8[26], current8[26];
        for (int i = 0; i < 26; ++i) {
            normal8[i]  = static_cast<uint8_t>(FORLAN_NORMAL[i]);
            current8[i] = static_cast<uint8_t>(FORLAN_CURRENT[i]);
        }

        for (uint8_t* p = regionStart; p <= regionEnd8; ++p) {
            if (memcmp(p, normal8, 26) == 0 || memcmp(p, current8, 26) == 0) {
                uint8_t* scanMin = (p - 16384 > regionStart) ? (p - 16384) : regionStart;
                uint8_t* scanMax = (p + 16384 < regionEnd8)  ? (p + 16384) : regionEnd8;

                for (uint8_t* sub = scanMin; sub <= scanMax; ++sub) {
                    if (IsValidPlayerStatsBlock8(sub)) {
                        for (int k = 0; k < 26; ++k) {
                            sub[k] = static_cast<uint8_t>(TARGET_STAT_VALUE);
                        }
                        sub += 25;
                    }
                }
            }
        }
    }
    fclose(fp);
}

void StatsHackThread() {
    sleep(15);
    while (true) {
        ScanAndModifyStats();
        sleep(5);
    }
}

// --- دوال Riru v26 ---
static void forkAndSpecializePre(
        JNIEnv* env, jclass clazz, jint* uid, jint* gid, jintArray* gids, jint* runtimeFlags,
        jobjectArray* rlimits, jint* mountExternal, jstring* seInfo, jstring* niceName,
        jintArray* fdsToClose, jintArray* fdsToIgnore, jboolean* is_child_zygote,
        jstring* instructionSet, jstring* appDataDir, jboolean* isTopApp,
        jobjectArray* pkgDataInfoList, jobjectArray* whitelistedDataInfoList,
        jboolean* bindMountAppDataDirs, jboolean* bindMountAppStorageDirs) {
    if (niceName && *niceName) {
        const char* process = env->GetStringUTFChars(*niceName, nullptr);
        if (process && strcmp(process, TARGET_PACKAGE) == 0) {
            shouldInject = true;
        }
        if (process) env->ReleaseStringUTFChars(*niceName, process);
    }
}

static void forkAndSpecializePost(JNIEnv* env, jclass clazz, jint res) {
    if (res == 0 && shouldInject) {
        std::thread(StatsHackThread).detach();
    }
}

struct RiruVersionedModuleInfo {
    int moduleApiVersion;
    void* moduleInfo;
};

struct RiruModuleInfoV26 {
    int supportHide;
    int version;
    const char* versionName;
    void (*onModuleLoaded)();
    int (*shouldSkipUid)(int uid);
    void (*forkAndSpecializePre)(JNIEnv*, jclass, jint*, jint*, jintArray*, jint*, jobjectArray*, jint*, jstring*, jstring*, jintArray*, jintArray*, jboolean*, jstring*, jstring*, jboolean*, jobjectArray*, jobjectArray*, jboolean*, jboolean*);
    void (*forkAndSpecializePost)(JNIEnv*, jclass, jint);
    void (*forkSystemServerPre)(JNIEnv*, jclass, jint*, jint*, jintArray*, jint*, jobjectArray*, jint*, jlong*, jlong*);
    void (*forkSystemServerPost)(JNIEnv*, jclass, jint);
    void (*specializeAppProcessPre)(JNIEnv*, jclass, jint*, jint*, jintArray*, jint*, jobjectArray*, jint*, jstring*, jstring*, jboolean*, jstring*, jstring*, jboolean*, jobjectArray*, jobjectArray*, jboolean*, jboolean*);
    void (*specializeAppProcessPost)(JNIEnv*, jclass);
};

static RiruModuleInfoV26 moduleInfo = {
    .supportHide = 1,
    .version = 1,
    .versionName = "1.0",
    .onModuleLoaded = nullptr,
    .shouldSkipUid = nullptr,
    .forkAndSpecializePre = forkAndSpecializePre,
    .forkAndSpecializePost = forkAndSpecializePost,
    .forkSystemServerPre = nullptr,
    .forkSystemServerPost = nullptr,
    .specializeAppProcessPre = nullptr,
    .specializeAppProcessPost = nullptr
};

static RiruVersionedModuleInfo versionedModuleInfo = {
    .moduleApiVersion = 26,
    .moduleInfo = &moduleInfo
};

extern "C" __attribute__((visibility("default")))
void* init(void* arg) {
    return &versionedModuleInfo;
}
