#version 330
uniform sampler2D sc_scene;
uniform vec2 sc_resolution;
uniform float phase;
in vec2 fragTexCoord;
in vec4 fragColor;
out vec4 finalColor;

void main() {
    float depth = clamp((fragTexCoord.y - 184.0) / 27.0, 0.0, 1.0);
    float ripple = sin(fragTexCoord.y * 0.84 + phase) + 0.45 * sin(fragTexCoord.x * 0.17 - phase);
    vec2 uv = gl_FragCoord.xy / sc_resolution;
    uv.x += ripple * (0.0018 + depth * 0.0012);
    vec3 background = texture(sc_scene, uv).rgb;
    finalColor = vec4(mix(background, fragColor.rgb, 0.28 + depth * 0.38), fragColor.a);
}
