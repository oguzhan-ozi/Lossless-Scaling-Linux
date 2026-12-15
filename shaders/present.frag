#version 450
layout(location = 0) in vec2 vUV;
layout(location = 0) out vec4 oColor;

layout(set = 0, binding = 0) uniform sampler2D uTex;

layout(push_constant) uniform HudPush {
    uint packedChars; // 4-bit nibble per character (pre-encoded on CPU)
    int charCount;
    int hudScale;
    int drawFps;
} pc;

// 5x7 font bitmaps: digits 0..9 and '/' (10)
const uint FONT[11] = uint[11](
    (0x0Eu) | (0x11u << 5) | (0x13u << 10) | (0x15u << 15) | (0x19u << 20) | (0x11u << 25),
    (0x04u) | (0x0Cu << 5) | (0x04u << 10) | (0x04u << 15) | (0x04u << 20) | (0x04u << 25),
    (0x0Eu) | (0x11u << 5) | (0x01u << 10) | (0x06u << 15) | (0x08u << 20) | (0x10u << 25),
    (0x1Fu) | (0x02u << 5) | (0x04u << 10) | (0x06u << 15) | (0x01u << 20) | (0x11u << 25),
    (0x02u) | (0x06u << 5) | (0x0Au << 10) | (0x12u << 15) | (0x1Fu << 20) | (0x02u << 25),
    (0x1Fu) | (0x10u << 5) | (0x1Eu << 10) | (0x01u << 15) | (0x01u << 20) | (0x11u << 25),
    (0x06u) | (0x08u << 5) | (0x10u << 10) | (0x1Eu << 15) | (0x11u << 20) | (0x11u << 25),
    (0x1Fu) | (0x01u << 5) | (0x02u << 10) | (0x04u << 15) | (0x08u << 20) | (0x08u << 25),
    (0x0Eu) | (0x11u << 5) | (0x11u << 10) | (0x0Eu << 15) | (0x11u << 20) | (0x11u << 25),
    (0x0Eu) | (0x11u << 5) | (0x11u << 10) | (0x0Fu << 15) | (0x01u << 20) | (0x02u << 25),
    (0x01u) | (0x02u << 5) | (0x02u << 10) | (0x04u << 15) | (0x08u << 20) | (0x08u << 25)
);

const uint ROW6[11] = uint[11](0x0Eu, 0x0Eu, 0x1Fu, 0x0Eu, 0x02u, 0x0Eu, 0x0Eu, 0x08u, 0x0Eu, 0x0Cu, 0x10u);

bool sampleGlyph(int g, int gx, int gy) {
    if (g < 0 || g >= 11 || gx < 0 || gx >= 5 || gy < 0 || gy >= 7) return false;
    uint row = (gy < 6) ? ((FONT[g] >> (gy * 5)) & 0x1Fu) : ROW6[g];
    return ((row >> (4 - gx)) & 1u) != 0u;
}

void main() {
    vec3 rgb = texture(uTex, vUV).rgb;

    if (pc.drawFps != 0 && pc.charCount > 0 && gl_FragCoord.y < 160.0 && gl_FragCoord.x < 640.0) {
        int s = max(pc.hudScale, 2);
        int marginX = 8 * s;
        int marginY = 6 * s;
        int padIn = 3 * s;
        int boxW = pc.charCount * 6 * s + padIn * 2;
        int boxH = 7 * s + padIn * 2;
        ivec2 px = ivec2(gl_FragCoord.xy);

        if (px.x >= marginX && px.y >= marginY && px.x < marginX + boxW && px.y < marginY + boxH) {
            int lx = px.x - marginX - padIn;
            int ly = px.y - marginY - padIn;
            bool hit = false;
            if (lx >= 0 && ly >= 0 && ly < 7 * s) {
                int charIdx = lx / (6 * s);
                int cx = (lx % (6 * s)) / s;
                int cy = ly / s;
                if (charIdx < pc.charCount && cx < 5) {
                    int g = int((pc.packedChars >> (uint(charIdx) * 4u)) & 0xFu);
                    hit = sampleGlyph(g, cx, cy);
                }
            }
            rgb = hit ? vec3(0.83, 0.83, 0.83) : (rgb * 0.35);
        }
    }

    // 254/255 premultiplied alpha keeps 99.6% opacity visually indistinguishable
    // while preventing GNOME Mutter from treating the overlay as an opaque occluder.
    oColor = vec4(rgb * 0.996, 0.996);
}
