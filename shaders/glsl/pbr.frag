#version 450

layout(location = 0) in vec3 inWorldPos;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;
layout(location = 3) in vec4 inTangent;
layout(location = 4) in vec4 inShadowCoord;
layout(location = 5) in float inLocalY;

layout(location = 0) out vec4 outColor;

struct GPULight {
    vec4 posRadius;
    vec4 colorIntensity;
};

layout(set = 0, binding = 0) uniform FrameUBO {
    mat4 view;
    mat4 proj;
    mat4 invProj;
    mat4 viewProj;
    mat4 lightViewProj;
    mat4 reflectViewProj;
    vec4 camPosTime;
    vec4 screenParams;
    vec4 moonDirIntensity;
    vec4 moonColorFlash;
    vec4 ambientFogDensity;
    vec4 fogColorDarkness;
    vec4 playerPosLamp;
    vec4 pointShadowPosRad;
    ivec4 counts;
    GPULight lights[16];
} ubo;

layout(set = 0, binding = 1) uniform sampler2DArray albedoArray;
layout(set = 0, binding = 2) uniform sampler2DArray normalArray;
layout(set = 0, binding = 3) uniform sampler2DArray ormArray;
layout(set = 0, binding = 4) uniform sampler2DShadow shadowMap;
layout(set = 0, binding = 5) uniform samplerCube pointShadowMap;
layout(set = 0, binding = 6) uniform sampler2D ssaoMap;
layout(set = 0, binding = 7) uniform sampler2D reflectMap;

layout(push_constant) uniform ObjPC {
    mat4 model;
    vec4 baseColor;
    vec4 emissiveLayer;
    vec4 matParams;
    vec4 extra;
} pc;

const float PI = 3.14159265;

float D_GGX(float NdotH, float rough) {
    float a = rough * rough;
    float a2 = a * a;
    float d = NdotH * NdotH * (a2 - 1.0) + 1.0;
    return a2 / max(PI * d * d, 1e-6);
}

float G_Smith(float NdotV, float NdotL, float rough) {
    float r = rough + 1.0;
    float k = (r * r) * 0.125;
    float gv = NdotV / (NdotV * (1.0 - k) + k);
    float gl = NdotL / (NdotL * (1.0 - k) + k);
    return gv * gl;
}

vec3 F_Schlick(float cosT, vec3 F0) {
    return F0 + (1.0 - F0) * pow(clamp(1.0 - cosT, 0.0, 1.0), 5.0);
}

// 16-tap rotated Vogel-disk soft PCF moonlight shadows
float calcMoonShadow(vec4 sc, float NdotL) {
    vec3 proj = sc.xyz / max(sc.w, 1e-5);
    vec2 uv = proj.xy * 0.5 + 0.5;
    if (uv.x < 0.002 || uv.x > 0.998 || uv.y < 0.002 || uv.y > 0.998 || proj.z < 0.0 || proj.z > 1.0) {
        return 1.0;
    }
    float bias = max(0.0018 * (1.0 - NdotL), 0.00065);
    float rot = fract(52.9829189 * fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715)))) * 6.2831853;
    mat2 rm = mat2(cos(rot), -sin(rot), sin(rot), cos(rot));
    vec2 texel = vec2(1.0 / 2048.0);
    float spread = 2.6;

    float lit = 0.0;
    for (int i = 0; i < 16; ++i) {
        float fi = (float(i) + 0.5) / 16.0;
        float theta = float(i) * 2.3999632;
        vec2 off = rm * (vec2(cos(theta), sin(theta)) * sqrt(fi)) * texel * spread;
        lit += texture(shadowMap, vec3(uv + off, proj.z - bias));
    }
    return lit / 16.0;
}

// Soft omnidirectional cubemap shadow for primary flame / player lamp
float calcPointShadow(vec3 worldPos, vec3 lightPos, float radius) {
    if (radius <= 0.1) return 1.0;
    vec3 dir = worldPos - lightPos;
    float d = length(dir);
    if (d >= radius) return 1.0;
    float cur = d / radius;
    float bias = 0.022 + 0.015 * cur;

    const vec3 offsets[8] = vec3[](
        vec3( 1,  1,  1), vec3(-1,  1,  1), vec3( 1, -1,  1), vec3(-1, -1,  1),
        vec3( 1,  1, -1), vec3(-1,  1, -1), vec3( 1, -1, -1), vec3(-1, -1, -1)
    );
    float disk = 0.018 * (0.4 + cur);
    float lit = 0.0;
    for (int i = 0; i < 8; ++i) {
        float closest = texture(pointShadowMap, dir + offsets[i] * disk).r;
        lit += (cur - bias <= closest) ? 1.0 : 0.0;
    }
    return lit * 0.125;
}

// Animated concentric rain-splash ripples on wet puddles/stone
vec2 rainRippleOffset(vec2 p, float t) {
    vec2 cell = floor(p * 1.8);
    vec2 f = fract(p * 1.8) - 0.5;
    float h = fract(sin(dot(cell, vec2(127.1, 311.7))) * 43758.5453);
    float phase = fract(t * 0.95 + h);
    float r = length(f);
    float ring = sin((r - phase * 0.45) * 44.0) * exp(-abs(r - phase * 0.45) * 18.0) * (1.0 - phase);
    return normalize(f + vec2(1e-4)) * ring;
}

// Parallax Occlusion Mapping (uses orm.a height map)
vec2 applyPOM(vec2 uv, float layer, vec3 viewDirTS, float scale) {
    if (scale <= 0.0005 || viewDirTS.z < 0.10) return uv;
    const float minSteps = 6.0;
    const float maxSteps = 12.0;
    float steps = mix(maxSteps, minSteps, clamp(viewDirTS.z, 0.0, 1.0));
    float layerDepth = 1.0 / steps;
    float curLayerDepth = 0.0;
    vec2 P = clamp(viewDirTS.xy / max(viewDirTS.z, 0.25), -1.8, 1.8) * scale;
    vec2 deltaUV = P / steps;
    vec2 curUV = uv;
    float curMapDepth = 1.0 - textureLod(ormArray, vec3(curUV, layer), 0.0).a;

    for (int i = 0; i < 12; ++i) {
        if (float(i) >= steps || curLayerDepth >= curMapDepth) break;
        curUV -= deltaUV;
        curMapDepth = 1.0 - textureLod(ormArray, vec3(curUV, layer), 0.0).a;
        curLayerDepth += layerDepth;
    }

    vec2 prevUV = curUV + deltaUV;
    float afterD = curMapDepth - curLayerDepth;
    float beforeD = (1.0 - textureLod(ormArray, vec3(prevUV, layer), 0.0).a) - curLayerDepth + layerDepth;
    float w = clamp(afterD / max(afterD - beforeD, 1e-4), 0.0, 1.0);
    return mix(curUV, prevUV, w);
}

// Analytical night-sky / moonlight / horizon IBL
vec3 sampleNightIBL(vec3 R, float rough, float outdoor) {
    float h = clamp(R.y * 0.5 + 0.5, 0.0, 1.0);
    vec3 skyCol = outdoor > 0.5
        ? mix(vec3(0.015, 0.022, 0.048), vec3(0.065, 0.095, 0.22), smoothstep(0.35, 0.92, h))
        : mix(vec3(0.010, 0.010, 0.018), vec3(0.042, 0.036, 0.062), smoothstep(0.25, 0.95, h));
    float moonSpec = pow(max(dot(R, normalize(ubo.moonDirIntensity.xyz)), 0.0), mix(96.0, 6.0, rough));
    skyCol += ubo.moonColorFlash.rgb * moonSpec * (outdoor > 0.5 ? 1.8 : 0.35) * (1.0 - rough * 0.65);
    skyCol += vec3(0.28, 0.38, 0.72) * ubo.moonColorFlash.w * 0.65;
    return skyCol;
}

void main() {
    int flags = int(pc.matParams.w + 0.5);
    float time = ubo.camPosTime.w;
    bool isReflectPass = (flags & 256) != 0;

    if (isReflectPass && inWorldPos.y < -0.02) {
        discard;
    }

    vec3 V = normalize(ubo.camPosTime.xyz - inWorldPos);
    vec3 geoN = normalize(inNormal);
    if (dot(geoN, V) < 0.0) geoN = -geoN;

    // Mirror-crisp wet courtyard puddle (real planar reflection + rain ripples!)
    if ((flags & 4) != 0) {
        float distC = length(inLocalY);
        vec2 rip = (ubo.counts.y == 1) ? rainRippleOffset(inWorldPos.xz, time) : vec2(0.0);
        vec3 pN = normalize(vec3(rip.x * 0.14, 1.0, rip.y * 0.14));
        float fresnel = 0.22 + 0.78 * pow(clamp(1.0 - max(dot(pN, V), 0.0), 0.0, 1.0), 3.0);

        vec4 rClip = ubo.reflectViewProj * vec4(inWorldPos, 1.0);
        vec2 rUV = rClip.xy / max(abs(rClip.w), 1e-4) * 0.5 + 0.5;
        rUV = clamp(rUV + rip * 0.016, 0.003, 0.997);
        vec3 reflCol = texture(reflectMap, rUV).rgb;

        // Soft puddle radial feather from mesh UV
        vec2 pOff = (inUV - vec2(0.5)) * 2.0;
        float edge = 1.0 - smoothstep(0.55, 0.98, length(pOff));

        // Add glossy warm flame specular glints onto puddles
        vec3 specAdd = vec3(0.0);
        for (int i = 0; i < ubo.counts.x; ++i) {
            vec3 Lvec = ubo.lights[i].posRadius.xyz - inWorldPos;
            float d = length(Lvec);
            float rad = ubo.lights[i].posRadius.w;
            if (d < rad) {
                vec3 L = Lvec / max(d, 1e-4);
                vec3 H = normalize(L + V);
                float att = clamp(1.0 - d / rad, 0.0, 1.0);
                specAdd += ubo.lights[i].colorIntensity.rgb * ubo.lights[i].colorIntensity.w *
                           pow(max(dot(pN, H), 0.0), 120.0) * att * att * 0.85;
            }
        }
        vec3 col = mix(vec3(0.012, 0.016, 0.028), reflCol * 1.15, fresnel) + specAdd;
        outColor = vec4(col, edge * pc.baseColor.a);
        return;
    }

    if ((flags & 16) != 0) {
        outColor = vec4(pc.baseColor.rgb + pc.emissiveLayer.rgb, pc.baseColor.a);
        return;
    }

    // Tangent basis
    vec3 T = normalize(inTangent.xyz - geoN * dot(geoN, inTangent.xyz));
    vec3 B = cross(geoN, T) * inTangent.w;
    mat3 TBN = mat3(T, B, geoN);

    float layer = pc.emissiveLayer.w;
    vec3 viewDirTS = normalize(vec3(dot(V, T), dot(V, B), dot(V, geoN)));
    vec2 uv = inUV;
    // Apply POM depth relief on masonry/cobblestones/bark
    float pomScale = ((flags & 32) != 0) ? 0.032 : (layer > 11.5 && layer < 12.5 ? 0.025 : 0.0);
    if (!isReflectPass && pomScale > 0.0) {
        uv = applyPOM(uv, layer, viewDirTS, pomScale);
    }

    vec4 albS = texture(albedoArray, vec3(uv, layer));
    vec3 nMap = texture(normalArray, vec3(uv, layer)).xyz * 2.0 - 1.0;
    vec4 orm  = texture(ormArray, vec3(uv, layer));

    vec3 N = normalize(TBN * vec3(nMap.xy * 1.25, nMap.z));
    if (dot(N, geoN) < 0.0) N = geoN;

    vec3 albedo = albS.rgb * pc.baseColor.rgb;
    float rough = clamp(orm.g * pc.matParams.x, 0.06, 1.0);
    float metal = clamp(orm.b * pc.matParams.y, 0.0, 1.0);
    float matAO = orm.r;

    // Subtle geometric floor/wall crevice AO darkening for grounded heaviness
    float creviceAO = 1.0;
    if ((flags & 32) != 0 && inWorldPos.y >= 0.0 && inWorldPos.y < 0.65) {
        creviceAO = mix(0.46, 1.0, smoothstep(0.0, 0.65, inWorldPos.y));
    }

    // Wetness sheen on outdoor flagstones during rain
    if (ubo.counts.y == 1 && (flags & 32) != 0 && geoN.y > 0.85) {
        rough = mix(rough, 0.14, smoothstep(0.45, 0.85, 1.0 - orm.a) * 0.55);
        albedo *= 0.86;
    }

    // Screen-space GTAO / SSAO (skip during planar reflection pass)
    float ssao = 1.0;
    if (!isReflectPass) {
        vec2 sUV = clamp(gl_FragCoord.xy * ubo.screenParams.zw, 0.0, 1.0);
        ssao = texture(ssaoMap, sUV).r;
    }
    float totalAO = matAO * creviceAO * ssao;

    vec3 F0 = mix(vec3(0.04), albedo, metal);
    float NdotV = max(dot(N, V), 1e-4);

    vec3 Lo = vec3(0.0);

    // 1. Directional Moonlight + Storm Lightning Flash + Soft 16-tap PCF Shadow
    {
        vec3 L = normalize(ubo.moonDirIntensity.xyz);
        vec3 H = normalize(L + V);
        float NdotL = max(dot(N, L), 0.0);
        float sh = isReflectPass ? 1.0 : calcMoonShadow(inShadowCoord, NdotL);
        float moonPow = ubo.moonDirIntensity.w + ubo.moonColorFlash.w * 2.6;
        vec3 rad = ubo.moonColorFlash.rgb * moonPow;

        float D = D_GGX(max(dot(N, H), 0.0), rough);
        float G = G_Smith(NdotV, NdotL, rough);
        vec3 F = F_Schlick(max(dot(H, V), 0.0), F0);
        vec3 kD = (1.0 - F) * (1.0 - metal);
        vec3 spec = (D * G * F) / max(4.0 * NdotV * NdotL, 1e-4);

        Lo += (kD * albedo / PI + spec) * rad * NdotL * sh;

        // Soft wrap SSS on porcelain skin, wax candles, organs
        if ((flags & 64) != 0) {
            float wrap = max((dot(N, L) + 0.55) / 1.55, 0.0);
            Lo += albedo * rad * wrap * 0.28 * (0.35 + 0.65 * sh);
        }
    }

    // 2. Dynamic Flickering Point Lights (Fire, Candelabras, Braziers, Lamp, Tesla, Ghosts)
    int lightCount = ubo.counts.x;
    for (int i = 0; i < lightCount; ++i) {
        vec3 lPos = ubo.lights[i].posRadius.xyz;
        float rad = ubo.lights[i].posRadius.w;
        vec3 Lvec = lPos - inWorldPos;
        float d = length(Lvec);
        if (d >= rad) continue;

        vec3 L = Lvec / max(d, 1e-4);
        vec3 H = normalize(L + V);
        float NdotL = max(dot(N, L), 0.0);

        // Physically grounded warm falloff with smooth radius cutoff
        float win = clamp(1.0 - pow(d / rad, 4.0), 0.0, 1.0);
        float att = (win * win) / (0.38 + d * d * 0.42);
        vec3 radiance = ubo.lights[i].colorIntensity.rgb * ubo.lights[i].colorIntensity.w * att;

        // Omnidirectional cubemap shadow for the primary shadow-casting flame/lamp!
        float pSh = 1.0;
        if (!isReflectPass && ubo.pointShadowPosRad.w > 0.1 && distance(lPos, ubo.pointShadowPosRad.xyz) < 0.25) {
            pSh = calcPointShadow(inWorldPos, ubo.pointShadowPosRad.xyz, ubo.pointShadowPosRad.w);
        }

        float D = D_GGX(max(dot(N, H), 0.0), rough);
        float G = G_Smith(NdotV, NdotL, rough);
        vec3 F = F_Schlick(max(dot(H, V), 0.0), F0);
        vec3 kD = (1.0 - F) * (1.0 - metal);
        vec3 spec = (D * G * F) / max(4.0 * NdotV * NdotL, 1e-4);

        Lo += (kD * albedo / PI + spec) * radiance * NdotL * pSh;

        if ((flags & 64) != 0) {
            float wrap = max((dot(N, L) + 0.65) / 1.65, 0.0);
            Lo += albedo * radiance * wrap * 0.35 * (0.25 + 0.75 * pSh);
        }
    }

    // 3. Ambient + Procedural Night-Sky IBL (deep rich obsidian shadows!)
    vec3 R = reflect(-V, N);
    vec3 envDiff = ubo.ambientFogDensity.rgb * albedo * totalAO;
    vec3 F_ibl = F_Schlick(NdotV, F0);
    vec3 envSpec = sampleNightIBL(R, rough, float(ubo.counts.y)) * F_ibl * mix(1.0 - rough * 0.8, 1.0, metal) * totalAO;

    // 4. Planar reflection blend onto polished marble floors inside Lab/Sanctuary
    if (!isReflectPass && geoN.y > 0.90 && inWorldPos.y < 0.04 && (flags & 32) != 0 && rough < 0.28) {
        vec4 rClip = ubo.reflectViewProj * vec4(inWorldPos, 1.0);
        vec2 rUV = clamp(rClip.xy / max(abs(rClip.w), 1e-4) * 0.5 + 0.5, 0.002, 0.998);
        vec3 pRefl = texture(reflectMap, rUV).rgb;
        envSpec = mix(envSpec, pRefl * (0.12 + 0.55 * F_ibl.r), (0.28 - rough) / 0.28);
    }

    // 5. Charlie-style Velvet / Lace Sheen on Bride's Gown
    float rimTerm = pow(clamp(1.0 - NdotV, 0.0, 1.0), 3.4);
    vec3 rimCol = ubo.moonColorFlash.rgb * rimTerm * pc.extra.y * (0.25 + 0.75 * totalAO);
    if ((flags & 128) != 0) {
        float sheen = pow(clamp(1.0 - NdotV, 0.0, 1.0), 4.0) * 0.38;
        rimCol += (ubo.moonColorFlash.rgb * 0.7 + vec3(0.18, 0.14, 0.20)) * sheen;
    }

    vec3 color = envDiff + envSpec + Lo + rimCol + pc.emissiveLayer.rgb;

    // Crypt darkness dread without the Storm Lamp
    if (ubo.fogColorDarkness.w > 0.01) {
        float pd = length(inWorldPos.xz - ubo.playerPosLamp.xz);
        float vis = exp(-pd * 0.42 * (1.0 - ubo.playerPosLamp.w));
        color *= mix(0.10, 1.0, vis);
    }

    // Subtle atmospheric depth fog
    float camDist = length(ubo.camPosTime.xyz - inWorldPos);
    float fogAmt = 1.0 - exp(-max(camDist - 16.0, 0.0) * ubo.ambientFogDensity.w);
    color = mix(color, ubo.fogColorDarkness.rgb, clamp(fogAmt, 0.0, 0.62));

    // Spectral ghost ectoplasm Fresnel translucency
    float alpha = pc.baseColor.a;
    if ((flags & 1) != 0) {
        float fres = pow(clamp(1.0 - NdotV, 0.0, 1.0), 1.8);
        color += vec3(0.28, 1.25, 0.95) * (0.45 + 0.85 * fres);
        alpha = clamp(0.28 + 0.68 * fres, 0.0, 0.92);
    }

    outColor = vec4(color, alpha);
}
