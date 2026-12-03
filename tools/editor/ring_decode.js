// SPDX-License-Identifier: AGPL-3.0-or-later
// SOTNRING layout reference: tools/pc/ring_decode.py (see its parity test).
const RING_HEADER_BYTES = 84;

class RingDecoder {
  constructor(bytes) {
    this.bytes = bytes;
    this.view = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
    const v = this.view;
    const h = this.header = {
      magic: this.text(0, 8),
      version: v.getUint32(8, true),
      header_bytes: v.getUint32(12, true),
      record_bytes: v.getUint32(16, true),
      fps: v.getUint16(20, true), count: v.getUint16(22, true),
      max_w: v.getUint16(24, true), max_h: v.getUint16(26, true),
      format: v.getUint32(28, true), capture_us: v.getUint32(32, true),
      game_version: this.text(36, 32), platform: this.text(68, 16),
    };
    if (h.magic !== "SOTNRING" || h.format !== 1 ||
        ![1, 2].includes(h.version) ||
        h.record_bytes !== (h.version === 1 ? 68 : 72) ||
        h.header_bytes < RING_HEADER_BYTES || h.header_bytes > bytes.length) {
      throw new Error("Unsupported ring format");
    }
    this.offset = h.header_bytes;
    this.frames = [];
  }

  text(at, length) {
    let text = "";
    for (const byte of this.bytes.subarray(at, at + length)) {
      if (byte === 0) break;
      text += byte < 128 ? String.fromCharCode(byte) : "\uFFFD";
    }
    return text;
  }

  readAvailable(available) {
    const h = this.header;
    const v = this.view;
    const names = h.version === 1 ? 36 : 40;
    const hasPad = h.version === 2 && h.header_bytes >= RING_HEADER_BYTES + 4 &&
      this.text(RING_HEADER_BYTES, 4) === "PAD1";
    while (this.frames.length < h.count && this.offset + h.record_bytes <= available) {
      const at = this.offset;
      const w = v.getUint16(at + 24, true);
      const hgt = v.getUint16(at + 26, true);
      if (!w || !hgt || w > h.max_w || hgt > h.max_h) {
        throw new Error("Invalid ring frame dimensions");
      }
      const start = at + h.record_bytes;
      const end = start + w * hgt * 2;
      if (end > available) break;
      const rec = {
        frame: v.getUint32(at, true), ms: v.getUint32(at + 4, true),
        player_x: v.getInt32(at + 8, true), player_y: v.getInt32(at + 12, true),
        camera_x: v.getInt32(at + 16, true), camera_y: v.getInt32(at + 20, true),
        w, h: hgt,
        room: v.getInt16(at + 28, true),
        cell_x: v.getInt16(at + 30, true), cell_y: v.getInt16(at + 32, true),
        stage: v.getUint8(at + 34), inverted: v.getUint8(at + 35),
        game_state: h.version >= 2 ? v.getUint8(at + 36) : "",
        engine_step: h.version >= 2 ? v.getUint8(at + 37) : "",
        pad: hasPad ? v.getUint16(at + 38, true) : "",
        stage_name: this.text(at + names, 8), aspect: this.text(at + names + 8, 8),
        character: this.text(at + names + 16, 8), lang: this.text(at + names + 24, 8),
      };
      this.frames.push([rec, this.bytes.subarray(start, end)]);
      this.offset = end;
    }
  }
}

function rgb565ToRgba(pixels, rgba) {
  for (let i = 0, j = 0; i < pixels.length; i += 2, j += 4) {
    const v = pixels[i] | (pixels[i + 1] << 8);
    const r = v >> 11, g = (v >> 5) & 63, b = v & 31;
    rgba[j] = (r << 3) | (r >> 2);
    rgba[j + 1] = (g << 2) | (g >> 4);
    rgba[j + 2] = (b << 3) | (b >> 2);
    rgba[j + 3] = 255;
  }
}

if (typeof module !== "undefined") module.exports = {RingDecoder, rgb565ToRgba};
