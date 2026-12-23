// Lit, untextured geometry with distance haze. Colours are display-referred (sRGB) on the CPU side
// and are linearised here, because the surface format is not an sRGB one.
struct Uniforms {
    model_view_projection: mat4x4f,
    model: mat4x4f,
    color: vec4f,
    sun_direction: vec4f,
    camera_position: vec4f,
    sky_color: vec4f,
}

@group(0) @binding(0) var<uniform> uniforms: Uniforms;

struct VertexOutput {
    @builtin(position) clip_position: vec4f,
    @location(0) world_position: vec3f,
    @location(1) normal: vec3f,
}

@vertex
fn vs_main(@location(0) position: vec3f, @location(1) normal: vec3f) -> VertexOutput {
    var output: VertexOutput;
    output.clip_position = uniforms.model_view_projection * vec4f(position, 1.0);
    output.world_position = (uniforms.model * vec4f(position, 1.0)).xyz;
    // Cubes are flat shaded, so axis scaling does not skew these normals.
    output.normal = (uniforms.model * vec4f(normal, 0.0)).xyz;
    return output;
}

@fragment
fn fs_main(input: VertexOutput) -> @location(0) vec4f {
    let albedo = pow(uniforms.color.rgb, vec3f(2.2));
    let sky = pow(uniforms.sky_color.rgb, vec3f(2.2));
    let normal = normalize(input.normal);
    let sun = max(dot(normal, -uniforms.sun_direction.xyz), 0.0);
    let hemisphere = 0.5 + 0.5 * normal.y;
    let lit = albedo * (sun * vec3f(1.0, 0.93, 0.8) + hemisphere * sky * 0.5);
    let distance = length(uniforms.camera_position.xyz - input.world_position);
    let haze = 1.0 - exp(-distance * 0.012);
    return vec4f(pow(mix(lit, sky, haze), vec3f(1.0 / 2.2)), 1.0);
}
