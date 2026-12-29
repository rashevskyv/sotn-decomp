// SPDX-License-Identifier: AGPL-3.0-or-later
// Candle light on the GPU: the relief passes of
// research/web/lighting/relief_test.html (P1..P3) and the light of the approved
// mock-up, research/web/lighting/index.html: LIGHT, shine, steps8, cut15,
// lightUp, HERO_DARK and HERO_GAIN of HERO_FS (P4, P5).
// Built for Switch 1: P1..P3 run a part a frame, and the loop over the lights
// is at a quarter of the size (P4), for Alucard alone at the full one (P5).
// The caller adds #version and precision lines. Canvas row 0 is the top: no
// flip. The grid of P1..P4 lies on the room's tiles, so nothing crawls: its
// texel T holds canvas px T + uOff.
#ifndef ROOM_LIGHT_GLSL_H
#define ROOM_LIGHT_GLSL_H

static const char ROOM_LIGHT_VS[] =
    "void main(){gl_Position="
    "vec4(vec2(gl_VertexID&1,gl_VertexID>>1)*4.-1.,0,1);}";

// the wall picture: log luminance, validity, what the pixel is: 1 a wall,
// .5 not on the screen, 0 a far picture (no front tile changed it); and the
// marks of mortar in bits: 1 pale and warm, 2 the pale joint of a red brick,
// 4 the red brick itself (the tower of the Outer Wall)
static const char ROOM_LIGHT_P1[] =
    "uniform sampler2D uScene, uSky; uniform int uSkyOk, uRes;\n"
    "uniform vec2 uOff; uniform vec4 uClip; out vec4 o;\n"
    "void main() {\n"
    "  vec2 q = gl_FragCoord.xy + uOff, p = clamp(q, uClip.xy + .5, uClip.zw - "
    ".5);\n"
    "  vec3 c = texelFetch(uScene, ivec2(p) * uRes + uRes / 2, 0).rgb;\n"
    "  float v = float(any(greaterThan(c, vec3(0.)))), kind = p == q ? 1. : "
    ".5;\n"
    "  if (uSkyOk != 0) {\n"
    "    vec3 d = abs(c - texelFetch(uSky, ivec2(p), 0).rgb);\n"
    "    if (max(d.r, max(d.g, d.b)) < .002) kind = 0.;\n"
    "  }\n"
    "  float hi = max(c.r, max(c.g, c.b)), lo = min(c.r, min(c.g, c.b));\n"
    "  bool warm = c.r > c.b * 1.12;\n"
    "  bool red = warm && hi > .15 && abs(c.g - c.b) <= .2 * (c.r - c.g);\n"
    "  bool brick = red && hi - lo >= .4 * hi, joint = red && !brick;\n"
    "  bool pale = warm && !brick && hi > .3 && hi - lo < .5 * hi;\n"
    "  int mark = int(pale) + 2 * int(joint) + 4 * int(brick);\n"
    "  o = vec4((log(dot(c, vec3(.299, .587, .114)) + .04) + 3.2189) / 3.2581 "
    "* v, v, kind, float(mark) / 255.); }\n";

static const char ROOM_LIGHT_P2[] =
    "uniform sampler2D uH; uniform vec2 uInv; out vec4 o;\n"
    "float H(vec2 d) { return texelFetch(uH, ivec2(gl_FragCoord.xy + d), "
    "0).r; }\n"
    "// how far a thin line stands over both sides of it, which are alike and "
    "are\n"
    "// not black\n"
    "float line(float h, vec2 d) {\n"
    "  float a = H(-d), b = H(d);\n"
    "  if (min(a, b) < .25) return 0.;\n"
    "  return min(h - a, h - b) - .03 - .5 * abs(a - b); }\n"
    "// how far a pale joint must go down to lie under the bricks on both "
    "sides\n"
    "float seam(float h, ivec2 d) {\n"
    "  ivec2 q = ivec2(gl_FragCoord.xy);\n"
    "  vec4 a = texelFetch(uH, q - d, 0), b = texelFetch(uH, q + d, 0);\n"
    "  if ((int(a.a * 255. + .5) & int(b.a * 255. + .5) & 4) == 0) return 0.;\n"
    "  return h - min(a.r, b.r) + .06; }\n"
    "void main() {\n"
    "  vec2 uv = gl_FragCoord.xy * uInv;\n"
    "  vec4 h = texelFetch(uH, ivec2(gl_FragCoord.xy), 0), m = textureLod(uH, "
    "uv, 4.);\n"
    "  int mark = int(h.a * 255. + .5);\n"
    "  // a thin black line is a dark pixel; only a large black area has no "
    "height (BAKE voids)\n"
    "  float v = max(h.g, smoothstep(.15, .4, textureLod(uH, uv, 3.).g));\n"
    "  // pale mortar is brighter than its stones, but lies deeper: its line "
    "goes\n"
    "  // as far under them as it was over them, and more\n"
    "  float up = 0.;\n"
    "  if ((mark & 1) != 0)\n"
    "    for (float k = 2.; k < 5.; k++)\n"
    "      up = max(up, max(line(h.r, vec2(k, 0.)), line(h.r, vec2(0., "
    "k))));\n"
    "  // the joints of the red brick are 2 to 4 px wide and no brighter than "
    "the\n"
    "  // lit edge of a brick: the colour finds them, not the brightness\n"
    "  float low = 3. * up;\n"
    "  if ((mark & 2) != 0)\n"
    "    for (int k = 2; k < 5; k++)\n"
    "      low = max(low, max(max(seam(h.r, ivec2(k, 0)), seam(h.r, ivec2(0, "
    "k))),\n"
    "                         max(seam(h.r, ivec2(k, k)), seam(h.r, ivec2(k, "
    "-k)))));\n"
    "  float d = (h.r - low - m.r / max(m.g, 1e-3)) * 3.2581 * v;\n"
    "  o = vec4(d * .25 + .5, v, min(d * d * .25, 1.), h.b); }\n";

// the stone map: x and y of the normal, depth, darkness; all in grid px
static const char ROOM_LIGHT_P3[] =
    "uniform sampler2D uLoc, uDepth; uniform vec2 uInv, uOrg, uTiles; "
    "uniform float uK; out vec4 o;\n"
    "vec4 T(vec2 q, float lod) { return textureLod(uLoc, q * uInv, lod); }\n"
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
    "  vec2 q = gl_FragCoord.xy, s = vec2(0.);\n"
    "  float d = D(q), kind = texelFetch(uLoc, ivec2(q), 0).a;\n"
    "  float keep = kind > .25 ? step(.01, d) : 0.;           // sky: 0\n"
    "  if (kind > .75) {                                      // else only its "
    "tile is known\n"
    "    vec4 m = T(q, 4.);\n"
    "    float den = sqrt(m.b * 4. / max(m.g, 1e-3)) + .15;\n"
    "    s = -(0.20 * sob(q, 1., 0.) + sob(q, 2.0, 1.0)) * uK / den;   // "
    "BAKE:268-270\n"
    "    s /= max(length(s), 1.); if (d < .3) s *= .7;                     // "
    "BAKE:272-274\n"
    "    keep *= smoothstep(.15, .4, T(q, 3.).g);             // large black "
    "areas: 0\n"
    "  }\n"
    "  s -= 5. * vec2(D(q + vec2(3., 0.)) - D(q - vec2(3., 0.)), D(q + "
    "vec2(0., 3.)) - D(q - vec2(0., 3.))) / 6.;\n"
    "  s /= max(length(s), 1.);                                                "
    "                             // bevel, BAKE:276-277\n"
    "  float db = (d + D(q + vec2(2., 0.)) + D(q - vec2(2., 0.)) + D(q + "
    "vec2(0., 2.)) + D(q - vec2(0., 2.))) / 5.;\n"
    "  // no hard step of the darkness beside a picture that stays bright\n"
    "  o = vec4((128. + 127. * s * keep) / 255., db * keep, keep * "
    "smoothstep(0., 16., edge(q))); }\n";

// of P4 and P5: one light and its power
#define ROOM_LIGHT_SHARED                                                      \
    "precision highp sampler2DArray;\n"                                        \
    "const vec3 FAR_TINT = vec3(1.0, 0.62, 0.38);\n"                           \
    "const vec3 LUMA = vec3(0.3, 0.59, 0.11);\n"                               \
    "const float CORE = 3.0;\n"                                                \
    "const float GEM_CORE = 0.8;\n" /* flatter: its picture must reach far */  \
    "const float LIFT = 0.35;\n"                                               \
    "const float Z_BACK = 22.0;\n"                                             \
    "const float Z_FRONT = 10.0;\n"                                            \
    "const float FAR_R = 160.0;\n"                                             \
    "const float FAR_GAIN = 0.35;\n"                                           \
    "const float FAR_STONE = 0.7;\n"                                           \
    "const vec2 FIG_Z = vec2(5.0, 0.5);\n" /* of a figure: at 0, a px */       \
    "uniform sampler2D uMap;\n"                                                \
    "uniform vec2 uMapOff;\n" /* canvas px of its first texel */               \
    "uniform vec2 uOff, uOrg;\n"                                               \
    "uniform int uN;\n"                                                        \
    "uniform vec4 uL[22];\n" /* x, y (room px), intensity, radius */           \
    "uniform vec4 uC[22];\n" /* colour, layer of uVis; < 0: a fire, -size */   \
    "uniform vec3 uS[22];\n" /* sway of the flame */                           \
    "uniform sampler2DArray uVis;\n"                                           \
    "uniform highp samplerCube uGlass;\n" /* save_light.c, by direction */     \
    "uniform int uGem;\n" /* the light of the save crystal, -1: none */        \
    "uniform float uSoftGlass;\n" /* a level of uGlass */                      \
    "uniform float uStrength, uFar;\n"                                         \
    "vec4 stone(vec2 g) {\n"                                                   \
    "  return texelFetch(uMap, clamp(ivec2(floor(g - uMapOff)), ivec2(0), "    \
    "textureSize(uMap, 0) - 1), 0);\n"                                         \
    "}\n"                                                                      \
    "// what the crystal lets through; z: of the lit point from that light\n"  \
    "vec3 glass(vec2 d, float z) {\n"                                          \
    "  return textureLod(uGlass, vec3(d, z), uSoftGlass).rgb;\n"               \
    "}\n"                                                                      \
    "// at: where the visibility is taken\n"                                   \
    "float power(int i, float r, vec2 at, out vec3 tint) {\n"                  \
    "  vec4 L = uL[i], C = uC[i];\n"                                           \
    "  // the light of a fire starts at its edge\n"                            \
    "  float q = clamp((r - max(-C.w, 0.0) * 0.7) / L.w, 0.0, 1.0);\n"         \
    "  float fall = (1.0 - q * q) * (1.0 - q * q) / (1.0 + (i == uGem ? "      \
    "GEM_CORE : CORE) * q * q);\n"                                             \
    "  tint = mix(C.rgb, C.rgb * FAR_TINT, smoothstep(0.1, 0.95, q));\n"       \
    "  // it moves: no wall stops it, and it does not reach far\n"             \
    "  if (C.w < 0.0) return fall * L.z;\n"                                    \
    "  float far = uFar * FAR_GAIN * max(1.0 - r * r / (FAR_R * FAR_R), "      \
    "0.0) * q;\n"                                                              \
    "  if (fall + far <= 0.0) return 0.0;\n"                                   \
    "  float vis = textureLod(uVis, vec3((at - L.xy) / 320.0 + 0.5, C.w), "    \
    "0.0).r;\n"                                                                \
    "  return (fall * vis + far * mix(FAR_STONE, 1.0, vis)) * L.z;\n"          \
    "}\n"

// The light at every fourth px, for any normal: P5 reads it between them.
// o0: colour on a figure, which is flat; o1, o2: mean direction and power of
// the lights to the right and to the left; o3: glow, and where a flame is.
static const char ROOM_LIGHT_P4[] = ROOM_LIGHT_SHARED
    "const float GLOW_R = 26.0;\n"
    "layout(location = 0) out vec4 o0;\n"
    "layout(location = 1) out vec4 o1;\n"
    "layout(location = 2) out vec4 o2;\n"
    "layout(location = 3) out vec4 o3;\n"
    "void main() {\n"
    "  vec2 g = gl_FragCoord.xy * 4.0 + uOff, p = g - uOrg;\n"
    "  float lzA = mix(Z_BACK, Z_FRONT, smoothstep(0.3, 1.0, stone(g).b));\n"
    "  o0 = o1 = o2 = o3 = vec4(0.0);\n"
    "  for (int i = 0; i < uN; i++) {\n"
    "    vec4 L = uL[i], C = uC[i];\n"
    "    vec2 d = L.xy - p;\n"
    "    float r = length(d), size = max(-C.w, 0.0);\n"
    "    if (r >= (C.w < 0.0 ? L.w + size * 0.7 : FAR_R)) continue;\n"
    "    float halo = max(1.0 - r / (GLOW_R + size), 0.0);\n"
    "    vec3 near = C.rgb * (halo * halo * L.z);\n"
    "    // the pictures of the crystal have sharp edges: P5 makes them\n"
    "    if (i == uGem) {\n"
    "      o3.rgb += near * glass(-d, 40.0);\n"
    "      continue;\n"
    "    }\n"
    "    o3.rgb += near;\n"
    "    // the flame itself: the mock-up draws it over the light\n"
    "    float own = max(6.0, size * 0.7);\n"
    "    o3.a = max(o3.a, min(L.z, 1.0) * (1.0 - smoothstep(own, own * 2.0, "
    "r)));\n"
    "    vec3 tint;\n"
    "    float k = power(i, r, p, tint);\n"
    "    if (k <= 0.0) continue;\n"
    "    float lz = lzA + LIFT * r;\n"
    "    vec3 l = normalize(vec3(d + uS[i].xy * lz, lz * uS[i].z));\n"
    "    vec4 one = vec4(l, 1.0) * (k * dot(tint, LUMA));\n"
    "    if (l.x >= 0.0) o1 += one; else o2 += one;\n"
    "    lz = FIG_Z.x + FIG_Z.y * r;\n"
    "    o0.rgb += tint * (k * normalize(vec3(d + uS[i].xy * lz, lz * "
    "uS[i].z)).z);\n"
    "  }\n"
    "}\n";

// the light over the finished picture; alpha is the mask bit and stays
static const char ROOM_LIGHT_P5[] = ROOM_LIGHT_SHARED
    "const vec3 AMB_DARK = vec3(0.30, 0.33, 0.46);\n"
    "const float KNEE = 0.7;\n"
    "const float HERO_DARK = 0.75;\n"
    "const float HERO_GAIN = 1.5;\n"
    "const float FIG_LO = 0.02;\n"
    "const float FIG_HI = 0.16;\n"
    "const float RIM_GAIN = 3.4;\n" // 5 * the slider "Alucard" 68
    "const float DIFF_GAIN = 2.2;\n"
    "const float SPEC_GAIN = 3.0;\n"
    "const float GLOW_GAIN = 0.16;\n"
    "const float PROJECT = 0.09;  // this part of the crystal's light does not "
    "ask the wall for its colour\n"
    "uniform sampler2D uScene, uKeep, uF0, uF1, uF2, uF3;\n"
    "uniform int uKeepOk, uRes;\n"
    "uniform vec2 uInv;\n"
    "uniform float uShine, uRelief, uDark;\n"
    "const float RAY_Z = 0.8;       // how much the light of the windows comes "
    "from the front\n"
    "const float RAY_SHOW = 0.10;   // part of it that shows on black walls "
    "too\n"
    "const float PANE_GLOW = 0.6;   // the glass itself\n"
    "uniform sampler2D uLit, uAir, uSky;  // glass_light.h\n"
    "uniform int uRays;         // 0: no window shines, 2: the hall of "
    "windows\n"
    "uniform vec2 uSlant;       // way of that light, length 1\n"
    "uniform sampler2D uHero;   // hero_relief.h\n"
    "uniform vec4 uHeroAt;      // canvas px, size; width < 0: mirrored\n"
    "out vec4 o;\n"
    "vec2 vRoom;\n"
    "// the material of a pixel of Alucard\n"
    "float spec = 0.0, gloss = 24.0, rim = 0.0, sheen = 0.0, soft = 0.0;\n"
    "void material(float id) {\n"
    "  if (id < 1.5) return;                                   // outline\n"
    "  if (id < 2.5) { rim = .35; sheen = .07; soft = .35; }        // coat\n"
    "  else if (id < 3.5) { rim = .35; sheen = .08; soft = .4; }    // cloak\n"
    "  else if (id < 4.5) { spec = 1.; gloss = 40.; rim = 1.; }     // hair, "
    "metal\n"
    "  else {                                                  // gold to "
    "skin\n"
    "    float k = (id - 5.) / 250.;\n"
    "    spec = mix(1.2, .25, k); gloss = mix(48., 12., k);\n"
    "    rim = mix(1., .5, k); soft = .5 * k;\n"
    "  }\n"
    "}\n"
    "const float BAYER[16] = float[16](0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, "
    "6.0, 3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0);\n"
    "// PS1: 8 steps per channel, ordered dither fixed to room pixels. Zero "
    "stays zero.\n"
    "vec3 steps8(vec3 v) {\n"
    "  ivec2 c = ivec2(floor(vRoom)) & 3;\n"
    "  return floor(v * 8.0 + (BAYER[c.y * 4 + c.x] + 0.5) / 16.0) / 8.0;\n"
    "}\n"
    "// PS1: a pixel that the light changed is cut to 15 bit colour; else it "
    "stays as it is.\n"
    "vec3 cut15(vec3 v, vec3 orig) {\n"
    "  if (all(lessThan(abs(v - orig), vec3(0.5 / 255.0)))) return v;\n"
    "  vec3 k = min(floor(clamp(v, 0.0, 1.0) * 255.0 / 8.0 + 0.5), 31.0);\n"
    "  return (k * 8.0 + floor(k / 4.0)) / 255.0;\n"
    "}\n"
    "// the highlight of the light from l: x^24 of the half vector\n"
    "float shiny(vec3 N, vec3 l) {\n"
    "  vec3 h = normalize(l + vec3(0.0, 0.0, 1.0));\n"
    "  vec2 x = vec2(max(dot(N, h), 0.0), h.z);\n"
    "  x *= x; x *= x; x *= x;\n"
    "  x *= x * x;\n"
    "  return max(x.x - x.y, 0.0);\n"
    "}\n"
    "// of one side of the field\n"
    "float shiny(vec3 N, vec4 f) { return shiny(N, f.xyz / max(length(f.xyz), "
    "1e-4)) * f.w; }\n"
    "void main() {\n"
    "  ivec2 q = ivec2(gl_FragCoord.xy);\n"
    "  vec2 g = vec2(q / uRes) + 0.5, p = g - uOrg;\n"
    "  vRoom = p;\n"
    "  vec4 s = texelFetch(uScene, q, 0), m = stone(g);\n"
    "  vec3 c = s.rgb;\n"
    "  // the save crystal is lit already; its mark goes\n"
    "  if (uGem >= 0 && abs(s.a - 0.5) < 0.1) { o = vec4(c, 0.0); return; }\n"
    "  vec4 part = vec4(0.0);  // of Alucard\n"
    "  vec2 at = floor(g - uHeroAt.xy);\n"
    "  float wide = abs(uHeroAt.z);\n"
    "  if (at.x >= 0.0 && at.y >= 0.0 && at.x < wide && at.y < uHeroAt.w) {\n"
    "    if (uHeroAt.z < 0.0) at.x = wide - 1.0 - at.x;\n"
    "    part = floor(texelFetch(uHero, ivec2(at), 0) * 255.0 + 0.5);\n"
    "  }\n"
    "  // a pixel that left the kept wall picture is a figure; where his "
    "picture lies, any change is he\n"
    "  vec3 diff = abs(c - texelFetch(uKeep, q, 0).rgb);\n"
    "  float fig = max(diff.r, max(diff.g, diff.b));\n"
    "  bool hero = uKeepOk != 0 && part.a > 0.5 && fig >= 1e-3;\n"
    "  fig = uKeepOk == 0 ? 0.0 : hero ? 1.0 : smoothstep(FIG_LO, FIG_HI, "
    "fig);\n"
    "  vec4 ray = uRays > 0 ? texelFetch(uLit, ivec2(g), 0) : vec4(0.0);\n"
    "  vec3 rl = normalize(vec3(-uSlant, RAY_Z));\n"
    "  vec3 dif, spc, extra = vec3(0.0);\n"
    "  float share = 0.0;      // of the rim in spc\n"
    "  vec2 uv = (g - uOff) * uInv;\n"
    "  if (hero) {\n"
    "    vec3 N = vec3((part.rg - 128.0) / 127.0, 0.0), sumD = vec3(0.0), "
    "sumS = vec3(0.0), sumR = vec3(0.0);\n"
    "    if (uHeroAt.z < 0.0) N.x = -N.x;\n"
    "    N.z = sqrt(max(1.0 - dot(N.xy, N.xy), 0.0));\n"
    "    material(part.a);\n"
    "    // he stands in the light or out of it as a whole, as in the mock-up\n"
    "    vec2 mid = uHeroAt.xy + vec2(wide, uHeroAt.w) * 0.5 - uOrg;\n"
    "    float back = pow(max(1.0 - N.z, 0.0), 1.5);\n"
    "    for (int i = 0; i < uN; i++) {\n"
    "      vec2 d = uL[i].xy - p;\n"
    "      float r = length(d);\n"
    "      vec3 tint;\n"
    "      float k = power(i, r, mid, tint);\n"
    "      if (k <= 0.0) continue;\n"
    "      if (i == uGem) tint *= glass(-d, -26.0);\n"
    "      float lz = FIG_Z.x + FIG_Z.y * r;\n"
    "      vec2 dn = d + uS[i].xy * lz;\n"
    "      vec3 l = normalize(vec3(dn, lz * uS[i].z)), h = normalize(l + "
    "vec3(0.0, 0.0, 1.0));\n"
    "      sumD += tint * (k * max((dot(N, l) + soft) / (1.0 + soft), 0.0));\n"
    "      sumS += tint * (k * max(pow(max(dot(N, h), 0.0), gloss) - "
    "pow(max(h.z, 0.0), gloss), 0.0));\n"
    "      sumR += tint * (k * back * max(dot(dn / max(length(dn), 0.001), "
    "N.xy), 0.0));\n"
    "    }\n"
    "    if (uRays > 0) {\n"
    "      vec3 h = normalize(rl + vec3(0.0, 0.0, 1.0));\n"
    "      sumD += ray.rgb * max((dot(N, rl) + soft) / (1.0 + soft), 0.0);\n"
    "      sumS += ray.rgb * max(pow(max(dot(N, h), 0.0), gloss) - pow(h.z, "
    "gloss), 0.0);\n"
    "      sumR += ray.rgb * (back * max(dot(-uSlant, N.xy), 0.0));\n"
    "    }\n"
    "    float crease = part.b / 255.0;\n"
    "    // light that wraps round cloth is spread thinner\n"
    "    dif = sumD * (HERO_GAIN * crease / (1.0 + soft));\n"
    "    vec3 side = steps8(sumR * (uStrength * RIM_GAIN * rim));\n"
    "    spc = steps8(sumS * (uStrength * uShine * SPEC_GAIN * spec * "
    "crease)) + side;\n"
    "    share = dot(side, vec3(1.0)) / max(dot(spc, vec3(1.0)), 1e-3);\n"
    "  } else {\n"
    "    vec3 flat_ = textureLod(uF0, uv, 0.0).rgb;\n"
    "    vec4 a = textureLod(uF1, uv, 0.0), b = textureLod(uF2, uv, 0.0);\n"
    "    // The cloth and the gold threads of a save room, by their colour: "
    "cloth\n"
    "    // is flatter, has no highlight and takes more light.\n"
    "    vec3 k8 = c * 255.0;\n"
    "    bool save = uGem >= 0 && fig < 0.5;\n"
    "    bool gold = save && ((k8.r > 23.5 && k8.r - k8.g > 5.5 && k8.g >= "
    "0.65 * k8.r && k8.r - k8.b > 13.5) || (k8.r > 89.5 && k8.g >= 0.4 * k8.r "
    "&& k8.b < 0.4 * k8.r));\n"
    "    bool cloth = save && !gold && k8.r > 15.5 && max(k8.g, k8.b) < 0.65 * "
    "k8.r;\n"
    "    vec3 N = normalize(vec3((m.rg * 255.0 - 128.0) / 127.0 * uRelief * "
    "(1.0 - fig) * (cloth ? 0.55 : 1.0), 1.0));\n"
    "    float solid = smoothstep(0.02, 0.2, m.b);  // the void gets no light\n"
    "    vec3 hue = flat_ * (solid * (1.0 - fig) / max(dot(flat_, LUMA), "
    "1e-4));\n"
    "    dif = hue * (max(dot(N, a.xyz), 0.0) + max(dot(N, b.xyz), 0.0)) + "
    "flat_ * (HERO_GAIN * fig);\n"
    "    spc = hue * (shiny(N, a) + shiny(N, b));\n"
    "    if (uGem >= 0) {\n"
    "      vec2 d = uL[uGem].xy - p;\n"
    "      float r = length(d);\n"
    "      vec3 tint;\n"
    "      float k = power(uGem, r, p, tint) * mix(solid, HERO_GAIN, fig);\n"
    "      // a figure and front stone stand before the crystal, cloth never\n"
    "      float front = cloth || gold ? 0.0 : m.b;\n"
    "      if (k > 0.0) {\n"
    "        tint *= glass(-d, fig > 0.5 ? -26.0 : front > 0.45 ? -30.0 : "
    "40.0);\n"
    "        float lz = mix(mix(Z_BACK, Z_FRONT, smoothstep(0.3, 1.0, front)) "
    "+ "
    "LIFT * r, FIG_Z.x + FIG_Z.y * r, fig);\n"
    "        vec3 l = normalize(vec3(d + uS[uGem].xy * lz, lz * uS[uGem].z));\n"
    "        dif += tint * (k * max(dot(N, l), 0.0));\n"
    "        spc += tint * (k * (1.0 - fig) * shiny(N, l));\n"
    "      }\n"
    "      dif *= cloth ? 1.5 : gold ? 1.25 : 1.0;\n"
    "      spc *= cloth ? 0.0 : gold ? 3.5 : 1.0;\n"
    "      // the colours of the glass show on dark cloth too\n"
    "      float top = max(dif.r, max(dif.g, dif.b)), low = min(dif.r, "
    "min(dif.g, dif.b));\n"
    "      sheen = PROJECT * (1.0 - fig) * smoothstep(0.3, 0.8, 1.0 - low / "
    "max(top, 0.001));\n"
    "    }\n"
    "    if (uRays > 0) {\n"
    "      dif += ray.rgb * (mix(solid, HERO_GAIN, fig) * max(dot(N, rl), "
    "0.0));\n"
    "      spc += ray.rgb * (solid * (1.0 - fig) * shiny(N, rl));\n"
    "      extra = steps8(ray.rgb * uStrength) * (RAY_SHOW * solid * (1.0 - "
    "fig));\n"
    "    }\n"
    "    spc = steps8(spc * (uStrength * uShine * SPEC_GAIN));\n"
    "  }\n"
    "  dif = steps8(dif * (uStrength * DIFF_GAIN));\n"
    "  vec4 glow = textureLod(uF3, uv, 0.0);\n"
    "  // no glow on the sky: there it is only loose dots\n"
    "  glow.rgb = steps8(glow.rgb * (GLOW_GAIN * uStrength * mix(m.a, 1.0, "
    "fig)));\n"
    "  // The glass does not get dark. The hall gets dark, but for its panes.\n"
    "  float dark = m.a;\n"
    "  if (uRays == 1) {\n"
    "    dark *= 1.0 - ray.a;\n"
    "    extra += c * (ray.a * PANE_GLOW * (1.0 - fig));\n"
    "  } else if (uRays == 2) dark = max(dark, 1.0 - ray.a);\n"
    "  vec3 base = c * mix(vec3(1.0), AMB_DARK, uDark * mix(dark, HERO_DARK, "
    "fig));\n"
    "  // sheen: black cloth still answers to light, softly\n"
    "  vec3 add = dif * (c + sheen) + spc * (0.25 + mix(vec3(dot(c, LUMA)), c, "
    "share)) + extra;\n"
    "  add = mix(add, KNEE + (1.0 - KNEE) * (1.0 - exp(-max(add - KNEE, 0.0) / "
    "(1.0 - KNEE))), step(KNEE, add));\n"
    "  // a flame keeps its colour: a sprite, or bright pixels of the wall\n"
    "  float own = glow.a * max(fig, smoothstep(0.5, 0.75, max(c.r, max(c.g, "
    "c.b))));\n"
    "  o = vec4(cut15(mix(base + add - base * min(add, 1.0) + glow.rgb, c, "
    "own), c), s.a);\n"
    "  if (uRays > 0) {\n"
    "    vec3 air = uRays == 2 && m.a < 0.5 && fig < 0.5 ? texelFetch(uSky, "
    "ivec2(g), 0).rgb : texelFetch(uAir, ivec2(g), 0).rgb;\n"
    "    o.rgb += air - o.rgb * air;\n"
    "  }\n"
    "}\n";

#endif
