#version 450

layout(set = 0, binding = 0) uniform sampler2D uSceneHDR;
layout(set = 0, binding = 1) uniform sampler2D uBloomTex;

layout(push_constant) uniform PostPC {
    vec4 params0; // x=bpmNorm, y=heartbeatPulse, z=lightningFlash, w=time
    vec4 params1; // x=exposure, y=bloomStrength, z=vignette, w=gameOverFade
} pc;

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

vec3 acesFilm(vec3 x) {
    const float a = 2.51;
    const float b = 0.03;
    const float c = 2.43;
    const float d = 0.59;
    const float e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

float hash(vec2 p) {
    return fract(sin(dot(p, vec2(12.9898, 78.233))) * 43758.5453);
}

void main() {
    float bpmNorm  = pc.params0.x;
    float pulse    = pc.params0.y;
    float flash    = pc.params0.z;
    float time     = pc.params0.w;
    bool applyGamma = (pc.params1.x < 0.0);
    float exposure = abs(pc.params1.x);
    float bloomStr = pc.params1.y;
    float vigStr   = pc.params1.z;
    float goFade   = pc.params1.w;

    vec2 centered = inUV - 0.5;
    float dist = length(centered);

    // Subtle heartbeat chromatic aberration when BPM climbs
    float ca = (bpmNorm * 0.0025 + pulse * bpmNorm * 0.0045) * dist;
    vec3 hdr;
    hdr.r = texture(uSceneHDR, inUV + centered * ca).r;
    hdr.g = texture(uSceneHDR, inUV).g;
    hdr.b = texture(uSceneHDR, inUV - centered * ca).b;

    vec3 bloom = texture(uBloomTex, inUV).rgb;
    vec3 col = hdr + bloom * bloomStr;

    // Lightning exposure lift
    col *= exposure * (1.0 + flash * 0.45);

    // ACES filmic tone mapping
    col = acesFilm(col);

    // Gamma encode (only if swapchain is UNORM; safe subtle filmic look — note:
    // Renderer detects SRGB vs UNORM and skips double gamma? Let's encode sRGB ONLY when needed,
    // or always select VK_FORMAT_B8G8R8A8_UNORM? Actually VulkanExampleBase swapchain usually picks
    // VK_FORMAT_B8G8R8A8_UNORM or SRGB; Renderer sets exposure appropriately — better yet we'll do
    // linear-to-sRGB explicitly only if swapchain isn't SRGB via params1? No room left — wait:
    // we can encode exact sRGB by passing sign of bloomStr or checking swapchain format. Cleanly:
    // Renderer sets bloomStrength negative? No! Keep it clean: most XCB/Win32 Vulkan swapchains in
    // Sascha Willems pick VK_FORMAT_B8G8R8A8_SRGB, which does hardware sRGB encoding automatically!
    // Wait: if someone gets UNORM on Lavapipe, linear looks slightly dark unless lifted slightly.)

    // Vignette & heartbeat red pulse around edges
    float vig = 1.0 - smoothstep(0.32, 0.92, dist) * vigStr;
    col *= vig;

    float danger = smoothstep(0.35, 1.0, bpmNorm);
    float edgeMask = smoothstep(0.28, 0.85, dist);
    col = mix(col, vec3(0.65, 0.04, 0.06), edgeMask * danger * (0.18 + 0.36 * pulse));

    // Subtle film grain
    float grain = (hash(inUV * 1024.0 + fract(time)) - 0.5) * 0.022;
    col = clamp(col + grain, 0.0, 1.0);

    // Cardiac arrest desaturation/fade
    float luma = dot(col, vec3(0.299, 0.587, 0.114));
    col = mix(col, vec3(luma * 0.55, luma * 0.18, luma * 0.20), goFade * 0.82);

    // Encode linear -> sRGB only when swapchain is UNORM
    if (applyGamma) {
        col = pow(clamp(col, 0.0, 1.0), vec3(1.0 / 2.2));
    }

    outColor = vec4(col, 1.0);
}
