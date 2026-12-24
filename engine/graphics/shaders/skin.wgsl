// Bends a mesh with its skeleton, then treats it as any other object. Needs mesh.wgsl.
@group(0) @binding(1) var<storage, read> joint_rows: array<vec4f>;

struct Skin {
    @location(8) joints: vec4u,
    @location(9) weights: vec4f,    // add up to 1
    @location(10) first_row: u32,   // of this instance's joints, three rows each
}

fn bend(vertex: MeshVertex, skin: Skin) -> MeshVertex {
    var x = vec4f(0.0);
    var y = vec4f(0.0);
    var z = vec4f(0.0);
    for (var i = 0u; i < 4u; i++) {
        let row = skin.first_row + skin.joints[i] * 3u;
        x += joint_rows[row] * skin.weights[i];
        y += joint_rows[row + 1u] * skin.weights[i];
        z += joint_rows[row + 2u] * skin.weights[i];
    }
    var bent = vertex;
    let position = vec4f(vertex.position, 1.0);
    bent.position = vec3f(dot(x, position), dot(y, position), dot(z, position));
    let normal = vertex.normal.xyz;
    bent.normal = vec4f(dot(x.xyz, normal), dot(y.xyz, normal), dot(z.xyz, normal), vertex.normal.w);
    return bent;
}

@vertex
fn vs_skinned(vertex: MeshVertex, instance: MeshInstance, skin: Skin) -> MeshOutput {
    var out = shape(bend(vertex, skin), instance);
    out.local = vertex.position * instance.scale; // Patterns stay put on the moving surface.
    if (surface_kind(vertex) == PERSON) {
        // See SurfaceKind::Person in mesh.h for what the colour means.
        out.kind = u32(round(vertex.color.r * 255.0)) + 1u;
        out.color = vec4f(mix(vec3f(1.0), instance.tint.rgb * 2.0, vertex.color.g), 0.0);
        out.local = vec3f(vertex.color.b, 0.0, 0.0);
    }
    return out;
}

@vertex
fn vs_skinned_shadow(vertex: MeshVertex, instance: MeshInstance, skin: Skin) -> @builtin(position) vec4f {
    return frame.view_projection * vec4f(place(bend(vertex, skin), instance), 1.0);
}
