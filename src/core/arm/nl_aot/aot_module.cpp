// Copyright 2026 Samus Returns port
// Licensed under GPLv2 or any later version
// Refer to the license.txt file included.

// Compiled with the generated code: the registry as one Module. A library built from the
// player's dump (NL_AOT_SHARED, tools/nl/recomp/build_module.py) exports it; a recompiled
// build links it in. NL_AOT_RUNTIME_SHA256 is the hash of aot_runtime.h (see aot_generated.h).

#include "aot_generated.h"

#ifndef NL_AOT_RUNTIME_SHA256
#error "NL_AOT_RUNTIME_SHA256 must be defined (the SHA-256 of aot_runtime.h)"
#endif

#if defined(NL_AOT_SHARED) && defined(_WIN32)
#define NL_AOT_EXPORT __declspec(dllexport)
#elif defined(NL_AOT_SHARED)
#define NL_AOT_EXPORT __attribute__((visibility("default")))
#else
#define NL_AOT_EXPORT
#endif

extern "C" NL_AOT_EXPORT const NlAot::Module* nl_aot_module() {
    // Filled on each call rather than initialized once: no guard variable, so the library
    // needs nothing from the C++ runtime.
    static NlAot::Module module;
    module = NlAot::Module{
        NlAot::kModuleVersion,
        static_cast<NlAot::u32>(sizeof(NlAot::Ctx)),
        NL_AOT_RUNTIME_SHA256,
        NlAot::kShards,
        NlAot::kShardCount,
        NlAot::kCodeSha256,
        NlAot::kTextBase,
        NlAot::kTextSize,
        NlAot::kPatchable,
        NlAot::kPatchableCount,
    };
    return &module;
}

#ifdef NL_AOT_SHARED
// Not part of Module, so libraries built before it still load: 3dnewland looks this up when a game mod changes
// the code, and asks for a rebuild without it. (A recompiled build links code generated earlier, without spans.)
extern "C" NL_AOT_EXPORT const NlAot::RegionSpan* nl_aot_region_spans(NlAot::u32* count) {
    *count = NlAot::kRegionSpanCount;
    return NlAot::kRegionSpans;
}
#endif
