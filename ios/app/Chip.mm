// The graphics chip for the synthesizer (core/Gpu.h): Metal's compute, on every iPad and iPhone from 2013 on. The program is put together when it is first needed.
#import <Metal/Metal.h>
#include "../core/Gpu.h"

static std::string why(NSError *e, const char *what) { return std::string(what) + (e ? ": " + std::string(e.localizedDescription.UTF8String ?: "") : ""); }
/// Metal's names around the texts that are the same for all (core/Voices.h).
static NSString *source() {
    const char *head = "#include <metal_stdlib>\nusing namespace metal;\n#define GROUP group_\n#define ME me_\n#define WAIT threadgroup_barrier(mem_flags::mem_threadgroup);\n#define REAL(x) as_type<float>(x)\n";
    const char *in = "(device const uint *arena [[buffer(0)]], device const uint *segs [[buffer(1)]], device float *state [[buffer(2)]], device float *mixed [[buffer(3)]], uint group_ [[threadgroup_position_in_grid]], uint me_ [[thread_position_in_threadgroup]]";
    return [NSString stringWithFormat:@"%skernel void voices%s, threadgroup float *y [[threadgroup(0)]], threadgroup float *gain [[threadgroup(1)]]) {\n%s}\nkernel void sums%s) {\n%s}\n", head, in, VOICES, in, SUMS];
}
struct MetalChip : Chip {
    id<MTLDevice> device; id<MTLCommandQueue> queue; id<MTLComputePipelineState> voices, sums; id<MTLBuffer> arena, state, tables, mixed; size_t arenaSize = 0;
    std::string open() override {
        @autoreleasepool {
            device = MTLCreateSystemDefaultDevice(); if (!device) return "This device has no Metal.";
            queue = [device newCommandQueue]; NSError *e = nil; id<MTLLibrary> l = [device newLibraryWithSource:source() options:nil error:&e]; if (!l) return why(e, "Metal did not take the program");
            voices = [device newComputePipelineStateWithFunction:[l newFunctionWithName:@"voices"] error:&e]; if (!voices) return why(e, "Metal did not take the program");
            sums = [device newComputePipelineStateWithFunction:[l newFunctionWithName:@"sums"] error:&e]; if (!sums) return why(e, "Metal did not take the program");
            if (voices.maxTotalThreadsPerThreadgroup < 64 || sums.maxTotalThreadsPerThreadgroup < 64) return "This device's graphics chip is too small for it.";
            state = [device newBufferWithLength:SLOTS * 8 options:MTLResourceStorageModeShared]; if (!state) return "There is no room for the voices.";
            name = device.name.UTF8String ?: "graphics chip"; return "";
        }
    }
    int64_t most() override { int64_t n = 256 << 20; if (@available(iOS 12.0, *)) n = (int64_t)device.maxBufferLength; return std::min<int64_t>({ n, 1 << 30, (int64_t)(NSProcessInfo.processInfo.physicalMemory / 6) }) / 4 * 4; }
    std::string room(int64_t bytes) override {
        @autoreleasepool { id<MTLBuffer> b = [device newBufferWithLength:(NSUInteger)bytes options:MTLResourceStorageModeShared]; if (!b) return "There is no room for the soundfont."; if (arena) memcpy(b.contents, arena.contents, arenaSize); arena = b; arenaSize = (size_t)bytes; return ""; }
    }
    std::string put(int64_t at, const void *p, int64_t bytes) override { memcpy((char *)arena.contents + at, p, (size_t)bytes); return ""; }       // (no table is being worked out now)
    std::string run(const std::vector<std::pair<const void *, size_t>> &t, int groups, int floats, float *out) override {
        @autoreleasepool {
            size_t all = 0; for (auto &x : t) all += x.second;
            if (!tables || tables.length < all) tables = [device newBufferWithLength:all + all / 2 options:MTLResourceStorageModeShared | MTLResourceCPUCacheModeWriteCombined];
            const size_t need = (size_t)(groups + 1) * floats * 4; if (!mixed || mixed.length < need) mixed = [device newBufferWithLength:need + need / 2 options:MTLResourceStorageModeShared];
            if (!tables || !mixed) return "There is no room for the table.";
            char *to = (char *)tables.contents; for (auto &x : t) { memcpy(to, x.first, x.second); to += x.second; }
            id<MTLCommandBuffer> c = [queue commandBuffer]; id<MTLBuffer> b[] = { arena, tables, state, mixed };
            for (int pass = 0; pass < 2; pass++) {      // (one after the other: each its own encoder, so the second sees what the first wrote)
                id<MTLComputeCommandEncoder> k = [c computeCommandEncoder]; [k setComputePipelineState:pass ? sums : voices]; for (NSUInteger i = 0; i < 4; i++) [k setBuffer:b[i] offset:0 atIndex:i];
                if (!pass) { [k setThreadgroupMemoryLength:4096 atIndex:0]; [k setThreadgroupMemoryLength:2048 atIndex:1]; }
                [k dispatchThreadgroups:MTLSizeMake((NSUInteger)(pass ? (floats + 63) / 64 : groups), 1, 1) threadsPerThreadgroup:MTLSizeMake(64, 1, 1)]; [k endEncoding];
            }
            [c commit]; [c waitUntilCompleted]; if (c.status != MTLCommandBufferStatusCompleted) return why(c.error, "no answer from the graphics chip");
            memcpy(out, mixed.contents, (size_t)floats * 4); return "";
        }
    }
};
/// From here on the synthesizer can have it.
void metalChip() { chipMaker = [] { return (Chip *)new MetalChip; }; }
