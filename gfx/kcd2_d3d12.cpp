// gfx/kcd2_d3d12.cpp - Direct3D 12 (vkd3d-proton 3.2) + DXGI 1.6 + Vulkan WSI bridge for Kingdom Come: Deliverance II.
#define INITGUID
#define WIDL_EXPLICIT_AGGREGATE_RETURNS
#define VK_NO_PROTOTYPES

#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <unistd.h>
#include <mutex>

#ifdef __ANDROID__
#include <android/native_window.h>
#define VK_USE_PLATFORM_ANDROID_KHR
#else
#define VK_USE_PLATFORM_XLIB_KHR
#include <X11/Xlib.h>
#undef None
#undef Bool
#undef Status
#endif

#include <vulkan/vulkan.h>
#include <vkd3d_windows.h>
#include <vkd3d_d3d12.h>
#include <vkd3d_swapchain_factory.h>
#include "kcd2_dxgi_abi.h"

extern "C" {
void w64_log(const char *fmt, ...);
void kcd2_d3d12_refresh_ranges(void);
__attribute__((weak)) void kcd2_vk_mark_boot_ok(void);
HRESULT D3D12CreateDevice(IUnknown *adapter, D3D_FEATURE_LEVEL min_fl, REFIID iid, void **device);
HRESULT D3D12GetInterface(REFCLSID rclsid, REFIID iid, void **out);
HRESULT D3D12GetDebugInterface(REFIID iid, void **debug);
HRESULT D3D12SerializeRootSignature(const D3D12_ROOT_SIGNATURE_DESC *desc, D3D_ROOT_SIGNATURE_VERSION ver, ID3DBlob **blob, ID3DBlob **err);
HRESULT D3D12SerializeVersionedRootSignature(const D3D12_VERSIONED_ROOT_SIGNATURE_DESC *desc, ID3DBlob **blob, ID3DBlob **err);
HRESULT D3D12CreateRootSignatureDeserializer(const void *data, SIZE_T sz, REFIID iid, void **out);
HRESULT D3D12CreateVersionedRootSignatureDeserializer(const void *data, SIZE_T sz, REFIID iid, void **out);
HRESULT D3D12EnableExperimentalFeatures(UINT n, const IID *iids, void *cfgs, UINT *sizes);
}

// Standard DXGI & D3D12 IIDs
static const GUID G_IUnknown         = {0x00000000,0x0000,0x0000,{0xc0,0x00,0x00,0x00,0x00,0x00,0x00,0x46}};
static const GUID G_IDXGIObject      = {0xaec22fb8,0x76f3,0x4639,{0x9b,0xe0,0x28,0xeb,0x43,0xa6,0x7a,0x2e}};
static const GUID G_IDXGIDevSubObj   = {0x3d3e0379,0xf9de,0x4d58,{0xbb,0x6c,0x18,0xd6,0x29,0x92,0xf1,0xa6}};
static const GUID G_IDXGIFactory     = {0x7b7166ec,0x21c7,0x44ae,{0xb2,0x1a,0xc9,0xae,0x32,0x1a,0xe3,0x69}};
static const GUID G_IDXGIFactory1    = {0x770aae78,0xf26f,0x4dba,{0xa8,0x29,0x25,0x3c,0x83,0xd1,0xb3,0x87}};
static const GUID G_IDXGIFactory2    = {0x50c83a1c,0xe072,0x4c48,{0x87,0xb0,0x36,0x30,0xfa,0x36,0xa6,0xd0}};
static const GUID G_IDXGIFactory3    = {0x25483823,0xcd46,0x4c7d,{0x86,0xca,0x47,0xaa,0x95,0xb8,0x37,0xbd}};
static const GUID G_IDXGIFactory4    = {0x1bc6ea02,0xef36,0x464f,{0xbf,0x0c,0x21,0xca,0x39,0xe5,0x16,0x8a}};
static const GUID G_IDXGIFactory5    = {0x7632e1f5,0xee65,0x4dca,{0x87,0xfd,0x84,0xcd,0x75,0xf8,0x83,0x8d}};
static const GUID G_IDXGIFactory6    = {0xc1b6694f,0xff09,0x44a9,{0xb0,0x3c,0x77,0x90,0x0a,0x0a,0x1d,0x17}};
static const GUID G_IDXGIFactory7    = {0xa4966eed,0x76db,0x44da,{0x84,0xc1,0xee,0x9a,0x7a,0xfb,0x20,0xa8}};
static const GUID G_IDXGIAdapter     = {0x2411e7e1,0x12ac,0x4ccf,{0xbd,0x14,0x97,0x98,0xe8,0x53,0x4d,0xc0}};
static const GUID G_IDXGIAdapter1    = {0x29038f61,0x3839,0x4626,{0x91,0xfd,0x08,0x68,0x79,0x01,0x1a,0x05}};
static const GUID G_IDXGIAdapter2    = {0x0aa1ae0a,0xfa0e,0x4b84,{0x86,0x44,0xe0,0x5f,0xf8,0xe5,0xac,0xb5}};
static const GUID G_IDXGIAdapter3    = {0x645967a4,0x1392,0x4310,{0xa7,0x98,0x80,0x53,0xce,0x3e,0x93,0xfd}};
static const GUID G_IDXGIAdapter4    = {0x3c8d99d1,0x4fbf,0x4181,{0xa8,0x2c,0xaf,0x66,0xbf,0x7b,0xd2,0x4e}};
static const GUID G_IDXGIOutput      = {0xae02eedb,0xc735,0x4690,{0x8d,0x52,0x5a,0x8d,0xc2,0x02,0x13,0xaa}};
static const GUID G_IDXGIOutput1     = {0x00cddea8,0x939b,0x4b83,{0xa3,0x40,0xa6,0x85,0x22,0x66,0x66,0xcc}};
static const GUID G_IDXGIOutput2     = {0x595e39d1,0x2724,0x4663,{0x99,0xb1,0xda,0x96,0x9d,0xe2,0x83,0x64}};
static const GUID G_IDXGIOutput3     = {0x8a6bb301,0x7e7e,0x41f4,{0xa8,0xe0,0x5b,0x32,0xf7,0xf9,0x9b,0x18}};
static const GUID G_IDXGIOutput4     = {0xdc7dca35,0x2196,0x414d,{0x9f,0x53,0x61,0x78,0x84,0x03,0x2a,0x60}};
static const GUID G_IDXGIOutput5     = {0x80a07424,0xab52,0x42eb,{0x83,0x3c,0x0c,0x42,0xfd,0x28,0x2d,0x98}};
static const GUID G_IDXGIOutput6     = {0x068346e8,0xaaec,0x4b84,{0xad,0xd7,0x13,0x7f,0x51,0x3f,0x77,0xa1}};
static const GUID G_IDXGISwapChain   = {0x310d36a0,0xd2e7,0x4c0a,{0xaa,0x04,0x6a,0x9d,0x23,0xb8,0x88,0x6a}};
static const GUID G_IDXGISwapChain1  = {0x790a45f7,0x0d42,0x4876,{0x98,0x3a,0x0a,0x55,0xcf,0xe6,0xf4,0xaa}};
static const GUID G_IDXGISwapChain2  = {0xa8be2ac4,0x199f,0x4946,{0xb3,0x31,0x79,0x59,0x9f,0xb9,0x8d,0xe7}};
static const GUID G_IDXGISwapChain3  = {0x94d99bdb,0xf1f8,0x4ab0,{0xb2,0x36,0x7d,0xa0,0x17,0x0e,0xda,0xb1}};
static const GUID G_IDXGISwapChain4  = {0x3d585d5a,0xbd4a,0x489e,{0xb1,0xf4,0x3d,0xbc,0xb6,0x45,0x2f,0xfb}};
static const GUID G_ID3D12CmdList    = {0x5b160d0f,0xac1b,0x4185,{0x8b,0xa8,0xb3,0xae,0x42,0xa5,0xa4,0x55}};

static bool guid_eq(const GUID &a, const GUID &b) { return std::memcmp(&a, &b, sizeof(GUID)) == 0; }

/* =========================================================================
 * Platform WSI
 * ========================================================================= */
namespace {
std::mutex g_wsi_mu;
uint32_t g_screen_w = 1280;
uint32_t g_screen_h = 720;
void *g_hwnd_token = reinterpret_cast<void *>(uintptr_t{0x20001});
#ifdef __ANDROID__
ANativeWindow *g_android_win = nullptr;
std::atomic<uint64_t> g_surface_gen{0};
#else
Display *g_xdisp = nullptr;
Window g_xwin = 0;
#endif
}

extern "C" {
void hp_wsi_get_screen(uint32_t *w, uint32_t *h) {
    std::lock_guard<std::mutex> l(g_wsi_mu);
    if (w) *w = g_screen_w;
    if (h) *h = g_screen_h;
}
void *hp_wsi_window_handle(void) {
    std::lock_guard<std::mutex> l(g_wsi_mu);
    return g_hwnd_token;
}
static std::atomic<unsigned long> g_present_count{0};
static std::atomic<int> g_wsi_paused{0};
void hp_wsi_present_begin(void) {}
void hp_wsi_present_end(void) {}
void hp_wsi_pause(int paused, int wait_ms) { (void)wait_ms; g_wsi_paused.store(paused, std::memory_order_release); }
unsigned long hp_present_count(void) { return g_present_count.load(std::memory_order_acquire); }

#ifdef __ANDROID__
void hp_wsi_set_screen(uint32_t w, uint32_t h) {
    std::lock_guard<std::mutex> l(g_wsi_mu);
    g_screen_w = w; g_screen_h = h;
    if (g_android_win) ANativeWindow_setBuffersGeometry(g_android_win, (int32_t)w, (int32_t)h, WINDOW_FORMAT_RGBA_8888);
}
void *hp_wsi_set_window(ANativeWindow *win) {
    std::lock_guard<std::mutex> l(g_wsi_mu);
    if (g_android_win) ANativeWindow_release(g_android_win);
    g_android_win = win;
    if (g_android_win) {
        ANativeWindow_acquire(g_android_win);
        if (g_screen_w && g_screen_h) ANativeWindow_setBuffersGeometry(g_android_win, (int32_t)g_screen_w, (int32_t)g_screen_h, WINDOW_FORMAT_RGBA_8888);
        else { g_screen_w = (uint32_t)ANativeWindow_getWidth(g_android_win); g_screen_h = (uint32_t)ANativeWindow_getHeight(g_android_win); }
    }
    g_surface_gen.fetch_add(1, std::memory_order_release);
    return g_hwnd_token;
}
int hp_wsi_has_window(void) { std::lock_guard<std::mutex> l(g_wsi_mu); return g_android_win != nullptr ? 1 : 0; }
uint64_t hp_wsi_surface_gen(void) { return g_surface_gen.load(std::memory_order_acquire); }
#else
void *hp_wsi_host_open(uint32_t w, uint32_t h) {
    std::lock_guard<std::mutex> l(g_wsi_mu);
    if (w >= 320 && h >= 240) { g_screen_w = w; g_screen_h = h; }
    if (!g_xdisp) {
        g_xdisp = XOpenDisplay(nullptr);
        if (g_xdisp) {
            int scr = DefaultScreen(g_xdisp);
            g_xwin = XCreateSimpleWindow(g_xdisp, RootWindow(g_xdisp, scr), 0, 0, g_screen_w, g_screen_h, 0, 0, 0);
            XMapWindow(g_xdisp, g_xwin);
            XFlush(g_xdisp);
            w64_log("[wsi] X11 window %#lx (%ux%u)", (unsigned long)g_xwin, g_screen_w, g_screen_h);
        } else {
            w64_log("[wsi] XOpenDisplay failed");
        }
    }
    return g_hwnd_token;
}
#endif
}

/* =========================================================================
 * Vulkan GPU metadata probe
 * ========================================================================= */
namespace {
struct GpuInfo {
    bool probed = false;
    uint32_t vendor_id = 0x5143;
    uint32_t device_id = 0x0830;
    uint64_t vram_bytes = 6ULL << 30;
    uint64_t sys_bytes = 4ULL << 30;
    char name[128] = "Vulkan D3D12 Adapter";
    uint32_t luid_lo = 1;
    int32_t  luid_hi = 0;
} g_gpu;

PFN_vkGetInstanceProcAddr resolve_vk_gipa() {
    auto custom = (PFN_vkGetInstanceProcAddr (*)(void))dlsym(RTLD_DEFAULT, "kcd2_get_vk_instance_proc_addr");
    if (custom) {
        if (auto p = custom()) return p;
    }
#ifdef __ANDROID__
    static void *lib = dlopen("libvulkan.so", RTLD_LAZY);
#else
    static void *lib = dlopen("libvulkan.so.1", RTLD_LAZY);
#endif
    return lib ? (PFN_vkGetInstanceProcAddr)dlsym(lib, "vkGetInstanceProcAddr") : nullptr;
}

void probe_vulkan_gpu() {
    if (g_gpu.probed) return;
    g_gpu.probed = true;
    auto gipa = resolve_vk_gipa();
    if (!gipa) return;
    auto pCreate = (PFN_vkCreateInstance)gipa(VK_NULL_HANDLE, "vkCreateInstance");
    if (!pCreate) return;
    VkApplicationInfo ai{};
    ai.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
    ai.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
    ci.pApplicationInfo = &ai;
    VkInstance inst = VK_NULL_HANDLE;
    if (pCreate(&ci, nullptr, &inst) != VK_SUCCESS || !inst) return;
    auto pEnum = (PFN_vkEnumeratePhysicalDevices)gipa(inst, "vkEnumeratePhysicalDevices");
    auto pProps = (PFN_vkGetPhysicalDeviceProperties)gipa(inst, "vkGetPhysicalDeviceProperties");
    auto pMem = (PFN_vkGetPhysicalDeviceMemoryProperties)gipa(inst, "vkGetPhysicalDeviceMemoryProperties");
    auto pDestroy = (PFN_vkDestroyInstance)gipa(inst, "vkDestroyInstance");
    uint32_t cnt = 0;
    if (pEnum && pEnum(inst, &cnt, nullptr) == VK_SUCCESS && cnt > 0) {
        VkPhysicalDevice devs[8]{};
        if (cnt > 8) cnt = 8;
        if (pEnum(inst, &cnt, devs) == VK_SUCCESS && cnt > 0) {
            VkPhysicalDeviceProperties props{};
            pProps(devs[0], &props);
            g_gpu.vendor_id = props.vendorID ? props.vendorID : 0x10DE;
            g_gpu.device_id = props.deviceID ? props.deviceID : 0x2204;
            snprintf(g_gpu.name, sizeof g_gpu.name, "%s", props.deviceName);
            VkPhysicalDeviceMemoryProperties mp{};
            pMem(devs[0], &mp);
            uint64_t dl = 0, host = 0;
            for (uint32_t i = 0; i < mp.memoryHeapCount; i++) {
                if (mp.memoryHeaps[i].flags & VK_MEMORY_HEAP_DEVICE_LOCAL_BIT) dl += mp.memoryHeaps[i].size;
                else host += mp.memoryHeaps[i].size;
            }
            if (dl >= (512ULL << 20)) g_gpu.vram_bytes = dl;
            if (host >= (256ULL << 20)) g_gpu.sys_bytes = host;
            w64_log("[dxgi] Vulkan GPU: '%s' (vendor=%#x device=%#x vram=%.1f GB)",
                    g_gpu.name, g_gpu.vendor_id, g_gpu.device_id, (double)g_gpu.vram_bytes / (1024.0*1024.0*1024.0));
        }
    }
    if (pDestroy) pDestroy(inst, nullptr);
}

void write_utf16(uint16_t *dst, size_t cap, const char *src) {
    size_t i = 0;
    for (; i + 1 < cap && src[i]; i++) dst[i] = (uint16_t)(uint8_t)src[i];
    dst[i] = 0;
}

class Kcd2SurfaceFactory final : public IDXGIVkSurfaceFactory {
    std::atomic<ULONG> refs_{1};
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **out) override {
        if (!out) return E_POINTER;
        if (guid_eq(riid, G_IUnknown) || guid_eq(riid, IID_IDXGIVkSurfaceFactory)) {
            *out = static_cast<IDXGIVkSurfaceFactory *>(this);
            AddRef();
            return S_OK;
        }
        *out = nullptr;
        return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override { ULONG r = --refs_; if (!r) delete this; return r; }
    VkResult STDMETHODCALLTYPE CreateSurface(VkInstance instance, VkPhysicalDevice adapter, VkSurfaceKHR *pSurface) override {
        (void)adapter;
        auto gipa = resolve_vk_gipa();
        if (!gipa) return VK_ERROR_INITIALIZATION_FAILED;
#ifdef __ANDROID__
        auto pCreate = (PFN_vkCreateAndroidSurfaceKHR)gipa(instance, "vkCreateAndroidSurfaceKHR");
        if (!pCreate) { w64_log("[wsi] vkCreateAndroidSurfaceKHR missing"); return VK_ERROR_EXTENSION_NOT_PRESENT; }
        std::lock_guard<std::mutex> l(g_wsi_mu);
        if (!g_android_win) return VK_ERROR_SURFACE_LOST_KHR;
        VkAndroidSurfaceCreateInfoKHR ci{};
        ci.sType = VK_STRUCTURE_TYPE_ANDROID_SURFACE_CREATE_INFO_KHR;
        ci.window = g_android_win;
        VkResult vr = pCreate(instance, &ci, nullptr, pSurface);
        w64_log("[wsi] vkCreateAndroidSurfaceKHR -> %d", (int)vr);
        return vr;
#else
        if (getenv("KCD2_HEADLESS")) {
            auto pHeadless = (PFN_vkCreateHeadlessSurfaceEXT)gipa(instance, "vkCreateHeadlessSurfaceEXT");
            if (pHeadless) {
                VkHeadlessSurfaceCreateInfoEXT hci{};
                hci.sType = VK_STRUCTURE_TYPE_HEADLESS_SURFACE_CREATE_INFO_EXT;
                VkResult vr = pHeadless(instance, &hci, nullptr, pSurface);
                if (vr == VK_SUCCESS) setenv("VKD3D_DISABLE_PRESENT_WAIT", "1", 1);
                w64_log("[wsi] vkCreateHeadlessSurfaceEXT -> %d", (int)vr);
                return vr;
            }
        }
        hp_wsi_host_open(g_screen_w, g_screen_h);
        auto pCreate = (PFN_vkCreateXlibSurfaceKHR)gipa(instance, "vkCreateXlibSurfaceKHR");
        if (!pCreate) { w64_log("[wsi] vkCreateXlibSurfaceKHR missing"); return VK_ERROR_EXTENSION_NOT_PRESENT; }
        std::lock_guard<std::mutex> l(g_wsi_mu);
        if (!g_xdisp || !g_xwin) return VK_ERROR_SURFACE_LOST_KHR;
        VkXlibSurfaceCreateInfoKHR ci{};
        ci.sType = VK_STRUCTURE_TYPE_XLIB_SURFACE_CREATE_INFO_KHR;
        ci.dpy = g_xdisp;
        ci.window = g_xwin;
        VkResult vr = pCreate(instance, &ci, nullptr, pSurface);
        w64_log("[wsi] vkCreateXlibSurfaceKHR -> %d", (int)vr);
        if (vr == VK_SUCCESS && adapter) {
            auto pSup = (PFN_vkGetPhysicalDeviceSurfaceSupportKHR)gipa(instance, "vkGetPhysicalDeviceSurfaceSupportKHR");
            VkBool32 sup = VK_FALSE;
            if (pSup && pSup(adapter, 0, *pSurface, &sup) == VK_SUCCESS && !sup) {
                auto pDestroy = (PFN_vkDestroySurfaceKHR)gipa(instance, "vkDestroySurfaceKHR");
                auto pHeadless = (PFN_vkCreateHeadlessSurfaceEXT)gipa(instance, "vkCreateHeadlessSurfaceEXT");
                if (pHeadless) {
                    if (pDestroy) pDestroy(instance, *pSurface, nullptr);
                    *pSurface = VK_NULL_HANDLE;
                    VkHeadlessSurfaceCreateInfoEXT hci{};
                    hci.sType = VK_STRUCTURE_TYPE_HEADLESS_SURFACE_CREATE_INFO_EXT;
                    vr = pHeadless(instance, &hci, nullptr, pSurface);
                    if (vr == VK_SUCCESS) setenv("VKD3D_DISABLE_PRESENT_WAIT", "1", 1);
                    w64_log("[wsi] X11 DRI3 unavailable -> fallback vkCreateHeadlessSurfaceEXT -> %d", (int)vr);
                }
            }
        }
        return vr;
#endif
    }
};

class Kcd2DxgiFactory;
class Kcd2DxgiAdapter;

class Kcd2DxgiOutput final : public kcd2dxgi::IOutput6 {
    std::atomic<ULONG> refs_{1};
    Kcd2DxgiAdapter *parent_;
public:
    explicit Kcd2DxgiOutput(Kcd2DxgiAdapter *p) : parent_(p) {}
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **out) override {
        if (!out) return E_POINTER;
        if (guid_eq(riid, G_IUnknown) || guid_eq(riid, G_IDXGIObject)
         || guid_eq(riid, G_IDXGIOutput) || guid_eq(riid, G_IDXGIOutput1)
         || guid_eq(riid, G_IDXGIOutput2) || guid_eq(riid, G_IDXGIOutput3)
         || guid_eq(riid, G_IDXGIOutput4) || guid_eq(riid, G_IDXGIOutput5)
         || guid_eq(riid, G_IDXGIOutput6)) {
            *out = static_cast<kcd2dxgi::IOutput6 *>(this);
            AddRef();
            return S_OK;
        }
        *out = nullptr; return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override { ULONG r = --refs_; if (!r) delete this; return r; }
    HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID, UINT, const void *) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE SetPrivateDataInterface(REFGUID, const IUnknown *) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID, UINT *sz, void *) override { if (sz) *sz = 0; return 0x887A0002; }
    HRESULT STDMETHODCALLTYPE GetParent(REFIID riid, void **out) override;
    HRESULT STDMETHODCALLTYPE GetDesc(kcd2dxgi::OUTPUT_DESC *d) override {
        if (!d) return E_INVALIDARG;
        memset(d, 0, sizeof *d);
        write_utf16(d->DeviceName, 32, "\\\\.\\DISPLAY1");
        uint32_t w = 1280, h = 720; hp_wsi_get_screen(&w, &h);
        d->DesktopCoordinates.right = (LONG)w; d->DesktopCoordinates.bottom = (LONG)h;
        d->AttachedToDesktop = TRUE; d->Rotation = 1;
        d->Monitor = reinterpret_cast<HMONITOR>(uintptr_t{0x10001});
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetDisplayModeList(DXGI_FORMAT fmt, UINT, UINT *num, kcd2dxgi::MODE_DESC *desc) override {
        if (!num) return E_INVALIDARG;
        uint32_t w = 1280, h = 720; hp_wsi_get_screen(&w, &h);
        if (!desc) { *num = 1; return S_OK; }
        if (*num >= 1) { memset(&desc[0], 0, sizeof desc[0]); desc[0].Width = w; desc[0].Height = h; desc[0].RefreshRate = {60, 1}; desc[0].Format = fmt; }
        *num = 1; return S_OK;
    }
    HRESULT STDMETHODCALLTYPE FindClosestMatchingMode(const kcd2dxgi::MODE_DESC *in, kcd2dxgi::MODE_DESC *out, IUnknown *) override {
        if (!out) return E_INVALIDARG;
        uint32_t w = 1280, h = 720; hp_wsi_get_screen(&w, &h);
        *out = in ? *in : kcd2dxgi::MODE_DESC{};
        if (!out->Width) out->Width = w;
        if (!out->Height) out->Height = h;
        if (!out->RefreshRate.Numerator) out->RefreshRate = {60, 1};
        if (out->Format == DXGI_FORMAT_UNKNOWN) out->Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE WaitForVBlank() override { return S_OK; }
    HRESULT STDMETHODCALLTYPE TakeOwnership(IUnknown *, BOOL) override { return S_OK; }
    void    STDMETHODCALLTYPE ReleaseOwnership() override {}
    HRESULT STDMETHODCALLTYPE GetGammaControlCapabilities(void *) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE SetGammaControl(const void *) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE GetGammaControl(void *) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE SetDisplaySurface(void *) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE GetDisplaySurfaceData(void *) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetFrameStatistics(void *) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE GetDisplayModeList1(DXGI_FORMAT fmt, UINT, UINT *num, kcd2dxgi::MODE_DESC1 *desc) override {
        if (!num) return E_INVALIDARG;
        uint32_t w = 1280, h = 720; hp_wsi_get_screen(&w, &h);
        if (!desc) { *num = 1; return S_OK; }
        if (*num >= 1) { memset(&desc[0], 0, sizeof desc[0]); desc[0].Width = w; desc[0].Height = h; desc[0].RefreshRate = {60, 1}; desc[0].Format = fmt; }
        *num = 1; return S_OK;
    }
    HRESULT STDMETHODCALLTYPE FindClosestMatchingMode1(const kcd2dxgi::MODE_DESC1 *in, kcd2dxgi::MODE_DESC1 *out, IUnknown *) override {
        if (!out) return E_INVALIDARG;
        uint32_t w = 1280, h = 720; hp_wsi_get_screen(&w, &h);
        *out = in ? *in : kcd2dxgi::MODE_DESC1{};
        if (!out->Width) out->Width = w;
        if (!out->Height) out->Height = h;
        if (!out->RefreshRate.Numerator) out->RefreshRate = {60, 1};
        if (out->Format == DXGI_FORMAT_UNKNOWN) out->Format = DXGI_FORMAT_R8G8B8A8_UNORM;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE GetDisplaySurfaceData1(void *) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE DuplicateOutput(IUnknown *, void **) override { return E_NOTIMPL; }
    BOOL    STDMETHODCALLTYPE SupportsOverlays() override { return FALSE; }
    HRESULT STDMETHODCALLTYPE CheckOverlaySupport(DXGI_FORMAT, IUnknown *, UINT *f) override { if (f) *f = 0; return S_OK; }
    HRESULT STDMETHODCALLTYPE CheckOverlayColorSpaceSupport(DXGI_FORMAT, UINT, IUnknown *, UINT *f) override { if (f) *f = 0; return S_OK; }
    HRESULT STDMETHODCALLTYPE DuplicateOutput1(IUnknown *, UINT, UINT, const DXGI_FORMAT *, void **) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetDesc1(kcd2dxgi::OUTPUT_DESC1 *d) override {
        if (!d) return E_INVALIDARG;
        memset(d, 0, sizeof *d);
        write_utf16(d->DeviceName, 32, "\\\\.\\DISPLAY1");
        uint32_t w = 1280, h = 720; hp_wsi_get_screen(&w, &h);
        d->DesktopCoordinates.right = (LONG)w; d->DesktopCoordinates.bottom = (LONG)h;
        d->AttachedToDesktop = TRUE; d->Rotation = 1;
        d->Monitor = reinterpret_cast<HMONITOR>(uintptr_t{0x10001});
        d->BitsPerColor = 8; d->ColorSpace = 0;
        d->RedPrimary[0] = 0.64f; d->RedPrimary[1] = 0.33f;
        d->GreenPrimary[0] = 0.30f; d->GreenPrimary[1] = 0.60f;
        d->BluePrimary[0] = 0.15f; d->BluePrimary[1] = 0.06f;
        d->WhitePoint[0] = 0.3127f; d->WhitePoint[1] = 0.3290f;
        d->MinLuminance = 0.05f; d->MaxLuminance = 300.0f; d->MaxFullFrameLuminance = 300.0f;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE CheckHardwareCompositionSupport(UINT *f) override { if (f) *f = 0; return S_OK; }
};

class Kcd2DxgiAdapter final : public kcd2dxgi::IAdapter4 {
    std::atomic<ULONG> refs_{1};
    Kcd2DxgiFactory *parent_;
public:
    explicit Kcd2DxgiAdapter(Kcd2DxgiFactory *p) : parent_(p) { probe_vulkan_gpu(); }
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **out) override {
        if (!out) return E_POINTER;
        if (guid_eq(riid, G_IUnknown) || guid_eq(riid, G_IDXGIObject)
         || guid_eq(riid, G_IDXGIAdapter) || guid_eq(riid, G_IDXGIAdapter1)
         || guid_eq(riid, G_IDXGIAdapter2) || guid_eq(riid, G_IDXGIAdapter3)
         || guid_eq(riid, G_IDXGIAdapter4)) {
            *out = static_cast<kcd2dxgi::IAdapter4 *>(this);
            AddRef();
            return S_OK;
        }
        *out = nullptr; return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override { ULONG r = --refs_; if (!r) delete this; return r; }
    HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID, UINT, const void *) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE SetPrivateDataInterface(REFGUID, const IUnknown *) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID, UINT *sz, void *) override { if (sz) *sz = 0; return 0x887A0002; }
    HRESULT STDMETHODCALLTYPE GetParent(REFIID riid, void **out) override;
    HRESULT STDMETHODCALLTYPE EnumOutputs(UINT idx, void **out) override {
        if (!out) return E_INVALIDARG;
        if (idx > 0) { *out = nullptr; return 0x887A0002; }
        *out = static_cast<kcd2dxgi::IOutput6 *>(new Kcd2DxgiOutput(this));
        return S_OK;
    }
    template <class D> void fill_desc(D *d) {
        memset(d, 0, sizeof *d);
        write_utf16(d->Description, 128, g_gpu.name);
        d->VendorId = g_gpu.vendor_id;
        d->DeviceId = g_gpu.device_id;
        d->DedicatedVideoMemory = (SIZE_T)g_gpu.vram_bytes;
        d->SharedSystemMemory = (SIZE_T)g_gpu.sys_bytes;
        d->AdapterLuid.LowPart = g_gpu.luid_lo;
        d->AdapterLuid.HighPart = g_gpu.luid_hi;
    }
    HRESULT STDMETHODCALLTYPE GetDesc(kcd2dxgi::ADAPTER_DESC *d) override { if (!d) return E_INVALIDARG; fill_desc(d); return S_OK; }
    HRESULT STDMETHODCALLTYPE CheckInterfaceSupport(REFGUID, KCD2_LARGE_INTEGER *v) override { if (v) v->QuadPart = (31LL << 48); return S_OK; }
    HRESULT STDMETHODCALLTYPE GetDesc1(kcd2dxgi::ADAPTER_DESC1 *d) override { if (!d) return E_INVALIDARG; fill_desc(d); return S_OK; }
    HRESULT STDMETHODCALLTYPE GetDesc2(kcd2dxgi::ADAPTER_DESC2 *d) override { if (!d) return E_INVALIDARG; fill_desc(d); return S_OK; }
    HRESULT STDMETHODCALLTYPE RegisterHardwareContentProtectionTeardownStatusEvent(HANDLE, DWORD *c) override { if (c) *c = 1; return S_OK; }
    void    STDMETHODCALLTYPE UnregisterHardwareContentProtectionTeardownStatus(DWORD) override {}
    HRESULT STDMETHODCALLTYPE QueryVideoMemoryInfo(UINT, UINT grp, kcd2dxgi::QUERY_VIDEO_MEMORY_INFO *info) override {
        if (!info) return E_INVALIDARG;
        memset(info, 0, sizeof *info);
        info->Budget = (grp == 0) ? g_gpu.vram_bytes : g_gpu.sys_bytes;
        info->AvailableForReservation = info->Budget / 2;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetVideoMemoryReservation(UINT, UINT, UINT64) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE RegisterVideoMemoryBudgetChangeNotificationEvent(HANDLE, DWORD *c) override { if (c) *c = 1; return S_OK; }
    void    STDMETHODCALLTYPE UnregisterVideoMemoryBudgetChangeNotification(DWORD) override {}
    HRESULT STDMETHODCALLTYPE GetDesc3(kcd2dxgi::ADAPTER_DESC3 *d) override { if (!d) return E_INVALIDARG; fill_desc(d); return S_OK; }
};

HRESULT STDMETHODCALLTYPE Kcd2DxgiOutput::GetParent(REFIID riid, void **out) {
    return parent_ ? parent_->QueryInterface(riid, out) : E_NOINTERFACE;
}

class Kcd2DxgiSwapChain final : public kcd2dxgi::ISwapChain4 {
    std::atomic<ULONG> refs_{1};
    Kcd2DxgiFactory *parent_;
    IDXGIVkSwapChain *vksc_;
    kcd2dxgi::SWAP_CHAIN_DESC1 desc_;
    HWND hwnd_;
    uint64_t frame_count_ = 0;
    ID3D12CommandQueue *queue_ = nullptr;
    time_t last_shot_ts_ = 0;
    int fps_cap_ = -1;
    uint64_t next_frame_ns_ = 0;
    void pace_frame() {
        if (fps_cap_ < 0) {
            const char *fe = getenv("W64_FPS_CAP");
            if (!fe || !*fe) fe = getenv("KCD2_FPS");
            fps_cap_ = (fe && *fe) ? atoi(fe) : 0;
            if (fps_cap_ < 0 || fps_cap_ > 240) fps_cap_ = 0;
        }
        if (fps_cap_ <= 0) return;
        struct timespec now;
        clock_gettime(CLOCK_MONOTONIC, &now);
        uint64_t now_ns = (uint64_t)now.tv_sec * 1000000000ULL + (uint64_t)now.tv_nsec;
        uint64_t period_ns = 1000000000ULL / (uint64_t)fps_cap_;
        if (next_frame_ns_ == 0 || now_ns > next_frame_ns_ + period_ns * 2ULL) {
            next_frame_ns_ = now_ns + period_ns;
            return;
        }
        if (next_frame_ns_ > now_ns) {
            struct timespec target;
            target.tv_sec = (time_t)(next_frame_ns_ / 1000000000ULL);
            target.tv_nsec = (long)(next_frame_ns_ % 1000000000ULL);
            clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &target, nullptr);
        }
        next_frame_ns_ += period_ns;
    }
    void maybe_dump_frame(uint64_t f) {
        const char *dir = getenv("KCD2_SCREENSHOT_DIR");
        if (!dir || !*dir || !vksc_ || !queue_) return;
        time_t now = time(nullptr);
        bool due = (f == 1) || (now - last_shot_ts_ >= 8);
        if (!due) return;
        last_shot_ts_ = now;
        ID3D12Device *dev = nullptr;
        if (FAILED(vksc_->GetDevice(IID_ID3D12Device, (void **)&dev)) || !dev) return;
        UINT idx = vksc_->GetImageIndex();
        ID3D12Resource *back = nullptr;
        if (FAILED(vksc_->GetImage(idx, IID_ID3D12Resource, (void **)&back)) || !back) { dev->Release(); return; }
        D3D12_RESOURCE_DESC rdesc{};
        back->GetDesc(&rdesc);
        UINT w = (UINT)rdesc.Width, h = rdesc.Height;
        if (w == 0 || h == 0 || w > 4096 || h > 4096) { back->Release(); dev->Release(); return; }
        UINT row_pitch = ((w * 4) + 255u) & ~255u;
        UINT64 buf_sz = (UINT64)row_pitch * h;
        D3D12_HEAP_PROPERTIES hp{}; hp.Type = D3D12_HEAP_TYPE_READBACK;
        D3D12_RESOURCE_DESC bd{};
        bd.Dimension = D3D12_RESOURCE_DIMENSION_BUFFER;
        bd.Width = buf_sz; bd.Height = 1; bd.DepthOrArraySize = 1; bd.MipLevels = 1;
        bd.SampleDesc.Count = 1; bd.Layout = D3D12_TEXTURE_LAYOUT_ROW_MAJOR;
        ID3D12Resource *rb = nullptr;
        ID3D12CommandAllocator *alloc = nullptr;
        ID3D12GraphicsCommandList *cl = nullptr;
        ID3D12Fence *fence = nullptr;
        if (SUCCEEDED(dev->CreateCommittedResource(&hp, D3D12_HEAP_FLAG_NONE, &bd, D3D12_RESOURCE_STATE_COPY_DEST, nullptr, IID_ID3D12Resource, (void **)&rb))
         && SUCCEEDED(dev->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT, IID_ID3D12CommandAllocator, (void **)&alloc))
         && SUCCEEDED(dev->CreateCommandList(0, D3D12_COMMAND_LIST_TYPE_DIRECT, alloc, nullptr, IID_ID3D12GraphicsCommandList, (void **)&cl))
         && SUCCEEDED(dev->CreateFence(0, D3D12_FENCE_FLAG_NONE, IID_ID3D12Fence, (void **)&fence))) {
            D3D12_RESOURCE_BARRIER b{};
            b.Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
            b.Transition.pResource = back;
            b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
            b.Transition.StateBefore = D3D12_RESOURCE_STATE_PRESENT;
            b.Transition.StateAfter = D3D12_RESOURCE_STATE_COPY_SOURCE;
            cl->ResourceBarrier(1, &b);
            D3D12_TEXTURE_COPY_LOCATION src{}; src.pResource = back; src.Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX;
            D3D12_TEXTURE_COPY_LOCATION dst{}; dst.pResource = rb; dst.Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT;
            dst.PlacedFootprint.Footprint.Format = rdesc.Format;
            dst.PlacedFootprint.Footprint.Width = w;
            dst.PlacedFootprint.Footprint.Height = h;
            dst.PlacedFootprint.Footprint.Depth = 1;
            dst.PlacedFootprint.Footprint.RowPitch = row_pitch;
            cl->CopyTextureRegion(&dst, 0, 0, 0, &src, nullptr);
            b.Transition.StateBefore = D3D12_RESOURCE_STATE_COPY_SOURCE;
            b.Transition.StateAfter = D3D12_RESOURCE_STATE_PRESENT;
            cl->ResourceBarrier(1, &b);
            if (SUCCEEDED(cl->Close())) {
                ID3D12CommandList *lists[1] = { cl };
                queue_->ExecuteCommandLists(1, lists);
                queue_->Signal(fence, 1);
                for (int tries = 0; tries < 2000 && fence->GetCompletedValue() < 1; tries++) usleep(1000);
                void *ptr = nullptr;
                D3D12_RANGE rng{ 0, (SIZE_T)buf_sz };
                if (SUCCEEDED(rb->Map(0, &rng, &ptr)) && ptr) {
                    char path[512];
                    snprintf(path, sizeof path, "%s/frame_%04llu.ppm", dir, (unsigned long long)f);
                    FILE *fp = fopen(path, "wb");
                    if (fp) {
                        fprintf(fp, "P6\n%u %u\n255\n", w, h);
                        uint8_t *row_rgb = (uint8_t *)malloc(w * 3);
                        uint64_t nonblack = 0;
                        bool is_r10 = (rdesc.Format == DXGI_FORMAT_R10G10B10A2_UNORM);
                        bool is_bgr = (rdesc.Format == DXGI_FORMAT_B8G8R8A8_UNORM || rdesc.Format == DXGI_FORMAT_B8G8R8A8_UNORM_SRGB);
                        for (UINT y = 0; y < h; y++) {
                            const uint8_t *p = (const uint8_t *)ptr + (size_t)y * row_pitch;
                            for (UINT x = 0; x < w; x++) {
                                uint8_t r, g, bl;
                                if (is_r10) {
                                    uint32_t v; memcpy(&v, p + x * 4, 4);
                                    r  = (uint8_t)(((v >>  0) & 0x3FF) >> 2);
                                    g  = (uint8_t)(((v >> 10) & 0x3FF) >> 2);
                                    bl = (uint8_t)(((v >> 20) & 0x3FF) >> 2);
                                } else if (is_bgr) {
                                    bl = p[x*4+0]; g = p[x*4+1]; r = p[x*4+2];
                                } else {
                                    r = p[x*4+0]; g = p[x*4+1]; bl = p[x*4+2];
                                }
                                row_rgb[x*3+0] = r; row_rgb[x*3+1] = g; row_rgb[x*3+2] = bl;
                                if (r > 4 || g > 4 || bl > 4) nonblack++;
                            }
                            fwrite(row_rgb, 1, w * 3, fp);
                        }
                        free(row_rgb);
                        fclose(fp);
                        w64_log("[dxgi] saved %s (idx=%u/%u %ux%u fmt=%u fence=%llu nonblack=%.1f%%)",
                                path, idx, desc_.BufferCount, w, h, (unsigned)rdesc.Format,
                                (unsigned long long)fence->GetCompletedValue(),
                                100.0 * (double)nonblack / (double)(w * h));
                    }
                    D3D12_RANGE empty{ 0, 0 };
                    rb->Unmap(0, &empty);
                }
            }
        }
        if (fence) fence->Release();
        if (cl) cl->Release();
        if (alloc) alloc->Release();
        if (rb) rb->Release();
        back->Release();
        dev->Release();
    }
public:
    Kcd2DxgiSwapChain(Kcd2DxgiFactory *p, IDXGIVkSwapChain *vksc, ID3D12CommandQueue *q, const kcd2dxgi::SWAP_CHAIN_DESC1 &d, HWND hwnd)
        : parent_(p), vksc_(vksc), desc_(d), hwnd_(hwnd), queue_(q) { if (queue_) queue_->AddRef(); }
    ~Kcd2DxgiSwapChain() { if (queue_) queue_->Release(); if (vksc_) vksc_->Release(); }

    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **out) override {
        if (!out) return E_POINTER;
        if (guid_eq(riid, G_IUnknown) || guid_eq(riid, G_IDXGIObject) || guid_eq(riid, G_IDXGIDevSubObj)
         || guid_eq(riid, G_IDXGISwapChain) || guid_eq(riid, G_IDXGISwapChain1)
         || guid_eq(riid, G_IDXGISwapChain2) || guid_eq(riid, G_IDXGISwapChain3)
         || guid_eq(riid, G_IDXGISwapChain4)) {
            *out = static_cast<kcd2dxgi::ISwapChain4 *>(this);
            AddRef();
            return S_OK;
        }
        *out = nullptr; return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override { ULONG r = --refs_; if (!r) delete this; return r; }
    HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID, UINT, const void *) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE SetPrivateDataInterface(REFGUID, const IUnknown *) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID, UINT *sz, void *) override { if (sz) *sz = 0; return 0x887A0002; }
    HRESULT STDMETHODCALLTYPE GetParent(REFIID riid, void **out) override;
    HRESULT STDMETHODCALLTYPE GetDevice(REFIID riid, void **out) override { return vksc_ ? vksc_->GetDevice(riid, out) : E_FAIL; }
    HRESULT STDMETHODCALLTYPE Present(UINT sync, UINT flags) override {
        frame_count_++;
        g_present_count.fetch_add(1, std::memory_order_relaxed);
        if (g_wsi_paused.load(std::memory_order_acquire)) { usleep(16000); return S_OK; }
        if (frame_count_ == 1 || frame_count_ == 5 || frame_count_ == 15 || frame_count_ == 60 || (frame_count_ % 300) == 0) {
            w64_log("[dxgi] Present frame=%llu (%ux%u)", (unsigned long long)frame_count_, desc_.Width, desc_.Height);
        }
        maybe_dump_frame(frame_count_);
        HRESULT hr = vksc_ ? vksc_->Present(sync, flags, nullptr) : S_OK;
        if (frame_count_ == 1 && SUCCEEDED(hr) && kcd2_vk_mark_boot_ok) kcd2_vk_mark_boot_ok();
        pace_frame();
        return hr;
    }
    HRESULT STDMETHODCALLTYPE GetBuffer(UINT buf, REFIID riid, void **out) override {
        HRESULT hr = vksc_ ? vksc_->GetImage(buf, riid, out) : E_FAIL;
        kcd2_d3d12_refresh_ranges();
        return hr;
    }
    HRESULT STDMETHODCALLTYPE SetFullscreenState(BOOL, void *) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE GetFullscreenState(BOOL *fs, void **out) override { if (fs) *fs = FALSE; if (out) *out = nullptr; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetDesc(kcd2dxgi::SWAP_CHAIN_DESC *d) override {
        if (!d) return E_INVALIDARG;
        memset(d, 0, sizeof *d);
        d->BufferDesc.Width = desc_.Width; d->BufferDesc.Height = desc_.Height;
        d->BufferDesc.Format = desc_.Format; d->BufferDesc.RefreshRate = {60, 1};
        d->SampleDesc = desc_.SampleDesc; d->BufferUsage = desc_.BufferUsage;
        d->BufferCount = desc_.BufferCount; d->OutputWindow = hwnd_;
        d->Windowed = TRUE; d->SwapEffect = desc_.SwapEffect; d->Flags = desc_.Flags;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE ResizeBuffers(UINT count, UINT w, UINT h, DXGI_FORMAT fmt, UINT flags) override {
        if (count) desc_.BufferCount = count;
        if (w) desc_.Width = w;
        if (h) desc_.Height = h;
        if (fmt != DXGI_FORMAT_UNKNOWN) desc_.Format = fmt;
        desc_.Flags = flags;
        DXGI_SWAP_CHAIN_DESC1 vd{};
        memcpy(&vd, &desc_, sizeof vd);
        return vksc_ ? vksc_->ChangeProperties(&vd, nullptr, nullptr) : S_OK;
    }
    HRESULT STDMETHODCALLTYPE ResizeTarget(const kcd2dxgi::MODE_DESC *) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE GetContainingOutput(void **out) override { if (!out) return E_INVALIDARG; *out = static_cast<kcd2dxgi::IOutput6 *>(new Kcd2DxgiOutput(nullptr)); return S_OK; }
    HRESULT STDMETHODCALLTYPE GetFrameStatistics(void *s) override { if (s) memset(s, 0, 32); return S_OK; }
    HRESULT STDMETHODCALLTYPE GetLastPresentCount(UINT *cnt) override { if (cnt) *cnt = (UINT)frame_count_; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetDesc1(kcd2dxgi::SWAP_CHAIN_DESC1 *d) override { if (!d) return E_INVALIDARG; *d = desc_; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetFullscreenDesc(kcd2dxgi::SWAP_CHAIN_FULLSCREEN_DESC *d) override { if (!d) return E_INVALIDARG; memset(d, 0, sizeof *d); d->RefreshRate = {60, 1}; d->Windowed = TRUE; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetHwnd(HWND *h) override { if (h) *h = hwnd_; return S_OK; }
    HRESULT STDMETHODCALLTYPE GetCoreWindow(REFIID, void **out) override { if (out) *out = nullptr; return E_NOINTERFACE; }
    HRESULT STDMETHODCALLTYPE Present1(UINT sync, UINT flags, const void *pp) override {
        frame_count_++;
        g_present_count.fetch_add(1, std::memory_order_relaxed);
        if (g_wsi_paused.load(std::memory_order_acquire)) { usleep(16000); return S_OK; }
        if (frame_count_ == 1 || frame_count_ == 5 || frame_count_ == 15 || frame_count_ == 60 || (frame_count_ % 300) == 0) {
            w64_log("[dxgi] Present1 frame=%llu (%ux%u)", (unsigned long long)frame_count_, desc_.Width, desc_.Height);
        }
        maybe_dump_frame(frame_count_);
        HRESULT hr = vksc_ ? vksc_->Present(sync, flags, (const DXGI_PRESENT_PARAMETERS *)pp) : S_OK;
        if (frame_count_ == 1 && SUCCEEDED(hr) && kcd2_vk_mark_boot_ok) kcd2_vk_mark_boot_ok();
        pace_frame();
        return hr;
    }
    BOOL    STDMETHODCALLTYPE IsTemporaryMonoSupported() override { return FALSE; }
    HRESULT STDMETHODCALLTYPE GetRestrictToOutput(void **out) override { if (out) *out = nullptr; return 0x887A0002; }
    HRESULT STDMETHODCALLTYPE SetBackgroundColor(const void *) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE GetBackgroundColor(void *c) override { if (c) memset(c, 0, 16); return S_OK; }
    HRESULT STDMETHODCALLTYPE SetRotation(UINT) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE GetRotation(UINT *r) override { if (r) *r = 1; return S_OK; }
    HRESULT STDMETHODCALLTYPE SetSourceSize(UINT, UINT) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE GetSourceSize(UINT *w, UINT *h) override { if (w) *w = desc_.Width; if (h) *h = desc_.Height; return S_OK; }
    HRESULT STDMETHODCALLTYPE SetMaximumFrameLatency(UINT lat) override { return vksc_ ? vksc_->SetFrameLatency(lat) : S_OK; }
    HRESULT STDMETHODCALLTYPE GetMaximumFrameLatency(UINT *lat) override { if (lat) *lat = vksc_ ? vksc_->GetFrameLatency() : 2; return S_OK; }
    HANDLE  STDMETHODCALLTYPE GetFrameLatencyWaitableObject() override { return vksc_ ? vksc_->GetFrameLatencyEvent() : nullptr; }
    HRESULT STDMETHODCALLTYPE SetMatrixTransform(const void *) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE GetMatrixTransform(void *m) override { if (m) memset(m, 0, 24); return S_OK; }
    UINT    STDMETHODCALLTYPE GetCurrentBackBufferIndex() override { return vksc_ ? vksc_->GetImageIndex() : 0; }
    HRESULT STDMETHODCALLTYPE CheckColorSpaceSupport(UINT cs, UINT *sup) override {
        if (sup) *sup = vksc_ ? vksc_->CheckColorSpaceSupport((DXGI_COLOR_SPACE_TYPE)cs) : 1;
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetColorSpace1(UINT cs) override { return vksc_ ? vksc_->SetColorSpace((DXGI_COLOR_SPACE_TYPE)cs) : S_OK; }
    HRESULT STDMETHODCALLTYPE ResizeBuffers1(UINT count, UINT w, UINT h, DXGI_FORMAT fmt, UINT flags, const UINT *masks, IUnknown *const *queues) override {
        if (count) desc_.BufferCount = count;
        if (w) desc_.Width = w;
        if (h) desc_.Height = h;
        if (fmt != DXGI_FORMAT_UNKNOWN) desc_.Format = fmt;
        desc_.Flags = flags;
        DXGI_SWAP_CHAIN_DESC1 vd{};
        memcpy(&vd, &desc_, sizeof vd);
        return vksc_ ? vksc_->ChangeProperties(&vd, masks, queues) : S_OK;
    }
    HRESULT STDMETHODCALLTYPE SetHDRMetaData(UINT, UINT, void *) override { return S_OK; }
};

class Kcd2DxgiFactory final : public kcd2dxgi::IFactory7 {
    std::atomic<ULONG> refs_{1};
public:
    HRESULT STDMETHODCALLTYPE QueryInterface(REFIID riid, void **out) override {
        if (!out) return E_POINTER;
        if (guid_eq(riid, G_IUnknown) || guid_eq(riid, G_IDXGIObject)
         || guid_eq(riid, G_IDXGIFactory) || guid_eq(riid, G_IDXGIFactory1)
         || guid_eq(riid, G_IDXGIFactory2) || guid_eq(riid, G_IDXGIFactory3)
         || guid_eq(riid, G_IDXGIFactory4) || guid_eq(riid, G_IDXGIFactory5)
         || guid_eq(riid, G_IDXGIFactory6) || guid_eq(riid, G_IDXGIFactory7)) {
            *out = static_cast<kcd2dxgi::IFactory7 *>(this);
            AddRef();
            return S_OK;
        }
        *out = nullptr; return E_NOINTERFACE;
    }
    ULONG STDMETHODCALLTYPE AddRef() override { return ++refs_; }
    ULONG STDMETHODCALLTYPE Release() override { ULONG r = --refs_; if (!r) delete this; return r; }
    HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID, UINT, const void *) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE SetPrivateDataInterface(REFGUID, const IUnknown *) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID, UINT *sz, void *) override { if (sz) *sz = 0; return 0x887A0002; }
    HRESULT STDMETHODCALLTYPE GetParent(REFIID, void **out) override { if (out) *out = nullptr; return E_NOINTERFACE; }
    HRESULT STDMETHODCALLTYPE EnumAdapters(UINT idx, void **out) override {
        if (!out) return E_INVALIDARG;
        if (idx > 0) { *out = nullptr; return 0x887A0002; }
        *out = static_cast<kcd2dxgi::IAdapter4 *>(new Kcd2DxgiAdapter(this));
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE MakeWindowAssociation(HWND, UINT) override { return S_OK; }
    HRESULT STDMETHODCALLTYPE GetWindowAssociation(HWND *h) override { if (h) *h = nullptr; return S_OK; }
    HRESULT STDMETHODCALLTYPE CreateSwapChain(IUnknown *dev, kcd2dxgi::SWAP_CHAIN_DESC *d, void **out) override {
        if (!dev || !d || !out) return E_INVALIDARG;
        kcd2dxgi::SWAP_CHAIN_DESC1 d1{};
        d1.Width = d->BufferDesc.Width; d1.Height = d->BufferDesc.Height;
        d1.Format = d->BufferDesc.Format; d1.SampleDesc = d->SampleDesc;
        d1.BufferUsage = d->BufferUsage; d1.BufferCount = d->BufferCount;
        d1.SwapEffect = d->SwapEffect; d1.Flags = d->Flags;
        return CreateSwapChainForHwnd(dev, d->OutputWindow, &d1, nullptr, nullptr, out);
    }
    HRESULT STDMETHODCALLTYPE CreateSoftwareAdapter(HMODULE, void **out) override { if (out) *out = nullptr; return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE EnumAdapters1(UINT idx, void **out) override { return EnumAdapters(idx, out); }
    BOOL    STDMETHODCALLTYPE IsCurrent() override { return TRUE; }
    BOOL    STDMETHODCALLTYPE IsWindowedStereoEnabled() override { return FALSE; }
    HRESULT STDMETHODCALLTYPE CreateSwapChainForHwnd(IUnknown *queue, HWND hwnd, const kcd2dxgi::SWAP_CHAIN_DESC1 *d,
            const kcd2dxgi::SWAP_CHAIN_FULLSCREEN_DESC *, void *, void **out) override {
        if (!queue || !d || !out) return E_INVALIDARG;
        kcd2dxgi::SWAP_CHAIN_DESC1 desc = *d;
        uint32_t sw = 1280, sh = 720; hp_wsi_get_screen(&sw, &sh);
        if (!desc.Width) desc.Width = sw;
        if (!desc.Height) desc.Height = sh;
        if (desc.BufferCount < 2) desc.BufferCount = 2;
        if (desc.SampleDesc.Count == 0) desc.SampleDesc.Count = 1;
        w64_log("[dxgi] CreateSwapChainForHwnd %ux%u fmt=%u bufs=%u flags=%#x",
                desc.Width, desc.Height, (unsigned)desc.Format, desc.BufferCount, desc.Flags);

        IDXGIVkSwapChainFactory *vkfac = nullptr;
        HRESULT hr = queue->QueryInterface(IID_IDXGIVkSwapChainFactory, (void **)&vkfac);
        if (FAILED(hr) || !vkfac) {
            w64_log("[dxgi] QueryInterface(IID_IDXGIVkSwapChainFactory) failed hr=%#x", (unsigned)hr);
            return hr;
        }
        Kcd2SurfaceFactory *sf = new Kcd2SurfaceFactory();
        DXGI_SWAP_CHAIN_DESC1 vd{};
        memcpy(&vd, &desc, sizeof vd);
        IDXGIVkSwapChain *vksc = nullptr;
        hr = vkfac->CreateSwapChain(sf, &vd, &vksc);
        sf->Release();
        vkfac->Release();
        if (FAILED(hr) || !vksc) {
            w64_log("[dxgi] IDXGIVkSwapChainFactory::CreateSwapChain failed hr=%#x", (unsigned)hr);
            return hr;
        }
        ID3D12CommandQueue *cmdq = nullptr;
        queue->QueryInterface(IID_ID3D12CommandQueue, (void **)&cmdq);
        *out = static_cast<kcd2dxgi::ISwapChain4 *>(new Kcd2DxgiSwapChain(this, vksc, cmdq, desc, hwnd));
        if (cmdq) cmdq->Release();
        kcd2_d3d12_refresh_ranges();
        return S_OK;
    }
    HRESULT STDMETHODCALLTYPE CreateSwapChainForCoreWindow(IUnknown *, IUnknown *, const kcd2dxgi::SWAP_CHAIN_DESC1 *, void *, void **) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE GetSharedResourceAdapterLuid(HANDLE, LUID *) override { return E_NOTIMPL; }
    HRESULT STDMETHODCALLTYPE RegisterStereoStatusWindow(HWND, UINT, DWORD *c) override { if (c) *c = 1; return S_OK; }
    HRESULT STDMETHODCALLTYPE RegisterStereoStatusEvent(HANDLE, DWORD *c) override { if (c) *c = 1; return S_OK; }
    void    STDMETHODCALLTYPE UnregisterStereoStatus(DWORD) override {}
    HRESULT STDMETHODCALLTYPE RegisterOcclusionStatusWindow(HWND, UINT, DWORD *c) override { if (c) *c = 1; return S_OK; }
    HRESULT STDMETHODCALLTYPE RegisterOcclusionStatusEvent(HANDLE, DWORD *c) override { if (c) *c = 1; return S_OK; }
    void    STDMETHODCALLTYPE UnregisterOcclusionStatus(DWORD) override {}
    HRESULT STDMETHODCALLTYPE CreateSwapChainForComposition(IUnknown *, const kcd2dxgi::SWAP_CHAIN_DESC1 *, void *, void **) override { return E_NOTIMPL; }
    UINT    STDMETHODCALLTYPE GetCreationFlags() override { return 0; }
    HRESULT STDMETHODCALLTYPE EnumAdapterByLuid(LUID, REFIID riid, void **out) override {
        auto *a = new Kcd2DxgiAdapter(this);
        HRESULT hr = a->QueryInterface(riid, out);
        a->Release();
        return hr;
    }
    HRESULT STDMETHODCALLTYPE EnumWarpAdapter(REFIID riid, void **out) override { return EnumAdapterByLuid({}, riid, out); }
    HRESULT STDMETHODCALLTYPE CheckFeatureSupport(UINT feat, void *data, UINT sz) override {
        if (feat == 0 /* DXGI_FEATURE_PRESENT_ALLOW_TEARING */ && data && sz >= sizeof(BOOL)) {
            *(BOOL *)data = TRUE;
            return S_OK;
        }
        return E_INVALIDARG;
    }
    HRESULT STDMETHODCALLTYPE EnumAdapterByGpuPreference(UINT idx, UINT, REFIID riid, void **out) override {
        if (!out) return E_INVALIDARG;
        if (idx > 0) { *out = nullptr; return 0x887A0002; }
        auto *a = new Kcd2DxgiAdapter(this);
        HRESULT hr = a->QueryInterface(riid, out);
        a->Release();
        return hr;
    }
    HRESULT STDMETHODCALLTYPE RegisterAdaptersChangedEvent(HANDLE, DWORD *c) override { if (c) *c = 1; return S_OK; }
    HRESULT STDMETHODCALLTYPE UnregisterAdaptersChangedEvent(DWORD) override { return S_OK; }
};

HRESULT STDMETHODCALLTYPE Kcd2DxgiAdapter::GetParent(REFIID riid, void **out) {
    return parent_ ? parent_->QueryInterface(riid, out) : E_NOINTERFACE;
}
HRESULT STDMETHODCALLTYPE Kcd2DxgiSwapChain::GetParent(REFIID riid, void **out) {
    return parent_ ? parent_->QueryInterface(riid, out) : E_NOINTERFACE;
}

template <class T, class M> int vidx(M T::*pm) {
    struct { uintptr_t ptr; intptr_t adj; } r;
    std::memcpy(&r, &pm, sizeof r);
#if defined(__aarch64__) || defined(__arm__)
    return (r.adj & 1) ? int(r.ptr / sizeof(void *)) : -1;
#else
    return (r.ptr & 1) ? int((r.ptr - 1) / sizeof(void *)) : -1;
#endif
}
} // namespace

extern "C" {
int kcd2_native_classify(void *self, uint64_t fn) {
    if (!self || !fn) return 1;
    void **vt = *reinterpret_cast<void ***>(self);
    static int idx_clear_dsv = vidx(&ID3D12GraphicsCommandList::ClearDepthStencilView);
    static int idx_depth_bounds = vidx(&ID3D12GraphicsCommandList1::OMSetDepthBounds);
    if ((idx_clear_dsv >= 0 && reinterpret_cast<uint64_t>(vt[idx_clear_dsv]) == fn)
     || (idx_depth_bounds >= 0 && reinterpret_cast<uint64_t>(vt[idx_depth_bounds]) == fn)) {
        auto *u = static_cast<IUnknown *>(self);
        void *p = nullptr;
        if (SUCCEEDED(u->QueryInterface(G_ID3D12CmdList, &p)) && p) {
            bool same = (p == self);
            static_cast<IUnknown *>(p)->Release();
            if (same) {
                if (idx_clear_dsv >= 0 && reinterpret_cast<uint64_t>(vt[idx_clear_dsv]) == fn) return 2;
                if (idx_depth_bounds >= 0 && reinterpret_cast<uint64_t>(vt[idx_depth_bounds]) == fn) return 3;
            }
        }
    }
    return 1;
}

int32_t kcd2_d3d12_create_device(void *adapter, uint32_t min_fl, const void *riid, void **out) {
    (void)adapter;
    /* Feature-level probe (ppDevice == NULL): avoid creating/destroying a full Vulkan + vkd3d-proton
     * device twice during adapter enumeration (saves ~25s on startup). Per D3D12 spec, returns S_FALSE (1). */
    if (!out && min_fl <= (uint32_t)D3D_FEATURE_LEVEL_12_1) {
        probe_vulkan_gpu();
        if (g_gpu.probed) return (int32_t)S_FALSE;
    }
    return (int32_t)D3D12CreateDevice(nullptr, (D3D_FEATURE_LEVEL)min_fl, *(const IID *)riid, out);
}
int32_t kcd2_d3d12_get_interface(const void *rclsid, const void *riid, void **out) {
    return (int32_t)D3D12GetInterface(*(const GUID *)rclsid, *(const IID *)riid, out);
}
int32_t kcd2_d3d12_get_debug_interface(const void *riid, void **out) {
    return (int32_t)D3D12GetDebugInterface(*(const IID *)riid, out);
}
int32_t kcd2_d3d12_serialize_root_sig(const void *desc, uint32_t ver, void **blob, void **err) {
    return (int32_t)D3D12SerializeRootSignature((const D3D12_ROOT_SIGNATURE_DESC *)desc,
                                                (D3D_ROOT_SIGNATURE_VERSION)ver, (ID3DBlob **)blob, (ID3DBlob **)err);
}
int32_t kcd2_d3d12_serialize_versioned_root_sig(const void *desc, void **blob, void **err) {
    return (int32_t)D3D12SerializeVersionedRootSignature((const D3D12_VERSIONED_ROOT_SIGNATURE_DESC *)desc,
                                                         (ID3DBlob **)blob, (ID3DBlob **)err);
}
int32_t kcd2_d3d12_create_root_sig_deserializer(const void *data, size_t sz, const void *riid, void **out) {
    return (int32_t)D3D12CreateRootSignatureDeserializer(data, sz, *(const IID *)riid, out);
}
int32_t kcd2_d3d12_create_versioned_root_sig_deserializer(const void *data, size_t sz, const void *riid, void **out) {
    return (int32_t)D3D12CreateVersionedRootSignatureDeserializer(data, sz, *(const IID *)riid, out);
}
int32_t kcd2_d3d12_enable_experimental_features(uint32_t n, const void *iids, void *cfgs, uint32_t *sizes) {
    return (int32_t)D3D12EnableExperimentalFeatures(n, (const IID *)iids, cfgs, sizes);
}
int32_t kcd2_dxgi_create_factory(uint32_t flags, const void *riid, void **out) {
    (void)flags;
    if (!riid || !out) return E_INVALIDARG;
    auto *f = new Kcd2DxgiFactory();
    HRESULT hr = f->QueryInterface(*(const IID *)riid, out);
    f->Release();
    kcd2_d3d12_refresh_ranges();
    return (int32_t)hr;
}
} // extern "C"
