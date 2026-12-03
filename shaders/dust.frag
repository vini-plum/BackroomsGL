#version 330 core
in float vFade;
out vec4 FragColor;

uniform vec3 uColor;

void main()
{
    float r = length(gl_PointCoord - 0.5);
    float a = smoothstep(0.5, 0.05, r) * vFade * 0.30;
    if (a < 0.002) discard;
    FragColor = vec4(uColor * a, a);
}
