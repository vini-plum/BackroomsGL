#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in float aSeed;

uniform mat4  uView;
uniform mat4  uProj;
uniform vec3  uCamPos;
uniform float uTime;
uniform float uBox;      // side length of the wrapping volume around the camera

out float vFade;

void main()
{
    // slow brownian drift, then wrap the particle cloud around the camera
    vec3 p = aPos;
    p.x += sin(uTime * 0.30 + aSeed * 6.2831) * 0.55;
    p.y += sin(uTime * 0.21 + aSeed * 3.1000) * 0.40;
    p.z += cos(uTime * 0.26 + aSeed * 5.1300) * 0.55;

    vec3 rel = p - uCamPos;
    rel = mod(rel + uBox * 0.5, uBox) - uBox * 0.5;

    vec3 world = uCamPos + rel;
    vec4 vp = uView * vec4(world, 1.0);
    gl_Position = uProj * vp;

    float d = max(-vp.z, 0.0);
    gl_PointSize = clamp(6.0 / max(d, 0.2), 1.0, 4.0);
    vFade = smoothstep(uBox * 0.45, uBox * 0.12, length(rel)) * smoothstep(0.0, 1.0, d);
}
