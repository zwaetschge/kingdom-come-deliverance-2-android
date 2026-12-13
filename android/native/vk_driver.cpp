// Custom Vulkan driver loader via libadrenotools (BSD-2-Clause) with safe dlopen fallback,
// on-demand Droid-Deck/Drivers (DD-Turnip-Emu) support, minApi + PT_LOAD page-size pre-flight,
// and .vk_boot_pending crash-guard automatic fallback to System Vulkan.
// Exports kcd2_get_vk_instance_proc_addr() and kcd2_vk_mark_boot_ok().
#include <android/log.h>
#include <dlfcn.h>
#include <elf.h>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vulkan/vulkan.h>
#ifdef HP_ADRENOTOOLS
#include <adrenotools/driver.h>
#endif

static PFN_vkGetInstanceProcAddr g_custom_gipa = nullptr;
static char g_vk_summary[512] = "Vulkan driver: System (default, path=libvulkan.so)";
static std::string g_pending_marker;

extern "C" __attribute__((visibility("default")))
PFN_vkGetInstanceProcAddr kcd2_get_vk_instance_proc_addr(void) {
    return g_custom_gipa;
}

extern "C" __attribute__((visibility("default")))
PFN_vkGetInstanceProcAddr hp_vk_get_instance_proc_addr(void) {
    return g_custom_gipa;
}

extern "C" __attribute__((visibility("default")))
void kcd2_vk_mark_boot_ok(void) {
    if (!g_pending_marker.empty()) {
        unlink(g_pending_marker.c_str());
        g_pending_marker.clear();
    }
}

extern "C" const char* hp_vk_driver_summary(void) {
    return g_vk_summary;
}

static void setSummary(const char* fmt, const char* a = "", const char* b = "", const char* c = "", const char* d = "") {
    std::snprintf(g_vk_summary, sizeof(g_vk_summary), fmt,
        a ? a : "", b ? b : "", c ? c : "", d ? d : "");
    __android_log_print(ANDROID_LOG_INFO, "KCD2Android", "[vulkan] %s", g_vk_summary);
}

/* Verify every PT_LOAD segment in an AArch64 ELF has p_align >= sysconf(_SC_PAGESIZE).
 * Prevents dlopen crashes on 16-KiB-page Android 15+ kernels when given a 4-KiB-aligned .so. */
static bool elfPageAlignOk(const std::string& path, long* outPageSize = nullptr, uint64_t* outMinAlign = nullptr) {
    long pageSz = sysconf(_SC_PAGESIZE);
    if (pageSz <= 0) pageSz = 4096;
    if (outPageSize) *outPageSize = pageSz;
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    Elf64_Ehdr eh{};
    if (std::fread(&eh, sizeof(eh), 1, f) != 1) { std::fclose(f); return false; }
    if (eh.e_ident[EI_MAG0] != ELFMAG0 || eh.e_ident[EI_MAG1] != ELFMAG1 ||
        eh.e_ident[EI_MAG2] != ELFMAG2 || eh.e_ident[EI_MAG3] != ELFMAG3 ||
        eh.e_ident[EI_CLASS] != ELFCLASS64 || eh.e_machine != EM_AARCH64) {
        std::fclose(f);
        return false;
    }
    uint64_t minAlign = UINT64_MAX;
    bool anyLoad = false;
    if (eh.e_phoff && eh.e_phnum > 0 && eh.e_phentsize >= sizeof(Elf64_Phdr)) {
        for (uint16_t i = 0; i < eh.e_phnum; i++) {
            if (std::fseek(f, static_cast<long>(eh.e_phoff + static_cast<uint64_t>(i) * eh.e_phentsize), SEEK_SET) != 0) break;
            Elf64_Phdr ph{};
            if (std::fread(&ph, sizeof(ph), 1, f) != 1) break;
            if (ph.p_type == PT_LOAD) {
                anyLoad = true;
                if (ph.p_align < minAlign) minAlign = ph.p_align;
            }
        }
    }
    std::fclose(f);
    if (!anyLoad) return false;
    if (outMinAlign) *outMinAlign = minAlign;
    return minAlign >= static_cast<uint64_t>(pageSz);
}

static bool probeVulkanDriverHasAdapter(void* gipaRaw, std::string* outName = nullptr,
                                        std::string* outApi = nullptr, uint32_t* outVendor = nullptr,
                                        uint32_t* outApiRaw = nullptr) {
    auto gipa = reinterpret_cast<PFN_vkGetInstanceProcAddr>(gipaRaw);
    if (!gipa) return false;
    auto createInst = reinterpret_cast<PFN_vkCreateInstance>(gipa(VK_NULL_HANDLE, "vkCreateInstance"));
    if (!createInst) return false;
    VkApplicationInfo app{};
    app.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    app.apiVersion = VK_API_VERSION_1_1;
    VkInstanceCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ici.pApplicationInfo = &app;
    VkInstance inst = VK_NULL_HANDLE;
    if (createInst(&ici, nullptr, &inst) != VK_SUCCESS || !inst) return false;
    auto enumDevs = reinterpret_cast<PFN_vkEnumeratePhysicalDevices>(gipa(inst, "vkEnumeratePhysicalDevices"));
    auto getProps = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties>(gipa(inst, "vkGetPhysicalDeviceProperties"));
    auto destroyInst = reinterpret_cast<PFN_vkDestroyInstance>(gipa(inst, "vkDestroyInstance"));
    uint32_t count = 0;
    bool ok = enumDevs && enumDevs(inst, &count, nullptr) == VK_SUCCESS && count > 0;
    if (ok && getProps) {
        VkPhysicalDevice dev = VK_NULL_HANDLE;
        uint32_t one = 1;
        if (enumDevs(inst, &one, &dev) == VK_SUCCESS && dev != VK_NULL_HANDLE) {
            VkPhysicalDeviceProperties props{};
            getProps(dev, &props);
            if (outName) *outName = props.deviceName;
            if (outVendor) *outVendor = props.vendorID;
            if (outApiRaw) *outApiRaw = props.apiVersion;
            if (outApi) {
                char vbuf[32];
                std::snprintf(vbuf, sizeof(vbuf), "%u.%u.%u",
                    VK_API_VERSION_MAJOR(props.apiVersion),
                    VK_API_VERSION_MINOR(props.apiVersion),
                    VK_API_VERSION_PATCH(props.apiVersion));
                *outApi = vbuf;
            }
        }
    }
    if (destroyInst) destroyInst(inst, nullptr);
    return ok;
}

static std::string querySystemVulkanGpu(std::string* outApi = nullptr, uint32_t* outVendor = nullptr, uint32_t* outApiRaw = nullptr) {
    void* sysVk = dlopen("libvulkan.so", RTLD_NOW | RTLD_LOCAL);
    if (!sysVk) return {};
    void* fn = dlsym(sysVk, "vkGetInstanceProcAddr");
    std::string name;
    if (fn) probeVulkanDriverHasAdapter(fn, &name, outApi, outVendor, outApiRaw);
    dlclose(sysVk);
    return name;
}

static void* openCustomVulkanLib(const char* tempDir, const std::string& hooks,
                                 const std::string& drvDir, const std::string& drvLib,
                                 const std::string& fullPath, std::string* outLoader) {
    void* h = nullptr;
#ifdef HP_ADRENOTOOLS
    if (!hooks.empty()) {
        h = adrenotools_open_libvulkan(RTLD_NOW, ADRENOTOOLS_DRIVER_CUSTOM,
            tempDir && *tempDir ? tempDir : nullptr, hooks.c_str(),
            drvDir.c_str(), drvLib.c_str(), nullptr, nullptr);
        if (h) {
            if (outLoader) *outLoader = "libadrenotools";
            return h;
        }
    }
#else
    (void)tempDir; (void)hooks; (void)drvDir; (void)drvLib;
#endif
    const char* preloads[] = { "libhardware.so", "libcutils.so", "libsync.so", "libhidlbase.so", nullptr };
    for (int i = 0; preloads[i]; i++) dlopen(preloads[i], RTLD_NOW | RTLD_GLOBAL);
    h = dlopen(fullPath.c_str(), RTLD_NOW | RTLD_LOCAL);
    if (h && outLoader) *outLoader = "dlopen";
    return h;
}

static void* resolveInstanceProcAddr(void* h) {
    void* fn = dlsym(h, "vkGetInstanceProcAddr");
    if (!fn) fn = dlsym(h, "vk_icdGetInstanceProcAddr");
    return fn;
}

static bool isQualcommAdreno(const std::string& gpuName, uint32_t vendorId) {
    return vendorId == 0x5143 || gpuName.find("Adreno") != std::string::npos;
}

static void writeSmallFile(const std::string& path, const char* content) {
    FILE* f = std::fopen(path.c_str(), "w");
    if (f) { std::fputs(content ? content : "1\n", f); std::fclose(f); }
}

extern "C" void hp_load_custom_vulkan_driver(const char* tempDir, const char* userDir) {
    g_custom_gipa = nullptr;
    g_pending_marker.clear();

    Dl_info dli{};
    std::string hooks;
    if (dladdr(reinterpret_cast<const void*>(&hp_load_custom_vulkan_driver), &dli) && dli.dli_fname) {
        hooks = dli.dli_fname;
        auto slash = hooks.rfind('/');
        if (slash != std::string::npos) hooks.resize(slash + 1);
        else hooks.clear();
    }

    const char* mode = std::getenv("HP_VK_DRIVER");
    if (!mode || !*mode) mode = "auto";
    const char* extDir = std::getenv("HP_VK_DRIVER_DIR");
    const char* extLib = std::getenv("HP_VK_DRIVER_LIB");
    const char* extName = std::getenv("HP_VK_DRIVER_NAME");
    const char* extMinApiEnv = std::getenv("HP_VK_DRIVER_MIN_API");
    const char* ddDir = std::getenv("HP_VK_TURNIP_DIR");
    const char* ddLib = std::getenv("HP_VK_TURNIP_LIB");
    const char* ddName = std::getenv("HP_VK_TURNIP_NAME");
    const char* ddMinApiEnv = std::getenv("HP_VK_TURNIP_MIN_API");
    const char* sdkEnv = std::getenv("HP_VK_SDK_INT");
    int sdkInt = (sdkEnv && *sdkEnv) ? std::atoi(sdkEnv) : 29;

    std::string sysApi;
    uint32_t sysVendor = 0, sysApiRaw = 0;
    std::string sysGpu = querySystemVulkanGpu(&sysApi, &sysVendor, &sysApiRaw);

    if (std::strcmp(mode, "system") == 0) {
        setSummary("Vulkan driver: System (selected, gpu='%s', vk=%s, path=libvulkan.so)", sysGpu.c_str(), sysApi.c_str());
        return;
    }

    bool hasDd = ddDir && *ddDir && ddLib && *ddLib;
    bool hasCustom = extDir && *extDir && extLib && *extLib;
    int minApi = 29;
    bool requireAdreno = false;
    std::string drvDir, drvLib, label;

    if (std::strcmp(mode, "custom") == 0) {
        if (!hasCustom) {
            setSummary("Vulkan driver: System fallback (custom mode selected, no driver imported; gpu='%s', vk=%s)",
                sysGpu.c_str(), sysApi.c_str());
            return;
        }
        drvDir = extDir; drvLib = extLib;
        label = (extName && *extName) ? extName : drvLib;
        minApi = (extMinApiEnv && *extMinApiEnv) ? std::atoi(extMinApiEnv) : 29;
    } else if (std::strcmp(mode, "turnip") == 0) {
        if (!hasDd) {
            setSummary("Vulkan driver: System fallback (DD-Turnip-Emu not downloaded yet; gpu='%s', vk=%s)",
                sysGpu.c_str(), sysApi.c_str());
            return;
        }
        drvDir = ddDir; drvLib = ddLib;
        label = (ddName && *ddName) ? ddName : "DD-Turnip-Emu";
        minApi = (ddMinApiEnv && *ddMinApiEnv) ? std::atoi(ddMinApiEnv) : 30;
        requireAdreno = true;
    } else {
        /* Auto mode: prefer installed compatible DD-Turnip-Emu on Qualcomm Adreno 6xx/7xx/8xx;
         * Mali/Immortalis/Xclipse and devices without DD-Turnip downloaded stay cleanly on System Vulkan. */
        if (isQualcommAdreno(sysGpu, sysVendor) && hasDd) {
            drvDir = ddDir; drvLib = ddLib;
            label = ((ddName && *ddName) ? std::string(ddName) : std::string("DD-Turnip-Emu")) + " [auto]";
            minApi = (ddMinApiEnv && *ddMinApiEnv) ? std::atoi(ddMinApiEnv) : 30;
            requireAdreno = true;
        } else {
            setSummary("Vulkan driver: System (auto, gpu='%s', vk=%s, path=libvulkan.so)", sysGpu.c_str(), sysApi.c_str());
            return;
        }
    }

    if (requireAdreno && !isQualcommAdreno(sysGpu, sysVendor)) {
        setSummary("Vulkan driver: System fallback ('%s' requires Qualcomm Adreno, found '%s', vk=%s)",
            label.c_str(), sysGpu.c_str(), sysApi.c_str());
        return;
    }
    if (sdkInt < minApi) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "SDK %d < minApi %d", sdkInt, minApi);
        setSummary("Vulkan driver: System fallback ('%s' skipped: %s; gpu='%s', vk=%s)",
            label.c_str(), buf, sysGpu.c_str(), sysApi.c_str());
        return;
    }

    if (!drvDir.empty() && drvDir.back() != '/') drvDir += '/';
    std::string fullPath = drvDir + drvLib;
    if (access(fullPath.c_str(), R_OK) != 0) {
        setSummary("Vulkan driver: System fallback (driver file missing: %s)", fullPath.c_str());
        return;
    }

    long pageSz = 4096;
    uint64_t minAlign = 0;
    if (!elfPageAlignOk(fullPath, &pageSz, &minAlign)) {
        char buf[96];
        std::snprintf(buf, sizeof(buf), "PT_LOAD p_align=%llu < page=%ld",
            static_cast<unsigned long long>(minAlign), pageSz);
        setSummary("Vulkan driver: System fallback ('%s' incompatible page size: %s; gpu='%s', vk=%s)",
            label.c_str(), buf, sysGpu.c_str(), sysApi.c_str());
        return;
    }

    /* Crash-guard: if previous launch with custom/DD-Turnip died before first Present(), fall back to System. */
    std::string pendingPath, noticePath;
    if (userDir && *userDir) {
        pendingPath = std::string(userDir) + "/.vk_boot_pending";
        noticePath = std::string(userDir) + "/.vk_fallback_notice";
        if (access(pendingPath.c_str(), F_OK) == 0) {
            unlink(pendingPath.c_str());
            writeSmallFile(noticePath, label.c_str());
            setSummary("Vulkan driver: System fallback (crash-guard triggered after '%s' failed to boot; gpu='%s', vk=%s)",
                label.c_str(), sysGpu.c_str(), sysApi.c_str());
            return;
        }
        writeSmallFile(pendingPath, label.c_str());
        g_pending_marker = pendingPath;
    }

    std::string loader;
    void* h = openCustomVulkanLib(tempDir, hooks, drvDir, drvLib, fullPath, &loader);
    if (h) {
        void* fn = resolveInstanceProcAddr(h);
        std::string adapterName, apiVer;
        if (fn && probeVulkanDriverHasAdapter(fn, &adapterName, &apiVer)) {
            g_custom_gipa = reinterpret_cast<PFN_vkGetInstanceProcAddr>(fn);
            setSummary("Vulkan driver: %s (adapter='%s', vk=%s, loader=%s)",
                label.c_str(),
                adapterName.empty() ? drvLib.c_str() : adapterName.c_str(),
                apiVer.c_str(),
                loader.c_str());
            return;
        }
        kcd2_vk_mark_boot_ok();
        setSummary("Vulkan driver: System fallback ('%s' loaded via %s but Vulkan probe failed; gpu='%s', vk=%s)",
            label.c_str(), loader.c_str(), sysGpu.c_str(), sysApi.c_str());
    } else {
        kcd2_vk_mark_boot_ok();
        setSummary("Vulkan driver: System fallback (failed to load '%s': %s)",
            label.c_str(), dlerror() ? dlerror() : "unknown");
    }
}
