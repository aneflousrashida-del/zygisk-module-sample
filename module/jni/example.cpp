#include <cstdlib>
#include <unistd.h>
#include <fcntl.h>
#include <thread>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <jni.h>

// --- الإزاحات المؤكدة من لعبتك و صورتك ---
constexpr uintptr_t OFFSET_GWORLD                  = 0xA62A260;
constexpr uintptr_t OFFSET_PERSISTENT_LEVEL        = 0x0030; // UWorld::PersistentLevel
constexpr uintptr_t OFFSET_TIME_DILATION           = 0x02E8; // AWorldSettings::TimeDilation
constexpr uintptr_t OFFSET_MAX_GLOBAL_TIME_DILATION= 0x02F8; // AWorldSettings::MaxGlobalTimeDilation

// --- السرعة العامة المطلوبة (عدّلها كما تريد: 1.3f أو 1.5f أو 2.0f) ---
constexpr float GLOBAL_SPEED = 1.5f;

// اسم حزمة اللعبة المستهدفة
constexpr const char* TARGET_PACKAGE = "jp.konami.pesam";

static bool shouldInject = false;

uintptr_t GetLibBase(const char* libName) {
    FILE* fp = fopen("/proc/self/maps", "r");
    if (!fp) return 0;
    char line[512];
    uintptr_t base = 0;
    while (fgets(line, sizeof(line), fp)) {
        if (strstr(line, libName)) {
            base = strtoull(line, nullptr, 16);
            break;
        }
    }
    fclose(fp);
    return base;
}

bool IsValidPtr(uintptr_t addr) {
    return (addr >= 0x10000000 && addr <= 0x7FFFFFFFFFFF);
}

template <typename T>
T ReadMem(uintptr_t addr) {
    if (!IsValidPtr(addr)) return T{};
    return *reinterpret_cast<T*>(addr);
}

void SpeedHackThread() {
    uintptr_t ue4Base = 0;
    while ((ue4Base = GetLibBase("libUE4.so")) == 0) {
        sleep(1);
    }
    sleep(5);

    // الإزاحات المحتملة لمؤشر WorldSettings داخل ULevel في UE4
    constexpr uintptr_t POSSIBLE_WS_OFFSETS[] = {0x0248, 0x0250, 0x0240, 0x0258};

    while (true) {
        uintptr_t gWorld = ReadMem<uintptr_t>(ue4Base + OFFSET_GWORLD);
        if (IsValidPtr(gWorld)) {
            uintptr_t level = ReadMem<uintptr_t>(gWorld + OFFSET_PERSISTENT_LEVEL);
            if (IsValidPtr(level)) {
                for (uintptr_t wsOff : POSSIBLE_WS_OFFSETS) {
                    uintptr_t worldSettings = ReadMem<uintptr_t>(level + wsOff);
                    if (IsValidPtr(worldSettings)) {
                        float* timeDilationPtr = reinterpret_cast<float*>(worldSettings + OFFSET_TIME_DILATION);
                        float* maxGlobalPtr    = reinterpret_cast<float*>(worldSettings + OFFSET_MAX_GLOBAL_TIME_DILATION);

                        float curTD  = *timeDilationPtr;
                        float curMax = *maxGlobalPtr;

                        // التحقق من أن هذا المؤشر هو فعلاً AWorldSettings (القيمة الافتراضية تكون 1.0 و MaxGlobal تكون 20.0)
                        if ((curTD >= 0.1f && curTD <= 20.0f) && (curMax >= 1.0f && curMax <= 100.0f)) {
                            if (curMax < GLOBAL_SPEED) {
                                *maxGlobalPtr = GLOBAL_SPEED + 5.0f;
                            }
                            if (curTD != GLOBAL_SPEED) {
                                *timeDilationPtr = GLOBAL_SPEED;
                            }
                            break;
                        }
                    }
                }
            }
        }
        usleep(50000);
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
        std::thread(SpeedHackThread).detach();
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
