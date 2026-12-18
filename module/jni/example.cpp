#include <cstdlib>
#include <unistd.h>
#include <fcntl.h>
#include <thread>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <jni.h>

// --- الإزاحات المؤكدة من لعبتك ---
constexpr uintptr_t OFFSET_GWORLD               = 0xA62A260;
constexpr uintptr_t OFFSET_GAME_INSTANCE        = 0x0180;
constexpr uintptr_t OFFSET_LOCAL_PLAYERS        = 0x0038;
constexpr uintptr_t OFFSET_PLAYER_CONTROLLER    = 0x0030;
constexpr uintptr_t OFFSET_ACKNOWLEDGED_PAWN    = 0x02A0;
constexpr uintptr_t OFFSET_CUSTOM_TIME_DILATION = 0x0098;

// السرعة المطلوبة (1.5x)
constexpr float TARGET_SPEED = 1.5f;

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

template <typename T>
T ReadMem(uintptr_t addr) {
    if (addr < 0x10000000 || addr > 0x7FFFFFFFFFFF) return T{};
    return *reinterpret_cast<T*>(addr);
}

void SpeedHackThread() {
    uintptr_t ue4Base = 0;
    while ((ue4Base = GetLibBase("libUE4.so")) == 0) {
        sleep(1);
    }
    sleep(5);

    while (true) {
        uintptr_t gWorld = ReadMem<uintptr_t>(ue4Base + OFFSET_GWORLD);
        if (gWorld) {
            uintptr_t gameInstance = ReadMem<uintptr_t>(gWorld + OFFSET_GAME_INSTANCE);
            if (gameInstance) {
                uintptr_t localPlayersData = ReadMem<uintptr_t>(gameInstance + OFFSET_LOCAL_PLAYERS);
                if (localPlayersData) {
                    uintptr_t localPlayer = ReadMem<uintptr_t>(localPlayersData);
                    if (localPlayer) {
                        uintptr_t playerController = ReadMem<uintptr_t>(localPlayer + OFFSET_PLAYER_CONTROLLER);
                        if (playerController) {
                            uintptr_t myPawn = ReadMem<uintptr_t>(playerController + OFFSET_ACKNOWLEDGED_PAWN);
                            if (myPawn) {
                                float* timeDilationPtr = reinterpret_cast<float*>(myPawn + OFFSET_CUSTOM_TIME_DILATION);
                                if (*timeDilationPtr != TARGET_SPEED) {
                                    *timeDilationPtr = TARGET_SPEED;
                                }
                            }
                        }
                    }
                }
            }
        }
        usleep(50000);
    }
}

// --- دوال Riru v26 القياسية ---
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
    void (*forkAndSpecializePre)(JNIEnv*, jclass, jint*, jint*, jintArray*, jint*, jobjectArray*, jint*, jstring*, jstring*, jintArray*, jintArray*, jboolean*, jstring*, jstring*, jboolean*, jobjectArray*, jobjectArray*, jboolean*, jobjectArray*);
    void (*forkAndSpecializePost)(JNIEnv*, jclass, jint);
    void (*forkSystemServerPre)(JNIEnv*, jclass, jint*, jint*, jintArray*, jint*, jobjectArray*, jint*, jlong*, jlong*);
    void (*forkSystemServerPost)(JNIEnv*, jclass, jint);
    void (*specializeAppProcessPre)(JNIEnv*, jclass, jint*, jint*, jintArray*, jint*, jobjectArray*, jint*, jstring*, jstring*, jboolean*, jstring*, jstring*, jboolean*, jobjectArray*, jobjectArray*, jboolean*, jobjectArray*);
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
