// Sun shadows and surface shading. Needs common.wgsl.
@group(1) @binding(0) var shadow_atlas: texture_depth_2d;
@group(1) @binding(1) var shadow_sampler: sampler_comparison;

fn sample_cascade(index: i32, position: vec3f) -> f32 {
    let clip = frame.shadow_matrices[index] * vec4f(position, 1.0);
    let local = vec2f(clip.x * 0.5 + 0.5, 0.5 - clip.y * 0.5);
    let texel = frame.cascade_ends.w;
    // Stay inside this cascade's third of the atlas, filter kernel included.
    let margin = texel * 2.0;
    let inside = clamp(local, vec2f(margin), vec2f(1.0 - margin));
    var lit = 0.0;
    for (var y = -1; y <= 1; y++) {
        for (var x = -1; x <= 1; x++) {
            let tap = inside + vec2f(f32(x), f32(y)) * texel;
            let uv = vec2f((tap.x + f32(index)) / 3.0, tap.y);
            lit += textureSampleCompareLevel(shadow_atlas, shadow_sampler, uv, clip.z);
        }
    }
    return lit / 9.0;
}

fn sun_visibility(position: vec3f, normal: vec3f) -> f32 {
    let distance = length(position - frame.camera_time.xyz);
    if (distance >= frame.cascade_ends.z) {
        return 1.0;
    }
    var index = 2;
    if (distance < frame.cascade_ends.x) {
        index = 0;
    } else if (distance < frame.cascade_ends.y) {
        index = 1;
    }
    let offset = position + normal * (0.05 + 0.08 * f32(index * index));
    let lit = sample_cascade(index, offset);
    let fade = smoothstep(frame.cascade_ends.z * 0.85, frame.cascade_ends.z, distance);
    return mix(lit, 1.0, fade);
}

fn shade(albedo: vec3f, normal: vec3f, position: vec3f, translucency: f32) -> vec3f {
    let sun = frame.sun_direction.xyz;
    let facing = dot(normal, sun);
    let direct = max(facing, 0.0) + translucency * (0.5 + 0.5 * max(-facing, 0.0));
    let visibility = sun_visibility(position, normal) * (1.0 - 0.75 * frame.sun_direction.w);
    let sky_light = mix(frame.ambient_ground.rgb,
                        mix(frame.sky_horizon.rgb, frame.sky_zenith.rgb, 0.4),
                        0.5 + 0.5 * normal.y);
    let wet = frame.sky_zenith.w;
    let base = albedo * (1.0 - 0.35 * wet);
    var color = base * (frame.sun_color.rgb * direct * visibility + sky_light * 0.62);
    for (var i = 0; i < 16; i += 2) {
        let light = frame.lights[i];
        let offset = light.xyz - position;
        let distance = length(offset);
        if (distance < light.w) {
            let falloff = 1.0 - distance / light.w;
            let lambert = 0.25 + 0.75 * max(dot(normal, offset / max(distance, 0.05)), 0.0);
            color += base * frame.lights[i + 1].rgb * (falloff * falloff * lambert);
        }
    }
    // Wet ground picks up a soft reflection of the sky.
    let view = normalize(frame.camera_time.xyz - position);
    let fresnel = pow(1.0 - max(dot(view, normal), 0.0), 5.0);
    color += frame.sky_horizon.rgb * fresnel * wet * 0.35 * max(normal.y, 0.0);
    return color;
}
