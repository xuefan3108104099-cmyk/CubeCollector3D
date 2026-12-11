// ---------------------------------------------------------------------------
// shaders.h - GLSL 3.30 core shader sources (embedded so the exe is portable)
//
//   kVertexShaderSrc / kFragmentShaderSrc : main forward-shading program
//   kDepthVertexSrc / kDepthFragmentSrc   : depth-only program used to render
//                                           the scene into the shadow map
// ---------------------------------------------------------------------------
#pragma once

static const char* kVertexShaderSrc = R"GLSL(
#version 330 core
layout (location = 0) in vec3 aPos;
layout (location = 1) in vec3 aNormal;
layout (location = 2) in vec2 aUV;

uniform mat4 uModel;
uniform mat4 uViewProj;
uniform mat3 uNormalMat;

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUV;

void main()
{
    vec4 worldPos = uModel * vec4(aPos, 1.0);
    vWorldPos = worldPos.xyz;
    vNormal   = uNormalMat * aNormal;
    vUV       = aUV;
    gl_Position = uViewProj * worldPos;
}
)GLSL";

static const char* kFragmentShaderSrc = R"GLSL(
#version 330 core
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;

uniform vec3  uColor;       // base albedo of the object
uniform vec3  uLightDir;    // direction towards the light (normalized)
uniform vec3  uViewPos;     // camera position in world space
uniform vec3  uGridColor;   // color of the grid lines on the floor
uniform float uGridScale;   // 0 = no grid, otherwise size of one grid cell
uniform float uEmissive;    // > 0.5 = unlit (glowing) object
uniform float uUseTexture;  // > 0.5 = multiply albedo by uTexture
uniform float uUVScale;     // tiling factor for the albedo texture
uniform sampler2D uTexture;

uniform sampler2D uShadowMap;
uniform mat4  uLightViewProj;   // world -> light clip space
uniform float uShadowsEnabled;  // 0 = skip shadow lookup

out vec4 FragColor;

// Percentage-closer filtering with a 3x3 kernel.
float shadowFactor(vec3 worldPos, vec3 N)
{
    if (uShadowsEnabled < 0.5) return 0.0;

    vec3 L = normalize(uLightDir);
    vec4 lightClip = uLightViewProj * vec4(worldPos + N * 0.05, 1.0);
    vec3 proj = lightClip.xyz / lightClip.w * 0.5 + 0.5;
    if (proj.z > 1.0 || proj.x < 0.0 || proj.x > 1.0 || proj.y < 0.0 || proj.y > 1.0) return 0.0;

    float bias = max(0.004 * (1.0 - dot(N, L)), 0.0015);
    vec2 texel = 1.0 / vec2(textureSize(uShadowMap, 0));

    float shadow = 0.0;
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) {
            float closest = texture(uShadowMap, proj.xy + vec2(x, y) * texel).r;
            shadow += (proj.z - bias > closest) ? 1.0 : 0.0;
        }
    }
    return shadow / 9.0;
}

void main()
{
    vec3 base = uColor;

    if (uUseTexture > 0.5) {
        base *= texture(uTexture, vUV * uUVScale).rgb;
    }

    // Procedural grid on the floor, drawn with screen-space derivatives so the
    // lines keep a constant width no matter how far away they are.
    if (uGridScale > 0.0) {
        vec2 coord = vWorldPos.xz / uGridScale;
        vec2 grid  = abs(fract(coord - 0.5) - 0.5) / fwidth(coord);
        float line = 1.0 - min(min(grid.x, grid.y), 1.0);
        base = mix(base, uGridColor, line);
    }

    // Unlit objects (collectibles and HUD) just glow with their own color.
    if (uEmissive > 0.5) {
        FragColor = vec4(base, 1.0);
        return;
    }

    // Blinn-Phong lighting (one directional light + ambient) + shadow map.
    vec3  N = normalize(vNormal);
    vec3  L = normalize(uLightDir);
    vec3  V = normalize(uViewPos - vWorldPos);
    vec3  H = normalize(L + V);

    float diffuse  = max(dot(N, L), 0.0);
    float specular = pow(max(dot(N, H), 0.0), 64.0) * 0.35;

    float shadow = shadowFactor(vWorldPos, N) * 0.7;   // shadows keep 30% ambient bounce
    vec3  color  = base * 0.22 + (base * 0.9 * diffuse + vec3(specular)) * (1.0 - shadow);

    // Distance fog so the arena border fades into the background.
    float dist = length(uViewPos - vWorldPos);
    color = mix(color, vec3(0.05, 0.06, 0.09), clamp((dist - 20.0) / 25.0, 0.0, 1.0));

    FragColor = vec4(color, 1.0);
}
)GLSL";

// --- Depth-only shader used for the shadow map pass -------------------------
static const char* kDepthVertexSrc = R"GLSL(
#version 330 core
layout (location = 0) in vec3 aPos;

uniform mat4 uModel;
uniform mat4 uViewProj;

void main()
{
    gl_Position = uViewProj * uModel * vec4(aPos, 1.0);
}
)GLSL";

static const char* kDepthFragmentSrc = R"GLSL(
#version 330 core
void main()
{
    // Depth is written automatically; nothing to output.
}
)GLSL";
