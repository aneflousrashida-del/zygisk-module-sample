#include <cstdlib>
#include <unistd.h>
#include <fcntl.h>
#include <thread>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include "zygisk.hpp"

using zygisk::Api;
using zygisk::AppSpecializeArgs;

// --- الإزاحات المؤكدة من لعبتك ---
constexpr uintptr_t OFFSET_GWORLD              = 0xA62A260;
constexpr uintptr_t OFFSET_GAME_INSTANCE       = 0x0180;
constexpr uintptr_t OFFSET_LOCAL_PLAYERS       = 0x0038;
constexpr uintptr_t OFFSET_PLAYER_CONTROLLER   = 0x0030;
constexpr uintptr_t OFFSET_ACKNOWLEDGED_PAWN   = 0x02A0;
constexpr uintptr_t OFFSET_CUSTOM_TIME_DILATION= 0x0098;

// السرعة المطلوبة (1.5x)
constexpr float TARGET_SPEED = 1.5f;

// ضع اسم حزمة لعبتك هنا مكان com.example.game
constexpr const char* TARGET_PACKAGE = "jp.konami.pesam";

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

class SpeedModule : public zygisk::ModuleBase {
public:
    void onLoad(Api* api, JNIEnv* env) override {
        this->api = api;
        this->env = env;
    }

    void preAppSpecialize(AppSpecializeArgs* args) override {
        const char* process = env->GetStringUTFChars(args->nice_name, nullptr);
        if (process && strcmp(process, TARGET_PACKAGE) == 0) {
            shouldInject = true;
        } else {
            api->setOption(zygisk::Option::DLCLOSE_MODULE_LIBRARY);
        }
        if (process) env->ReleaseStringUTFChars(args->nice_name, process);
    }

    void postAppSpecialize(const AppSpecializeArgs* args) override {
        if (shouldInject) {
            std::thread(SpeedHackThread).detach();
        }
    }

private:
    Api* api = nullptr;
    JNIEnv* env = nullptr;
    bool shouldInject = false;
};

REGISTER_ZYGISK_MODULE(SpeedModule)
