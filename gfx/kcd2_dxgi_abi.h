// gfx/kcd2_dxgi_abi.h - Exact public Microsoft DXGI 1.6 COM ABI vtable declarations (clean-room).
// Ensures 100% binary-exact slot indices for Unreal Engine 5 Win64 DXGI 1.6 calls.
#pragma once
#include <cstdint>
#include <vkd3d_windows.h>
#include <vkd3d_dxgiformat.h>
#include <vkd3d_dxgitype.h>

#ifndef KCD2_DXGI_EXTRA_TYPES
#define KCD2_DXGI_EXTRA_TYPES
typedef void *HMONITOR;
typedef union KCD2_LARGE_INTEGER { int64_t QuadPart; } KCD2_LARGE_INTEGER;
#endif

namespace kcd2dxgi {

struct RATIONAL { UINT Numerator; UINT Denominator; };
struct MODE_DESC {
    UINT Width, Height;
    RATIONAL RefreshRate;
    DXGI_FORMAT Format;
    UINT ScanlineOrdering;
    UINT Scaling;
};
struct MODE_DESC1 {
    UINT Width, Height;
    RATIONAL RefreshRate;
    DXGI_FORMAT Format;
    UINT ScanlineOrdering;
    UINT Scaling;
    BOOL Stereo;
};
struct ADAPTER_DESC {
    uint16_t Description[128];
    UINT VendorId, DeviceId, SubSysId, Revision;
    SIZE_T DedicatedVideoMemory, DedicatedSystemMemory, SharedSystemMemory;
    LUID AdapterLuid;
};
struct ADAPTER_DESC1 {
    uint16_t Description[128];
    UINT VendorId, DeviceId, SubSysId, Revision;
    SIZE_T DedicatedVideoMemory, DedicatedSystemMemory, SharedSystemMemory;
    LUID AdapterLuid;
    UINT Flags;
};
struct ADAPTER_DESC2 {
    uint16_t Description[128];
    UINT VendorId, DeviceId, SubSysId, Revision;
    SIZE_T DedicatedVideoMemory, DedicatedSystemMemory, SharedSystemMemory;
    LUID AdapterLuid;
    UINT Flags;
    UINT GraphicsPreemptionGranularity;
    UINT ComputePreemptionGranularity;
};
struct ADAPTER_DESC3 {
    uint16_t Description[128];
    UINT VendorId, DeviceId, SubSysId, Revision;
    SIZE_T DedicatedVideoMemory, DedicatedSystemMemory, SharedSystemMemory;
    LUID AdapterLuid;
    UINT Flags;
    UINT GraphicsPreemptionGranularity;
    UINT ComputePreemptionGranularity;
};
struct OUTPUT_DESC {
    uint16_t DeviceName[32];
    RECT DesktopCoordinates;
    BOOL AttachedToDesktop;
    UINT Rotation;
    HMONITOR Monitor;
};
struct OUTPUT_DESC1 {
    uint16_t DeviceName[32];
    RECT DesktopCoordinates;
    BOOL AttachedToDesktop;
    UINT Rotation;
    HMONITOR Monitor;
    UINT BitsPerColor;
    UINT ColorSpace;
    float RedPrimary[2];
    float GreenPrimary[2];
    float BluePrimary[2];
    float WhitePoint[2];
    float MinLuminance;
    float MaxLuminance;
    float MaxFullFrameLuminance;
};
struct SWAP_CHAIN_DESC {
    MODE_DESC BufferDesc;
    DXGI_SAMPLE_DESC SampleDesc;
    UINT BufferUsage;
    UINT BufferCount;
    HWND OutputWindow;
    BOOL Windowed;
    UINT SwapEffect;
    UINT Flags;
};
struct SWAP_CHAIN_DESC1 {
    UINT Width, Height;
    DXGI_FORMAT Format;
    BOOL Stereo;
    DXGI_SAMPLE_DESC SampleDesc;
    UINT BufferUsage;
    UINT BufferCount;
    UINT Scaling;
    UINT SwapEffect;
    UINT AlphaMode;
    UINT Flags;
};
struct SWAP_CHAIN_FULLSCREEN_DESC {
    RATIONAL RefreshRate;
    UINT ScanlineOrdering;
    UINT Scaling;
    BOOL Windowed;
};
struct QUERY_VIDEO_MEMORY_INFO {
    UINT64 Budget;
    UINT64 CurrentUsage;
    UINT64 AvailableForReservation;
    UINT64 CurrentReservation;
};

struct IObject : public IUnknown {
    virtual HRESULT STDMETHODCALLTYPE SetPrivateData(REFGUID, UINT, const void *) = 0;       // slot 3
    virtual HRESULT STDMETHODCALLTYPE SetPrivateDataInterface(REFGUID, const IUnknown *) = 0;// slot 4
    virtual HRESULT STDMETHODCALLTYPE GetPrivateData(REFGUID, UINT *, void *) = 0;           // slot 5
    virtual HRESULT STDMETHODCALLTYPE GetParent(REFIID, void **) = 0;                        // slot 6
};

struct IDeviceSubObject : public IObject {
    virtual HRESULT STDMETHODCALLTYPE GetDevice(REFIID, void **) = 0;                        // slot 7
};

struct IOutput6 : public IObject {
    // IDXGIOutput (slots 7..18)
    virtual HRESULT STDMETHODCALLTYPE GetDesc(OUTPUT_DESC *) = 0;                            // 7
    virtual HRESULT STDMETHODCALLTYPE GetDisplayModeList(DXGI_FORMAT, UINT, UINT *, MODE_DESC *) = 0; // 8
    virtual HRESULT STDMETHODCALLTYPE FindClosestMatchingMode(const MODE_DESC *, MODE_DESC *, IUnknown *) = 0; // 9
    virtual HRESULT STDMETHODCALLTYPE WaitForVBlank() = 0;                                   // 10
    virtual HRESULT STDMETHODCALLTYPE TakeOwnership(IUnknown *, BOOL) = 0;                   // 11
    virtual void    STDMETHODCALLTYPE ReleaseOwnership() = 0;                                // 12
    virtual HRESULT STDMETHODCALLTYPE GetGammaControlCapabilities(void *) = 0;               // 13
    virtual HRESULT STDMETHODCALLTYPE SetGammaControl(const void *) = 0;                     // 14
    virtual HRESULT STDMETHODCALLTYPE GetGammaControl(void *) = 0;                           // 15
    virtual HRESULT STDMETHODCALLTYPE SetDisplaySurface(void *) = 0;                         // 16
    virtual HRESULT STDMETHODCALLTYPE GetDisplaySurfaceData(void *) = 0;                     // 17
    virtual HRESULT STDMETHODCALLTYPE GetFrameStatistics(void *) = 0;                        // 18
    // IDXGIOutput1 (slots 19..22)
    virtual HRESULT STDMETHODCALLTYPE GetDisplayModeList1(DXGI_FORMAT, UINT, UINT *, MODE_DESC1 *) = 0; // 19
    virtual HRESULT STDMETHODCALLTYPE FindClosestMatchingMode1(const MODE_DESC1 *, MODE_DESC1 *, IUnknown *) = 0; // 20
    virtual HRESULT STDMETHODCALLTYPE GetDisplaySurfaceData1(void *) = 0;                    // 21
    virtual HRESULT STDMETHODCALLTYPE DuplicateOutput(IUnknown *, void **) = 0;              // 22
    // IDXGIOutput2..5 (slots 23..26)
    virtual BOOL    STDMETHODCALLTYPE SupportsOverlays() = 0;                                // 23
    virtual HRESULT STDMETHODCALLTYPE CheckOverlaySupport(DXGI_FORMAT, IUnknown *, UINT *) = 0; // 24
    virtual HRESULT STDMETHODCALLTYPE CheckOverlayColorSpaceSupport(DXGI_FORMAT, UINT, IUnknown *, UINT *) = 0; // 25
    virtual HRESULT STDMETHODCALLTYPE DuplicateOutput1(IUnknown *, UINT, UINT, const DXGI_FORMAT *, void **) = 0; // 26
    // IDXGIOutput6 (slots 27..28)
    virtual HRESULT STDMETHODCALLTYPE GetDesc1(OUTPUT_DESC1 *) = 0;                          // 27
    virtual HRESULT STDMETHODCALLTYPE CheckHardwareCompositionSupport(UINT *) = 0;           // 28
};

struct IAdapter4 : public IObject {
    // IDXGIAdapter (slots 7..9)
    virtual HRESULT STDMETHODCALLTYPE EnumOutputs(UINT, void **) = 0;                        // 7
    virtual HRESULT STDMETHODCALLTYPE GetDesc(ADAPTER_DESC *) = 0;                           // 8
    virtual HRESULT STDMETHODCALLTYPE CheckInterfaceSupport(REFGUID, KCD2_LARGE_INTEGER *) = 0; // 9
    // IDXGIAdapter1 (slot 10)
    virtual HRESULT STDMETHODCALLTYPE GetDesc1(ADAPTER_DESC1 *) = 0;                         // 10
    // IDXGIAdapter2 (slot 11)
    virtual HRESULT STDMETHODCALLTYPE GetDesc2(ADAPTER_DESC2 *) = 0;                         // 11
    // IDXGIAdapter3 (slots 12..17)
    virtual HRESULT STDMETHODCALLTYPE RegisterHardwareContentProtectionTeardownStatusEvent(HANDLE, DWORD *) = 0; // 12
    virtual void    STDMETHODCALLTYPE UnregisterHardwareContentProtectionTeardownStatus(DWORD) = 0; // 13
    virtual HRESULT STDMETHODCALLTYPE QueryVideoMemoryInfo(UINT, UINT, QUERY_VIDEO_MEMORY_INFO *) = 0; // 14
    virtual HRESULT STDMETHODCALLTYPE SetVideoMemoryReservation(UINT, UINT, UINT64) = 0;     // 15
    virtual HRESULT STDMETHODCALLTYPE RegisterVideoMemoryBudgetChangeNotificationEvent(HANDLE, DWORD *) = 0; // 16
    virtual void    STDMETHODCALLTYPE UnregisterVideoMemoryBudgetChangeNotification(DWORD) = 0; // 17
    // IDXGIAdapter4 (slot 18)
    virtual HRESULT STDMETHODCALLTYPE GetDesc3(ADAPTER_DESC3 *) = 0;                         // 18
};

struct ISwapChain4 : public IDeviceSubObject {
    // IDXGISwapChain (slots 8..17)
    virtual HRESULT STDMETHODCALLTYPE Present(UINT, UINT) = 0;                               // 8
    virtual HRESULT STDMETHODCALLTYPE GetBuffer(UINT, REFIID, void **) = 0;                  // 9
    virtual HRESULT STDMETHODCALLTYPE SetFullscreenState(BOOL, void *) = 0;                  // 10
    virtual HRESULT STDMETHODCALLTYPE GetFullscreenState(BOOL *, void **) = 0;               // 11
    virtual HRESULT STDMETHODCALLTYPE GetDesc(SWAP_CHAIN_DESC *) = 0;                        // 12
    virtual HRESULT STDMETHODCALLTYPE ResizeBuffers(UINT, UINT, UINT, DXGI_FORMAT, UINT) = 0;// 13
    virtual HRESULT STDMETHODCALLTYPE ResizeTarget(const MODE_DESC *) = 0;                   // 14
    virtual HRESULT STDMETHODCALLTYPE GetContainingOutput(void **) = 0;                      // 15
    virtual HRESULT STDMETHODCALLTYPE GetFrameStatistics(void *) = 0;                        // 16
    virtual HRESULT STDMETHODCALLTYPE GetLastPresentCount(UINT *) = 0;                       // 17
    // IDXGISwapChain1 (slots 18..28)
    virtual HRESULT STDMETHODCALLTYPE GetDesc1(SWAP_CHAIN_DESC1 *) = 0;                      // 18
    virtual HRESULT STDMETHODCALLTYPE GetFullscreenDesc(SWAP_CHAIN_FULLSCREEN_DESC *) = 0;   // 19
    virtual HRESULT STDMETHODCALLTYPE GetHwnd(HWND *) = 0;                                   // 20
    virtual HRESULT STDMETHODCALLTYPE GetCoreWindow(REFIID, void **) = 0;                    // 21
    virtual HRESULT STDMETHODCALLTYPE Present1(UINT, UINT, const void *) = 0;                // 22
    virtual BOOL    STDMETHODCALLTYPE IsTemporaryMonoSupported() = 0;                        // 23
    virtual HRESULT STDMETHODCALLTYPE GetRestrictToOutput(void **) = 0;                      // 24
    virtual HRESULT STDMETHODCALLTYPE SetBackgroundColor(const void *) = 0;                  // 25
    virtual HRESULT STDMETHODCALLTYPE GetBackgroundColor(void *) = 0;                        // 26
    virtual HRESULT STDMETHODCALLTYPE SetRotation(UINT) = 0;                                 // 27
    virtual HRESULT STDMETHODCALLTYPE GetRotation(UINT *) = 0;                               // 28
    // IDXGISwapChain2 (slots 29..35)
    virtual HRESULT STDMETHODCALLTYPE SetSourceSize(UINT, UINT) = 0;                         // 29
    virtual HRESULT STDMETHODCALLTYPE GetSourceSize(UINT *, UINT *) = 0;                     // 30
    virtual HRESULT STDMETHODCALLTYPE SetMaximumFrameLatency(UINT) = 0;                      // 31
    virtual HRESULT STDMETHODCALLTYPE GetMaximumFrameLatency(UINT *) = 0;                    // 32
    virtual HANDLE  STDMETHODCALLTYPE GetFrameLatencyWaitableObject() = 0;                   // 33
    virtual HRESULT STDMETHODCALLTYPE SetMatrixTransform(const void *) = 0;                  // 34
    virtual HRESULT STDMETHODCALLTYPE GetMatrixTransform(void *) = 0;                        // 35
    // IDXGISwapChain3 (slots 36..39)
    virtual UINT    STDMETHODCALLTYPE GetCurrentBackBufferIndex() = 0;                       // 36
    virtual HRESULT STDMETHODCALLTYPE CheckColorSpaceSupport(UINT, UINT *) = 0;              // 37
    virtual HRESULT STDMETHODCALLTYPE SetColorSpace1(UINT) = 0;                              // 38
    virtual HRESULT STDMETHODCALLTYPE ResizeBuffers1(UINT, UINT, UINT, DXGI_FORMAT, UINT, const UINT *, IUnknown *const *) = 0; // 39
    // IDXGISwapChain4 (slot 40)
    virtual HRESULT STDMETHODCALLTYPE SetHDRMetaData(UINT, UINT, void *) = 0;                // 40
};

struct IFactory7 : public IObject {
    // IDXGIFactory (slots 7..11)
    virtual HRESULT STDMETHODCALLTYPE EnumAdapters(UINT, void **) = 0;                       // 7
    virtual HRESULT STDMETHODCALLTYPE MakeWindowAssociation(HWND, UINT) = 0;                 // 8
    virtual HRESULT STDMETHODCALLTYPE GetWindowAssociation(HWND *) = 0;                      // 9
    virtual HRESULT STDMETHODCALLTYPE CreateSwapChain(IUnknown *, SWAP_CHAIN_DESC *, void **) = 0; // 10
    virtual HRESULT STDMETHODCALLTYPE CreateSoftwareAdapter(HMODULE, void **) = 0;           // 11
    // IDXGIFactory1 (slots 12..13)
    virtual HRESULT STDMETHODCALLTYPE EnumAdapters1(UINT, void **) = 0;                      // 12
    virtual BOOL    STDMETHODCALLTYPE IsCurrent() = 0;                                       // 13
    // IDXGIFactory2 (slots 14..24)
    virtual BOOL    STDMETHODCALLTYPE IsWindowedStereoEnabled() = 0;                         // 14
    virtual HRESULT STDMETHODCALLTYPE CreateSwapChainForHwnd(IUnknown *, HWND, const SWAP_CHAIN_DESC1 *, const SWAP_CHAIN_FULLSCREEN_DESC *, void *, void **) = 0; // 15
    virtual HRESULT STDMETHODCALLTYPE CreateSwapChainForCoreWindow(IUnknown *, IUnknown *, const SWAP_CHAIN_DESC1 *, void *, void **) = 0; // 16
    virtual HRESULT STDMETHODCALLTYPE GetSharedResourceAdapterLuid(HANDLE, LUID *) = 0;      // 17
    virtual HRESULT STDMETHODCALLTYPE RegisterStereoStatusWindow(HWND, UINT, DWORD *) = 0;   // 18
    virtual HRESULT STDMETHODCALLTYPE RegisterStereoStatusEvent(HANDLE, DWORD *) = 0;        // 19
    virtual void    STDMETHODCALLTYPE UnregisterStereoStatus(DWORD) = 0;                     // 20
    virtual HRESULT STDMETHODCALLTYPE RegisterOcclusionStatusWindow(HWND, UINT, DWORD *) = 0;// 21
    virtual HRESULT STDMETHODCALLTYPE RegisterOcclusionStatusEvent(HANDLE, DWORD *) = 0;     // 22
    virtual void    STDMETHODCALLTYPE UnregisterOcclusionStatus(DWORD) = 0;                  // 23
    virtual HRESULT STDMETHODCALLTYPE CreateSwapChainForComposition(IUnknown *, const SWAP_CHAIN_DESC1 *, void *, void **) = 0; // 24
    // IDXGIFactory3 (slot 25)
    virtual UINT    STDMETHODCALLTYPE GetCreationFlags() = 0;                                // 25
    // IDXGIFactory4 (slots 26..27)
    virtual HRESULT STDMETHODCALLTYPE EnumAdapterByLuid(LUID, REFIID, void **) = 0;          // 26
    virtual HRESULT STDMETHODCALLTYPE EnumWarpAdapter(REFIID, void **) = 0;                  // 27
    // IDXGIFactory5 (slot 28)
    virtual HRESULT STDMETHODCALLTYPE CheckFeatureSupport(UINT, void *, UINT) = 0;           // 28
    // IDXGIFactory6 (slot 29)
    virtual HRESULT STDMETHODCALLTYPE EnumAdapterByGpuPreference(UINT, UINT, REFIID, void **) = 0; // 29
    // IDXGIFactory7 (slots 30..31)
    virtual HRESULT STDMETHODCALLTYPE RegisterAdaptersChangedEvent(HANDLE, DWORD *) = 0;     // 30
    virtual HRESULT STDMETHODCALLTYPE UnregisterAdaptersChangedEvent(DWORD) = 0;             // 31
};

} // namespace kcd2dxgi
