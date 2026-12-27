// The effects' programs for the graphics chip: the same text as in the Android app's ShineCode.java.
#pragma once
namespace shine {
    static const char *const TOP_V = "attribute vec3 p; attribute vec4 c; uniform vec2 side; uniform vec2 map; uniform float scale; varying mediump vec4 v;\n"
            "void main() { v = c; float z = mix(p.z, p.y, side.x); gl_Position = vec4(p.x * 2.0, log(1.0 + max(z - map.x, 0.0) * map.y) * scale * 2.0 - 1.0, 0.0, 1.0); }\n";
    static const char *const TOP_F = "precision mediump float; varying mediump vec4 v; void main() { gl_FragColor = v; }\n";
    static const char *const RAY_V = "attribute vec3 p; attribute vec2 u; uniform mat4 m; varying highp vec2 q; void main() { q = u; gl_Position = m * vec4(p, 1.0); }\n";
    static const char *const FLOOR_F = "precision highp float; varying highp vec2 q; uniform sampler2D notes; uniform sampler2D lights; uniform vec2 map; uniform float scale; uniform vec2 power; uniform vec2 reach;\n"
            "vec4 see(vec2 p) { float v = log(1.0 + max(p.y - map.x, 0.0) * map.y) * scale; if (abs(p.x) > 0.5 || v > 1.0 || p.y < map.x) return vec4(0.0); return texture2D(notes, vec2(p.x + 0.5, v)); }\n"
            "float falls(float d) { float k = 1.0 + d * 70.0; return 1.0 / (k * sqrt(k)); }\n"
            "uniform vec2 eye; uniform vec2 eye2; uniform float rough;\n"
            "void main() {\n"
            " vec3 P = vec3(q.x, -reach.x, q.y), E = vec3(eye.x, eye.y, eye2.x), d = normalize(P - E);\n"
            " float n = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))); vec3 sum = vec3(0.0);\n"
            " for (int i = 0; i < RAYS; i++) {\n"
            "  float a = 6.2831853 * (n + float(i) * 0.618034), r = sqrt((float(i) + 0.5) / float(RAYS)) * rough; vec3 R = vec3(d.x + cos(a) * r, abs(d.y), d.z + sin(a) * r);\n"
            "  sum += see(P.xz + R.xz * (reach.x / max(R.y, 0.03))).rgb;\n"
            " }\n"
            " vec3 c = sum / float(RAYS) * power.x * (0.9 + 0.6 * pow(1.0 - abs(d.y), 3.0));\n"
            " if (power.y > 0.0 && q.y > 0.0) {\n"
            "  vec3 l = vec3(0.0); float T = reach.x / (reach.x + 0.05);\n"
            "  for (int i = 0; i < 16; i++) { float x = (float(i) + 0.5) / 16.0; vec3 L = vec3(x - 0.5 - P.x, reach.x + 0.05, -P.z); l += texture2D(lights, vec2(x, 0.5)).rgb * falls(dot(L, L)) * (1.0 - 0.85 * see(P.xz + L.xz * T).a); }\n"
            "  l *= power.y * 16.0; c += l / (1.0 + l * 1.4) * 0.6 * smoothstep(0.0, 0.03, q.y);\n"
            " }\n"
            " gl_FragColor = vec4(c * smoothstep(reach.y, reach.y * 0.6, q.y), 1.0);\n"
            "}\n";
    static const char *const LIGHT_F = "precision highp float; varying highp vec2 q; uniform sampler2D notes; uniform sampler2D lights; uniform vec2 map; uniform float scale; uniform vec2 power; uniform vec2 reach;\n"
            "vec4 see(vec2 p) { float v = log(1.0 + max(p.y - map.x, 0.0) * map.y) * scale; if (abs(p.x) > 0.5 || v > 1.0 || p.y < map.x) return vec4(0.0); return texture2D(notes, vec2(p.x + 0.5, v)); }\n"
            "float falls(float d) { float k = 1.0 + d * 70.0; return 1.0 / (k * sqrt(k)); }\n"
            "void main() {\n"
            " vec3 l = vec3(0.0); vec4 s = see(q);\n"
            " if (s.a > 0.0) for (int i = 0; i < 16; i++) { float x = (float(i) + 0.5) / 16.0; vec3 L = vec3(x - 0.5 - q.x, 0.05, -q.y); l += texture2D(lights, vec2(x, 0.5)).rgb * falls(dot(L, L)); }\n"
            " l *= power.y * 1.6; gl_FragColor = vec4(l / (1.0 + l * 1.6) * (s.rgb * 0.55 + s.a * 0.1) * smoothstep(-0.02, 0.02, q.y), 1.0);\n"
            "}\n";
    static const char *const BRIGHT_F = "precision highp float; varying highp vec2 t; uniform sampler2D photo; uniform vec2 one; uniform float from;\n"
            "vec3 at(float x, float y) { vec3 c = texture2D(photo, t + one * vec2(x, y)).rgb; float m = max(c.r, max(c.g, c.b)); float s = (m - min(c.r, min(c.g, c.b))) / max(m, 0.01); return c * smoothstep(from, from + 0.35, m) * (0.25 + 0.75 * s); }\n"
            "void main() { gl_FragColor = vec4((at(-1.0, -1.0) + at(1.0, -1.0) + at(-1.0, 1.0) + at(1.0, 1.0)) * 0.25, 1.0); }\n";
    static const char *const DOWN_F = "precision highp float; varying highp vec2 t; uniform sampler2D photo; uniform vec2 one; vec3 at(float x, float y) { return texture2D(photo, t + one * vec2(x, y)).rgb; }\n"
            "void main() { gl_FragColor = vec4(at(0.0, 0.0) * 0.5 + (at(-1.0, -1.0) + at(1.0, -1.0) + at(-1.0, 1.0) + at(1.0, 1.0)) * 0.125, 1.0); }\n";
    static const char *const UP_F = "precision highp float; varying highp vec2 t; uniform sampler2D photo; uniform vec2 one; uniform float part; vec3 at(float x, float y) { return texture2D(photo, t + one * vec2(x, y)).rgb; }\n"
            "void main() { gl_FragColor = vec4((at(-1.0, 0.0) + at(1.0, 0.0) + at(0.0, -1.0) + at(0.0, 1.0)) * 0.1666667 + (at(-0.5, -0.5) + at(0.5, -0.5) + at(-0.5, 0.5) + at(0.5, 0.5)) * 0.0833333, part); }\n";
    static const char *const LAST_F = "precision highp float; varying highp vec2 t; uniform sampler2D photo; uniform sampler2D glow; uniform float bloom; uniform vec2 light; uniform vec2 rest; uniform float wide;\n"
            "void main() {\n"
            " vec3 c = texture2D(photo, t).rgb; if (bloom > 0.0) { vec3 b = texture2D(glow, t).rgb * bloom; b = min(b / (1.0 + b * 0.7), 1.0); c = c + b - c * b; }\n"
            " c = (c - 0.5) * light.y + 0.5; c = max(c, 0.0) * light.x; c = mix(vec3(dot(c, vec3(0.2126, 0.7152, 0.0722))), c, rest.x);\n"
            " vec2 k = (t - 0.5) * vec2(wide, 1.0); c *= 1.0 - rest.y * smoothstep(0.15, 1.0, dot(k, k) * 4.0 / (1.0 + wide * wide));\n"
            " float n = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))); gl_FragColor = vec4(c + (n - 0.5) / 255.0, 1.0);\n"
            "}\n";
    static const char *const DOT_V = "attribute vec3 p; attribute vec4 c; attribute vec2 u; uniform mat4 m; varying mediump vec4 v; varying mediump vec2 t; void main() { v = c; t = u; gl_Position = m * vec4(p, 1.0); }\n";
    static const char *const DOT_F = "precision mediump float; varying mediump vec4 v; varying mediump vec2 t; void main() { mediump vec2 q = t * 2.0 - 1.0; mediump float a = max(0.0, 1.0 - dot(q, q)); gl_FragColor = vec4(v.rgb * (a * a * v.a), 0.0); }\n";
    static const char *const ADD_F = "precision mediump float; varying highp vec2 t; uniform sampler2D photo; void main() { gl_FragColor = vec4(texture2D(photo, t).rgb, 0.0); }\n";
}
