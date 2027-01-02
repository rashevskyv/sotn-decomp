// SPDX-License-Identifier: AGPL-3.0-or-later
// The crystal of the save rooms on the GPU: GEM and GLASS of the approved
// mock-up (research/web/lighting/index.html). The caller adds #version and
// precision lines. Canvas row 0 is the top: no flip.
#ifndef SAVE_LIGHT_GLSL_H
#define SAVE_LIGHT_GLSL_H

// Stained glass of a texel: its hue, lit through. Dark texels are the lead.
#define SAVE_LIGHT_GLASS_OF                                                    \
    "vec3 glassOf(vec4 t) {\n"                                                 \
    "  float v = max(t.r, max(t.g, t.b));\n"                                   \
    "  return t.a < 0.5 ? vec3(0.0) : mix(t.rgb / max(v, 0.01), vec3(1.0), "   \
    "0.06) * pow(smoothstep(0.10, 0.55, v), 0.7);\n"                           \
    "}\n"

// aPos: game px from the middle of the crystal; uMid: that in the canvas
static const char SAVE_LIGHT_GEM_VS[] =
    "layout(location = 0) in vec2 aPos;\n"
    "layout(location = 1) in vec2 aUv;\n"
    "layout(location = 2) in vec3 aCol;\n"
    "uniform vec2 uMid, uSize;\n"
    "out vec2 vUv; out vec3 vCol;\n"
    "void main() {\n"
    "  vUv = aUv;\n"
    "  vCol = aCol;\n"
    "  gl_Position = vec4((aPos + uMid) / uSize * 2.0 - 1.0, 0.0, 1.0);\n"
    "}\n";

// Triangles and wires, blend out = c + dst * a. aUv: px of the atlas, x < 0
// is plain white. aCol: colour factor, kind and opacity. Kinds: 1 wire
// (additive B + F/4), 2 glass in front, 3 glass behind, 4 coffin outside,
// 5 coffin inside, 6 the glow at the light (aUv -1..1).
static const char SAVE_LIGHT_GEM_FS[] =
    "in vec2 vUv; in vec3 vCol;\n"
    "out vec4 o;\n"
    "uniform sampler2D uTex;\n"
    "uniform vec3 uAmb;\n"
    "uniform float uBeat;   // heartbeat, 0: out\n"
    "uniform float uFade;\n"
    "uniform vec2 uRes, uOrg; // target px: in a canvas px, of canvas px 0,0\n"
    "uniform vec2 uMid;\n"
    "uniform int uMark;     // 1: only alpha .5, the pixel is lit already\n"
    "uniform int uDots;     // sotn.ini dithering; 0: smooth 8 bit light\n"
    "const float BAYER[16] = float[16](0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, "
    "6.0, 3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0);\n" //
    SAVE_LIGHT_GLASS_OF
    "// x in n steps, dithered; smooth with the dithering off\n"
    "float stepped(float x, float n, float d) { return uDots != 0 ? floor(x * n + d) / n : x; }\n"
    "void main() {\n"
    "  int kind = int(vCol.y + 0.5);\n"
    "  vec2 p = (gl_FragCoord.xy - uOrg) / uRes;\n"
    "  ivec2 b = ivec2(floor(p)) & 3;\n"
    "  float dither = (BAYER[b.y * 4 + b.x] + 0.5) / 16.0;\n"
    "  if (kind == 6) {\n"
    "    float d = length(vUv);\n"
    "    if (d >= 1.0) discard;\n"
    "    vec3 c = min(vec3(1.0, 0.9, 0.72) * (exp(-d * d * 9.0) * 1.3 + 0.25 * "
    "(1.0 - d) * (1.0 - d)) * min(uBeat, 1.6) * uFade, 1.0);\n"
    "    // where it shows it counts as lit: else the room light dims it with\n"
    "    // the wall as soon as the coffin shades that. The dots are only at\n"
    "    // its faint rim\n"
    "    if (uMark == 1) {\n"
    "      if (uDots != 0 ? c.r * 4.0 <= dither : c.r <= 0.0) discard;\n"
    // smooth: alpha .25 .. .45 is the share of "lit already" (ROOM_LIGHT_P5)
    "      o = vec4(0.0, 0.0, 0.0, uDots != 0 || c.r >= 0.25 ? 0.5 : 0.25 + c.r * 0.8);\n"
    "      return;\n"
    "    }\n"
    "    vec3 k = min(floor(c * 31.0 + dither), 31.0);\n"
    "    o = vec4(uDots != 0 ? (k * 8.0 + floor(k / 4.0)) / 255.0 : c, 1.0);\n"
    "    return;\n"
    "  }\n"
    "  vec4 t = vUv.x < 0.0 ? vec4(1.0) : texelFetch(uTex, "
    "ivec2(floor(vUv)), 0);\n"
    "  if (t.a < 0.5) discard;\n"
    "  // a wire adds to the wall, which the light has still to reach\n"
    "  if (uMark == 1 && kind == 1) discard;\n"
    "  if (uMark == 1) { o = vec4(0.0, 0.0, 0.0, 0.5); return; }\n"
    "  vec2 far2 = p - uMid, q = far2 / 18.0;\n"
    "  float uF = vCol.z;\n"
    "  if (kind == 2 || kind == 3) {\n"
    "    vec3 T = glassOf(t), c = T * 0.35;\n"
    "    float a = 0.6;\n"
    "    if (kind == 2) {\n"
    "      float k = stepped(0.55 + exp(-dot(q, q)), 8.0, dither);\n"
    "      c = min(T * k * vCol.x * clamp(uBeat, 0.6, 1.3) * uFade, 1.0);\n"
    "      a = 0.35 * max(T.r, T.g);\n"
    "    }\n"
    "    // the wall seen through is not lit yet and will not be: it gets the\n"
    "    // darkness of the room here, less near the light. A root: there are\n"
    "    // two layers of glass before it\n"
    "    float wall = sqrt(mix(dot(uAmb, vec3(0.3, 0.59, 0.11)), 1.0, "
    "exp(-dot(far2, far2) / 3600.0)));\n"
    "    o = vec4(c * uF, mix(1.0, a, uF) * wall);\n"
    "  } else if (kind >= 4) {\n"
    "    vec3 k = mix(vec3(1.0), uAmb, 0.75);\n"
    "    if (kind == 5) {  // the inside catches the light while it is near\n"
    "      k = uAmb * 0.5 + stepped(1.4 * exp(-dot(q, q) * 0.1), 8.0, dither) "
    "* min(uBeat, 1.0) * uFade;\n"
    "    }\n"
    "    o = vec4(min(t.rgb * k, 1.0) * uF, 1.0 - uF);\n"
    "  } else {\n"
    "    o = vec4(min(t.rgb * vCol.x, 1.0) * 0.25, 1.0);\n"
    "  }\n"
    "}\n";

// What the crystal lets through, seen from the light: one side of the cube
// round it. aPos: x right, y down, z away, the light is the origin. aUv: px of
// the atlas and two barycentrics. aCol: opacity, 1 for the coffin.
static const char SAVE_LIGHT_GLASS_VS[] =
    "layout(location = 0) in vec3 aPos;\n"
    "layout(location = 1) in vec4 aUv;\n"
    "layout(location = 2) in vec2 aCol;\n"
    "uniform int uSide;\n"
    "out vec4 vUv; out vec2 vCol;\n"
    "void main() {\n"
    "  vUv = aUv;\n"
    "  vCol = aCol;\n"
    "  vec3 p = aPos;\n"
    "  vec3 q = uSide == 0 ? vec3(-p.z, -p.y, p.x) : uSide == 1 ? vec3(p.z, "
    "-p.y, -p.x) : uSide == 2 ? vec3(p.x, p.z, p.y)\n"
    "    : uSide == 3 ? vec3(p.x, -p.z, -p.y) : uSide == 4 ? vec3(p.x, -p.y, "
    "p.z) : vec3(-p.x, -p.y, -p.z);\n"
    "  // A near plane half a px from the light. With z = 0 some GPUs keep "
    "what\n"
    "  // is behind the side (w < 0), mirrored.\n"
    "  gl_Position = vec4(q.xy, q.z - 1.0, q.z);\n"
    "}\n";

static const char SAVE_LIGHT_GLASS_FS[] =
    "in vec4 vUv; in vec2 vCol;\n"
    "out vec4 o;\n"
    "uniform sampler2D uTex;\n"
    "uniform float uTint;   // strength of the colours, 1: as they are\n" //
    SAVE_LIGHT_GLASS_OF
    "void main() {\n"
    "  if (vCol.y > 0.5) { o = vec4(vec3(1.0 - vCol.x), 1.0); return; }\n"
    "  vec3 T = glassOf(texelFetch(uTex, ivec2(floor(vUv.xy)), 0));\n"
    "  // a soft lead along the border\n"
    "  T *= smoothstep(0.0, 0.05, min(min(vUv.z, vUv.w), 1.0 - vUv.z - "
    "vUv.w));\n"
    "  T = clamp(mix(vec3(0.5), T, uTint), 0.0, 1.0);\n"
    "  o = vec4(mix(vec3(1.0), T, vCol.x), 1.0);\n"
    "}\n";

#endif
