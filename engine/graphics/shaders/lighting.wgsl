// Sun shadows and surface shading. Needs common.wgsl.
@group(1) @binding(0) var shadow_atlas: texture_depth_2d;
@group(1) @binding(1) var shadow_sampler: sampler_comparison;

// One filtered sample is enough where the surface itself is ragged, as leaves are.
fn sample_cascade(index: i32, position: vec3f, soft: bool) -> f32 {
    let clip = frame.shadow_matrices[index] * vec4f(position, 1.0);
    let local = vec2f(clip.x * 0.5 + 0.5, 0.5 - clip.y * 0.5);
    let texel = frame.cascade_ends.w;
    // Stay inside this cascade's third of the atlas, filter kernel included.
    let margin = texel * 2.0;
    let inside = clamp(local, vec2f(margin), vec2f(1.0 - margin));
    if (!soft) {
        let uv = vec2f((inside.x + f32(index)) / 3.0, inside.y);
        return textureSampleCompareLevel(shadow_atlas, shadow_sampler, uv, clip.z);
    }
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

fn sun_visibility(position: vec3f, normal: vec3f, soft: bool) -> f32 {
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
    let lit = sample_cascade(index, offset, soft);
    let fade = smoothstep(frame.cascade_ends.z * 0.85, frame.cascade_ends.z, distance);
    return mix(lit, 1.0, fade);
}

// What a point on a surface is made of. Reflectance is the mirror strength seen head-on.
struct Surface {
    albedo: vec3f,
    normal: vec3f,
    roughness: f32,
    reflectance: f32,
    translucency: f32,
    flesh: f32,         // how much light spreads under the surface, as in skin
}

// Fraction of fine detail to show: all of it up close, none beyond the quality setting's reach.
fn detail_at(position: vec3f) -> f32 {
    let reach = frame.wind.z;
    if (reach <= 0.0) {
        return 0.0;
    }
    return 1.0 - smoothstep(reach * 0.35, reach, length(position - frame.camera_time.xyz));
}

// Tilts a normal by a height in metres that varies across the surface. Uses screen derivatives, so
// every pixel must reach this call.
fn relief(normal: vec3f, position: vec3f, height: f32) -> vec3f {
    let px = dpdx(position);
    let py = dpdy(position);
    let r1 = cross(py, normal);
    let r2 = cross(normal, px);
    let det = dot(px, r1);
    let gradient = sign(det) * (dpdx(height) * r1 + dpdy(height) * r2);
    let tilted = abs(det) * normal - gradient;
    let size = length(tilted);
    return select(normal, tilted / max(size, 1e-12), size > 1e-12);
}

fn sky_mirror(direction: vec3f) -> vec3f {
    let sky = mix(frame.sky_horizon.rgb, frame.sky_zenith.rgb, clamp(direction.y, 0.0, 1.0));
    return mix(frame.ambient_ground.rgb, sky, smoothstep(-0.25, 0.15, direction.y));
}

// How much snow lies on a surface. Mirrors SnowCover in climate.cpp.
fn snow_on(s: Surface, position: vec3f) -> f32 {
    let line = frame.surfaces.y;
    if (position.y < max(line - 8.0, 0.05) || s.flesh > 0.0) {
        return 0.0;
    }
    let drifts = value_noise(position.xz * 0.13);
    let cover = smoothstep(line, line + 22.0, position.y + (drifts - 0.5) * 14.0);
    let ragged = value_noise(position.xz * 1.9 + position.y);
    return cover * smoothstep(0.38, 0.72, s.normal.y + (ragged - 0.5) * 0.3);
}

fn shade(bare: Surface, position: vec3f) -> vec3f {
    var s = bare;
    let snow = snow_on(s, position);
    s.albedo = mix(s.albedo, vec3f(0.74, 0.78, 0.84) * (0.86 + 0.14 * value_noise(position.xz * vec2f(0.55, 1.7))), snow);
    s.roughness = mix(s.roughness, 0.80, snow);
    let sun = frame.sun_direction.xyz;
    let view = normalize(frame.camera_time.xyz - position);
    let wet = frame.sky_zenith.w * (1.0 - snow);
    let soaked = wet * max(s.normal.y, 0.0);
    let roughness = mix(s.roughness, 0.28, soaked * 0.8);
    let base = s.albedo * (1.0 - 0.4 * wet);

    let facing = dot(s.normal, sun);
    let visibility = sun_visibility(position, s.normal, s.translucency == 0.0) * (1.0 - 0.75 * frame.sun_direction.w);
    // Under skin, red light travels furthest past the edge of the shade.
    let spread = s.flesh * vec3f(0.34, 0.12, 0.07);
    let direct = max((facing + spread) / (1.0 + spread), vec3f(0.0)) + s.translucency * (0.5 + 0.5 * max(-facing, 0.0));

    // Skylight from above, ground light from below, and sunlight bounced off nearby ground, which
    // keeps shaded walls from going black.
    let sky_light = mix(frame.ambient_ground.rgb,
                        mix(frame.sky_horizon.rgb, frame.sky_zenith.rgb, 0.4),
                        0.5 + 0.5 * s.normal.y);
    let bounce = frame.sun_color.rgb * vec3f(1.0, 0.86, 0.66)
        * (0.075 * max(sun.y, 0.0) * (1.0 - 0.6 * frame.sun_direction.w) * (1.0 - 0.7 * s.normal.y));
    var color = base * (frame.sun_color.rgb * direct * visibility + sky_light * 0.82 + bounce);

    // Highlights: a GGX lobe for the sun, and a cheap mirror of the sky.
    let half_vector = normalize(view + sun);
    let nh = max(dot(s.normal, half_vector), 0.0);
    let nv = max(dot(s.normal, view), 0.001);
    let a = roughness * roughness;
    let d = nh * nh * (a * a - 1.0) + 1.0;
    let lobe = a * a / (3.1416 * d * d) / (4.0 * mix(nv, 1.0, 0.5 + 0.5 * a));
    let edge = s.reflectance + (1.0 - s.reflectance) * pow(1.0 - max(dot(view, half_vector), 0.0), 5.0);
    color += frame.sun_color.rgb * min(lobe * edge, 8.0) * max(facing, 0.0) * visibility;
    let gloss = (1.0 - roughness) * (1.0 - roughness);
    let rim = s.reflectance + (1.0 - s.reflectance) * pow(1.0 - nv, 5.0);
    color += sky_mirror(reflect(-view, s.normal)) * rim * gloss * (0.35 + 0.65 * visibility);

    for (var i = 0; i < 16; i += 2) {
        let light = frame.lights[i];
        let offset = light.xyz - position;
        let distance = length(offset);
        if (distance < light.w) {
            let falloff = 1.0 - distance / light.w;
            let lambert = 0.25 + 0.75 * max(dot(s.normal, offset / max(distance, 0.05)), 0.0);
            color += base * frame.lights[i + 1].rgb * (falloff * falloff * lambert);
        }
    }
    return color;
}
