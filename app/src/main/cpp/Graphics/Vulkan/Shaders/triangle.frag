#version 450

layout(location = 0) in vec3 vertexColor;
layout(location = 0) out vec4 outputColor;

layout(push_constant) uniform OverlayData {
    uint mode;
    uint textScale;
    uint lineCount;
    uint charactersPerLine;
    uint originX;
    uint originY;
    uint packedText[24];
} pushData;

uint GlyphBits(uint character) {
    switch (character) {
        case 65u: return 0x5beau; // A
        case 66u: return 0x3aebu; // B
        case 67u: return 0x624eu; // C
        case 68u: return 0x3b6bu; // D
        case 69u: return 0x72cfu; // E
        case 70u: return 0x12cfu; // F
        case 71u: return 0x6b4eu; // G
        case 72u: return 0x5bedu; // H
        case 73u: return 0x7497u; // I
        case 74u: return 0x2b24u; // J
        case 75u: return 0x5aedu; // K
        case 76u: return 0x7249u; // L
        case 77u: return 0x5bfdu; // M
        case 78u: return 0x5ffdu; // N
        case 79u: return 0x2b6au; // O
        case 80u: return 0x12ebu; // P
        case 81u: return 0x6f6au; // Q
        case 82u: return 0x5aebu; // R
        case 83u: return 0x388eu; // S
        case 84u: return 0x2497u; // T
        case 85u: return 0x7b6du; // U
        case 86u: return 0x2b6du; // V
        case 87u: return 0x5fedu; // W
        case 88u: return 0x5aadu; // X
        case 89u: return 0x24adu; // Y
        case 90u: return 0x72a7u; // Z
        case 48u: return 0x7b6fu; // 0
        case 49u: return 0x749au; // 1
        case 50u: return 0x72a3u; // 2
        case 51u: return 0x38a3u; // 3
        case 52u: return 0x49edu; // 4
        case 53u: return 0x38cfu; // 5
        case 54u: return 0x2aceu; // 6
        case 55u: return 0x24a7u; // 7
        case 56u: return 0x2aaau; // 8
        case 57u: return 0x39aau; // 9
        case 43u: return 0x25d2u; // +
        case 45u: return 0x01c0u; // -
        case 46u: return 0x2000u; // .
        case 47u: return 0x12a4u; // /
        case 58u: return 0x0410u; // :
        default: return 0u;
    }
}

uint CharacterAt(uint index) {
    uint packed = pushData.packedText[index >> 2u];
    uint byteOffset = (index & 3u) * 8u;
    return (packed >> byteOffset) & 0xffu;
}

void main() {
    if (pushData.mode == 0u) {
        outputColor = vec4(vertexColor, 1.0);
        return;
    }

    int scale = int(max(pushData.textScale, 1u));
    int localX = int(gl_FragCoord.x) - int(pushData.originX);
    int localY = int(gl_FragCoord.y) - int(pushData.originY);
    int cellWidth = 4 * scale;
    int cellHeight = 6 * scale;
    int line = localY / cellHeight;
    int column = localX / cellWidth;
    if (localX < 0 || localY < 0 || line >= int(pushData.lineCount) ||
        column >= int(pushData.charactersPerLine)) {
        discard;
    }

    int glyphRow = (localY % cellHeight) / scale;
    int glyphColumn = (localX % cellWidth) / scale;
    uint textIndex = uint(line) * pushData.charactersPerLine + uint(column);
    uint bits = GlyphBits(CharacterAt(textIndex));
    bool glyphPixel = glyphRow < 5 && glyphColumn < 3 &&
        (bits & (1u << uint(glyphRow * 3 + glyphColumn))) != 0u;

    if (glyphPixel) {
        outputColor = vec4(0.91, 0.95, 1.0, 1.0);
    } else {
        outputColor = vec4(0.025, 0.040, 0.065, 1.0);
    }
}
