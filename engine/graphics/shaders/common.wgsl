// Shared by every scene shader. Mirrors FrameUniforms in renderer.cpp. All colours are linear.
struct Frame {
    view_projection: mat4x4f,
    inverse_view_projection: mat4x4f,
    shadow_matrices: array<mat4x4f, 3>,
    camera_time: vec4f,      // xyz camera position, w seconds
    sun_direction: vec4f,    // xyz towards the sun or moon, w cloud cover
    sun_color: vec4f,        // rgb light colour times intensity, w star brightness
    sky_zenith: vec4f,       // rgb, w wetness
    sky_horizon: vec4f,      // rgb, w fog density
    ambient_ground: vec4f,   // rgb, w fog height falloff
    cascade_ends: vec4f,     // xyz far distance of each cascade, w shadow texel size in UV
    wind: vec4f,             // xz direction times strength, z reach of fine surface detail, w grass fade distance
    disc_color: vec4f,       // rgb sun or moon disc, w terrain hole radius for the far mesh
    surfaces: vec4f,         // x is 1 once the scanned images are loaded, y height above which snow lies
    lights: array<vec4f, 16>, // pairs: xyz position and w reach, then rgb colour
}

@group(0) @binding(0) var<uniform> frame: Frame;

fn hash21(p: vec2f) -> f32 {
    var q = fract(vec3f(p.xyx) * 0.1031);
    q += dot(q, q.yzx + 33.33);
    return fract((q.x + q.y) * q.z);
}

fn value_noise(p: vec2f) -> f32 {
    let cell = floor(p);
    let f = fract(p);
    let u = f * f * (3.0 - 2.0 * f);
    return mix(mix(hash21(cell), hash21(cell + vec2f(1.0, 0.0)), u.x),
               mix(hash21(cell + vec2f(0.0, 1.0)), hash21(cell + vec2f(1.0, 1.0)), u.x), u.y);
}

fn fbm(p: vec2f, octaves: i32) -> f32 {
    var sum = 0.0;
    var amplitude = 0.5;
    var q = p;
    for (var i = 0; i < octaves; i++) {
        sum += amplitude * value_noise(q);
        q = mat2x2f(1.6, 1.2, -1.2, 1.6) * q;
        amplitude *= 0.5;
    }
    return sum;
}

// Clear-sky colour without the disc or clouds. Distance haze uses the same function, so far
// terrain melts into the sky behind it.
fn sky_gradient(direction: vec3f) -> vec3f {
    let up = clamp(direction.y, 0.0, 1.0);
    var color = mix(frame.sky_horizon.rgb, frame.sky_zenith.rgb, pow(up, 0.45));
    let towards_sun = max(dot(direction, frame.sun_direction.xyz), 0.0);
    let glow = pow(towards_sun, 6.0) * 0.18 + pow(towards_sun, 48.0) * 0.35;
    return color + frame.sun_color.rgb * glow * (1.0 - 0.8 * frame.sun_direction.w) * 0.25;
}

fn apply_fog(color: vec3f, world_position: vec3f) -> vec3f {
    let offset = world_position - frame.camera_time.xyz;
    let distance = length(offset);
    let direction = offset / max(distance, 0.001);
    let falloff = frame.ambient_ground.w;
    // Closed-form integral of exponential height fog along the view ray.
    let rise = direction.y * falloff * distance;
    let slope = select((1.0 - exp(-rise)) / rise, 1.0 - 0.5 * rise, abs(rise) < 0.001);
    let start = exp(-max(frame.camera_time.y, 0.0) * falloff);
    let amount = 1.0 - exp(-frame.sky_horizon.w * start * distance * slope);
    return mix(color, sky_gradient(vec3f(direction.x, max(direction.y, 0.02), direction.z)),
               clamp(amount, 0.0, 1.0));
}
