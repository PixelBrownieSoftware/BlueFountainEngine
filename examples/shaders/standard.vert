#version 300 es
// BFE standard vertex-shader input contract (GLES3 / GLSL ES 3.00).
// Attribute locations are bound by the engine:
//   0 a_pos, 1 a_normal, 2 a_uv, 3 a_joints, 4 a_weights,
//   5..8 a_inst0..3 (instance model matrix columns), 9 a_tint.
// Uniforms below are populated per draw by the engine when declared.
precision highp float;
in vec3 a_pos;
in vec3 a_normal;
in vec2 a_uv;
in vec4 a_joints;
in vec4 a_weights;
in vec4 a_inst0;
in vec4 a_inst1;
in vec4 a_inst2;
in vec4 a_inst3;
in vec4 a_tint;
uniform mat4 u_model;
uniform mat4 u_viewproj;
uniform mat4 u_light_vp;
uniform int u_skinned;
uniform int u_instanced;
uniform highp sampler2D u_joints;
out vec3 v_normal;
out vec3 v_world_pos;
out vec2 v_uv;
out vec4 v_tint;
out vec4 v_shadow_pos;
mat4 joint_mat(float j) {
    int i = int(j + 0.5);
    return mat4(texelFetch(u_joints, ivec2(0, i), 0),
                texelFetch(u_joints, ivec2(1, i), 0),
                texelFetch(u_joints, ivec2(2, i), 0),
                texelFetch(u_joints, ivec2(3, i), 0));
}
void main() {
    mat4 model = u_model;
    v_tint = vec4(1.0);
    if (u_instanced == 1) {
        model = mat4(a_inst0, a_inst1, a_inst2, a_inst3);
        v_tint = a_tint;
    }
    vec4 p = vec4(a_pos, 1.0);
    vec3 n = a_normal;
    if (u_skinned == 1) {
        mat4 jm = joint_mat(a_joints.x) * a_weights.x;
        jm += joint_mat(a_joints.y) * a_weights.y;
        jm += joint_mat(a_joints.z) * a_weights.z;
        jm += joint_mat(a_joints.w) * a_weights.w;
        p = jm * p;
        n = mat3(jm) * n;
    }
    vec4 wp = model * p;
    v_normal = normalize(mat3(model) * n);
    v_world_pos = wp.xyz;
    v_uv = a_uv;
    v_shadow_pos = u_light_vp * wp;
    gl_Position = u_viewproj * wp;
}
