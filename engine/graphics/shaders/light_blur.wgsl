// Removes the sampling noise of the light pass without crossing depth edges. Needs common and screen.
@group(1) @binding(0) var light: texture_2d<f32>;
@group(1) @binding(2) var scene_depth: texture_depth_2d;

@fragment
fn fs_main(@builtin(position) clip: vec4f) -> @location(0) vec4f {
    let pixel = vec2i(clip.xy);
    let limit = vec2i(textureDimensions(light)) - 1;
    let full = vec2i(textureDimensions(scene_depth)) - 1;
    let center = depth_metres(textureLoad(scene_depth, min(pixel * 2 + 1, full), 0));
    var sum = vec4f(0.0);
    var weight = 0.0;
    for (var y = -2; y <= 1; y++) {
        for (var x = -2; x <= 1; x++) {
            let at = clamp(pixel + vec2i(x, y), vec2i(0), limit);
            let metres = depth_metres(textureLoad(scene_depth, min(at * 2 + 1, full), 0));
            let w = max(1.0 - abs(metres - center) / (0.06 * center + 0.05), 0.001);
            sum += textureLoad(light, at, 0) * w;
            weight += w;
        }
    }
    return sum / weight;
}
