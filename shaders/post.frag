#version 330 core
in vec2 vUV;
out vec4 FragColor;

uniform sampler2D uScene;
uniform float uTime;
uniform vec2  uRes;

float hash21(vec2 p)
{
    p = fract(p * vec2(123.34, 456.21));
    p += dot(p, p + 45.32);
    return fract(p.x * p.y);
}

void main()
{
    vec3 col = texture(uScene, vUV).rgb;

    // very slight lens softness: the walls of the backrooms are never fully sharp
    vec3 blur = vec3(0.0);
    blur += texture(uScene, vUV + vec2( 0.0015, 0.0)).rgb;
    blur += texture(uScene, vUV + vec2(-0.0015, 0.0)).rgb;
    blur += texture(uScene, vUV + vec2(0.0,  0.0015)).rgb;
    blur += texture(uScene, vUV + vec2(0.0, -0.0015)).rgb;
    col = mix(col, blur * 0.25, 0.22);

    // mild warm/cool split so the yellow walls do not turn into flat ochre
    col = pow(col, vec3(0.96, 1.0, 1.04));

    // filmic response: keeps the fluorescents from clipping to flat white
    col = col / (col + vec3(0.72)) * vec3(1.06);

    // vignette
    float r = length((vUV - 0.5) * vec2(uRes.x / uRes.y, 1.0)) * 1.15;
    float vig = smoothstep(1.02, 0.32, r);
    col *= mix(0.42, 1.0, vig);

    // film grain + faint horizontal sensor band, animated
    float g = hash21(vUV * uRes + fract(uTime) * 91.7);
    col += (g - 0.5) * 0.055;
    col += 0.008 * sin(vUV.y * 900.0 + uTime * 2.0);

    FragColor = vec4(max(col, 0.0), 1.0);
}
