// Scanned images, one layer per kind of surface. The order matches tools/pack_assets.py.
@group(1) @binding(2) var scan_colors: texture_2d_array<f32>;
@group(1) @binding(3) var scan_sampler: sampler;
@group(1) @binding(4) var scan_details: texture_2d_array<f32>; // normal x, normal y, roughness

const SCAN_WOOD = 0u;
const SCAN_ROOF = 1u;
const SCAN_DIRT = 2u;
const SCAN_SAND = 3u;
const SCAN_GRASSLAND = 4u;
const SCAN_WOODLAND = 5u;
const SCAN_ROCK = 6u;
const SCAN_BARK = 7u;

// Average colour of each layer, printed by tools/pack_assets.py. Dividing by it leaves only the
// variation, so that the game's own palette still decides how bright and warm things are.
const SCAN_MEANS = array<vec3f, 13>(
    vec3f(0.0770, 0.0547, 0.0415), // wood
    vec3f(0.1870, 0.0699, 0.0212), // roof
    vec3f(0.1458, 0.0906, 0.0434), // dirt
    vec3f(0.2908, 0.1559, 0.0773), // sand
    vec3f(0.3728, 0.2665, 0.1769), // grassland
    vec3f(0.1967, 0.1661, 0.0818), // woodland
    vec3f(0.2205, 0.1380, 0.0794), // rock
    vec3f(0.1266, 0.0811, 0.0493), // bark
    vec3f(0.1191, 0.0520, 0.0221), // crate
    vec3f(0.0627, 0.0256, 0.0101), // barrel
    vec3f(0.1197, 0.0707, 0.0386), // boulder
    vec3f(0.1349, 0.1332, 0.0181), // foliage
    vec3f(0.0700, 0.0789, 0.0181), // grass
);

struct Scan {
    tone: vec3f,     // colour relative to the layer's average
    slope: vec3f,    // added to the surface normal, in world space
    roughness: f32,
}

fn scan_mean(layer: u32) -> vec3f {
    var means = SCAN_MEANS;
    return means[layer];
}

// Colour is pulled a little towards grey, or strongly coloured flecks would overpower the palette.
fn scan_tone(layer: u32, uv: vec2f, dx: vec2f, dy: vec2f) -> vec3f {
    let tone = textureSampleGrad(scan_colors, scan_sampler, uv, layer, dx, dy).rgb / scan_mean(layer);
    return min(mix(vec3f(dot(tone, vec3f(0.3333))), tone, 0.6), vec3f(3.5));
}

// The image's own colour, for people.
fn read_portrait(layer: u32, uv: vec2f, dx: vec2f, dy: vec2f, u_axis: vec3f, v_axis: vec3f) -> Scan {
    let color = textureSampleGrad(scan_colors, scan_sampler, uv, layer, dx, dy).rgb;
    let detail = textureSampleGrad(scan_details, scan_sampler, uv, layer, dx, dy).xyz;
    let tilt = detail.xy * 2.0 - 1.0;
    let rise = sqrt(max(1.0 - dot(tilt, tilt), 0.05));
    return Scan(color, (u_axis * tilt.x - v_axis * tilt.y) / rise, detail.z);
}

// u_axis and v_axis are the world directions in which the image runs right and down.
fn read_scan(layer: u32, uv: vec2f, dx: vec2f, dy: vec2f, u_axis: vec3f, v_axis: vec3f) -> Scan {
    let detail = textureSampleGrad(scan_details, scan_sampler, uv, layer, dx, dy).xyz;
    let tilt = detail.xy * 2.0 - 1.0;
    let rise = sqrt(max(1.0 - dot(tilt, tilt), 0.05));
    return Scan(scan_tone(layer, uv, dx, dy), (u_axis * tilt.x - v_axis * tilt.y) / rise, detail.z);
}
