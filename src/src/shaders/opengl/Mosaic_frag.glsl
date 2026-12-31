in vec2 uv;
in vec4 tint;

out vec4 color;

uniform sampler2D ColorMap;
uniform vec2 TextureDimensions;
uniform float TileSize;

void main() {
    // no early return: a plain ending is the simplest for every driver
    vec2 at = uv;
    if (TileSize > 1.0) {
        vec2 tileUvSize = TileSize / TextureDimensions;
        at = (floor(uv / tileUvSize) + vec2(0.5)) * tileUvSize;
    }
    color = tint * texture(ColorMap, at);
}
