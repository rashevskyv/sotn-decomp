// SPDX-License-Identifier: AGPL-3.0-or-later
// Candle light on the GPU: the relief passes of
// research/web/lighting/relief_test.html (P1..P3) and the light of the approved
// mock-up, research/web/lighting/index.html: LIGHT, shine, steps8, cut15,
// lightUp, HERO_DARK and HERO_GAIN of HERO_FS (P4, P5).
// The caller adds #version and precision lines. Canvas row 0 is the top: no
// flip. The grid of P1..P4 is the room's: its texel T holds game px T + uOff.
#ifndef ROOM_LIGHT_GLSL_H
#define ROOM_LIGHT_GLSL_H

static const char ROOM_LIGHT_VS[] =
    "void main(){gl_Position="
    "vec4(vec2(gl_VertexID&1,gl_VertexID>>1)*4.-1.,0,1);}";

// log luminance and validity of the wall picture; only the clip is copied
static const char ROOM_LIGHT_P1[] =
    "uniform sampler2D uScene; uniform float uRes; uniform vec2 uOff;\n"
    "uniform vec4 uClip; out vec4 o;\n"
    "void main() {\n"
    "  vec2 p = (gl_FragCoord.xy + uOff) * uRes;\n"
    "  bool ok = all(greaterThanEqual(p, uClip.xy)) && all(lessThan(p, "
    "uClip.zw));\n"
    "  vec3 c = ok ? texelFetch(uScene, ivec2(p), 0).rgb : vec3(0.);\n"
    "  float v = float(any(greaterThan(c, vec3(0.))));\n"
    "  o = vec4((log(dot(c, vec3(.299, .587, .114)) + .04) + 3.2189) / 3.2581 "
    "* v, v, 0., 1.); }\n";

static const char ROOM_LIGHT_P2[] =
    "uniform sampler2D uH; uniform vec2 uInv; out vec4 o;\n"
    "void main() {\n"
    "  vec2 uv = gl_FragCoord.xy * uInv;\n"
    "  vec4 h = texelFetch(uH, ivec2(gl_FragCoord.xy), 0), m = textureLod(uH, "
    "uv, 4.);\n"
    "  // a thin black line is a dark pixel; only a large black area has no "
    "height (BAKE voids)\n"
    "  float v = max(h.g, smoothstep(.15, .4, textureLod(uH, uv, 3.).g));\n"
    "  float d = (h.r - m.r / max(m.g, 1e-3)) * 3.2581 * v;\n"
    "  o = vec4(d * .25 + .5, v, min(d * d * .25, 1.), 1.); }\n";

static const char ROOM_LIGHT_P3[] =
    "uniform sampler2D uLoc, uDepth; uniform vec2 uInv, uOff, uOrg, uTiles; "
    "uniform float uK; out vec4 o;\n"
    "vec4 T(vec2 q, float lod) { return textureLod(uLoc, (q - uOff) * uInv, "
    "lod); }   // q: canvas px\n"
    "float L(vec2 q, float lod) { return (T(q, lod).r - .5) * 4.; }\n"
    "vec2 sob(vec2 q, float s, float lod) {                      // Sobel / 8, "
    "BAKE grad\n"
    "  float a = L(q + vec2(-s, -s), lod), b = L(q + vec2(0., -s), lod), c = "
    "L(q + vec2(s, -s), lod), d = L(q + vec2(-s, 0.), lod),\n"
    "        e = L(q + vec2(s, 0.), lod), f = L(q + vec2(-s, s), lod), g = L(q "
    "+ vec2(0., s), lod), h = L(q + vec2(s, s), lod);\n"
    "  return vec2(c + 2. * e + h - a - 2. * d - f, f + 2. * g + h - a - 2. * "
    "b - c) / (8. * s); }\n"
    "float D(vec2 q) { vec2 t = (q - uOrg) / 16.;                // tile "
    "depth; beside the room: back wall\n"
    "  return any(lessThan(t, vec2(0.))) || any(greaterThanEqual(t, uTiles)) ? "
    "64. / 255. : texelFetch(uDepth, ivec2(t), 0).r; }\n"
    "float edge(vec2 q) {                                    // px to the "
    "nearest open tile (sky, a far hall)\n"
    "  vec2 p = q - uOrg, t = floor(p / 16.) * 16.; float r = 16.;\n"
    "  for (int i = 0; i < 9; i++) {\n"
    "    vec2 a = t + vec2(i % 3 - 1, i / 3 - 1) * 16.;\n"
    "    if (D(uOrg + a + 8.) < .01) r = min(r, length(max(max(a - p, p - a - "
    "16.), 0.)));\n"
    "  }\n"
    "  return r; }\n"
    "void main() {\n"
    "  vec2 q = gl_FragCoord.xy + uOff; vec4 m = T(q, 4.);\n"
    "  float den = sqrt(m.b * 4. / max(m.g, 1e-3)) + .15;\n"
    "  vec2 s = -(0.20 * sob(q, 1., 0.) + sob(q, 2.0, 1.0)) * uK / den;   // "
    "BAKE:268-270\n"
    "  s /= max(length(s), 1.); float d = D(q); if (d < .3) s *= .7;           "
    "                             // BAKE:272-274\n"
    "  s -= 5. * vec2(D(q + vec2(3., 0.)) - D(q - vec2(3., 0.)), D(q + "
    "vec2(0., 3.)) - D(q - vec2(0., 3.))) / 6.;\n"
    "  s /= max(length(s), 1.);                                                "
    "                             // bevel, BAKE:276-277\n"
    "  float keep = smoothstep(.15, .4, T(q, 3.).g) * step(.01, d);            "
    "       // large black areas and sky: 0\n"
    "  float db = (d + D(q + vec2(2., 0.)) + D(q - vec2(2., 0.)) + D(q + "
    "vec2(0., 2.)) + D(q - vec2(0., 2.))) / 5.;\n"
    "  // no hard step of the darkness beside a picture that stays bright\n"
    "  o = vec4((128. + 127. * s * keep) / 255., db * keep, keep * "
    "smoothstep(0., 16., edge(q))); }\n";

// of P4 and P5: a pixel that left the kept wall picture is a figure
#define ROOM_LIGHT_SHARED                                                      \
    "const float HERO_DARK = 0.75;\n"                                          \
    "const float HERO_GAIN = 1.5;\n"                                           \
    "const float FIG_LO = 0.02;\n"                                             \
    "const float FIG_HI = 0.16;\n"                                             \
    "uniform sampler2D uScene, uKeep, uMap;\n"                                 \
    "uniform int uKeepOk, uRes;\n"                                             \
    "uniform vec2 uOff;\n"                                                     \
    "float figAt(ivec2 q) {\n"                                                 \
    "  q = clamp(q, ivec2(0), textureSize(uScene, 0) - 1);\n"                  \
    "  vec3 d = abs(texelFetch(uScene, q, 0).rgb - texelFetch(uKeep, q, "      \
    "0).rgb);\n"                                                               \
    "  return uKeepOk == 0 ? 0. : smoothstep(FIG_LO, FIG_HI, max(d.r, "        \
    "max(d.g, d.b)));\n"                                                       \
    "}\n"

// the light of the pixels: diffuse, highlight and glow
static const char ROOM_LIGHT_P4[] =
    "precision highp sampler2DArray;\n" ROOM_LIGHT_SHARED
    "const vec3 FAR_TINT = vec3(1.0, 0.62, 0.38);\n"
    "const float LIFT = 0.35;\n"
    "const float SPEC_POW = 24.0;\n" // Alucard by parts needs his own
    "const float DIFF_GAIN = 2.2;\n"
    "const float SPEC_GAIN = 3.0;\n"
    "const float CORE = 3.0;\n"
    "const float FAR_R = 160.0;\n"
    "const float FAR_GAIN = 0.35;\n"
    "const float FAR_STONE = 0.7;\n"
    "const float GLOW_R = 26.0;\n"
    "const float GLOW_GAIN = 0.16;\n"
    "const float Z_BACK = 22.0;\n"
    "const float Z_FRONT = 10.0;\n"
    "uniform int uN;\n"
    "uniform vec4 uL[16];  // x, y (room px), intensity, radius\n"
    "uniform vec4 uC[16];  // colour, layer of the visibility map\n"
    "uniform vec3 uS[16];  // sway of the flame\n"
    "uniform sampler2DArray uVis;\n"
    "uniform float uStrength, uShine, uRelief, uFar;\n"
    "uniform vec2 uOrg;\n"
    "layout(location = 0) out vec4 o0;\n"
    "layout(location = 1) out vec4 o1;\n"
    "layout(location = 2) out vec4 o2;\n"
    "struct Lit { vec3 dif; vec3 spc; vec3 glow; float own; };\n"
    "vec2 vRoom;\n"
    "// p: the lit point, pv: where the visibility is taken, lz = lzA + lzB * "
    "distance\n"
    "Lit shine(vec3 N, vec2 p, vec2 pv, float lzA, float lzB) {\n"
    "  Lit s = Lit(vec3(0.0), vec3(0.0), vec3(0.0), 0.0);\n"
    "  for (int i = 0; i < uN; i++) {\n"
    "    vec4 L = uL[i];\n"
    "    vec3 col = uC[i].rgb;\n"
    "    vec2 d = L.xy - p;\n"
    "    float r = length(d);\n"
    "    if (r >= max(L.w, uFar > 0.0 ? FAR_R : GLOW_R)) continue;\n"
    "    float g = max(1.0 - r / GLOW_R, 0.0);\n"
    "    s.glow += col * (g * g * L.z);\n"
    "    // the flame itself: the mock-up draws it over the light\n"
    "    s.own = max(s.own, min(L.z, 1.0) * (1.0 - smoothstep(6.0, 12.0, "
    "r)));\n"
    "    float q = clamp(r / L.w, 0.0, 1.0);\n"
    "    float fall = (1.0 - q * q) * (1.0 - q * q) / (1.0 + CORE * q * q);\n"
    "    float w = max(1.0 - r * r / (FAR_R * FAR_R), 0.0);\n"
    "    float far = uFar * FAR_GAIN * w * q;\n"
    "    if (fall + far <= 0.0) continue;\n"
    "    float vis = textureLod(uVis, vec3((pv - L.xy) / 320.0 + 0.5, "
    "uC[i].w), 0.0).r;\n"
    "    float lz = lzA + lzB * r + LIFT * r;\n"
    "    vec2 dn = d + uS[i].xy * lz;\n"
    "    vec3 l = normalize(vec3(dn, lz * uS[i].z));\n"
    "    float diff = max(dot(N, l), 0.0);\n"
    "    vec3 hv = normalize(l + vec3(0.0, 0.0, 1.0));\n"
    "    float spec = max(pow(max(dot(N, hv), 0.0), SPEC_POW) - pow(max(hv.z, "
    "0.0), SPEC_POW), 0.0);\n"
    "    vec3 tint = mix(col, col * FAR_TINT, smoothstep(0.1, 0.95, q));\n"
    "    float k = (fall * vis + far * mix(FAR_STONE, 1.0, vis)) * L.z;\n"
    "    s.dif += tint * diff * k;\n"
    "    s.spc += tint * spec * k;\n"
    "  }\n"
    "  return s;\n"
    "}\n"
    "const float BAYER[16] = float[16](0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, "
    "6.0, 3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0);\n"
    "// PS1: 8 steps per channel, ordered dither fixed to room pixels. Zero "
    "stays zero.\n"
    "vec3 steps8(vec3 v) {\n"
    "  ivec2 c = ivec2(floor(vRoom)) & 3;\n"
    "  return floor(v * 8.0 + (BAYER[c.y * 4 + c.x] + 0.5) / 16.0) / 8.0;\n"
    "}\n"
    "// 31 steps of 8 bits: one light on a wall stays below\n"
    "vec4 enc(vec3 v) { return vec4(min(v * 8.0, 31.0) * 8.0 / 255.0, 1.0); }\n"
    "void main() {\n"
    "  vec2 g = gl_FragCoord.xy + uOff, p = g - uOrg;\n"
    "  vRoom = p;\n"
    "  vec4 m = texelFetch(uMap, ivec2(gl_FragCoord.xy), 0);\n"
    "  float fig = figAt(ivec2(floor(g)) * uRes);\n"
    "  vec3 N = normalize(vec3((m.rg * 255.0 - 128.0) / 127.0 * uRelief * (1.0 "
    "- fig), 1.0));\n"
    "  float solid = mix(smoothstep(0.02, 0.2, m.b), 1.0, fig);  // the void "
    "gets no light, a figure does\n"
    "  Lit s = shine(N, p, p, mix(mix(Z_BACK, Z_FRONT, smoothstep(0.3, 1.0, "
    "m.b)), 5.0, fig), 0.15 * fig);\n"
    "  o0 = enc(steps8(s.dif * solid * mix(1.0, HERO_GAIN, fig) * (uStrength * "
    "DIFF_GAIN)));\n"
    "  o1 = enc(steps8(s.spc * solid * (1.0 - fig) * (uStrength * uShine * "
    "SPEC_GAIN)));\n"
    "  o2 = vec4(enc(steps8(s.glow * (GLOW_GAIN * uStrength))).rgb, s.own);\n"
    "}\n";

// the light over the finished picture; alpha is the mask bit and stays
static const char ROOM_LIGHT_P5[] = ROOM_LIGHT_SHARED
    "const vec3 AMB_DARK = vec3(0.30, 0.33, 0.46);\n"
    "const float KNEE = 0.7;\n"
    "uniform sampler2D uDif, uSpc, uGlow;\n"
    "uniform float uDark;\n"
    "out vec4 o;\n"
    "// PS1: a pixel that the light changed is cut to 15 bit colour; else it "
    "stays as it is.\n"
    "vec3 cut15(vec3 v, vec3 orig) {\n"
    "  if (all(lessThan(abs(v - orig), vec3(0.5 / 255.0)))) return v;\n"
    "  vec3 k = min(floor(clamp(v, 0.0, 1.0) * 255.0 / 8.0 + 0.5), 31.0);\n"
    "  return (k * 8.0 + floor(k / 4.0)) / 255.0;\n"
    "}\n"
    "vec3 dec(vec4 t) { return floor(t.rgb * 255.0 / 8.0 + 0.5) / 8.0; }\n"
    "void main() {\n"
    "  ivec2 q = ivec2(gl_FragCoord.xy), t = q / uRes - ivec2(uOff);\n"
    "  vec4 s = texelFetch(uScene, q, 0);\n"
    "  vec3 c = s.rgb;\n"
    "  float fig = figAt(q);\n"
    "  vec3 amb = mix(vec3(1.0), AMB_DARK, uDark * mix(texelFetch(uMap, t, "
    "0).a, HERO_DARK, fig));\n"
    "  vec3 base = c * amb;\n"
    "  vec3 add = c * dec(texelFetch(uDif, t, 0)) + dec(texelFetch(uSpc, t, "
    "0)) * (0.25 + dot(c, vec3(0.3, 0.59, 0.11)));\n"
    "  add = mix(add, KNEE + (1.0 - KNEE) * (1.0 - exp(-max(add - KNEE, 0.0) / "
    "(1.0 - KNEE))), step(KNEE, add));\n"
    "  vec4 glow = texelFetch(uGlow, t, 0);\n"
    "  // a flame keeps its colour: a sprite, or bright pixels of the wall\n"
    "  float own = glow.a * max(fig, smoothstep(0.5, 0.75, "
    "max(c.r, max(c.g, c.b))));\n"
    "  o = vec4(cut15(mix(base + add - base * min(add, 1.0) + dec(glow), c, "
    "own), c), s.a);\n"
    "}\n";

#endif
