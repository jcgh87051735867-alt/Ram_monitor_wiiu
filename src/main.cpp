#include <wups.h>
#include <wups/config/WUPSConfigItemBoolean.h>
#include <wups/config/WUPSConfigItemIntegerRange.h>
#include <notifications/notifications.h>
#include <coreinit/memexpheap.h>
#include <coreinit/memdefaultheap.h>
#include <coreinit/thread.h>
#include <coreinit/time.h>
#include <cstdio>
#include <cstring>

WUPS_PLUGIN_NAME("RAM Monitor");
WUPS_PLUGIN_DESCRIPTION("Monitor de memoria RAM libre en tiempo real para prevenir Out of Memory");
WUPS_PLUGIN_VERSION("v1.0");
WUPS_PLUGIN_AUTHOR("Usuario");
WUPS_PLUGIN_LICENSE("GPLv3");

WUPS_USE_WUT_DEVOPTAB();
WUPS_USE_STORAGE("ram_monitor");

static bool sEnabled = true;
static bool sAlwaysShow = true;
static int sWarnThresholdMB = 50;

static bool sRunning = false;
static OSThread sMonitorThread;
alignas(8) static uint8_t sThreadStack[0x4000];

static NotificationModuleHandle sOverlayHandle = 0;

static void UpdateOverlayText(const char* text, NMColor bgColor, NMColor textColor) {
    if (sOverlayHandle == 0) {
        NotificationModule_AddDynamicNotificationEx(
            text,
            &sOverlayHandle,
            textColor,
            bgColor,
            nullptr,
            nullptr,
            false
        );
    } else {
        NotificationModule_UpdateDynamicNotificationText(sOverlayHandle, text);
        NotificationModule_UpdateDynamicNotificationBackgroundColor(sOverlayHandle, bgColor);
        NotificationModule_UpdateDynamicNotificationTextColor(sOverlayHandle, textColor);
    }
}

static void ClearOverlay() {
    if (sOverlayHandle != 0) {
        NotificationModule_FinishDynamicNotification(sOverlayHandle, 0.0f);
        sOverlayHandle = 0;
    }
}

static int MonitorThreadEntry(int argc, const char** argv) {
    uint32_t initialFreeMB = 0;

    while (sRunning) {
        if (!sEnabled) {
            ClearOverlay();
            OSSleepTicks(OSSecondsToTicks(1));
            continue;
        }

        MEMHeapHandle mem2Heap = MEMGetBaseHeapHandle(MEM_BASE_HEAP_MEM2);
        MEMHeapHandle mem1Heap = MEMGetBaseHeapHandle(MEM_BASE_HEAP_MEM1);

        uint32_t freeMem2Bytes = 0;
        uint32_t freeMem1Bytes = 0;

        if (mem2Heap != nullptr) {
            freeMem2Bytes = MEMGetAllocatableSizeForExpHeapEx(mem2Heap, 4);
        }
        if (mem1Heap != nullptr) {
            freeMem1Bytes = MEMGetAllocatableSizeForExpHeapEx(mem1Heap, 4);
        }

        uint32_t freeMem2MB = freeMem2Bytes / (1024 * 1024);
        uint32_t freeMem1KB = freeMem1Bytes / 1024;

        if (initialFreeMB == 0 && freeMem2MB > 0) {
            initialFreeMB = freeMem2MB;
        }

        char msg[96];
        NMColor textWhite = {255, 255, 255, 255};
        NMColor bgGreen   = {20, 110, 45, 210};
        NMColor bgYellow  = {180, 130, 10, 225};
        NMColor bgRed     = {190, 25, 25, 240};

        if (freeMem2MB > 0 && freeMem2MB <= (uint32_t)sWarnThresholdMB) {
            snprintf(msg, sizeof(msg), "PELIGRO RAM: %u MB libres (MEM1: %u KB) - GUARDA YA", freeMem2MB, freeMem1KB);
            UpdateOverlayText(msg, bgRed, textWhite);
        } else if (freeMem2MB > 0 && freeMem2MB <= (uint32_t)(sWarnThresholdMB + 35)) {
            if (sAlwaysShow) {
                snprintf(msg, sizeof(msg), "RAM Media: %u MB libres | MEM1: %u KB", freeMem2MB, freeMem1KB);
                UpdateOverlayText(msg, bgYellow, textWhite);
            } else {
                ClearOverlay();
            }
        } else {
            if (sAlwaysShow) {
                snprintf(msg, sizeof(msg), "RAM OK: %u MB libres | MEM1: %u KB", freeMem2MB, freeMem1KB);
                UpdateOverlayText(msg, bgGreen, textWhite);
            } else {
                ClearOverlay();
            }
        }

        OSSleepTicks(OSSecondsToTicks(1));
    }

    ClearOverlay();
    return 0;
}

static void OnEnabledChanged(ConfigItemBoolean* item, bool newValue) {
    sEnabled = newValue;
    WUPSStorageAPI::Store("enabled", sEnabled);
}

static void OnAlwaysShowChanged(ConfigItemBoolean* item, bool newValue) {
    sAlwaysShow = newValue;
    WUPSStorageAPI::Store("always_show", sAlwaysShow);
}

static void OnThresholdChanged(ConfigItemIntegerRange* item, int newValue) {
    sWarnThresholdMB = newValue;
    WUPSStorageAPI::Store("threshold_mb", sWarnThresholdMB);
}

static WUPSConfigAPICallbackStatus ConfigMenuOpenedCallback(WUPSConfigCategoryHandle rootHandle) {
    WUPSConfigCategory root = WUPSConfigCategory(rootHandle);

    root.add(WUPSConfigItemBoolean::Create("enabled", "Activar Monitor de RAM", true, sEnabled, &OnEnabledChanged));
    root.add(WUPSConfigItemBoolean::Create("always_show", "Mostrar barra siempre en pantalla", true, sAlwaysShow, &OnAlwaysShowChanged));
    root.add(WUPSConfigItemIntegerRange::Create("threshold_mb", "Aviso rojo al bajar de (MB)", 50, sWarnThresholdMB, 15, 150, &OnThresholdChanged));

    return WUPSCONFIG_API_CALLBACK_RESULT_SUCCESS;
}

static void ConfigMenuClosedCallback() {
    WUPSStorageAPI::SaveStorage();
}

INITIALIZE_PLUGIN() {
    WUPSStorageAPI::GetOrStoreDefault("enabled", sEnabled, true);
    WUPSStorageAPI::GetOrStoreDefault("always_show", sAlwaysShow, true);
    WUPSStorageAPI::GetOrStoreDefault("threshold_mb", sWarnThresholdMB, 50);

    WUPSConfigAPIOptionsV1 configOptions = {.name = "RAM Monitor"};
    WUPSConfigAPI_Init(configOptions, ConfigMenuOpenedCallback, ConfigMenuClosedCallback);
}

ON_APPLICATION_START() {
    if (NotificationModule_InitLibrary() != NOTIFICATION_MODULE_RESULT_SUCCESS) {
        return;
    }
    sRunning = true;
    OSCreateThread(&sMonitorThread, MonitorThreadEntry, 0, nullptr,
                   sThreadStack + sizeof(sThreadStack), sizeof(sThreadStack),
                   16, OS_THREAD_ATTR_AFFINITY_ANY);
    OSResumeThread(&sMonitorThread);
}

ON_APPLICATION_ENDS() {
    sRunning = false;
    OSJoinThread(&sMonitorThread, nullptr);
    NotificationModule_DeInitLibrary();
}
