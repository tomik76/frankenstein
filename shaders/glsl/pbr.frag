#version 450

layout(location = 0) in vec3 inWorldPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;
layout(location = 3) in vec4 inTangent;
layout(location = 4) in vec4 inShadowCoord;

layout(location = 0) out vec4 outColor;

struct GPULight {
    vec4 posRadius;
    vec4 colorIntensity;
};

layout(set = 0, binding = 0, std140) uniform FrameUBO {
    mat4 view;
    mat4 proj;
    mat4 viewProj;
    mat4 lightViewProj;
    vec4 camPosTime;
    vec4 moonDirIntensity;
    vec4 moonColorFlash;
    vec4 ambientFogDensity;
    vec4 fogColorDarkness;
    vec4 playerPosLamp;
    ivec4 counts;
    GPULight lights[16];
} uFrame;

layout(set = 0, binding = 1) uniform sampler2DArray uAlbedoMap;
layout(set = 0, binding = 2) uniform sampler2DArray uNormalMap;
layout(set = 0, binding = 3) uniform sampler2DArray uOrmMap;
layout(set = 0, binding = 4) uniform sampler2DShadow uShadowMap;

layout(push_constant) uniform ObjectPC {
    mat4 model;
    vec4 baseColor;
    vec4 emissiveLayer; // rgb=emissive, w=texture layer
    vec4 matParams;     // x=roughMul, y=metalMul, z=uvScale, w=flags
    vec4 extra;         // x=cutawayAlpha, y=rimStrength, z=puddleWetness, w=swayAmp
} pc;

const float PI = 3.14159265359;

float D_GGX(float NdotH, float rough) {
    float a = rough * rough;
    float a2 = a * a;
    float d = (NdotH * NdotH) * (a2 - 1.0) + 1.0;
    return a2 / max(PI * d * d, 1e-6);
}

float G_SchlickGGX(float NdotV, float rough) {
    float r = rough + 1.0;
    float k = (r * r) / 8.0;
    return NdotV / max(NdotV * (1.0 - k) + k, 1e-6);
}

float G_Smith(float NdotV, float NdotL, float rough) {
    return G_SchlickGGX(NdotV, rough) * G_SchlickGGX(NdotL, rough);
}

vec3 F_Schlick(float cosTheta, vec3 F0) {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosTheta, 0.0, 1.0), 5.0);
}

float sampleShadowPCF(vec4 sc, float bias) {
    vec3 projCoords = sc.xyz / max(sc.w, 1e-5);
    vec2 uv = projCoords.xy * 0.5 + 0.5;
    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0 || projCoords.z < 0.0 || projCoords.z > 1.0) {
        return 1.0;
    }
    vec2 texel = 1.0 / vec2(textureSize(uShadowMap, 0));
    float sum = 0.0;
    for (int y = -1; y <= 1; ++y) {
        for (int x = -1; x <= 1; ++x) {
            sum += texture(uShadowMap, vec3(uv + vec2(x, y) * texel * 1.4, projCoords.z - bias));
        }
    }
    return sum / 9.0;
}

vec3 evalLight(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 albedo, float rough, float metal, vec3 F0) {
    float NdotL = max(dot(N, L), 0.0);
    if (NdotL <= 0.0) return vec3(0.0);
    float NdotV = max(dot(N, V), 1e-4);
    vec3 H = normalize(V + L);
    float NdotH = max(dot(N, H), 0.0);
    float HdotV = max(dot(H, V), 0.0);

    float D = D_GGX(NdotH, rough);
    float G = G_Smith(NdotV, NdotL, rough);
    vec3 F = F_Schlick(HdotV, F0);

    vec3 spec = (D * G * F) / max(4.0 * NdotV * NdotL, 1e-5);
    vec3 kD = (vec3(1.0) - F) * (1.0 - metal);
    return (kD * albedo / PI + spec) * radiance * NdotL;
}

void main() {
    float flags = pc.matParams.w;
    bool isGhost    = (int(flags) & 1) != 0;
    bool isMoonbeam = (int(flags) & 2) != 0;
    bool isPuddle   = (int(flags) & 4) != 0;
    bool isUnlit    = (int(flags) & 16) != 0;

    float time = uFrame.camPosTime.w;
    vec3 V = normalize(uFrame.camPosTime.xyz - inWorldPos);
    vec3 N0 = normalize(inNormal);

    // Volumetric moonbeam cone shader
    if (isMoonbeam) {
        float fres = pow(1.0 - abs(dot(N0, V)), 1.6);
        float heightFade = smoothstep(0.0, 0.9, inWorldPos.y) * smoothstep(6.2, 1.5, inWorldPos.y);
        float shimmer = 0.85 + 0.15 * sin(time * 1.4 + inWorldPos.y * 1.8);
        vec3 col = pc.baseColor.rgb * (0.55 + 0.65 * uFrame.moonColorFlash.w) * shimmer;
        float alpha = clamp(pc.baseColor.a * (0.35 + 0.65 * fres) * heightFade, 0.0, 0.45);
        outColor = vec4(col, alpha);
        return;
    }

    // Wet reflective courtyard puddle
    if (isPuddle) {
        vec2 rippleUV = inWorldPos.xz * 2.8;
        float r1 = sin(length(fract(rippleUV + vec2(0.1 * time, 0.0)) - 0.5) * 28.0 - time * 6.5);
        float r2 = sin(length(fract(rippleUV * 1.4 + vec2(-0.07 * time, 0.08 * time)) - 0.5) * 32.0 - time * 5.2);
        vec3 Np = normalize(vec3((r1 + r2) * 0.04, 1.0, (r1 - r2) * 0.04));
        vec3 R = reflect(-V, Np);
        vec3 moonL = normalize(uFrame.moonDirIntensity.xyz);
        float moonSpec = pow(max(dot(R, moonL), 0.0), 90.0) * (1.2 + uFrame.moonColorFlash.w * 2.5);
        float fres = 0.15 + 0.85 * pow(1.0 - max(dot(Np, V), 0.0), 4.0);
        vec3 reflCol = mix(vec3(0.04, 0.06, 0.12), vec3(0.28, 0.36, 0.62), fres + uFrame.moonColorFlash.w * 0.5);
        vec3 col = reflCol + uFrame.moonColorFlash.rgb * moonSpec * 2.2;
        float radial = length(inUV - 0.5) * 2.0;
        float edge = 1.0 - smoothstep(0.62, 1.0, radial);
        outColor = vec4(col, edge * pc.baseColor.a * 0.72);
        return;
    }

    // Sample procedural texture array
    float layer = pc.emissiveLayer.w;
    vec3 texAlbedo = texture(uAlbedoMap, vec3(inUV, layer)).rgb;
    vec3 texNormal = texture(uNormalMap, vec3(inUV, layer)).xyz * 2.0 - 1.0;
    vec4 texOrm    = texture(uOrmMap,    vec3(inUV, layer));

    vec3 albedo = texAlbedo * pc.baseColor.rgb;
    float ao    = texOrm.r;
    float rough = clamp(texOrm.g * pc.matParams.x, 0.06, 1.0);
    float metal = clamp(texOrm.b * pc.matParams.y, 0.0, 1.0);
    float emissiveMask = texOrm.a;

    // Unlit shortcut (flames, eyes, glowing glass)
    if (isUnlit) {
        outColor = vec4(albedo + pc.emissiveLayer.rgb, pc.baseColor.a);
        return;
    }

    // Tangent-space normal mapping (safe against degenerate tangents)
    vec3 tOrtho = inTangent.xyz - N0 * dot(N0, inTangent.xyz);
    vec3 T = (dot(tOrtho, tOrtho) > 1e-6) ? normalize(tOrtho) : normalize(cross(abs(N0.y) < 0.9 ? vec3(0,1,0) : vec3(1,0,0), N0));
    vec3 B = cross(N0, T) * (inTangent.w < 0.0 ? -1.0 : 1.0);
    mat3 TBN = mat3(T, B, N0);
    vec3 N = normalize(TBN * texNormal);

    // Ghost ectoplasm translucency
    float outAlpha = pc.baseColor.a * pc.extra.x;
    if (isGhost) {
        float rim = pow(1.0 - max(dot(N, V), 0.0), 2.4);
        float pulse = 0.75 + 0.25 * sin(time * 3.8 + inWorldPos.y * 4.5);
        vec3 col = pc.emissiveLayer.rgb * (0.45 + 1.35 * rim) * pulse + albedo * 0.25;
        outColor = vec4(col, clamp((0.28 + 0.62 * rim) * outAlpha, 0.0, 0.92));
        return;
    }

    vec3 F0 = mix(vec3(0.04), albedo, metal);
    vec3 Lo = vec3(0.0);

    // 1. Directional Moonlight + PCF soft shadow
    vec3 moonL = normalize(uFrame.moonDirIntensity.xyz);
    float bias = max(0.0025 * (1.0 - max(dot(N, moonL), 0.0)), 0.0008);
    float shadow = sampleShadowPCF(inShadowCoord, bias);
    float moonBoost = uFrame.moonDirIntensity.w * (1.0 + uFrame.moonColorFlash.w * 2.1);
    vec3 moonRad = uFrame.moonColorFlash.rgb * moonBoost;
    Lo += evalLight(N, V, moonL, moonRad, albedo, rough, metal, F0) * shadow;

    // 2. Dynamic point lights (torches, candelabras, Tesla coils, sanctuary, player storm lamp)
    int lightCount = min(uFrame.counts.x, 16);
    for (int i = 0; i < lightCount; ++i) {
        vec3 lPos = uFrame.lights[i].posRadius.xyz;
        float radius = max(uFrame.lights[i].posRadius.w, 0.1);
        vec3 lCol = uFrame.lights[i].colorIntensity.xyz;
        float intensity = uFrame.lights[i].colorIntensity.w;

        vec3 toL = lPos - inWorldPos;
        float dist = length(toL);
        if (dist < radius) {
            vec3 L = toL / max(dist, 1e-4);
            float att = clamp(1.0 - (dist / radius), 0.0, 1.0);
            att = (att * att) / (1.0 + 0.12 * dist * dist);
            Lo += evalLight(N, V, L, lCol * intensity * att, albedo, rough, metal, F0);
        }
    }

    // 3. Ambient hemisphere fill (chilled in dark crypts without the lamp)
    float hemi = N.y * 0.5 + 0.5;
    vec3 amb = uFrame.ambientFogDensity.rgb * mix(0.45, 1.15, hemi) * albedo * ao;
    amb *= mix(1.0, 0.22, uFrame.fogColorDarkness.w);

    // 4. Gothic moonlight rim highlight for strong silhouettes
    float rimPow = pow(1.0 - max(dot(N, V), 0.0), 3.2);
    vec3 rimCol = mix(uFrame.moonColorFlash.rgb * 0.45, vec3(0.45, 0.85, 1.0) * 0.5, float(uFrame.counts.z));
    vec3 rim = rimCol * rimPow * pc.extra.y;

    // 5. Emissive
    vec3 emissive = pc.emissiveLayer.rgb * (0.65 + 0.35 * emissiveMask);

    vec3 color = amb + Lo + rim + emissive;

    // 6. Height + distance atmospheric fog
    float camDist = length(uFrame.camPosTime.xyz - inWorldPos);
    float distFog = 1.0 - exp(-pow(camDist * uFrame.ambientFogDensity.w, 2.0));
    float heightFog = exp(-max(inWorldPos.y, 0.0) * 0.95) * (uFrame.counts.y == 1 ? 0.38 : 0.18);
    float fogFactor = clamp(distFog * 0.55 + heightFog, 0.0, 0.72);
    color = mix(color, uFrame.fogColorDarkness.rgb * (1.0 + uFrame.moonColorFlash.w * 0.8), fogFactor);

    outColor = vec4(color, outAlpha);
}
