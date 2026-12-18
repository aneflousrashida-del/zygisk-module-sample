#include <cstdlib>
#include <unistd.h>
#include <fcntl.h>
#include <thread>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <jni.h>

// --- الإزاحات المؤكدة من لعبتك و SDK ---
constexpr uintptr_t OFFSET_GWORLD               = 0xA62A260;
constexpr uintptr_t OFFSET_GAME_INSTANCE        = 0x0180; // UWorld::OwningGameInstance
constexpr uintptr_t OFFSET_LOCAL_PLAYERS        = 0x0038; // UGameInstance::LocalPlayers
constexpr uintptr_t OFFSET_PLAYER_CONTROLLER    = 0x0030; // UPlayer::PlayerController
constexpr uintptr_t OFFSET_ACKNOWLEDGED_PAWN    = 0x02A0; // APlayerController::AcknowledgedPawn
constexpr uintptr_t OFFSET_CUSTOM_TIME_DILATION = 0x0098; // AActor::CustomTimeDilation

// --- إزاحات مكون الحركة (UCharacterMovementComponent) ---
constexpr uintptr_t OFFSET_CHARACTER_MOVEMENT   = 0x0288; // ACharacter::CharacterMovement
constexpr uintptr_t OFFSET_MAX_WALK_SPEED       = 0x018C; // أقصى سرعة جري
constexpr uintptr_t OFFSET_MAX_ACCELERATION     = 0x01A0; // أقصى تسارع

// --- القيم المنفصلة (عدّل كل واحد منها كما تريد) ---
constexpr float MULT_TIME_DILATION = 1.0f; // سرعة الزمن (1.0 = طبيعي، 1.5 = أسرع بنصف، 2.0 = الضعف)
constexpr float MULT_WALK_SPEED    = 2.0f; // مضاعفة أقصى سرعة جري (× 2)
constexpr float MULT_ACCELERATION  = 2.0f; // مضاعفة أقصى تسارع (× 2)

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

    uintptr_t lastMoveComp = 0;
    float baseWalkSpeed = 0.0f;
    float baseAcceleration = 0.0f;

    while (true) {
        uintptr_t gWorld = ReadMem<uintptr_t>(ue4Base + OFFSET_GWORLD);
        if (IsValidPtr(gWorld)) {
            uintptr_t gameInstance = ReadMem<uintptr_t>(gWorld + OFFSET_GAME_INSTANCE);
            if (IsValidPtr(gameInstance)) {
                uintptr_t localPlayersData = ReadMem<uintptr_t>(gameInstance + OFFSET_LOCAL_PLAYERS);
                if (IsValidPtr(localPlayersData)) {
                    uintptr_t localPlayer = ReadMem<uintptr_t>(localPlayersData);
                    if (IsValidPtr(localPlayer)) {
                        uintptr_t playerController = ReadMem<uintptr_t>(localPlayer + OFFSET_PLAYER_CONTROLLER);
                        if (IsValidPtr(playerController)) {
                            uintptr_t myPawn = ReadMem<uintptr_t>(playerController + OFFSET_ACKNOWLEDGED_PAWN);
                            if (IsValidPtr(myPawn)) {
                                // 1. التحكم المنفصل في CustomTimeDilation
                                float* timeDilationPtr = reinterpret_cast<float*>(myPawn + OFFSET_CUSTOM_TIME_DILATION);
                                if (*timeDilationPtr != MULT_TIME_DILATION) {
                                    *timeDilationPtr = MULT_TIME_DILATION;
                                }

                                // 2. التحكم المنفصل في MaxWalkSpeed و MaxAcceleration
                                uintptr_t moveComp = ReadMem<uintptr_t>(myPawn + OFFSET_CHARACTER_MOVEMENT);
                                if (IsValidPtr(moveComp)) {
                                    float* walkSpeedPtr = reinterpret_cast<float*>(moveComp + OFFSET_MAX_WALK_SPEED);
                                    float* accelPtr     = reinterpret_cast<float*>(moveComp + OFFSET_MAX_ACCELERATION);

                                    float curWalk  = *walkSpeedPtr;
                                    float curAccel = *accelPtr;

                                    if (curWalk > 50.0f && curWalk < 5000.0f && curAccel > 50.0f && curAccel < 20000.0f) {
                                        if (moveComp != lastMoveComp) {
                                            lastMoveComp     = moveComp;
                                            baseWalkSpeed    = curWalk;
                                            baseAcceleration = curAccel;
                                        }

                                        float targetWalk  = baseWalkSpeed * MULT_WALK_SPEED;
                                        float targetAccel = baseAcceleration * MULT_ACCELERATION;

                                        if (curWalk < targetWalk - 1.0f) {
                                            *walkSpeedPtr = targetWalk;
                                        }
                                        if (curAccel < targetAccel - 1.0f) {
                                            *accelPtr = targetAccel;
                                        }
                                    }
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
