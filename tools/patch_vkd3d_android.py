#!/usr/bin/env python3
"""Minimal Android API 29 + Win64 sync-handle + custom Vulkan driver patch for upstream vkd3d-proton."""
import os

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
VKD3D = os.path.join(ROOT, "third_party", "vkd3d-proton")

# 1. Android API 29 renameat2 syscall fallback
f1 = os.path.join(VKD3D, "libs", "vkd3d-common", "file_utils.c")
s1 = open(f1, "r", encoding="utf-8").read()
old1 = "    return renameat2(AT_FDCWD, from_path, AT_FDCWD, to_path, RENAME_NOREPLACE) == 0;"
new1 = """#if defined(__ANDROID__) && __ANDROID_API__ < 30
    return syscall(SYS_renameat2, AT_FDCWD, from_path, AT_FDCWD, to_path, 1 /* RENAME_NOREPLACE */) == 0;
#else
    return renameat2(AT_FDCWD, from_path, AT_FDCWD, to_path, RENAME_NOREPLACE) == 0;
#endif"""
if "SYS_renameat2" not in s1 and old1 in s1:
    if "#include <sys/syscall.h>" not in s1:
        s1 = "#include <sys/syscall.h>\n" + s1
    s1 = s1.replace(old1, new1, 1)
    open(f1, "w", encoding="utf-8").write(s1)
    print("Patched file_utils.c (Android API 29 renameat2)")

# 2. Android VK_KHR_android_surface + custom Vulkan driver vkGetInstanceProcAddr hook
f2 = os.path.join(VKD3D, "libs", "d3d12core", "main.c")
s2 = open(f2, "r", encoding="utf-8").read()
old2a = '        "VK_KHR_wayland_surface",\n#endif'
new2a = '        "VK_KHR_wayland_surface",\n        "VK_KHR_android_surface",\n        "VK_EXT_headless_surface",\n#endif'
if "VK_KHR_android_surface" not in s2 and old2a in s2:
    s2 = s2.replace(old2a, new2a, 1)
    print("Patched d3d12core/main.c (VK_KHR_android_surface + VK_EXT_headless_surface)")
elif "VK_EXT_headless_surface" not in s2 and '"VK_KHR_android_surface",\n#endif' in s2:
    s2 = s2.replace('"VK_KHR_android_surface",\n#endif', '"VK_KHR_android_surface",\n        "VK_EXT_headless_surface",\n#endif', 1)
    print("Patched d3d12core/main.c (+VK_EXT_headless_surface)")

old2b = """#else
        vulkan_module = dlopen(SONAME_LIBVULKAN, RTLD_LAZY);
        vulkan_vkGetInstanceProcAddr = (PFN_vkGetInstanceProcAddr)dlsym(vulkan_module, "vkGetInstanceProcAddr");
#endif"""
new2b = """#else
        if (!vulkan_vkGetInstanceProcAddr)
        {
            PFN_vkGetInstanceProcAddr (*custom_loader)(void) =
                (PFN_vkGetInstanceProcAddr (*)(void))dlsym(RTLD_DEFAULT, "kcd2_get_vk_instance_proc_addr");
#ifdef __ANDROID__
            if (!custom_loader)
            {
                void *mh = dlopen("libmain.so", RTLD_NOLOAD | RTLD_LAZY);
                if (mh) custom_loader = (PFN_vkGetInstanceProcAddr (*)(void))dlsym(mh, "kcd2_get_vk_instance_proc_addr");
            }
#endif
            if (custom_loader)
                vulkan_vkGetInstanceProcAddr = custom_loader();
        }
        if (!vulkan_vkGetInstanceProcAddr)
        {
            vulkan_module = dlopen(SONAME_LIBVULKAN, RTLD_LAZY);
            if (vulkan_module)
                vulkan_vkGetInstanceProcAddr = (PFN_vkGetInstanceProcAddr)dlsym(vulkan_module, "vkGetInstanceProcAddr");
        }
#endif"""
if "kcd2_get_vk_instance_proc_addr" not in s2 and old2b in s2:
    s2 = s2.replace(old2b, new2b, 1)
    print("Patched d3d12core/main.c (custom Vulkan loader hook)")
elif "RTLD_NOLOAD" not in s2 and 'dlsym(RTLD_DEFAULT, "kcd2_get_vk_instance_proc_addr")' in s2:
    s2 = s2.replace(
        '(PFN_vkGetInstanceProcAddr (*)(void))dlsym(RTLD_DEFAULT, "kcd2_get_vk_instance_proc_addr");',
        '(PFN_vkGetInstanceProcAddr (*)(void))dlsym(RTLD_DEFAULT, "kcd2_get_vk_instance_proc_addr");\n#ifdef __ANDROID__\n            if (!custom_loader) { void *mh = dlopen("libmain.so", RTLD_NOLOAD | RTLD_LAZY); if (mh) custom_loader = (PFN_vkGetInstanceProcAddr (*)(void))dlsym(mh, "kcd2_get_vk_instance_proc_addr"); }\n#endif',
        1,
    )
    print("Patched d3d12core/main.c (+Android RTLD_NOLOAD libmain.so)")
open(f2, "w", encoding="utf-8").write(s2)

# 3. Win64 runtime sync handle bridge (so ID3D12Fence::SetEventOnCompletion and swapchain latency waitables
#    work natively with Win32 CreateEvent / CreateSemaphore / WaitForSingleObject handles)
f3 = os.path.join(VKD3D, "include", "private", "vkd3d_native_sync_handle.h")
s3 = open(f3, "r", encoding="utf-8").read()
if "RTLD_NOLOAD" not in s3:
    patched_h = r'''/*
 * Win64-compatible native sync handle bridge for vkd3d-proton (Linux & Android).
 * Bridges Win32 Event/Semaphore HANDLEs directly to the host Win64 runtime's k32_sync.c.
 */
#ifndef __VKD3D_NATIVE_SYNC_HANDLE_H
#define __VKD3D_NATIVE_SYNC_HANDLE_H

#include <dlfcn.h>
#include <stdint.h>

enum vkd3d_native_sync_handle_type
{
    VKD3D_NATIVE_SYNC_HANDLE_TYPE_NONE = 0,
    VKD3D_NATIVE_SYNC_HANDLE_TYPE_EVENT = 1,
    VKD3D_NATIVE_SYNC_HANDLE_TYPE_SEMAPHORE = 2,
};

typedef struct { union { uint64_t handle; int fd; }; enum vkd3d_native_sync_handle_type type; } vkd3d_native_sync_handle;

typedef uint64_t (*kcd2_sync_create_fn)(uint32_t initial, int type);
typedef void     (*kcd2_sync_destroy_fn)(uint64_t h);
typedef int      (*kcd2_sync_release_fn)(uint64_t h, int type, uint32_t count);
typedef int      (*kcd2_sync_acquire_fn)(uint64_t h, int type, uint32_t timeout_ms);

static inline void kcd2_sync_resolve(kcd2_sync_create_fn *cr, kcd2_sync_destroy_fn *ds,
        kcd2_sync_release_fn *rl, kcd2_sync_acquire_fn *aq)
{
    static int inited = 0;
    static kcd2_sync_create_fn  p_cr;
    static kcd2_sync_destroy_fn p_ds;
    static kcd2_sync_release_fn p_rl;
    static kcd2_sync_acquire_fn p_aq;
    if (!inited)
    {
        void *scope = RTLD_DEFAULT;
        p_cr = (kcd2_sync_create_fn)dlsym(scope, "kcd2_vkd3d_sync_create");
#ifdef __ANDROID__
        if (!p_cr)
        {
            void *mh = dlopen("libmain.so", RTLD_NOLOAD | RTLD_LAZY);
            if (!mh) mh = dlopen("libmain.so", RTLD_LAZY);
            if (mh)
            {
                scope = mh;
                p_cr = (kcd2_sync_create_fn)dlsym(scope, "kcd2_vkd3d_sync_create");
            }
        }
#endif
        p_ds = (kcd2_sync_destroy_fn)dlsym(scope, "kcd2_vkd3d_sync_destroy");
        p_rl = (kcd2_sync_release_fn)dlsym(scope, "kcd2_vkd3d_sync_release");
        p_aq = (kcd2_sync_acquire_fn)dlsym(scope, "kcd2_vkd3d_sync_acquire");
        if (p_cr) inited = 1;
    }
    if (cr) *cr = p_cr;
    if (ds) *ds = p_ds;
    if (rl) *rl = p_rl;
    if (aq) *aq = p_aq;
}

static inline bool vkd3d_native_sync_handle_eq(vkd3d_native_sync_handle a, vkd3d_native_sync_handle b)
{
    return a.handle == b.handle;
}

static inline vkd3d_native_sync_handle vkd3d_native_sync_handle_wrap(HANDLE os_handle,
        enum vkd3d_native_sync_handle_type type)
{
    vkd3d_native_sync_handle h;
    h.handle = (uint64_t)(uintptr_t)os_handle;
    h.type = h.handle ? type : VKD3D_NATIVE_SYNC_HANDLE_TYPE_NONE;
    return h;
}

static inline int vkd3d_native_sync_handle_release(vkd3d_native_sync_handle handle, UINT count)
{
    kcd2_sync_release_fn fn = NULL;
    if (handle.type == VKD3D_NATIVE_SYNC_HANDLE_TYPE_NONE || !handle.handle)
        return -1;
    kcd2_sync_resolve(NULL, NULL, &fn, NULL);
    return fn ? fn(handle.handle, (int)handle.type, count) : 0;
}

static inline HRESULT vkd3d_native_sync_handle_signal(vkd3d_native_sync_handle handle)
{
    return vkd3d_native_sync_handle_release(handle, 1) >= 0 ? S_OK : E_FAIL;
}

static inline bool vkd3d_native_sync_handle_acquire(vkd3d_native_sync_handle handle)
{
    kcd2_sync_acquire_fn fn = NULL;
    if (handle.type == VKD3D_NATIVE_SYNC_HANDLE_TYPE_NONE || !handle.handle)
        return false;
    kcd2_sync_resolve(NULL, NULL, NULL, &fn);
    return fn ? (fn(handle.handle, (int)handle.type, 0xFFFFFFFFu) != 0) : true;
}

static inline bool vkd3d_native_sync_handle_acquire_timeout(vkd3d_native_sync_handle handle,
        unsigned int mills)
{
    kcd2_sync_acquire_fn fn = NULL;
    if (handle.type == VKD3D_NATIVE_SYNC_HANDLE_TYPE_NONE || !handle.handle)
        return false;
    kcd2_sync_resolve(NULL, NULL, NULL, &fn);
    return fn ? (fn(handle.handle, (int)handle.type, mills) != 0) : true;
}

static inline bool vkd3d_native_sync_handle_is_valid(vkd3d_native_sync_handle handle)
{
    return handle.type != VKD3D_NATIVE_SYNC_HANDLE_TYPE_NONE && handle.handle != 0;
}

static inline HRESULT vkd3d_native_sync_handle_create(UINT initial,
        enum vkd3d_native_sync_handle_type type,
        vkd3d_native_sync_handle *handle)
{
    kcd2_sync_create_fn fn = NULL;
    kcd2_sync_resolve(&fn, NULL, NULL, NULL);
    if (!fn)
    {
        handle->handle = 0;
        handle->type = VKD3D_NATIVE_SYNC_HANDLE_TYPE_NONE;
        return E_OUTOFMEMORY;
    }
    handle->handle = fn(initial, (int)type);
    handle->type = handle->handle ? type : VKD3D_NATIVE_SYNC_HANDLE_TYPE_NONE;
    return handle->handle ? S_OK : E_OUTOFMEMORY;
}

static inline void vkd3d_native_sync_handle_destroy(vkd3d_native_sync_handle handle)
{
    kcd2_sync_destroy_fn fn = NULL;
    if (handle.type == VKD3D_NATIVE_SYNC_HANDLE_TYPE_NONE || !handle.handle)
        return;
    kcd2_sync_resolve(NULL, &fn, NULL, NULL);
    if (fn) fn(handle.handle);
}

#endif
'''
    open(f3, "w", encoding="utf-8").write(patched_h)
    print("Patched vkd3d_native_sync_handle.h (Win64 k32_sync bridge)")

# 4. swapchain.c GetFrameLatencyEvent returns the Win64 runtime semaphore handle directly
f4 = os.path.join(VKD3D, "libs", "vkd3d", "swapchain.c")
s4 = open(f4, "r", encoding="utf-8").read()
old4 = """#else
    /* Ensure that we don't return fd 0 which would confuse the caller. */
    fd = dup(swapchain->frame_latency_event.fd);
    if (fd == 0)
    {
        fd = dup(fd);
        close(fd);
    }

    duplicated_handle = fd >= 0 ? (HANDLE)(intptr_t)fd : NULL;
#endif"""
new4 = """#else
    (void)fd;
    duplicated_handle = (HANDLE)(uintptr_t)swapchain->frame_latency_event.handle;
#endif"""
if old4 in s4:
    s4 = s4.replace(old4, new4, 1)
    open(f4, "w", encoding="utf-8").write(s4)
    print("Patched swapchain.c (GetFrameLatencyEvent Win64 handle)")

# 5. Guard vkWaitForPresentKHR / vkWaitForPresent2KHR against NULL device procs
# (e.g. headless/Android surfaces or drivers exposing the feature struct without proc).
s4 = open(f4, "r", encoding="utf-8").read()
old5a = """    chain->present.wait2 = id2_caps.presentId2Supported && wait2_caps.presentWait2Supported;
    chain->present.timing = chain->present.wait2 && present_timing_caps.presentTimingSupported &&
            (present_timing_caps.presentStageQueries & useful_present_stages);
    chain->present.timing_relative = chain->present.timing && present_timing_caps.presentAtRelativeTimeSupported;
    chain->present.timing_absolute = chain->present.timing && present_timing_caps.presentAtAbsoluteTimeSupported;

    chain->present.wait =
            chain->queue->device->device_info.present_wait_features.presentWait ||
            chain->present.wait2;"""
new5a = """    chain->present.wait2 = id2_caps.presentId2Supported && wait2_caps.presentWait2Supported &&
            device->vk_procs.vkWaitForPresent2KHR != NULL;
    chain->present.timing = chain->present.wait2 && present_timing_caps.presentTimingSupported &&
            (present_timing_caps.presentStageQueries & useful_present_stages);
    chain->present.timing_relative = chain->present.timing && present_timing_caps.presentAtRelativeTimeSupported;
    chain->present.timing_absolute = chain->present.timing && present_timing_caps.presentAtAbsoluteTimeSupported;

    chain->present.wait =
            (chain->queue->device->device_info.present_wait_features.presentWait &&
             device->vk_procs.vkWaitForPresentKHR != NULL) ||
            chain->present.wait2;
    if (getenv("VKD3D_DISABLE_PRESENT_WAIT"))
    {
        chain->present.wait2 = false;
        chain->present.wait = false;
        chain->present.timing = false;
        chain->present.timing_relative = false;
        chain->present.timing_absolute = false;
    }"""
old5a_prev = """    chain->present.wait =
            (chain->queue->device->device_info.present_wait_features.presentWait &&
             device->vk_procs.vkWaitForPresentKHR != NULL) ||
            chain->present.wait2;"""
new5a_env = """    chain->present.wait =
            (chain->queue->device->device_info.present_wait_features.presentWait &&
             device->vk_procs.vkWaitForPresentKHR != NULL) ||
            chain->present.wait2;
    if (getenv("VKD3D_DISABLE_PRESENT_WAIT"))
    {
        chain->present.wait2 = false;
        chain->present.wait = false;
        chain->present.timing = false;
        chain->present.timing_relative = false;
        chain->present.timing_absolute = false;
    }"""
old5b = """                if (chain->present.wait2)
                {
                    VkPresentWait2InfoKHR wait_info;
                    memset(&wait_info, 0, sizeof(wait_info));
                    wait_info.sType = VK_STRUCTURE_TYPE_PRESENT_WAIT_2_INFO_KHR;
                    wait_info.presentId = entry.id;
                    wait_info.timeout = UINT64_MAX;
                    VK_CALL(vkWaitForPresent2KHR(chain->queue->device->vk_device, chain->present.vk_swapchain,
                            &wait_info));
                }
                else
                {
                    VK_CALL(vkWaitForPresentKHR(chain->queue->device->vk_device, chain->present.vk_swapchain,
                            entry.id, UINT64_MAX));
                }"""
new5b = """                if (chain->present.wait2 && vk_procs->vkWaitForPresent2KHR)
                {
                    VkPresentWait2InfoKHR wait_info;
                    memset(&wait_info, 0, sizeof(wait_info));
                    wait_info.sType = VK_STRUCTURE_TYPE_PRESENT_WAIT_2_INFO_KHR;
                    wait_info.presentId = entry.id;
                    wait_info.timeout = UINT64_MAX;
                    VK_CALL(vkWaitForPresent2KHR(chain->queue->device->vk_device, chain->present.vk_swapchain,
                            &wait_info));
                }
                else if (vk_procs->vkWaitForPresentKHR)
                {
                    VK_CALL(vkWaitForPresentKHR(chain->queue->device->vk_device, chain->present.vk_swapchain,
                            entry.id, UINT64_MAX));
                }"""
changed5 = False
if old5a in s4:
    s4 = s4.replace(old5a, new5a, 1)
    changed5 = True
elif old5a_prev in s4 and "VKD3D_DISABLE_PRESENT_WAIT" not in s4:
    s4 = s4.replace(old5a_prev, new5a_env, 1)
    changed5 = True
if old5b in s4:
    s4 = s4.replace(old5b, new5b, 1)
    changed5 = True
if changed5:
    open(f4, "w", encoding="utf-8").write(s4)
    print("Patched swapchain.c (NULL-safe vkWaitForPresentKHR/2)")

# 6. Android mobile GPU compat: stock Qualcomm Adreno 8xx / Mali Vulkan 1.3 drivers expose
#    64-byte texel buffer alignment without singleTexelAlignment; warn instead of failing device creation.
f6 = os.path.join(VKD3D, "libs", "vkd3d", "device.c")
s6 = open(f6, "r", encoding="utf-8").read()
old6 = """    if (!single_storage_texel || !single_uniform_texel)
    {
        ERR("Lacking support for single texel alignment.\\n");
        return E_INVALIDARG;
    }"""
new6 = """    if (!single_storage_texel || !single_uniform_texel)
    {
#ifdef __ANDROID__
        WARN("Lacking support for single texel alignment (continuing on Android mobile GPU).\\n");
#else
        ERR("Lacking support for single texel alignment.\\n");
        return E_INVALIDARG;
#endif
    }"""
if "continuing on Android mobile GPU" not in s6 and old6 in s6:
    s6 = s6.replace(old6, new6, 1)
    open(f6, "w", encoding="utf-8").write(s6)
    print("Patched device.c (Android mobile GPU single-texel alignment compat)")

# 7. Android mobile GPU compat: make optional D3D12 meta compute pipelines (DirectStorage GDeflate,
#    Sampler Feedback, Work Graphs, Multi-Dispatch Indirect) non-fatal if mobile shader compiler rejects them,
#    and log which meta compute pipeline fails.
f7 = os.path.join(VKD3D, "libs", "vkd3d", "meta.c")
s7 = open(f7, "r", encoding="utf-8").read()
old7a = """    vr = VK_CALL(vkCreateComputePipelines(device->vk_device, VK_NULL_HANDLE, 1, &pipeline_info, NULL, pipeline));
    vkd3d_queue_timeline_trace_complete_pso_compile(&device->queue_timeline_trace, cookie, 0, "META COMP");"""
new7a = """    vr = VK_CALL(vkCreateComputePipelines(device->vk_device, VK_NULL_HANDLE, 1, &pipeline_info, NULL, pipeline));
    if (vr < 0)
        WARN("vkd3d_meta_create_compute_pipeline failed (code_size=%zu, vr=%d)\\n", code_size, vr);
    vkd3d_queue_timeline_trace_complete_pso_compile(&device->queue_timeline_trace, cookie, 0, "META COMP");"""
old7b = """    if (FAILED(hr = vkd3d_multi_dispatch_indirect_ops_init(&meta_ops->multi_dispatch_indirect, device)))
        goto fail_multi_dispatch_indirect_ops;

    if (FAILED(hr = vkd3d_dstorage_ops_init(&meta_ops->dstorage, device)))
        goto fail_dstorage_ops;

    if (d3d12_device_use_descriptor_heap(device))
        if (FAILED(hr = vkd3d_sampler_feedback_ops_init(&meta_ops->sampler_feedback_heap, device, true)))
            goto fail_sampler_feedback_heap;

    if (FAILED(hr = vkd3d_sampler_feedback_ops_init(&meta_ops->sampler_feedback_legacy, device, false)))
        goto fail_sampler_feedback_legacy;

    if (FAILED(hr = vkd3d_workgraph_ops_init(&meta_ops->workgraph, device)))
        goto fail_workgraphs;"""
new7b = """#ifdef __ANDROID__
    if (FAILED(hr = vkd3d_multi_dispatch_indirect_ops_init(&meta_ops->multi_dispatch_indirect, device)))
    {
        WARN("Optional meta_ops multi_dispatch_indirect failed (hr=%#x), continuing on Android.\\n", hr);
        vkd3d_multi_dispatch_indirect_ops_cleanup(&meta_ops->multi_dispatch_indirect, device);
        memset(&meta_ops->multi_dispatch_indirect, 0, sizeof(meta_ops->multi_dispatch_indirect));
    }

    if (FAILED(hr = vkd3d_dstorage_ops_init(&meta_ops->dstorage, device)))
    {
        WARN("Optional meta_ops dstorage failed (hr=%#x), continuing on Android.\\n", hr);
        vkd3d_dstorage_ops_cleanup(&meta_ops->dstorage, device);
        memset(&meta_ops->dstorage, 0, sizeof(meta_ops->dstorage));
    }

    if (d3d12_device_use_descriptor_heap(device))
        if (FAILED(hr = vkd3d_sampler_feedback_ops_init(&meta_ops->sampler_feedback_heap, device, true)))
        {
            WARN("Optional meta_ops sampler_feedback_heap failed (hr=%#x), continuing on Android.\\n", hr);
            vkd3d_sampler_feedback_ops_cleanup(&meta_ops->sampler_feedback_heap, device);
            memset(&meta_ops->sampler_feedback_heap, 0, sizeof(meta_ops->sampler_feedback_heap));
        }

    if (FAILED(hr = vkd3d_sampler_feedback_ops_init(&meta_ops->sampler_feedback_legacy, device, false)))
    {
        WARN("Optional meta_ops sampler_feedback_legacy failed (hr=%#x), continuing on Android.\\n", hr);
        vkd3d_sampler_feedback_ops_cleanup(&meta_ops->sampler_feedback_legacy, device);
        memset(&meta_ops->sampler_feedback_legacy, 0, sizeof(meta_ops->sampler_feedback_legacy));
    }

    if (FAILED(hr = vkd3d_workgraph_ops_init(&meta_ops->workgraph, device)))
    {
        WARN("Optional meta_ops workgraph failed (hr=%#x), continuing on Android.\\n", hr);
        vkd3d_workgraph_ops_cleanup(&meta_ops->workgraph, device);
        memset(&meta_ops->workgraph, 0, sizeof(meta_ops->workgraph));
    }
#else
    if (FAILED(hr = vkd3d_multi_dispatch_indirect_ops_init(&meta_ops->multi_dispatch_indirect, device)))
        goto fail_multi_dispatch_indirect_ops;

    if (FAILED(hr = vkd3d_dstorage_ops_init(&meta_ops->dstorage, device)))
        goto fail_dstorage_ops;

    if (d3d12_device_use_descriptor_heap(device))
        if (FAILED(hr = vkd3d_sampler_feedback_ops_init(&meta_ops->sampler_feedback_heap, device, true)))
            goto fail_sampler_feedback_heap;

    if (FAILED(hr = vkd3d_sampler_feedback_ops_init(&meta_ops->sampler_feedback_legacy, device, false)))
        goto fail_sampler_feedback_legacy;

    if (FAILED(hr = vkd3d_workgraph_ops_init(&meta_ops->workgraph, device)))
        goto fail_workgraphs;
#endif"""
changed7 = False
if "vkd3d_meta_create_compute_pipeline failed" not in s7 and old7a in s7:
    s7 = s7.replace(old7a, new7a, 1)
    changed7 = True
if "Optional meta_ops dstorage failed" not in s7 and old7b in s7:
    s7 = s7.replace(old7b, new7b, 1)
    changed7 = True
if changed7:
    open(f7, "w", encoding="utf-8").write(s7)
    print("Patched meta.c (Android non-fatal optional meta compute pipelines)")

# 8. Android Bionic/Scudo aligned_alloc rejects alignments > 64 KiB (vkd3d-proton descriptor heaps
#    require power-of-2 alignments up to 32 MiB for CPU VA bit-packing). Use trimmed anonymous mmap.
f8h = os.path.join(VKD3D, "include", "private", "vkd3d_memory.h")
s8h = open(f8h, "r", encoding="utf-8").read()
old8h = """static inline void *vkd3d_malloc_aligned(size_t size, size_t alignment)
{
#ifdef _WIN32
    return _aligned_malloc(size, alignment);
#else
    return aligned_alloc(alignment, align(size, alignment));
#endif
}

static inline void vkd3d_free_aligned(void *ptr)
{
#ifdef _WIN32
    _aligned_free(ptr);
#else
    free(ptr);
#endif
}"""
new8h = """#ifdef __ANDROID__
void *vkd3d_android_malloc_aligned(size_t size, size_t alignment);
void vkd3d_android_free_aligned(void *ptr);
#endif

static inline void *vkd3d_malloc_aligned(size_t size, size_t alignment)
{
#ifdef _WIN32
    return _aligned_malloc(size, alignment);
#elif defined(__ANDROID__)
    return vkd3d_android_malloc_aligned(size, alignment);
#else
    return aligned_alloc(alignment, align(size, alignment));
#endif
}

static inline void vkd3d_free_aligned(void *ptr)
{
#ifdef _WIN32
    _aligned_free(ptr);
#elif defined(__ANDROID__)
    vkd3d_android_free_aligned(ptr);
#else
    free(ptr);
#endif
}"""
if "vkd3d_android_malloc_aligned" not in s8h and old8h in s8h:
    s8h = s8h.replace(old8h, new8h, 1)
    open(f8h, "w", encoding="utf-8").write(s8h)
    print("Patched vkd3d_memory.h (Android large-alignment mmap allocator)")

f8c = os.path.join(VKD3D, "libs", "vkd3d-common", "memory.c")
s8c = open(f8c, "r", encoding="utf-8").read()
if "vkd3d_android_malloc_aligned" not in s8c:
    s8c += r'''
#ifdef __ANDROID__
#include <pthread.h>
#include <stdint.h>
#include <sys/mman.h>
#include <unistd.h>

#define VKD3D_ANDROID_MMAP_SLOTS 1024
static pthread_mutex_t g_vkd3d_mmap_mu = PTHREAD_MUTEX_INITIALIZER;
static struct { void *ptr; size_t len; } g_vkd3d_mmaps[VKD3D_ANDROID_MMAP_SLOTS];

void *vkd3d_android_malloc_aligned(size_t size, size_t alignment)
{
    if (size == 0) size = 1;
    if (alignment < sizeof(void *)) alignment = sizeof(void *);
    if (alignment <= 4096)
    {
        void *p = NULL;
        return posix_memalign(&p, alignment, size) == 0 ? p : NULL;
    }
    size_t page = (size_t)sysconf(_SC_PAGESIZE);
    if (page < 4096) page = 4096;
    size_t map_len = (size + page - 1) & ~(page - 1);
    size_t total = map_len + alignment;
    void *raw = mmap(NULL, total, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (raw == MAP_FAILED) return NULL;
    uintptr_t start = (uintptr_t)raw;
    uintptr_t aligned = (start + alignment - 1) & ~(alignment - 1);
    size_t prefix = (size_t)(aligned - start);
    if (prefix) munmap((void *)start, prefix);
    size_t suffix = total - prefix - map_len;
    if (suffix) munmap((void *)(aligned + map_len), suffix);
    pthread_mutex_lock(&g_vkd3d_mmap_mu);
    for (int i = 0; i < VKD3D_ANDROID_MMAP_SLOTS; i++)
    {
        if (!g_vkd3d_mmaps[i].ptr)
        {
            g_vkd3d_mmaps[i].ptr = (void *)aligned;
            g_vkd3d_mmaps[i].len = map_len;
            break;
        }
    }
    pthread_mutex_unlock(&g_vkd3d_mmap_mu);
    return (void *)aligned;
}

void vkd3d_android_free_aligned(void *ptr)
{
    if (!ptr) return;
    size_t map_len = 0;
    pthread_mutex_lock(&g_vkd3d_mmap_mu);
    for (int i = 0; i < VKD3D_ANDROID_MMAP_SLOTS; i++)
    {
        if (g_vkd3d_mmaps[i].ptr == ptr)
        {
            map_len = g_vkd3d_mmaps[i].len;
            g_vkd3d_mmaps[i].ptr = NULL;
            g_vkd3d_mmaps[i].len = 0;
            break;
        }
    }
    pthread_mutex_unlock(&g_vkd3d_mmap_mu);
    if (map_len)
        munmap(ptr, map_len);
    else
        free(ptr);
}
#endif
'''
    open(f8c, "w", encoding="utf-8").write(s8c)
    print("Patched libs/vkd3d-common/memory.c (Android large-alignment mmap allocator)")

# 9. Android WSI lifecycle:
#    (a) Recreate VkSurfaceKHR + VkSwapchainKHR cleanly when Android attaches a new ANativeWindow
#        on background->foreground resume (tracked via hp_wsi_surface_gen() in libmain.so).
#    (b) Ignore benign VK_SUBOPTIMAL_KHR on Android (IDENTITY preTransform on rotated panels),
#        preventing per-frame swapchain recreation thrashing.
s9 = open(f4, "r", encoding="utf-8").read()
changed9 = False
old9_struct = "    VkSurfaceKHR vk_surface;\n"
new9_struct = """    VkSurfaceKHR vk_surface;
#ifdef __ANDROID__
    IDXGIVkSurfaceFactory *android_surface_factory;
    uint64_t android_surface_gen;
#endif
"""
if "android_surface_factory" not in s9 and old9_struct in s9:
    s9 = s9.replace(old9_struct, new9_struct, 1)
    changed9 = True

old9_helper = "static HRESULT dxgi_vk_swap_chain_create_surface(struct dxgi_vk_swap_chain *chain, IDXGIVkSurfaceFactory *pFactory)"
new9_helper = """#ifdef __ANDROID__
#include <dlfcn.h>
static uint64_t vkd3d_android_surface_gen(void)
{
    typedef uint64_t (*gen_fn)(void);
    static gen_fn fn = NULL;
    static int looked_up = 0;
    if (!looked_up)
    {
        looked_up = 1;
        fn = (gen_fn)dlsym(RTLD_DEFAULT, "hp_wsi_surface_gen");
        if (!fn)
        {
            void *mh = dlopen("libmain.so", RTLD_NOLOAD | RTLD_LAZY);
            if (mh) fn = (gen_fn)dlsym(mh, "hp_wsi_surface_gen");
        }
    }
    return fn ? fn() : 0;
}
#endif

static HRESULT dxgi_vk_swap_chain_create_surface(struct dxgi_vk_swap_chain *chain, IDXGIVkSurfaceFactory *pFactory)"""
if "vkd3d_android_surface_gen" not in s9 and old9_helper in s9:
    s9 = s9.replace(old9_helper, new9_helper, 1)
    changed9 = True

old9_create = "    pthread_mutex_init(&chain->properties.lock, NULL);\n    pthread_mutex_init(&chain->timing.lock, NULL);\n    return S_OK;"
new9_create = """#ifdef __ANDROID__
    chain->android_surface_factory = pFactory;
    if (pFactory)
        IDXGIVkSurfaceFactory_AddRef(pFactory);
    chain->android_surface_gen = vkd3d_android_surface_gen();
#endif
    pthread_mutex_init(&chain->properties.lock, NULL);
    pthread_mutex_init(&chain->timing.lock, NULL);
    return S_OK;"""
if "chain->android_surface_factory = pFactory;" not in s9 and old9_create in s9:
    s9 = s9.replace(old9_create, new9_create, 1)
    changed9 = True

old9_cleanup = """    VK_CALL(vkDestroySurfaceKHR(chain->queue->device->vkd3d_instance->vk_instance,
            chain->vk_surface, NULL));"""
new9_cleanup = """    if (chain->vk_surface)
        VK_CALL(vkDestroySurfaceKHR(chain->queue->device->vkd3d_instance->vk_instance,
                chain->vk_surface, NULL));
#ifdef __ANDROID__
    if (chain->android_surface_factory)
    {
        IDXGIVkSurfaceFactory_Release(chain->android_surface_factory);
        chain->android_surface_factory = NULL;
    }
#endif"""
if "IDXGIVkSurfaceFactory_Release(chain->android_surface_factory)" not in s9 and old9_cleanup in s9:
    s9 = s9.replace(old9_cleanup, new9_cleanup, 1)
    changed9 = True

old9_recreate = """static void dxgi_vk_swap_chain_present_recreate_swapchain_if_required(struct dxgi_vk_swap_chain *chain)
{
    if (!chain->present.vk_swapchain || chain->present.force_swapchain_recreation)
        dxgi_vk_swap_chain_recreate_swapchain_in_present_task(chain);
}"""
new9_recreate = """static void dxgi_vk_swap_chain_present_recreate_swapchain_if_required(struct dxgi_vk_swap_chain *chain)
{
#ifdef __ANDROID__
    uint64_t cur_gen = vkd3d_android_surface_gen();
    if (cur_gen != chain->android_surface_gen && chain->android_surface_factory)
    {
        const struct vkd3d_vk_device_procs *vk_procs = &chain->queue->device->vk_procs;
        struct d3d12_device *device = chain->queue->device;
        VkSurfaceKHR new_surf = VK_NULL_HANDLE;
        dxgi_vk_swap_chain_destroy_swapchain_in_present_task(chain);
        if (chain->vk_surface)
        {
            VK_CALL(vkDestroySurfaceKHR(device->vkd3d_instance->vk_instance, chain->vk_surface, NULL));
            chain->vk_surface = VK_NULL_HANDLE;
        }
        VkResult vr = IDXGIVkSurfaceFactory_CreateSurface(chain->android_surface_factory,
                device->vkd3d_instance->vk_instance, device->vk_physical_device, &new_surf);
        if (vr == VK_SUCCESS && new_surf != VK_NULL_HANDLE)
        {
            chain->vk_surface = new_surf;
            chain->android_surface_gen = cur_gen;
            chain->present.is_surface_lost = false;
            chain->present.force_swapchain_recreation = true;
            INFO("Android WSI: recreated VkSurfaceKHR after resume (gen=%llu).\\n", (unsigned long long)cur_gen);
        }
        else
        {
            chain->present.is_surface_lost = true;
            return;
        }
    }
#endif
    if (!chain->present.vk_swapchain || chain->present.force_swapchain_recreation)
        dxgi_vk_swap_chain_recreate_swapchain_in_present_task(chain);
}"""
if "Android WSI: recreated VkSurfaceKHR after resume" not in s9 and old9_recreate in s9:
    s9 = s9.replace(old9_recreate, new9_recreate, 1)
    changed9 = True

old9_subopt = """    if (vr == VK_SUBOPTIMAL_KHR || vr < 0)
        chain->present.force_swapchain_recreation = true;"""
new9_subopt = """#ifdef __ANDROID__
    if (vr < 0)
        chain->present.force_swapchain_recreation = true;
#else
    if (vr == VK_SUBOPTIMAL_KHR || vr < 0)
        chain->present.force_swapchain_recreation = true;
#endif"""
if old9_subopt in s9:
    s9 = s9.replace(old9_subopt, new9_subopt)
    changed9 = True

if changed9:
    open(f4, "w", encoding="utf-8").write(s9)
    print("Patched swapchain.c (Android WSI resume VkSurfaceKHR recreation + ignore VK_SUBOPTIMAL_KHR)")
