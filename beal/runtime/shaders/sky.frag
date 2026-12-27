#version 300 es
precision highp float;
in vec3 v_ray;
uniform vec3 u_sky_top;
uniform vec3 u_sky_horizon;
uniform vec3 u_sky_ground_horizon;
uniform vec3 u_sky_ground_bottom;
uniform float u_sky_curve;
uniform float u_sky_ground_curve;
uniform float u_sky_energy;
out vec4 out_color;
void main() {
    vec3 d = normalize(v_ray);
    float y = d.y;
    vec3 col;
    if (y >= 0.0) {
        float t = pow(clamp(y, 0.0, 1.0), max(u_sky_curve, 0.001));
        col = mix(u_sky_horizon, u_sky_top, t);
    } else {
        float t = pow(clamp(-y, 0.0, 1.0), max(u_sky_ground_curve, 0.001));
        col = mix(u_sky_ground_horizon, u_sky_ground_bottom, t);
    }
    out_color = vec4(col * u_sky_energy, 1.0);
}
