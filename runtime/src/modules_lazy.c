/*
 * modules_lazy.c - Clean-room module layout table for Kingdom Come: Deliverance II Lazy JIT & AOT builds.
 * Loads KingdomCome.exe, WHGame.dll, and companion Win64 DLLs from the user's PC copy.
 */
#ifdef W64_LAZY_JIT
#include "w64_gen.h"

static const uint32_t k_zero_disp = 0;

const w64_modspec_t w64_modspecs[] = {
    { "KingdomCome",  "Bin/Win64MasterMasterSteamPGO/KingdomCome.exe",  0x140000000ull, NULL, &k_zero_disp, NULL, 0 },
    { "WHGame",       "Bin/Win64MasterMasterSteamPGO/WHGame.dll",       0x180000000ull, NULL, &k_zero_disp, NULL, 0 },
    { "Quatmosphere", "Bin/Win64MasterMasterSteamPGO/Quatmosphere.dll", 0x188000000ull, NULL, &k_zero_disp, NULL, 0 },
    { "WhGdk",        "Bin/Win64MasterMasterSteamPGO/WhGdk.dll",        0x189000000ull, NULL, &k_zero_disp, NULL, 0 },
    { "fmod",         "Bin/Win64Shared/fmod.dll",                       0x190000000ull, NULL, &k_zero_disp, NULL, 0 },
    { "fmodstudio",   "Bin/Win64Shared/fmodstudio.dll",                 0x192000000ull, NULL, &k_zero_disp, NULL, 0 },
    { "bink2w64",     "Bin/Win64Shared/bink2w64.dll",                   0x194000000ull, NULL, &k_zero_disp, NULL, 0 },
    { "OpenEXR-3_2",  "Bin/Win64Shared/OpenEXR-3_2.dll",                0x196000000ull, NULL, &k_zero_disp, NULL, 0 },
    { "OpenEXRCore-3_2", "Bin/Win64Shared/OpenEXRCore-3_2.dll",         0x197000000ull, NULL, &k_zero_disp, NULL, 0 },
    { "OpenEXRUtil-3_2", "Bin/Win64Shared/OpenEXRUtil-3_2.dll",         0x198000000ull, NULL, &k_zero_disp, NULL, 0 },
    { "Iex-3_2",      "Bin/Win64Shared/Iex-3_2.dll",                    0x199000000ull, NULL, &k_zero_disp, NULL, 0 },
    { "IlmThread-3_2","Bin/Win64Shared/IlmThread-3_2.dll",              0x199400000ull, NULL, &k_zero_disp, NULL, 0 },
    { "Imath-3_2",    "Bin/Win64Shared/Imath-3_2.dll",                  0x199800000ull, NULL, &k_zero_disp, NULL, 0 },
    { "dxcompiler",   "Bin/Win64Shared/dxcompiler.dll",                 0x19A000000ull, NULL, &k_zero_disp, NULL, 0 },
    { "dxil",         "Bin/Win64Shared/dxil.dll",                       0x19E000000ull, NULL, &k_zero_disp, NULL, 0 },
    { "amd_fidelityfx_loader_dx12",   "Bin/Win64Shared/amd_fidelityfx_loader_dx12.dll",   0x1A0000000ull, NULL, &k_zero_disp, NULL, 0 },
    { "amd_fidelityfx_upscaler_dx12", "Bin/Win64Shared/amd_fidelityfx_upscaler_dx12.dll", 0x1A1000000ull, NULL, &k_zero_disp, NULL, 0 },
};

const int w64_nmodspecs = (int)(sizeof(w64_modspecs) / sizeof(w64_modspecs[0]));
#endif /* W64_LAZY_JIT */
