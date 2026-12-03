#version 330 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;
layout(location = 3) in float aMat;
layout(location = 4) in vec3 aEmit;
layout(location = 5) in vec3 aTint;

uniform mat4 uModel;
uniform mat4 uView;
uniform mat4 uProj;

out vec3 vPos;
out vec3 vNormal;
out vec2 vUV;
flat out float vMat;
flat out vec3 vEmit;
out vec3 vTint;

void main()
{
    vec4 world = uModel * vec4(aPos, 1.0);
    vPos = world.xyz;
    vNormal = mat3(uModel) * aNormal;
    vUV = aUV;
    vMat = aMat;
    vEmit = aEmit;
    vTint = aTint;
    gl_Position = uProj * uView * world;
}
