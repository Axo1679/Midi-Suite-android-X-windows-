// The synthesizer's sound loop for a graphics chip: what Kernel.h works out, one voice to each invocation, 64 voices to a group. The same texts as the Android
// app's synth/Shader.java: they use only what Metal and OpenGL both have. app/Chip.mm puts Metal's names around them.
#pragma once
static const int SINC_WORDS = 257 * 64, HEAD_WORDS = 8, VOICE_WORDS = 24, SLOTS = 65536, ROWS = 32768;
static const char *const VOICES = R"(uint rows = segs[0], blocks = segs[1], points = segs[2], frames = blocks * 64u, row = GROUP * 64u + ME, slot = 0u;
float z1 = 0.0, z2 = 0.0; bool any = false; uint to = (GROUP + 1u) * frames * 4u;
for (uint b = 0u; b < blocks; b++) {
  uint s = 8u + (row * blocks + b) * 24u, flags = 0u; if (row < rows) flags = segs[s];
  bool on = (flags & 1u) != 0u, loops = (flags & 2u) != 0u, filtered = (flags & 4u) != 0u; int from = int(flags >> 8u) & 63;
  uint base = 0u, low = 0u, stepLow = 0u; int length = 0, high = 0, stepHigh = 0, end = 0, first = 0, last = 1; float b0 = 0.0, b1 = 0.0, a1 = 0.0, a2 = 0.0;
  if (on) {
    if (!any) { any = true; slot = segs[s + 1u]; z1 = state[slot * 2u]; z2 = state[slot * 2u + 1u]; }
    if ((flags & 8u) != 0u) { z1 = 0.0; z2 = 0.0; }
    base = segs[s + 2u]; length = int(segs[s + 3u]); high = int(segs[s + 4u]); low = segs[s + 5u]; stepHigh = int(segs[s + 6u]); stepLow = segs[s + 7u]; end = int(segs[s + 8u]); first = int(segs[s + 9u]); last = int(segs[s + 10u]);
    b0 = REAL(segs[s + 11u]); b1 = REAL(segs[s + 12u]); a1 = REAL(segs[s + 13u]); a2 = REAL(segs[s + 14u]);
  }
  for (uint k = 0u; k < 8u; k++) gain[ME * 8u + k] = on ? REAL(segs[s + 15u + k]) : 0.0;
  for (uint c = 0u; c < 4u; c++) {
    for (uint i = 0u; i < 16u; i++) {
      float x = 0.0; bool sounds = on && int(c * 16u + i) >= from;
      if (sounds) { if (loops) { if (high >= last) high = first + (high - first) % (last - first); } else if (high >= end) { on = false; sounds = false; } }
      if (sounds) {
        if (points <= 1u) {
          uint p = base + uint(high); float a = 0.0, b2 = 0.0;
          if (high >= 0 && high < length) a = float(int(arena[p >> 1u] << (16u - 16u * (p & 1u))) >> 16);
          p += 1u; if (high + 1 >= 0 && high + 1 < length) b2 = float(int(arena[p >> 1u] << (16u - 16u * (p & 1u))) >> 16);
          x = a + (b2 - a) * (float(low >> 8u) * 5.9604644775390625e-8);
        } else {
          uint w = (low >> 24u) * points; int at = high - int(points / 2u) + 1;
          for (uint j = 0u; j < points; j++) { int q = at + int(j); if (q >= 0 && q < length) { uint p = base + uint(q); x += REAL(arena[w + j]) * float(int(arena[p >> 1u] << (16u - 16u * (p & 1u))) >> 16); } }
        }
        uint next = low + stepLow; high += stepHigh; if (next < low) high += 1; low = next;
        if (filtered) { float v = b0 * x + z1; z1 = b1 * x - a1 * v + z2; z2 = b0 * x - a2 * v; x = v; }
      }
      y[ME * 16u + i] = x;
    }
    WAIT
    { uint i = ME & 15u, ch = ME >> 4u; float t = float(c * 16u + i), sum = 0.0; for (uint v = 0u; v < 64u; v++) sum += y[v * 16u + i] * (gain[v * 8u + ch * 2u] + gain[v * 8u + ch * 2u + 1u] * t); mixed[to + (b * 64u + c * 16u + i) * 4u + ch] = sum; }
    WAIT
  }
}
if (any) { state[slot * 2u] = z1; state[slot * 2u + 1u] = z2; }
)";
/// The groups' sums added up, into the buffer's beginning.
static const char *const SUMS = R"(uint all = segs[1] * 256u, groups = (segs[0] + 63u) / 64u, i = GROUP * 64u + ME;
if (i < all) { float sum = 0.0; for (uint g = 1u; g <= groups; g++) sum += mixed[g * all + i]; mixed[i] = sum; }
)";
