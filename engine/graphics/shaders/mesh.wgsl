// Kinds of surface with a scanned image of their own: image layer = kind - 1. See mesh.h.
const FIRST_SCANNED = 9u;
const FIRST_CARD = 12u; // cut out along the image's transparency
const PERSON = 14u;     // from here on, image layers of people; see vs_skinned
const TREE = 15u;       // a card that turns to the viewer; drawn as kind TREE_IMAGE
const TREE_IMAGE = 23u;

struct MeshVertex {
    @location(0) position: vec3f,
    @location(1) normal: vec4f,     // w holds the kind of surface, see mesh.h
    @location(2) color: vec4f,      // rgb albedo, a wind sway weight
    @location(7) uv: vec2f,         // only on scanned surfaces
}

struct MeshInstance {
    @location(3) position: vec3f,
    @location(4) scale: vec3f,
    @location(5) rotation: vec4f,
    @location(6) tint: vec4f,       // rgb multiplier (0.5 is neutral), a: 1 normal, 0.75 glowing, 0 fades like grass
}

struct MeshOutput {
    @builtin(position) clip: vec4f,
    @location(0) world: vec3f,
    @location(1) normal: vec3f,
    @location(2) color: vec4f,
    @location(3) local: vec3f,      // metres, in the object's own space
    @location(4) @interpolate(flat) kind: u32,
    @location(5) uv: vec2f,
}

fn surface_kind(vertex: MeshVertex) -> u32 {
    return u32(round(max(vertex.normal.w, 0.0) * 127.0 / 8.0));
}

fn rotate(q: vec4f, v: vec3f) -> vec3f {
    let t = 2.0 * cross(q.xyz, v);
    return v + q.w * t + cross(q.xyz, t);
}

// The level direction from a thing to the camera.
fn toward_viewer(instance: MeshInstance) -> vec3f {
    let away = frame.camera_time.xz - instance.position.xz;
    return vec3f(away, 0.0).xzy / max(length(away), 0.001);
}

// Moves to the picture taken from the side the viewer is on. There are eight, four in a row.
fn tree_uv(uv: vec2f, instance: MeshInstance) -> vec2f {
    let own = rotate(vec4f(-instance.rotation.xyz, instance.rotation.w), toward_viewer(instance));
    let side = (i32(round(atan2(own.x, own.z) * 1.2732395)) + 8) % 8;
    return uv + vec2f(f32(side % 4), f32(side / 4)) * 0.25;
}

fn place(vertex: MeshVertex, instance: MeshInstance) -> vec3f {
    var scale = instance.scale;
    if (instance.tint.a < 0.5) {
        let distance = length(instance.position.xz - frame.camera_time.xz);
        scale *= 1.0 - smoothstep(frame.wind.w * 0.7, frame.wind.w, distance);
    }
    var offset = vertex.position * scale;
    if (surface_kind(vertex) == TREE) {
        let toward = toward_viewer(instance);
        offset = vec3f(toward.z * offset.x, offset.y, -toward.x * offset.x);
    } else {
        offset = rotate(instance.rotation, offset);
    }
    var world = offset + instance.position;
    if (vertex.color.a > 0.0) {
        let phase = dot(instance.position.xz, vec2f(0.13, 0.17));
        let gust = 0.6 + 0.4 * sin(frame.camera_time.w * 0.7 - dot(world.xz, vec2f(0.03, 0.02)));
        let sway = sin(frame.camera_time.w * 2.1 + phase + world.y * 0.4) * 0.35 + 0.4;
        world += vec3f(frame.wind.x, 0.0, frame.wind.y) * (vertex.color.a * gust * sway);
    }
    return world;
}

fn shape(vertex: MeshVertex, instance: MeshInstance) -> MeshOutput {
    var out: MeshOutput;
    out.world = place(vertex, instance);
    out.clip = frame.view_projection * vec4f(out.world, 1.0);
    out.normal = rotate(instance.rotation, vertex.normal.xyz / max(instance.scale, vec3f(0.001)));
    out.local = vertex.position * instance.scale;
    out.kind = surface_kind(vertex);
    out.uv = vertex.uv;
    if (out.kind == TREE) {
        out.kind = TREE_IMAGE;
        out.uv = tree_uv(vertex.uv, instance);
        out.normal = toward_viewer(instance);
    }
    // Glowing things carry a negative alpha to the fragment shader.
    let glowing = instance.tint.a > 0.6 && instance.tint.a < 0.9;
    out.color = vec4f(vertex.color.rgb * instance.tint.rgb * 2.0, select(vertex.color.a, -1.0, glowing));
    return out;
}

@vertex
fn vs_main(vertex: MeshVertex, instance: MeshInstance) -> MeshOutput {
    return shape(vertex, instance);
}

// Used with the light's matrix in view_projection.
@vertex
fn vs_shadow(vertex: MeshVertex, instance: MeshInstance) -> @builtin(position) vec4f {
    return frame.view_projection * vec4f(place(vertex, instance), 1.0);
}

@vertex
fn vs_shadow_terrain(@location(0) position: vec3f) -> @builtin(position) vec4f {
    return frame.view_projection * vec4f(position, 1.0);
}
