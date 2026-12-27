#version 300 es
precision highp float;
uniform vec3 u_cam_right;
uniform vec3 u_cam_up;
uniform vec3 u_cam_forward;
uniform float u_tan_half_fov;
uniform float u_aspect;
out vec3 v_ray;
void main() {
    vec2 uv = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    vec2 pos = uv * 2.0 - 1.0;
    gl_Position = vec4(pos, 1.0, 1.0);
    v_ray = u_cam_forward + u_cam_right * (pos.x * u_aspect * u_tan_half_fov)
          + u_cam_up * (pos.y * u_tan_half_fov);
}
