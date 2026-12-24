// Puts contact shading and light shafts onto the scene at full size. Needs common and screen.
@group(1) @binding(0) var scene: texture_2d<f32>;
@group(1) @binding(2) var light: texture_2d<f32>;
@group(1) @binding(4) var scene_depth: texture_depth_2d;

@fragment
fn fs_main(@builtin(position) clip: vec4f) -> @location(0) vec4f {
    let pixel = vec2i(clip.xy);
    let color = textureLoad(scene, pixel, 0).rgb;
    let full = vec2i(textureDimensions(scene_depth)) - 1;
    let limit = vec2i(textureDimensions(light)) - 1;
    let center = depth_metres(textureLoad(scene_depth, pixel, 0));
    // Smooth enlargement that only mixes samples from the same surface.
    let at = clip.xy * 0.5 - 0.5;
    let corner = vec2i(floor(at));
    let f = fract(at);
    var sum = vec4f(0.0);
    var weight = 0.0;
    for (var i = 0; i < 4; i++) {
        let step = vec2i(i & 1, i >> 1u);
        let tap = clamp(corner + step, vec2i(0), limit);
        let metres = depth_metres(textureLoad(scene_depth, min(tap * 2 + 1, full), 0));
        let share = select(1.0 - f, f, step == vec2i(1));
        let w = (share.x * share.y + 0.001) * max(1.0 - abs(metres - center) / (0.06 * center + 0.05), 0.001);
        sum += textureLoad(light, tap, 0) * w;
        weight += w;
    }
    let air = sum / weight;
    // Direct sun reaches into corners that skylight does not, so bright surfaces darken less.
    let bright = dot(color, vec3f(0.3, 0.5, 0.2));
    let open = mix(air.a, 1.0, clamp(bright * 0.45, 0.0, 0.6));
    return vec4f(color * open + air.rgb, 1.0);
}
