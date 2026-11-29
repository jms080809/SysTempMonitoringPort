#define _POSIX_C_SOURCE 200809L

#include <ctype.h>
#include <dirent.h>
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* 온도 스케일 배율 (100 = 소수점 둘째 자리까지 표현, 예: 54.35 °C -> 5435) */
#define TEMP_SCALE 1000

/* ---------------- 내부 공용 유틸리티 ---------------- */

static int scale_celsius_to_int(double temp_c) {
    double scaled = temp_c * (double)TEMP_SCALE;
    return (int)(scaled >= 0.0 ? (scaled + 0.5) : (scaled - 0.5));
}

static int read_first_line(const char *path, char *buf, size_t buf_sz) {
    FILE *fp = fopen(path, "r");
    if (!fp) return -1;
    if (!fgets(buf, (int)buf_sz, fp)) {
        fclose(fp);
        return -1;
    }
    fclose(fp);

    size_t len = strlen(buf);
    while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r' || buf[len - 1] == ' ')) {
        buf[--len] = '\0';
    }
    return 0;
}

static int is_temp_input_file(const char *name) {
    size_t len = strlen(name);
    if (len <= 10 || strncmp(name, "temp", 4) != 0) return 0;
    if (strcmp(name + len - 6, "_input") != 0) return 0;

    for (size_t i = 4; i < len - 6; ++i) {
        if (!isdigit((unsigned char)name[i])) return 0;
    }
    return 1;
}

/* ---------------- 1. CPU 온도 (/sys/class/hwmon 직접 조회) ---------------- */

static int is_cpu_driver_name(const char *name) {
    return strcmp(name, "coretemp") == 0 ||     /* Intel CPU */
           strcmp(name, "k10temp") == 0 ||      /* AMD Ryzen / EPYC */
           strcmp(name, "zenpower") == 0 ||     /* AMD 커스텀 드라이버 */
           strcmp(name, "cpu_thermal") == 0 ||  /* ARM / SoC */
           strcmp(name, "fam15h_power") == 0;   /* 구형 AMD */
}

static double scan_hwmon_cpu_temp_c(int fallback_acpitz) {
    DIR *hwmon_dir = opendir("/sys/class/hwmon");
    if (!hwmon_dir) return -1.0;

    double max_temp = -1.0;
    struct dirent *hw_ent;

    while ((hw_ent = readdir(hwmon_dir)) != NULL) {
        if (strncmp(hw_ent->d_name, "hwmon", 5) != 0) continue;

        char dir_path[256];
        if (snprintf(dir_path, sizeof(dir_path), "/sys/class/hwmon/%s", hw_ent->d_name) >= (int)sizeof(dir_path)) {
            continue;
        }

        char name_path[512], driver_name[64] = "";
        snprintf(name_path, sizeof(name_path), "%s/name", dir_path);
        if (read_first_line(name_path, driver_name, sizeof(driver_name)) != 0) continue;

        if (!fallback_acpitz) {
            if (!is_cpu_driver_name(driver_name)) continue;
        } else {
            if (strcmp(driver_name, "acpitz") != 0) continue;
        }

        DIR *sdir = opendir(dir_path);
        if (!sdir) continue;

        struct dirent *fent;
        while ((fent = readdir(sdir)) != NULL) {
            if (!is_temp_input_file(fent->d_name)) continue;

            char input_path[512], raw_val[64];
            snprintf(input_path, sizeof(input_path), "%s/%s", dir_path, fent->d_name);
            if (read_first_line(input_path, raw_val, sizeof(raw_val)) != 0) continue;

            char *endptr = NULL;
            long millideg = strtol(raw_val, &endptr, 10);
            if (endptr != raw_val && millideg > 0 && millideg < 150000) {
                double temp_c = millideg / 1000.0;
                if (temp_c > max_temp) {
                    max_temp = temp_c;
                }
            }
        }
        closedir(sdir);
    }

    closedir(hwmon_dir);
    return max_temp;
}

static double scan_thermal_zone_cpu_temp_c(void) {
    DIR *tz_dir = opendir("/sys/class/thermal");
    if (!tz_dir) return -1.0;

    double max_temp = -1.0;
    struct dirent *ent;

    while ((ent = readdir(tz_dir)) != NULL) {
        if (strncmp(ent->d_name, "thermal_zone", 12) != 0) continue;

        char type_path[256], zone_type[64] = "";
        snprintf(type_path, sizeof(type_path), "/sys/class/thermal/%s/type", ent->d_name);
        if (read_first_line(type_path, zone_type, sizeof(zone_type)) != 0) continue;

        if (strstr(zone_type, "cpu") == NULL &&
            strstr(zone_type, "x86_pkg_temp") == NULL &&
            strstr(zone_type, "acpitz") == NULL) {
            continue;
        }

        char temp_path[256], raw_val[64];
        snprintf(temp_path, sizeof(temp_path), "/sys/class/thermal/%s/temp", ent->d_name);
        if (read_first_line(temp_path, raw_val, sizeof(raw_val)) != 0) continue;

        char *endptr = NULL;
        long millideg = strtol(raw_val, &endptr, 10);
        if (endptr != raw_val && millideg > 0 && millideg < 150000) {
            double temp_c = millideg / 1000.0;
            if (temp_c > max_temp) {
                max_temp = temp_c;
            }
        }
    }

    closedir(tz_dir);
    return max_temp;
}

int get_cpu_temp(void) {
    double temp_c = scan_hwmon_cpu_temp_c(0);
    if (temp_c < 0.0) {
        temp_c = scan_hwmon_cpu_temp_c(1);
    }
    if (temp_c < 0.0) {
        temp_c = scan_thermal_zone_cpu_temp_c();
    }
    if (temp_c < 0.0) {
        return -1;
    }
    return scale_celsius_to_int(temp_c);
}

/* ---------------- 2. GPU 온도 (NVIDIA NVML + AMD/Intel DRM hwmon) ---------------- */

typedef int nvmlReturn_t;
typedef struct nvmlDevice_st *nvmlDevice_t;
typedef unsigned int nvmlTemperatureSensors_t;

#define NVML_SUCCESS 0
#define NVML_TEMPERATURE_GPU 0

typedef nvmlReturn_t (*fn_nvmlInit)(void);
typedef nvmlReturn_t (*fn_nvmlShutdown)(void);
typedef nvmlReturn_t (*fn_nvmlDeviceGetCount)(unsigned int *);
typedef nvmlReturn_t (*fn_nvmlDeviceGetHandleByIndex)(unsigned int, nvmlDevice_t *);
typedef nvmlReturn_t (*fn_nvmlDeviceGetTemperature)(nvmlDevice_t, nvmlTemperatureSensors_t, unsigned int *);

static struct {
    int initialized;
    int ready;
    void *lib;
    fn_nvmlShutdown pShutdown;
    fn_nvmlDeviceGetCount pGetCount;
    fn_nvmlDeviceGetHandleByIndex pGetHandle;
    fn_nvmlDeviceGetTemperature pGetTemp;
} g_nvml = {0};

static void ensure_nvml_init(void) {
    if (g_nvml.initialized) return;
    g_nvml.initialized = 1;

    void *lib = dlopen("libnvidia-ml.so.1", RTLD_LAZY);
    if (!lib) lib = dlopen("libnvidia-ml.so", RTLD_LAZY);
    if (!lib) return;

    fn_nvmlInit pInit = (fn_nvmlInit)dlsym(lib, "nvmlInit_v2");
    if (!pInit) pInit = (fn_nvmlInit)dlsym(lib, "nvmlInit");

    fn_nvmlShutdown pShutdown = (fn_nvmlShutdown)dlsym(lib, "nvmlShutdown");

    fn_nvmlDeviceGetCount pGetCount = (fn_nvmlDeviceGetCount)dlsym(lib, "nvmlDeviceGetCount_v2");
    if (!pGetCount) pGetCount = (fn_nvmlDeviceGetCount)dlsym(lib, "nvmlDeviceGetCount");

    fn_nvmlDeviceGetHandleByIndex pGetHandle =
        (fn_nvmlDeviceGetHandleByIndex)dlsym(lib, "nvmlDeviceGetHandleByIndex_v2");
    if (!pGetHandle) pGetHandle = (fn_nvmlDeviceGetHandleByIndex)dlsym(lib, "nvmlDeviceGetHandleByIndex");

    fn_nvmlDeviceGetTemperature pGetTemp =
        (fn_nvmlDeviceGetTemperature)dlsym(lib, "nvmlDeviceGetTemperature");

    if (!pInit || !pShutdown || !pGetCount || !pGetHandle || !pGetTemp) {
        dlclose(lib);
        return;
    }

    if (pInit() != NVML_SUCCESS) {
        dlclose(lib);
        return;
    }

    g_nvml.lib = lib;
    g_nvml.pShutdown = pShutdown;
    g_nvml.pGetCount = pGetCount;
    g_nvml.pGetHandle = pGetHandle;
    g_nvml.pGetTemp = pGetTemp;
    g_nvml.ready = 1;
}

static double read_nvidia_gpu_temp_c(void) {
    ensure_nvml_init();
    if (!g_nvml.ready) return -1.0;

    unsigned int count = 0;
    if (g_nvml.pGetCount(&count) != NVML_SUCCESS || count == 0) {
        return -1.0;
    }

    double max_temp = -1.0;
    for (unsigned int i = 0; i < count; ++i) {
        nvmlDevice_t dev = NULL;
        if (g_nvml.pGetHandle(i, &dev) != NVML_SUCCESS) continue;

        unsigned int temp_c = 0;
        if (g_nvml.pGetTemp(dev, NVML_TEMPERATURE_GPU, &temp_c) == NVML_SUCCESS) {
            if ((double)temp_c > max_temp) {
                max_temp = (double)temp_c;
            }
        }
    }
    return max_temp;
}

static int is_drm_card_name(const char *name) {
    if (strncmp(name, "card", 4) != 0 || name[4] == '\0') return 0;
    for (const char *p = name + 4; *p; ++p) {
        if (!isdigit((unsigned char)*p)) return 0;
    }
    return 1;
}

static double read_drm_gpu_temp_c(void) {
    DIR *drm_dir = opendir("/sys/class/drm");
    if (!drm_dir) return -1.0;

    double max_temp = -1.0;
    struct dirent *card_ent;

    while ((card_ent = readdir(drm_dir)) != NULL) {
        if (!is_drm_card_name(card_ent->d_name)) continue;

        char hwmon_base[128];
        if (snprintf(hwmon_base, sizeof(hwmon_base),
                     "/sys/class/drm/%s/device/hwmon", card_ent->d_name) >= (int)sizeof(hwmon_base)) {
            continue;
        }

        DIR *hwmon_dir = opendir(hwmon_base);
        if (!hwmon_dir) continue;

        struct dirent *hw_ent;
        while ((hw_ent = readdir(hwmon_dir)) != NULL) {
            if (strncmp(hw_ent->d_name, "hwmon", 5) != 0) continue;

            char input_path[256], raw_val[64];
            if (snprintf(input_path, sizeof(input_path),
                         "%s/%s/temp1_input", hwmon_base, hw_ent->d_name) >= (int)sizeof(input_path)) {
                continue;
            }
            if (read_first_line(input_path, raw_val, sizeof(raw_val)) != 0) continue;

            char *endptr = NULL;
            long millideg = strtol(raw_val, &endptr, 10);
            if (endptr != raw_val && millideg > 0) {
                double temp_c = millideg / 1000.0;
                if (temp_c > max_temp) {
                    max_temp = temp_c;
                }
            }
        }
        closedir(hwmon_dir);
    }

    closedir(drm_dir);
    return max_temp;
}

int get_gpu_temp(void) {
    double temp_c = read_nvidia_gpu_temp_c();
    if (temp_c < 0.0) {
        temp_c = read_drm_gpu_temp_c();
    }
    if (temp_c < 0.0) {
        return -1;
    }
    return scale_celsius_to_int(temp_c);
}

/* ---------------- 종료 시 자동 정리 ---------------- */

__attribute__((destructor))
static void cleanup_nvml_on_exit(void) {
    if (g_nvml.ready && g_nvml.pShutdown) {
        g_nvml.pShutdown();
    }
    if (g_nvml.lib) {
        dlclose(g_nvml.lib);
    }
    memset(&g_nvml, 0, sizeof(g_nvml));
}