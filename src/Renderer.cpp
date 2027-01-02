#include "Renderer.h"
#include "CastleAsset.h"
#include "SkeletonAnimData.h"

#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>

#if defined(_WIN32)
constexpr uint32_t FK_KEY_TAB = VK_TAB, FK_KEY_F1 = VK_F1, FK_KEY_F2 = VK_F2;
constexpr uint32_t FK_KEY_V = 0x56, FK_KEY_SPACE = VK_SPACE, FK_KEY_M = 0x4D, FK_KEY_O = 0x4F;
#elif defined(VK_USE_PLATFORM_WAYLAND_KHR)
constexpr uint32_t FK_KEY_TAB = KEY_TAB, FK_KEY_F1 = KEY_F1, FK_KEY_F2 = KEY_F2;
constexpr uint32_t FK_KEY_V = KEY_V, FK_KEY_SPACE = KEY_SPACE, FK_KEY_M = KEY_M, FK_KEY_O = KEY_O;
#else
constexpr uint32_t FK_KEY_TAB = 0x17, FK_KEY_F1 = 0x43, FK_KEY_F2 = 0x44;
constexpr uint32_t FK_KEY_V = 0x37, FK_KEY_SPACE = 0x41, FK_KEY_M = 0x3A, FK_KEY_O = 0x20;
#endif

namespace {

struct CastleGPUBatch {
    fk::CastleBatchHeader header{};
    fk::GPUMesh gpu{};
};
struct CastleDrawItem { size_t batchIdx = 0; fk::ObjectPushConstants pc{}; bool castsShadow = true; bool inReflection = true; };

std::vector<CastleGPUBatch> gCastleBatches;
std::vector<CastleDrawItem> gCastleOpaqueDraws, gCastleAlphaDraws;
bool gCastleLoaded = false, gShowRoofs = true, gWallCutaway = true;
bool gFastShadowCleared = false, gFastBloomCleared = false;
float gCastleZoom = 1.0f;

float gCamYaw = 0.785398f, gCamPitch = 0.563f;
bool gOrbitActive = false, gPrevODown = false, gHasLastMouse = false;
float gLastMouseX = 0.0f, gLastMouseY = 0.0f;
glm::vec3 gCamFwd{0.6f,0.53f,0.6f}, gCamRight{0.707f,0,-0.707f}, gCamUp{-0.37f,0.85f,-0.37f};

uint32_t gCastleCutVer = 1, gLastCutBuiltVer = 0;
glm::vec3 gLastCutPlayerPos{1e9f};
float gLastCutBaseY = -999.0f, gLastCutYaw = -999.0f, gLastCutPitch = -999.0f;
bool gLastCutRoofs = true;

const std::vector<fk::LightDef>& getCastleLights() {
    static const std::vector<fk::LightDef> lights = {
        { {-28.5f, 2.5f, 34.5f}, {1.00f,0.56f,0.16f}, 7.0f, 16.0f, 2.5f },
        { {-19.5f, 2.5f, 38.0f}, {1.00f,0.56f,0.16f}, 7.0f, 16.0f, 2.2f },
        { {-10.0f, 2.5f, 24.5f}, {1.00f,0.56f,0.16f}, 6.5f, 15.0f, 2.0f },
        { {  9.5f, 2.5f, 18.5f}, {1.00f,0.56f,0.16f}, 6.5f, 15.0f, 2.4f },
        { { 25.5f, 2.5f, 18.5f}, {1.00f,0.56f,0.16f}, 6.5f, 15.0f, 2.4f },
        { { 17.5f, 4.2f, 12.5f}, {0.36f,0.78f,0.96f}, 5.5f, 16.0f, 1.2f },
        { {-18.5f, 4.2f,  8.0f}, {1.00f,0.62f,0.24f}, 7.0f, 18.0f, 1.8f },
        { {-30.5f,11.8f, 18.0f}, {1.00f,0.60f,0.22f}, 6.0f, 14.0f, 2.0f },
        { {-14.0f, 6.2f,-32.6f}, {0.52f,0.62f,1.00f}, 9.0f, 20.0f, 4.0f },
        { {-14.0f,14.8f,-33.5f}, {0.48f,0.72f,1.00f}, 8.5f, 20.0f, 3.8f },
        { { 15.5f, 4.2f,-13.5f}, {0.72f,0.52f,1.00f}, 6.5f, 16.0f, 2.0f },
        { { 21.6f, 7.8f,-13.5f}, {1.00f,0.58f,0.20f}, 6.0f, 14.0f, 2.0f },
        { { 36.0f, 3.5f,  4.0f}, {1.00f,0.66f,0.28f}, 6.0f, 16.0f, 1.6f },
        { { 38.0f, 4.5f,-34.0f}, {0.45f,0.68f,0.96f}, 5.0f, 20.0f, 0.8f },
    };
    return lights;
}

inline glm::mat4 makeTransform(glm::vec3 pos, float yaw = 0.0f, glm::vec3 scale = glm::vec3(1.0f)) {
    return glm::scale(glm::rotate(glm::translate(glm::mat4(1.0f), pos), yaw, glm::vec3(0,1,0)), scale);
}
inline fk::ObjectPushConstants makePC(glm::mat4 m, glm::vec4 bc, glm::vec4 el, float rm = 1.0f, float mm = 1.0f,
    float uv = 1.0f, float fl = 0.0f, float pom = 0.0f, float rim = 0.25f, float sw = 0.0f) {
    return { m, bc, el, glm::vec4(rm, mm, uv, fl), glm::vec4(pom, rim, 0.0f, sw) };
}
inline fk::ObjectPushConstants withFlag(fk::ObjectPushConstants pc, float bit) {
    pc.matParams.w = static_cast<float>(static_cast<int>(pc.matParams.w + 0.5f) | static_cast<int>(bit + 0.5f));
    return pc;
}

void drawItemIcon(ImDrawList* dl, fk::ItemType item, ImVec2 c, float s) {
    fk::KeyColor kc = fk::itemToKeyColor(item);
    if (kc != fk::KeyColor::None) {
        glm::vec3 rgb = fk::keyColorRGB(kc); ImU32 col = ImGui::ColorConvertFloat4ToU32({rgb.r,rgb.g,rgb.b,1});
        dl->AddCircle({c.x-s*0.2f,c.y-s*0.04f}, s*0.19f, col, 16, 3.0f);
        dl->AddLine({c.x-s*0.02f,c.y-s*0.04f}, {c.x+s*0.34f,c.y-s*0.04f}, col, 3.2f);
        dl->AddLine({c.x+s*0.20f,c.y-s*0.04f}, {c.x+s*0.20f,c.y+s*0.16f}, col, 2.8f);
    } else if (item == fk::ItemType::Lamp) {
        ImU32 br = IM_COL32(226,178,86,255);
        dl->AddRectFilled({c.x-s*0.16f,c.y-s*0.12f}, {c.x+s*0.16f,c.y+s*0.22f}, IM_COL32(255,210,96,255), 3.0f);
        dl->AddRect({c.x-s*0.19f,c.y-s*0.14f}, {c.x+s*0.19f,c.y+s*0.24f}, br, 2.0f, 0, 2.5f);
    } else if (item == fk::ItemType::Spade) {
        dl->AddLine({c.x-s*0.28f,c.y-s*0.3f}, {c.x+s*0.08f,c.y+s*0.08f}, IM_COL32(182,132,82,255), 3.5f);
        dl->AddTriangleFilled({c.x+s*0.02f,c.y+s*0.14f}, {c.x+s*0.18f,c.y-s*0.02f}, {c.x+s*0.36f,c.y+s*0.34f}, IM_COL32(208,218,232,255));
    } else if (item == fk::ItemType::Pickaxe) {
        dl->AddLine({c.x-s*0.24f,c.y+s*0.3f}, {c.x+s*0.2f,c.y-s*0.2f}, IM_COL32(182,132,82,255), 3.6f);
        dl->AddLine({c.x-s*0.16f,c.y-s*0.28f}, {c.x+s*0.22f,c.y-s*0.22f}, IM_COL32(205,218,240,255), 4.0f);
    } else if (item == fk::ItemType::Elixir) {
        dl->AddCircleFilled({c.x,c.y+s*0.1f}, s*0.22f, IM_COL32(72,236,210,255), 14);
    } else if (item == fk::ItemType::Fuse) {
        dl->AddRectFilled({c.x-s*0.14f,c.y-s*0.22f}, {c.x+s*0.14f,c.y+s*0.22f}, IM_COL32(168,122,255,255), 2.0f);
    }
}

void drawWorldMapRegion(ImDrawList* dl, const fk::GameState& game, ImVec2 center, ImVec2 size, float worldScale, glm::vec2 focusWorld, bool showLabels) {
    dl->PushClipRect({center.x-size.x*0.5f, center.y-size.y*0.5f}, {center.x+size.x*0.5f, center.y+size.y*0.5f}, true);
    auto toMap = [&](float wx, float wz) -> ImVec2 { return {center.x+(wx-focusWorld.x)*worldScale, center.y+(wz-focusWorld.y)*worldScale}; };
    if (gCastleLoaded) {
        struct BBox { const char* lbl; float x0, x1, z0, z1; ImU32 col; };
        static const BBox boxes[] = {
            {"Cmentarz",19,76,-65,-19,IM_COL32(42,74,54,210)}, {"Lab (Keep)",-31,3,-49,-18,IM_COL32(118,64,172,225)},
            {"Wieza",9,22,-20,-7,IM_COL32(128,86,178,225)}, {"West Wing",-54,-26,-14,14,IM_COL32(42,62,92,220)},
            {"Wielka Sala",-26,-11,-7,22,IM_COL32(112,78,56,225)}, {"Banqueting",-11,6,-7,17,IM_COL32(94,72,54,220)},
            {"East Wing",26,48,-17,15,IM_COL32(106,76,52,220)}, {"Dziedziniec",4,34,-2,26,IM_COL32(62,68,72,200)},
            {"South Wing",9,42,20,34,IM_COL32(88,68,52,220)}, {"Forecastle",-40,4,21,47,IM_COL32(50,70,56,205)},
            {"Most A",-33,-25,16,20,IM_COL32(160,140,100,235)}, {"Most B",3,12,-26,-16,IM_COL32(160,140,100,235)},
            {"Most C",21,26,-16,-11,IM_COL32(160,140,100,235)},
        };
        for (const auto& b : boxes) {
            ImVec2 a = toMap(b.x0, b.z0), c = toMap(b.x1, b.z1);
            dl->AddRectFilled(a, c, b.col, 2.0f); dl->AddRect(a, c, IM_COL32(215,196,150,200), 2.0f);
            if (showLabels) { ImVec2 m((a.x+c.x)*0.5f,(a.y+c.y)*0.5f), ts = ImGui::CalcTextSize(b.lbl); dl->AddText({m.x-ts.x*0.5f,m.y-ts.y*0.5f}, IM_COL32(244,234,208,240), b.lbl); }
        }
    } else {
        for (const auto& wz : game.world.zones) {
            ImU32 col = wz.zone==fk::ZoneType::Graveyard ? IM_COL32(42,74,54,200) : (wz.zone==fk::ZoneType::TowerLab ? IM_COL32(118,64,172,220) : IM_COL32(94,72,54,200));
            dl->AddRectFilled(toMap(wz.minX,wz.minZ), toMap(wz.maxX,wz.maxZ), col, 2.0f);
            dl->AddRect(toMap(wz.minX,wz.minZ), toMap(wz.maxX,wz.maxZ), IM_COL32(190,175,140,140), 2.0f);
        }
    }
    ImVec2 labP = toMap(game.world.slabPos.x, game.world.slabPos.z);
    dl->AddCircle(labP, 5.5f + 2.0f*std::sin(game.totalTime*4.0f), IM_COL32(140,255,190,210), 14, 1.8f);
    ImVec2 pp = toMap(game.playerPos.x, game.playerPos.z);
    dl->AddCircleFilled(pp, 4.2f, IM_COL32(255,240,165,255));
    dl->AddLine(pp, {pp.x+std::sin(game.playerYaw)*9.0f, pp.y+std::cos(game.playerYaw)*9.0f}, IM_COL32(255,255,255,255), 2.2f);
    dl->PopClipRect();
}

} // namespace

FrankensteinApp::FrankensteinApp() : VulkanExampleBase() {
    title = "Bride of Frankenstein — Open Castle World"; name = "frankenstein"; apiVersion = VK_API_VERSION_1_0;
    settings.overlay = false; settings.vsync = true; width = 1280; height = 720;
    logic.init(game); camFollowPos = game.playerPos + glm::vec3(0.0f, 0.85f + game.playerBaseY, 0.0f);
}

FrankensteinApp::~FrankensteinApp() {
    audio.shutdown();
    if (device != VK_NULL_HANDLE) vkDeviceWaitIdle(device);
    if (uiInitialized) { ui.freeResources(); uiInitialized = false; }
    for (auto& cb : gCastleBatches) {
        cb.gpu.vertexBuffer.destroy(); cb.gpu.indexBuffer.destroy();
    }
    gCastleBatches.clear(); gCastleOpaqueDraws.clear(); gCastleAlphaDraws.clear(); gCastleLoaded = false;
    destroyOffscreenTargets(); destroyRenderTarget(shadowRT);
    if (shadowFB) vkDestroyFramebuffer(device, shadowFB, nullptr);
    for (uint32_t f = 0; f < 6; ++f) {
        if (pointShadowRT.faceFBs[f]) vkDestroyFramebuffer(device, pointShadowRT.faceFBs[f], nullptr);
        if (pointShadowRT.faceViews[f]) vkDestroyImageView(device, pointShadowRT.faceViews[f], nullptr);
    }
    if (pointShadowRT.cubeView) vkDestroyImageView(device, pointShadowRT.cubeView, nullptr);
    if (pointShadowRT.image) vkDestroyImage(device, pointShadowRT.image, nullptr);
    if (pointShadowRT.memory) vkFreeMemory(device, pointShadowRT.memory, nullptr);
    destroyRenderTarget(dummyBlackTex);
    auto dRP = [&](VkRenderPass& r){ if (r){ vkDestroyRenderPass(device,r,nullptr); r=VK_NULL_HANDLE; } };
    auto dPi = [&](VkPipeline& p){ if (p){ vkDestroyPipeline(device,p,nullptr); p=VK_NULL_HANDLE; } };
    auto dLy = [&](VkPipelineLayout& l){ if (l){ vkDestroyPipelineLayout(device,l,nullptr); l=VK_NULL_HANDLE; } };
    auto dDS = [&](VkDescriptorSetLayout& d){ if (d){ vkDestroyDescriptorSetLayout(device,d,nullptr); d=VK_NULL_HANDLE; } };
    dRP(shadowRenderPass); dRP(pointShadowRenderPass); dRP(prepassRenderPass); dRP(ssaoRenderPass);
    dRP(reflectRenderPass); dRP(hdrRenderPass); dRP(bloomDownRenderPass); dRP(bloomUpRenderPass);
    dPi(shadowPipeline); dPi(pointShadowPipeline); dPi(prepassPipeline); dPi(ssaoPipeline); dPi(ssaoBlurPipeline);
    dPi(pbrOpaquePipeline); dPi(pbrAlphaPipeline); dPi(reflectOpaquePipeline); dPi(reflectAlphaPipeline);
    dPi(skyPipeline); dPi(reflectSkyPipeline); dPi(volPipeline); dPi(firePipeline); dPi(reflectFirePipeline);
    dPi(particlePipeline); dPi(lightningPipeline); dPi(reflectLightningPipeline); dPi(bloomDownPipeline); dPi(bloomUpPipeline); dPi(postPipeline);
    dLy(pbrPipeLayout); dLy(pointShadowPipeLayout); dLy(ssaoPipeLayout); dLy(ssaoBlurPipeLayout);
    dLy(skyPipeLayout); dLy(volPipeLayout); dLy(billboardPipeLayout); dLy(bloomPipeLayout); dLy(postPipeLayout);
    if (gameDescPool) vkDestroyDescriptorPool(device, gameDescPool, nullptr);
    dDS(sceneSetLayout); dDS(pointFaceSetLayout); dDS(ssaoSetLayout); dDS(ssaoBlurSetLayout); dDS(volSetLayout); dDS(tex1SetLayout); dDS(postSetLayout);
    for (auto& m : meshes) { m.vertexBuffer.destroy(); m.indexBuffer.destroy(); }
    for (uint32_t i = 0; i < maxConcurrentFrames; ++i) {
        frameUBOs[i].destroy(); reflectUBOs[i].destroy();
        for (uint32_t f = 0; f < 6; ++f) pointFaceUBOs[i][f].destroy();
        fireBuffers[i].destroy(); particleBuffers[i].destroy(); lightningBuffers[i].destroy();
    }
    destroyTextureArray(albedoArray); destroyTextureArray(normalArray); destroyTextureArray(ormArray);
    if (pbrSampler) vkDestroySampler(device, pbrSampler, nullptr);
    if (shadowSampler) vkDestroySampler(device, shadowSampler, nullptr);
    if (linearClampSampler) vkDestroySampler(device, linearClampSampler, nullptr);
}

void FrankensteinApp::autoDetectQuality() {
    std::string gpu = deviceProperties.deviceName;
    for (char& ch : gpu) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    if (deviceProperties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU || deviceProperties.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU ||
        gpu.find("kabini") != std::string::npos || gpu.find("hd 8") != std::string::npos || gpu.find("hd 7") != std::string::npos ||
        gpu.find("hd 6") != std::string::npos || gpu.find("hd 4") != std::string::npos || gpu.find("llvmpipe") != std::string::npos) quality = fk::QualityLevel::Fast;
    else if (gpu.find("750") != std::string::npos || gpu.find("660") != std::string::npos || gpu.find("gt ") != std::string::npos) quality = fk::QualityLevel::Balanced;
    else quality = fk::QualityLevel::Ultra;
}

void FrankensteinApp::cycleQuality() {
    quality = static_cast<fk::QualityLevel>((static_cast<int>(quality) + 1) % 3);
    pointShadowStaticReady = false; pointShadowFaceCursor = 0; gFastShadowCleared = false; gFastBloomCleared = false;
    game.toastText = std::string("Graphics Mode: ") + fk::qualityName(quality) + " [F1]"; game.toastTimer = 2.2f;
}

void FrankensteinApp::getEnabledFeatures() {
    if (deviceFeatures.samplerAnisotropy) enabledFeatures.samplerAnisotropy = VK_TRUE;
    if (deviceFeatures.depthBiasClamp) enabledFeatures.depthBiasClamp = VK_TRUE;
}

void FrankensteinApp::transitionImage(VkCommandBuffer cmd, VkImage img, VkImageAspectFlags asp, VkImageLayout ol, VkImageLayout nl,
    VkPipelineStageFlags ss, VkAccessFlags sa, VkPipelineStageFlags ds, VkAccessFlags da, uint32_t lc) {
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER,nullptr,sa,da,ol,nl,VK_QUEUE_FAMILY_IGNORED,VK_QUEUE_FAMILY_IGNORED,img,{asp,0,1,0,lc}};
    vkCmdPipelineBarrier(cmd, ss, ds, 0, 0, nullptr, 0, nullptr, 1, &b);
}

void FrankensteinApp::createImage2D(fk::RenderTarget& rt, uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags usage, VkImageAspectFlags asp) {
    rt.width = std::max(1u, w); rt.height = std::max(1u, h); rt.format = fmt;
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,nullptr,0,VK_IMAGE_TYPE_2D,fmt,{rt.width,rt.height,1},1,1,VK_SAMPLE_COUNT_1_BIT,VK_IMAGE_TILING_OPTIMAL,usage,VK_SHARING_MODE_EXCLUSIVE,0,nullptr,VK_IMAGE_LAYOUT_UNDEFINED};
    VK_CHECK_RESULT(vkCreateImage(device, &ci, nullptr, &rt.image));
    VkMemoryRequirements req{}; vkGetImageMemoryRequirements(device, rt.image, &req);
    VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,nullptr,req.size,vulkanDevice->getMemoryType(req.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
    VK_CHECK_RESULT(vkAllocateMemory(device, &mai, nullptr, &rt.memory));
    VK_CHECK_RESULT(vkBindImageMemory(device, rt.image, rt.memory, 0));
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,nullptr,0,rt.image,VK_IMAGE_VIEW_TYPE_2D,fmt,{},{asp,0,1,0,1}};
    VK_CHECK_RESULT(vkCreateImageView(device, &vi, nullptr, &rt.view));
}

void FrankensteinApp::destroyRenderTarget(fk::RenderTarget& rt) {
    if (rt.view) { vkDestroyImageView(device, rt.view, nullptr); rt.view = VK_NULL_HANDLE; }
    if (rt.image) { vkDestroyImage(device, rt.image, nullptr); rt.image = VK_NULL_HANDLE; }
    if (rt.memory) { vkFreeMemory(device, rt.memory, nullptr); rt.memory = VK_NULL_HANDLE; }
}

void FrankensteinApp::createDummyTexture() {
    createImage2D(dummyBlackTex, 1, 1, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    VkCommandBuffer cmd = vulkanDevice->createCommandBuffer(VK_COMMAND_BUFFER_LEVEL_PRIMARY, true);
    transitionImage(cmd, dummyBlackTex.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
    VkClearColorValue zero{}; VkImageSubresourceRange r{VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1};
    vkCmdClearColorImage(cmd, dummyBlackTex.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero, 1, &r);
    transitionImage(cmd, dummyBlackTex.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
    vulkanDevice->flushCommandBuffer(cmd, queue, true);
}

void FrankensteinApp::createTextureArray(fk::TextureArrayGPU& tex, const void* data, VkDeviceSize dataSize, uint32_t w, uint32_t h, uint32_t layers, VkFormat fmt) {
    tex.format = fmt; vks::Buffer st;
    VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &st, dataSize, const_cast<void*>(data)));
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,nullptr,0,VK_IMAGE_TYPE_2D,fmt,{w,h,1},1,layers,VK_SAMPLE_COUNT_1_BIT,VK_IMAGE_TILING_OPTIMAL,VK_IMAGE_USAGE_TRANSFER_DST_BIT|VK_IMAGE_USAGE_SAMPLED_BIT,VK_SHARING_MODE_EXCLUSIVE,0,nullptr,VK_IMAGE_LAYOUT_UNDEFINED};
    VK_CHECK_RESULT(vkCreateImage(device, &ci, nullptr, &tex.image));
    VkMemoryRequirements req{}; vkGetImageMemoryRequirements(device, tex.image, &req);
    VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,nullptr,req.size,vulkanDevice->getMemoryType(req.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
    VK_CHECK_RESULT(vkAllocateMemory(device, &mai, nullptr, &tex.memory));
    VK_CHECK_RESULT(vkBindImageMemory(device, tex.image, tex.memory, 0));
    VkCommandBuffer cmd = vulkanDevice->createCommandBuffer(VK_COMMAND_BUFFER_LEVEL_PRIMARY, true);
    transitionImage(cmd, tex.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, layers);
    std::vector<VkBufferImageCopy> regs(layers); VkDeviceSize lb = VkDeviceSize(w)*h*4;
    for (uint32_t i = 0; i < layers; ++i) regs[i] = {lb*i, 0, 0, {VK_IMAGE_ASPECT_COLOR_BIT,0,i,1}, {0,0,0}, {w,h,1}};
    vkCmdCopyBufferToImage(cmd, st.buffer, tex.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, layers, regs.data());
    transitionImage(cmd, tex.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT, layers);
    vulkanDevice->flushCommandBuffer(cmd, queue, true); st.destroy();
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,nullptr,0,tex.image,VK_IMAGE_VIEW_TYPE_2D_ARRAY,fmt,{},{VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,layers}};
    VK_CHECK_RESULT(vkCreateImageView(device, &vi, nullptr, &tex.view));
}

void FrankensteinApp::destroyTextureArray(fk::TextureArrayGPU& tex) {
    if (tex.view) { vkDestroyImageView(device, tex.view, nullptr); tex.view = VK_NULL_HANDLE; }
    if (tex.image) { vkDestroyImage(device, tex.image, nullptr); tex.image = VK_NULL_HANDLE; }
    if (tex.memory) { vkFreeMemory(device, tex.memory, nullptr); tex.memory = VK_NULL_HANDLE; }
}

void FrankensteinApp::createSamplers() {
    auto pbr = vks::initializers::samplerCreateInfo();
    pbr.magFilter = pbr.minFilter = VK_FILTER_LINEAR; pbr.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    pbr.addressModeU = pbr.addressModeV = pbr.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    pbr.anisotropyEnable = enabledFeatures.samplerAnisotropy;
    pbr.maxAnisotropy = enabledFeatures.samplerAnisotropy ? std::min(8.0f, deviceProperties.limits.maxSamplerAnisotropy) : 1.0f;
    VK_CHECK_RESULT(vkCreateSampler(device, &pbr, nullptr, &pbrSampler));
    auto sh = vks::initializers::samplerCreateInfo();
    sh.magFilter = sh.minFilter = VK_FILTER_LINEAR; sh.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sh.addressModeU = sh.addressModeV = sh.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    sh.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE; sh.compareEnable = VK_TRUE; sh.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    VK_CHECK_RESULT(vkCreateSampler(device, &sh, nullptr, &shadowSampler));
    auto lin = vks::initializers::samplerCreateInfo();
    lin.magFilter = lin.minFilter = VK_FILTER_LINEAR; lin.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    lin.addressModeU = lin.addressModeV = lin.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VK_CHECK_RESULT(vkCreateSampler(device, &lin, nullptr, &linearClampSampler));
}

void FrankensteinApp::uploadProceduralTextures() {
    fk::ProceduralTextureSet set = fk::generateProceduralTextures(512);
    VkDeviceSize total = VkDeviceSize(set.width) * set.height * 4 * set.layers;
    createTextureArray(albedoArray, set.albedo.data(), total, set.width, set.height, set.layers, VK_FORMAT_R8G8B8A8_SRGB);
    createTextureArray(normalArray, set.normal.data(), total, set.width, set.height, set.layers, VK_FORMAT_R8G8B8A8_UNORM);
    createTextureArray(ormArray, set.orm.data(), total, set.width, set.height, set.layers, VK_FORMAT_R8G8B8A8_UNORM);
}

void FrankensteinApp::uploadProceduralMeshes() {
    auto uploadOne = [&](const fk::MeshData& md, fk::GPUMesh& out) {
        if (md.vertices.empty() || md.indices.empty()) return;
        VkDeviceSize vS = md.vertices.size()*sizeof(fk::Vertex), iS = md.indices.size()*sizeof(uint32_t);
        vks::Buffer vs, is;
        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &vs, vS, const_cast<fk::Vertex*>(md.vertices.data())));
        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &is, iS, const_cast<uint32_t*>(md.indices.data())));
        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_VERTEX_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &out.vertexBuffer, vS));
        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_INDEX_BUFFER_BIT|VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &out.indexBuffer, iS));
        vulkanDevice->copyBuffer(&vs, &out.vertexBuffer, queue); vulkanDevice->copyBuffer(&is, &out.indexBuffer, queue);
        vs.destroy(); is.destroy(); out.indexCount = static_cast<uint32_t>(md.indices.size());
    };
    fk::ProceduralMeshSet set = fk::generateProceduralMeshes();
    for (uint32_t i = 0; i < fk::MESH_COUNT; ++i) uploadOne(set.meshes[i], meshes[i]);

    const char* visPaths[] = {"castle_visual.fkmesh","assets/castle_visual.fkmesh","data/castle_visual.fkmesh","../castle_visual.fkmesh","../assets/castle_visual.fkmesh","../../castle_visual.fkmesh"};
    std::vector<fk::CastleBatch> raw;
    for (const char* p : visPaths) {
        if (fk::loadCastleFKMesh(p, raw, true) && !raw.empty()) {
            gCastleBatches.reserve(raw.size());
            for (const auto& rb : raw) {
                CastleGPUBatch gb{}; gb.header = rb.header; uploadOne(rb.mesh, gb.gpu);
                gCastleBatches.push_back(std::move(gb));
            }
            gCastleLoaded = true; std::printf("[FKMC] Uploaded visual '%s' (%zu batches)\n", p, gCastleBatches.size()); return;
        }
    }
}

void FrankensteinApp::createDynamicBuffers() {
    for (uint32_t i = 0; i < maxConcurrentFrames; ++i) {
        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &frameUBOs[i], sizeof(fk::FrameUBO))); VK_CHECK_RESULT(frameUBOs[i].map());
        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &reflectUBOs[i], sizeof(fk::FrameUBO))); VK_CHECK_RESULT(reflectUBOs[i].map());
        for (uint32_t f = 0; f < 6; ++f) { VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &pointFaceUBOs[i][f], sizeof(fk::PointFaceUBO))); VK_CHECK_RESULT(pointFaceUBOs[i][f].map()); }
        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &fireBuffers[i], sizeof(fk::FireInstance)*fk::MAX_FIRE_FLAMES)); VK_CHECK_RESULT(fireBuffers[i].map());
        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &particleBuffers[i], sizeof(fk::ParticleVertex)*fk::MAX_PARTICLES)); VK_CHECK_RESULT(particleBuffers[i].map());
        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT|VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &lightningBuffers[i], sizeof(fk::LightningVertex)*fk::MAX_LIGHTNING_VERTS)); VK_CHECK_RESULT(lightningBuffers[i].map());
    }
}

void FrankensteinApp::createRenderPasses() {
    VkFormatProperties fp{}; vkGetPhysicalDeviceFormatProperties(physicalDevice, VK_FORMAT_D16_UNORM, &fp);
    VkFormatFeatureFlags need = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT|VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT|VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    shadowDepthFormat = ((fp.optimalTilingFeatures & need) == need) ? VK_FORMAT_D16_UNORM : VK_FORMAT_D32_SFLOAT;
    auto mkD = [&](VkRenderPass& rp) {
        VkAttachmentDescription a{0,shadowDepthFormat,VK_SAMPLE_COUNT_1_BIT,VK_ATTACHMENT_LOAD_OP_CLEAR,VK_ATTACHMENT_STORE_OP_STORE,VK_ATTACHMENT_LOAD_OP_DONT_CARE,VK_ATTACHMENT_STORE_OP_DONT_CARE,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
        VkAttachmentReference dr{0,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL}; VkSubpassDescription s{}; s.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS; s.pDepthStencilAttachment=&dr;
        VkSubpassDependency d[2]={{VK_SUBPASS_EXTERNAL,0,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT,VK_ACCESS_SHADER_READ_BIT,VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,0},{0,VK_SUBPASS_EXTERNAL,VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,0}};
        VkRenderPassCreateInfo ci{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,nullptr,0,1,&a,1,&s,2,d}; VK_CHECK_RESULT(vkCreateRenderPass(device,&ci,nullptr,&rp));
    };
    mkD(shadowRenderPass); mkD(pointShadowRenderPass);
    {
        VkAttachmentDescription a[2]={{0,VK_FORMAT_R16G16B16A16_SFLOAT,VK_SAMPLE_COUNT_1_BIT,VK_ATTACHMENT_LOAD_OP_CLEAR,VK_ATTACHMENT_STORE_OP_STORE,VK_ATTACHMENT_LOAD_OP_DONT_CARE,VK_ATTACHMENT_STORE_OP_DONT_CARE,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},{0,VK_FORMAT_D32_SFLOAT,VK_SAMPLE_COUNT_1_BIT,VK_ATTACHMENT_LOAD_OP_CLEAR,VK_ATTACHMENT_STORE_OP_STORE,VK_ATTACHMENT_LOAD_OP_DONT_CARE,VK_ATTACHMENT_STORE_OP_DONT_CARE,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL}};
        VkAttachmentReference cr{0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL}, dr{1,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL}; VkSubpassDescription s{}; s.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS; s.colorAttachmentCount=1; s.pColorAttachments=&cr; s.pDepthStencilAttachment=&dr;
        VkSubpassDependency d[2]={{VK_SUBPASS_EXTERNAL,0,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT,VK_ACCESS_SHADER_READ_BIT,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,0},{0,VK_SUBPASS_EXTERNAL,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,0}};
        VkRenderPassCreateInfo ci{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,nullptr,0,2,a,1,&s,2,d}; VK_CHECK_RESULT(vkCreateRenderPass(device,&ci,nullptr,&prepassRenderPass));
    }
    auto mkC = [&](VkRenderPass& rp, VkFormat fmt, VkAttachmentLoadOp lo, VkImageLayout il) {
        VkAttachmentDescription a{0,fmt,VK_SAMPLE_COUNT_1_BIT,lo,VK_ATTACHMENT_STORE_OP_STORE,VK_ATTACHMENT_LOAD_OP_DONT_CARE,VK_ATTACHMENT_STORE_OP_DONT_CARE,il,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkAttachmentReference cr{0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL}; VkSubpassDescription s{}; s.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS; s.colorAttachmentCount=1; s.pColorAttachments=&cr;
        VkSubpassDependency d[2]={{VK_SUBPASS_EXTERNAL,0,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_ACCESS_SHADER_READ_BIT,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|(lo==VK_ATTACHMENT_LOAD_OP_LOAD?VK_ACCESS_COLOR_ATTACHMENT_READ_BIT:0u),0},{0,VK_SUBPASS_EXTERNAL,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,0}};
        VkRenderPassCreateInfo ci{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,nullptr,0,1,&a,1,&s,2,d}; VK_CHECK_RESULT(vkCreateRenderPass(device,&ci,nullptr,&rp));
    };
    mkC(ssaoRenderPass, VK_FORMAT_R8_UNORM, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED);
    mkC(bloomDownRenderPass, VK_FORMAT_R16G16B16A16_SFLOAT, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED);
    mkC(bloomUpRenderPass, VK_FORMAT_R16G16B16A16_SFLOAT, VK_ATTACHMENT_LOAD_OP_LOAD, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);
    auto mkH = [&](VkRenderPass& rp) {
        VkAttachmentDescription a[2]={{0,VK_FORMAT_R16G16B16A16_SFLOAT,VK_SAMPLE_COUNT_1_BIT,VK_ATTACHMENT_LOAD_OP_CLEAR,VK_ATTACHMENT_STORE_OP_STORE,VK_ATTACHMENT_LOAD_OP_DONT_CARE,VK_ATTACHMENT_STORE_OP_DONT_CARE,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL},{0,VK_FORMAT_D32_SFLOAT,VK_SAMPLE_COUNT_1_BIT,VK_ATTACHMENT_LOAD_OP_CLEAR,VK_ATTACHMENT_STORE_OP_DONT_CARE,VK_ATTACHMENT_LOAD_OP_DONT_CARE,VK_ATTACHMENT_STORE_OP_DONT_CARE,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL}};
        VkAttachmentReference cr{0,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL}, dr{1,VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL}; VkSubpassDescription s{}; s.pipelineBindPoint=VK_PIPELINE_BIND_POINT_GRAPHICS; s.colorAttachmentCount=1; s.pColorAttachments=&cr; s.pDepthStencilAttachment=&dr;
        VkSubpassDependency d[2]={{VK_SUBPASS_EXTERNAL,0,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT|VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT,VK_ACCESS_SHADER_READ_BIT,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT|VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT,0},{0,VK_SUBPASS_EXTERNAL,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,VK_ACCESS_SHADER_READ_BIT,0}};
        VkRenderPassCreateInfo ci{VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO,nullptr,0,2,a,1,&s,2,d}; VK_CHECK_RESULT(vkCreateRenderPass(device,&ci,nullptr,&rp));
    };
    mkH(reflectRenderPass); mkH(hdrRenderPass);
}

void FrankensteinApp::createStaticTargets() {
    gFastShadowCleared = false;
    createImage2D(shadowRT, fk::SHADOW_MAP_SIZE, fk::SHADOW_MAP_SIZE, shadowDepthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
    VkFramebufferCreateInfo fb = vks::initializers::framebufferCreateInfo(); fb.renderPass=shadowRenderPass; fb.attachmentCount=1; fb.pAttachments=&shadowRT.view; fb.width=fb.height=fk::SHADOW_MAP_SIZE; fb.layers=1;
    VK_CHECK_RESULT(vkCreateFramebuffer(device, &fb, nullptr, &shadowFB));
    pointShadowRT.size = fk::POINT_SHADOW_SIZE;
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,nullptr,VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT,VK_IMAGE_TYPE_2D,shadowDepthFormat,{pointShadowRT.size,pointShadowRT.size,1},1,6,VK_SAMPLE_COUNT_1_BIT,VK_IMAGE_TILING_OPTIMAL,VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT,VK_SHARING_MODE_EXCLUSIVE,0,nullptr,VK_IMAGE_LAYOUT_UNDEFINED};
    VK_CHECK_RESULT(vkCreateImage(device, &ci, nullptr, &pointShadowRT.image));
    VkMemoryRequirements req{}; vkGetImageMemoryRequirements(device, pointShadowRT.image, &req);
    VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO,nullptr,req.size,vulkanDevice->getMemoryType(req.memoryTypeBits,VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT)};
    VK_CHECK_RESULT(vkAllocateMemory(device, &mai, nullptr, &pointShadowRT.memory));
    VK_CHECK_RESULT(vkBindImageMemory(device, pointShadowRT.image, pointShadowRT.memory, 0));
    VkCommandBuffer cmd = vulkanDevice->createCommandBuffer(VK_COMMAND_BUFFER_LEVEL_PRIMARY, true);
    transitionImage(cmd, pointShadowRT.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, 6);
    VkClearDepthStencilValue dc{1,0}; VkImageSubresourceRange dr{VK_IMAGE_ASPECT_DEPTH_BIT,0,1,0,6}; vkCmdClearDepthStencilImage(cmd, pointShadowRT.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &dc, 1, &dr);
    transitionImage(cmd, pointShadowRT.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT, 6);
    vulkanDevice->flushCommandBuffer(cmd, queue, true);
    VkImageViewCreateInfo cvi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,nullptr,0,pointShadowRT.image,VK_IMAGE_VIEW_TYPE_CUBE,shadowDepthFormat,{},{VK_IMAGE_ASPECT_DEPTH_BIT,0,1,0,6}};
    VK_CHECK_RESULT(vkCreateImageView(device, &cvi, nullptr, &pointShadowRT.cubeView));
    for (uint32_t f = 0; f < 6; ++f) {
        VkImageViewCreateInfo fvi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO,nullptr,0,pointShadowRT.image,VK_IMAGE_VIEW_TYPE_2D,shadowDepthFormat,{},{VK_IMAGE_ASPECT_DEPTH_BIT,0,1,f,1}};
        VK_CHECK_RESULT(vkCreateImageView(device, &fvi, nullptr, &pointShadowRT.faceViews[f]));
        VkFramebufferCreateInfo ffb = vks::initializers::framebufferCreateInfo(); ffb.renderPass=pointShadowRenderPass; ffb.attachmentCount=1; ffb.pAttachments=&pointShadowRT.faceViews[f]; ffb.width=ffb.height=pointShadowRT.size; ffb.layers=1;
        VK_CHECK_RESULT(vkCreateFramebuffer(device, &ffb, nullptr, &pointShadowRT.faceFBs[f]));
    }
}

void FrankensteinApp::clearOffscreenDefaults() {
    VkCommandBuffer cmd = vulkanDevice->createCommandBuffer(VK_COMMAND_BUFFER_LEVEL_PRIMARY, true);
    VkImageSubresourceRange cr{VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1}, dr{VK_IMAGE_ASPECT_DEPTH_BIT,0,1,0,1};
    auto clr = [&](VkImage img, float r, float g, float b, float a) {
        transitionImage(cmd,img,VK_IMAGE_ASPECT_COLOR_BIT,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,0,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_ACCESS_TRANSFER_WRITE_BIT);
        VkClearColorValue v{}; v.float32[0]=r; v.float32[1]=g; v.float32[2]=b; v.float32[3]=a; vkCmdClearColorImage(cmd,img,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,&v,1,&cr);
        transitionImage(cmd,img,VK_IMAGE_ASPECT_COLOR_BIT,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_ACCESS_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_ACCESS_SHADER_READ_BIT);
    };
    clr(prepassNormalRT.image,0,0,1,1); clr(ssaoBlurBRT.image,1,1,1,1); clr(reflectColorRT.image,0,0,0,1); clr(bloomMips[0].image,0,0,0,1);
    transitionImage(cmd,prepassDepthRT.image,VK_IMAGE_ASPECT_DEPTH_BIT,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,0,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_ACCESS_TRANSFER_WRITE_BIT);
    VkClearDepthStencilValue dv{1,0}; vkCmdClearDepthStencilImage(cmd,prepassDepthRT.image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,&dv,1,&dr);
    transitionImage(cmd,prepassDepthRT.image,VK_IMAGE_ASPECT_DEPTH_BIT,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_ACCESS_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_ACCESS_SHADER_READ_BIT);
    vulkanDevice->flushCommandBuffer(cmd, queue, true);
}

void FrankensteinApp::createOffscreenTargets() {
    gFastBloomCleared = false;
    uint32_t w = std::max(1u, width), h = std::max(1u, height);
    ssaoWidth = std::max(1u, w/2); ssaoHeight = std::max(1u, h/2); reflectWidth = std::max(1u, w/2); reflectHeight = std::max(1u, h/2);
    createImage2D(prepassNormalRT,w,h,VK_FORMAT_R16G16B16A16_SFLOAT,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT,VK_IMAGE_ASPECT_COLOR_BIT);
    createImage2D(prepassDepthRT,w,h,VK_FORMAT_D32_SFLOAT,VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT,VK_IMAGE_ASPECT_DEPTH_BIT);
    createImage2D(ssaoRT,ssaoWidth,ssaoHeight,VK_FORMAT_R8_UNORM,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT,VK_IMAGE_ASPECT_COLOR_BIT);
    createImage2D(ssaoBlurART,ssaoWidth,ssaoHeight,VK_FORMAT_R8_UNORM,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT,VK_IMAGE_ASPECT_COLOR_BIT);
    createImage2D(ssaoBlurBRT,ssaoWidth,ssaoHeight,VK_FORMAT_R8_UNORM,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT,VK_IMAGE_ASPECT_COLOR_BIT);
    createImage2D(reflectColorRT,reflectWidth,reflectHeight,VK_FORMAT_R16G16B16A16_SFLOAT,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT,VK_IMAGE_ASPECT_COLOR_BIT);
    createImage2D(reflectDepthRT,reflectWidth,reflectHeight,VK_FORMAT_D32_SFLOAT,VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,VK_IMAGE_ASPECT_DEPTH_BIT);
    createImage2D(hdrColorRT,w,h,VK_FORMAT_R16G16B16A16_SFLOAT,VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT,VK_IMAGE_ASPECT_COLOR_BIT);
    createImage2D(hdrDepthRT,w,h,VK_FORMAT_D32_SFLOAT,VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT,VK_IMAGE_ASPECT_DEPTH_BIT);
    uint32_t mw = std::max(1u,w/2), mh = std::max(1u,h/2);
    for (uint32_t m = 0; m < fk::BLOOM_MIP_COUNT; ++m) {
        createImage2D(bloomMips[m], mw, mh, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT|VK_IMAGE_USAGE_SAMPLED_BIT|VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
        mw = std::max(1u, mw/2); mh = std::max(1u, mh/2);
    }
    clearOffscreenDefaults(); createFramebuffers();
}

void FrankensteinApp::createFramebuffers() {
    auto mk2 = [&](VkRenderPass rp, VkImageView c, VkImageView d, uint32_t w, uint32_t h, VkFramebuffer& o){ VkImageView a[2]={c,d}; VkFramebufferCreateInfo f{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,nullptr,0,rp,2,a,w,h,1}; VK_CHECK_RESULT(vkCreateFramebuffer(device,&f,nullptr,&o)); };
    auto mk1 = [&](VkRenderPass rp, VkImageView v, uint32_t w, uint32_t h, VkFramebuffer& o){ VkFramebufferCreateInfo f{VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO,nullptr,0,rp,1,&v,w,h,1}; VK_CHECK_RESULT(vkCreateFramebuffer(device,&f,nullptr,&o)); };
    mk2(prepassRenderPass,prepassNormalRT.view,prepassDepthRT.view,prepassNormalRT.width,prepassNormalRT.height,prepassFB);
    mk1(ssaoRenderPass,ssaoRT.view,ssaoWidth,ssaoHeight,ssaoFB); mk1(ssaoRenderPass,ssaoBlurART.view,ssaoWidth,ssaoHeight,ssaoBlurAFB); mk1(ssaoRenderPass,ssaoBlurBRT.view,ssaoWidth,ssaoHeight,ssaoBlurBFB);
    mk2(reflectRenderPass,reflectColorRT.view,reflectDepthRT.view,reflectWidth,reflectHeight,reflectFB);
    mk2(hdrRenderPass,hdrColorRT.view,hdrDepthRT.view,hdrColorRT.width,hdrColorRT.height,hdrFB);
    for (uint32_t m = 0; m < fk::BLOOM_MIP_COUNT; ++m) mk1(bloomDownRenderPass, bloomMips[m].view, bloomMips[m].width, bloomMips[m].height, bloomFBs[m]);
}

void FrankensteinApp::destroyOffscreenTargets() {
    auto dFB = [&](VkFramebuffer& fb){ if(fb){ vkDestroyFramebuffer(device,fb,nullptr); fb=VK_NULL_HANDLE; } };
    dFB(prepassFB); dFB(ssaoFB); dFB(ssaoBlurAFB); dFB(ssaoBlurBFB); dFB(reflectFB); dFB(hdrFB);
    for (uint32_t m = 0; m < fk::BLOOM_MIP_COUNT; ++m) { dFB(bloomFBs[m]); destroyRenderTarget(bloomMips[m]); }
    destroyRenderTarget(prepassNormalRT); destroyRenderTarget(prepassDepthRT); destroyRenderTarget(ssaoRT);
    destroyRenderTarget(ssaoBlurART); destroyRenderTarget(ssaoBlurBRT); destroyRenderTarget(reflectColorRT);
    destroyRenderTarget(reflectDepthRT); destroyRenderTarget(hdrColorRT); destroyRenderTarget(hdrDepthRT);
}

void FrankensteinApp::createDescriptors() {
    auto mkB = [](uint32_t b, VkDescriptorType t, VkShaderStageFlags s){ return vks::initializers::descriptorSetLayoutBinding(t, s, b); };
    std::vector<VkDescriptorSetLayoutBinding> sB={mkB(0,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT),mkB(1,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,VK_SHADER_STAGE_FRAGMENT_BIT),mkB(2,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,VK_SHADER_STAGE_FRAGMENT_BIT),mkB(3,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,VK_SHADER_STAGE_FRAGMENT_BIT),mkB(4,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,VK_SHADER_STAGE_FRAGMENT_BIT),mkB(5,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,VK_SHADER_STAGE_FRAGMENT_BIT),mkB(6,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,VK_SHADER_STAGE_FRAGMENT_BIT),mkB(7,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,VK_SHADER_STAGE_FRAGMENT_BIT)};
    std::vector<VkDescriptorSetLayoutBinding> pfB={mkB(0,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT)};
    std::vector<VkDescriptorSetLayoutBinding> ssB={mkB(0,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,VK_SHADER_STAGE_FRAGMENT_BIT),mkB(1,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,VK_SHADER_STAGE_FRAGMENT_BIT),mkB(2,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,VK_SHADER_STAGE_FRAGMENT_BIT)};
    std::vector<VkDescriptorSetLayoutBinding> blB={mkB(0,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,VK_SHADER_STAGE_FRAGMENT_BIT),mkB(1,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,VK_SHADER_STAGE_FRAGMENT_BIT),mkB(2,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,VK_SHADER_STAGE_FRAGMENT_BIT)};
    std::vector<VkDescriptorSetLayoutBinding> vB={mkB(0,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT),mkB(1,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,VK_SHADER_STAGE_FRAGMENT_BIT)};
    std::vector<VkDescriptorSetLayoutBinding> t1B={mkB(0,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,VK_SHADER_STAGE_FRAGMENT_BIT)};
    std::vector<VkDescriptorSetLayoutBinding> pB={mkB(0,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,VK_SHADER_STAGE_FRAGMENT_BIT),mkB(1,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,VK_SHADER_STAGE_FRAGMENT_BIT)};
    auto mkL = [&](const std::vector<VkDescriptorSetLayoutBinding>& b, VkDescriptorSetLayout& o){ auto ci=vks::initializers::descriptorSetLayoutCreateInfo(b); VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device,&ci,nullptr,&o)); };
    mkL(sB,sceneSetLayout); mkL(pfB,pointFaceSetLayout); mkL(ssB,ssaoSetLayout); mkL(blB,ssaoBlurSetLayout); mkL(vB,volSetLayout); mkL(t1B,tex1SetLayout); mkL(pB,postSetLayout);
    std::vector<VkDescriptorPoolSize> ps={{VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,maxConcurrentFrames*12+8},{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,maxConcurrentFrames*20+32}};
    auto dp = vks::initializers::descriptorPoolCreateInfo(ps, maxConcurrentFrames*10+16); VK_CHECK_RESULT(vkCreateDescriptorPool(device,&dp,nullptr,&gameDescPool));
    for (uint32_t i = 0; i < maxConcurrentFrames; ++i) {
        auto aS=vks::initializers::descriptorSetAllocateInfo(gameDescPool,&sceneSetLayout,1); VK_CHECK_RESULT(vkAllocateDescriptorSets(device,&aS,&sceneDescSets[i])); VK_CHECK_RESULT(vkAllocateDescriptorSets(device,&aS,&reflectDescSets[i]));
        for (uint32_t f = 0; f < 6; ++f) {
            auto aP=vks::initializers::descriptorSetAllocateInfo(gameDescPool,&pointFaceSetLayout,1); VK_CHECK_RESULT(vkAllocateDescriptorSets(device,&aP,&pointFaceDescSets[i][f]));
            VkDescriptorBufferInfo bi{pointFaceUBOs[i][f].buffer,0,sizeof(fk::PointFaceUBO)}; auto w=vks::initializers::writeDescriptorSet(pointFaceDescSets[i][f],VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,0,&bi); vkUpdateDescriptorSets(device,1,&w,0,nullptr);
        }
        auto aSS=vks::initializers::descriptorSetAllocateInfo(gameDescPool,&ssaoSetLayout,1); VK_CHECK_RESULT(vkAllocateDescriptorSets(device,&aSS,&ssaoDescSets[i]));
        auto aV=vks::initializers::descriptorSetAllocateInfo(gameDescPool,&volSetLayout,1); VK_CHECK_RESULT(vkAllocateDescriptorSets(device,&aV,&volDescSets[i]));
    }
    auto aB=vks::initializers::descriptorSetAllocateInfo(gameDescPool,&ssaoBlurSetLayout,1); VK_CHECK_RESULT(vkAllocateDescriptorSets(device,&aB,&ssaoBlurADescSet)); VK_CHECK_RESULT(vkAllocateDescriptorSets(device,&aB,&ssaoBlurBDescSet));
    auto aT=vks::initializers::descriptorSetAllocateInfo(gameDescPool,&tex1SetLayout,1); VK_CHECK_RESULT(vkAllocateDescriptorSets(device,&aT,&bloomSrcHDRSet));
    for (uint32_t m = 0; m < fk::BLOOM_MIP_COUNT; ++m) VK_CHECK_RESULT(vkAllocateDescriptorSets(device,&aT,&bloomMipSets[m]));
    auto aPo=vks::initializers::descriptorSetAllocateInfo(gameDescPool,&postSetLayout,1); VK_CHECK_RESULT(vkAllocateDescriptorSets(device,&aPo,&postDescSet));
    updateOffscreenDescriptors();
}

void FrankensteinApp::updateOffscreenDescriptors() {
    VkDescriptorImageInfo alb{pbrSampler,albedoArray.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}, nrm{pbrSampler,normalArray.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}, orm{pbrSampler,ormArray.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo sh{shadowSampler,shadowRT.view,VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL}, psh{linearClampSampler,pointShadowRT.cubeView,VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo sso{linearClampSampler,ssaoBlurBRT.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}, rfl{linearClampSampler,reflectColorRT.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}, dum{linearClampSampler,dummyBlackTex.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo pd{linearClampSampler,prepassDepthRT.view,VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL}, pn{linearClampSampler,prepassNormalRT.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    VkDescriptorImageInfo sr{linearClampSampler,ssaoRT.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}, sa{linearClampSampler,ssaoBlurART.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}, hdr{linearClampSampler,hdrColorRT.view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}, b0{linearClampSampler,bloomMips[0].view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
    std::vector<VkWriteDescriptorSet> ws;
    for (uint32_t i = 0; i < maxConcurrentFrames; ++i) {
        VkDescriptorBufferInfo fb{frameUBOs[i].buffer,0,sizeof(fk::FrameUBO)}, rb{reflectUBOs[i].buffer,0,sizeof(fk::FrameUBO)};
        auto addS = [&](VkDescriptorSet ds, VkDescriptorBufferInfo* bi, VkDescriptorImageInfo* rf){
            ws.push_back(vks::initializers::writeDescriptorSet(ds,VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,0,bi));
            VkDescriptorImageInfo* im[7]={&alb,&nrm,&orm,&sh,&psh,&sso,rf};
            for (uint32_t k=0;k<7;++k) ws.push_back(vks::initializers::writeDescriptorSet(ds,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,k+1,im[k]));
        };
        addS(sceneDescSets[i], &fb, &rfl); addS(reflectDescSets[i], &rb, &dum);
        ws.push_back(vks::initializers::writeDescriptorSet(ssaoDescSets[i],VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,0,&fb));
        ws.push_back(vks::initializers::writeDescriptorSet(ssaoDescSets[i],VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,&pd));
        ws.push_back(vks::initializers::writeDescriptorSet(ssaoDescSets[i],VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,2,&pn));
        ws.push_back(vks::initializers::writeDescriptorSet(volDescSets[i],VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER,0,&fb));
        ws.push_back(vks::initializers::writeDescriptorSet(volDescSets[i],VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,&pd));
    }
    ws.push_back(vks::initializers::writeDescriptorSet(ssaoBlurADescSet,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,0,&sr));
    ws.push_back(vks::initializers::writeDescriptorSet(ssaoBlurADescSet,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,&pd));
    ws.push_back(vks::initializers::writeDescriptorSet(ssaoBlurADescSet,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,2,&pn));
    ws.push_back(vks::initializers::writeDescriptorSet(ssaoBlurBDescSet,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,0,&sa));
    ws.push_back(vks::initializers::writeDescriptorSet(ssaoBlurBDescSet,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,&pd));
    ws.push_back(vks::initializers::writeDescriptorSet(ssaoBlurBDescSet,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,2,&pn));
    ws.push_back(vks::initializers::writeDescriptorSet(bloomSrcHDRSet,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,0,&hdr));
    std::array<VkDescriptorImageInfo, fk::BLOOM_MIP_COUNT> mi{};
    for (uint32_t m = 0; m < fk::BLOOM_MIP_COUNT; ++m) { mi[m]={linearClampSampler,bloomMips[m].view,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL}; ws.push_back(vks::initializers::writeDescriptorSet(bloomMipSets[m],VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,0,&mi[m])); }
    ws.push_back(vks::initializers::writeDescriptorSet(postDescSet,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,0,&hdr));
    ws.push_back(vks::initializers::writeDescriptorSet(postDescSet,VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,1,&b0));
    vkUpdateDescriptorSets(device, static_cast<uint32_t>(ws.size()), ws.data(), 0, nullptr);
}

VkPipelineShaderStageCreateInfo FrankensteinApp::loadGameShader(const std::string& fn, VkShaderStageFlagBits st) {
    return loadShader("shaders/spv/" + fn, st);
}

void FrankensteinApp::createPipelines() {
    std::vector<VkDynamicState> dsV = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
auto dyn = vks::initializers::pipelineDynamicStateCreateInfo(dsV);
    auto vp = vks::initializers::pipelineViewportStateCreateInfo(1, 1);
    auto ms = vks::initializers::pipelineMultisampleStateCreateInfo(VK_SAMPLE_COUNT_1_BIT);
    auto triIA = vks::initializers::pipelineInputAssemblyStateCreateInfo(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST,0,VK_FALSE);
    auto lineIA = vks::initializers::pipelineInputAssemblyStateCreateInfo(VK_PRIMITIVE_TOPOLOGY_LINE_LIST,0,VK_FALSE);
    auto nbA = vks::initializers::pipelineColorBlendAttachmentState(0xF,VK_FALSE); auto noB = vks::initializers::pipelineColorBlendStateCreateInfo(1,&nbA);
    VkPipelineColorBlendAttachmentState alA{VK_TRUE,VK_BLEND_FACTOR_SRC_ALPHA,VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,VK_BLEND_OP_ADD,VK_BLEND_FACTOR_ONE,VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,VK_BLEND_OP_ADD,0xF};
    VkPipelineColorBlendAttachmentState adA{VK_TRUE,VK_BLEND_FACTOR_SRC_ALPHA,VK_BLEND_FACTOR_ONE,VK_BLEND_OP_ADD,VK_BLEND_FACTOR_ONE,VK_BLEND_FACTOR_ONE,VK_BLEND_OP_ADD,0xF};
    VkPipelineColorBlendAttachmentState paA{VK_TRUE,VK_BLEND_FACTOR_ONE,VK_BLEND_FACTOR_ONE,VK_BLEND_OP_ADD,VK_BLEND_FACTOR_ONE,VK_BLEND_FACTOR_ONE,VK_BLEND_OP_ADD,0xF};
    auto alB = vks::initializers::pipelineColorBlendStateCreateInfo(1,&alA), adB = vks::initializers::pipelineColorBlendStateCreateInfo(1,&adA), paB = vks::initializers::pipelineColorBlendStateCreateInfo(1,&paA);
    auto rast = vks::initializers::pipelineRasterizationStateCreateInfo(VK_POLYGON_MODE_FILL, VK_CULL_MODE_NONE, VK_FRONT_FACE_CLOCKWISE);
    auto emptyVI = vks::initializers::pipelineVertexInputStateCreateInfo();
    std::vector<VkVertexInputBindingDescription> mB = {vks::initializers::vertexInputBindingDescription(0,sizeof(fk::Vertex),VK_VERTEX_INPUT_RATE_VERTEX)};
    std::vector<VkVertexInputAttributeDescription> mA = {
        {0,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(fk::Vertex,pos)}, {1,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(fk::Vertex,normal)},
        {2,0,VK_FORMAT_R32G32_SFLOAT,offsetof(fk::Vertex,uv)}, {3,0,VK_FORMAT_R32G32B32A32_SFLOAT,offsetof(fk::Vertex,tangent)}
    };
    auto mVI = vks::initializers::pipelineVertexInputStateCreateInfo(mB, mA);
    auto mkLay = [&](VkDescriptorSetLayout* sl, uint32_t sc, VkShaderStageFlags ps, uint32_t psz, VkPipelineLayout& out) {
        VkPushConstantRange pr{ps,0,psz}; auto ci = vks::initializers::pipelineLayoutCreateInfo(sl,sc);
        if (psz) { ci.pushConstantRangeCount=1; ci.pPushConstantRanges=&pr; }
        VK_CHECK_RESULT(vkCreatePipelineLayout(device,&ci,nullptr,&out));
    };
    mkLay(&sceneSetLayout,1,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,sizeof(fk::ObjectPushConstants),pbrPipeLayout);
    mkLay(&pointFaceSetLayout,1,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,sizeof(fk::ObjectPushConstants),pointShadowPipeLayout);
    mkLay(&ssaoSetLayout,1,0,0,ssaoPipeLayout);
    mkLay(&ssaoBlurSetLayout,1,VK_SHADER_STAGE_FRAGMENT_BIT,sizeof(fk::BlurPushConstants),ssaoBlurPipeLayout);
    mkLay(nullptr,0,VK_SHADER_STAGE_FRAGMENT_BIT,sizeof(fk::SkyPushConstants),skyPipeLayout);
    mkLay(&volSetLayout,1,VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT,sizeof(fk::VolumetricPushConstants),volPipeLayout);
    mkLay(nullptr,0,VK_SHADER_STAGE_VERTEX_BIT,sizeof(fk::BillboardsPushConstants),billboardPipeLayout);
    mkLay(&tex1SetLayout,1,VK_SHADER_STAGE_FRAGMENT_BIT,sizeof(fk::BloomPushConstants),bloomPipeLayout);
    mkLay(&postSetLayout,1,VK_SHADER_STAGE_FRAGMENT_BIT,sizeof(fk::PostPushConstants),postPipeLayout);

    auto mkG = [&](VkPipelineLayout lay, VkRenderPass rp, const std::string& v, const std::string& f,
                   const VkPipelineVertexInputStateCreateInfo* vi, const VkPipelineInputAssemblyStateCreateInfo* ia,
                   const VkPipelineRasterizationStateCreateInfo* rs, VkBool32 dt, VkBool32 dw, VkCompareOp op,
                   const VkPipelineColorBlendStateCreateInfo* cb, const VkPipelineDynamicStateCreateInfo* dy, VkPipeline& out) {
        std::array<VkPipelineShaderStageCreateInfo,2> st={loadGameShader(v,VK_SHADER_STAGE_VERTEX_BIT),loadGameShader(f,VK_SHADER_STAGE_FRAGMENT_BIT)};
        auto ds = vks::initializers::pipelineDepthStencilStateCreateInfo(dt,dw,op);
        auto pci = vks::initializers::pipelineCreateInfo(lay,rp);
        pci.stageCount=2; pci.pStages=st.data(); pci.pVertexInputState=vi; pci.pInputAssemblyState=ia;
        pci.pViewportState=&vp; pci.pRasterizationState=rs; pci.pMultisampleState=&ms; pci.pDepthStencilState=&ds; pci.pColorBlendState=cb; pci.pDynamicState=dy;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device,pipelineCache,1,&pci,nullptr,&out));
    };
    auto shR = rast; shR.depthBiasEnable = VK_TRUE; auto emptyCB = vks::initializers::pipelineColorBlendStateCreateInfo(0,nullptr);
    std::vector<VkDynamicState> shD={VK_DYNAMIC_STATE_VIEWPORT,VK_DYNAMIC_STATE_SCISSOR,VK_DYNAMIC_STATE_DEPTH_BIAS}; auto shDyn=vks::initializers::pipelineDynamicStateCreateInfo(shD);
    mkG(pbrPipeLayout,shadowRenderPass,"shadow.vert.spv","shadow.frag.spv",&mVI,&triIA,&shR,VK_TRUE,VK_TRUE,VK_COMPARE_OP_LESS_OR_EQUAL,&emptyCB,&shDyn,shadowPipeline);
    mkG(pointShadowPipeLayout,pointShadowRenderPass,"point_shadow.vert.spv","point_shadow.frag.spv",&mVI,&triIA,&rast,VK_TRUE,VK_TRUE,VK_COMPARE_OP_LESS_OR_EQUAL,&emptyCB,&dyn,pointShadowPipeline);
    mkG(pbrPipeLayout,prepassRenderPass,"prepass.vert.spv","prepass.frag.spv",&mVI,&triIA,&rast,VK_TRUE,VK_TRUE,VK_COMPARE_OP_LESS_OR_EQUAL,&noB,&dyn,prepassPipeline);
    mkG(ssaoPipeLayout,ssaoRenderPass,"bloom_bright.vert.spv","ssao.frag.spv",&emptyVI,&triIA,&rast,VK_FALSE,VK_FALSE,VK_COMPARE_OP_ALWAYS,&noB,&dyn,ssaoPipeline);
    mkG(ssaoBlurPipeLayout,ssaoRenderPass,"bloom_bright.vert.spv","ssao_blur.frag.spv",&emptyVI,&triIA,&rast,VK_FALSE,VK_FALSE,VK_COMPARE_OP_ALWAYS,&noB,&dyn,ssaoBlurPipeline);
    mkG(pbrPipeLayout,hdrRenderPass,"pbr.vert.spv","pbr.frag.spv",&mVI,&triIA,&rast,VK_TRUE,VK_TRUE,VK_COMPARE_OP_LESS_OR_EQUAL,&noB,&dyn,pbrOpaquePipeline);
    mkG(pbrPipeLayout,hdrRenderPass,"pbr.vert.spv","pbr.frag.spv",&mVI,&triIA,&rast,VK_TRUE,VK_FALSE,VK_COMPARE_OP_LESS_OR_EQUAL,&alB,&dyn,pbrAlphaPipeline);
    mkG(pbrPipeLayout,reflectRenderPass,"pbr.vert.spv","pbr.frag.spv",&mVI,&triIA,&rast,VK_TRUE,VK_TRUE,VK_COMPARE_OP_LESS_OR_EQUAL,&noB,&dyn,reflectOpaquePipeline);
    mkG(pbrPipeLayout,reflectRenderPass,"pbr.vert.spv","pbr.frag.spv",&mVI,&triIA,&rast,VK_TRUE,VK_FALSE,VK_COMPARE_OP_LESS_OR_EQUAL,&alB,&dyn,reflectAlphaPipeline);
    mkG(skyPipeLayout,hdrRenderPass,"sky.vert.spv","sky.frag.spv",&emptyVI,&triIA,&rast,VK_FALSE,VK_FALSE,VK_COMPARE_OP_ALWAYS,&noB,&dyn,skyPipeline);
    mkG(skyPipeLayout,reflectRenderPass,"sky.vert.spv","sky.frag.spv",&emptyVI,&triIA,&rast,VK_FALSE,VK_FALSE,VK_COMPARE_OP_ALWAYS,&noB,&dyn,reflectSkyPipeline);
    mkG(volPipeLayout,hdrRenderPass,"volumetric.vert.spv","volumetric.frag.spv",&emptyVI,&triIA,&rast,VK_TRUE,VK_FALSE,VK_COMPARE_OP_LESS_OR_EQUAL,&adB,&dyn,volPipeline);
    std::vector<VkVertexInputBindingDescription> fB={vks::initializers::vertexInputBindingDescription(0,sizeof(fk::FireInstance),VK_VERTEX_INPUT_RATE_INSTANCE)};
    std::vector<VkVertexInputAttributeDescription> fA={{0,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(fk::FireInstance,pos)},{1,0,VK_FORMAT_R32_SFLOAT,offsetof(fk::FireInstance,width)},{2,0,VK_FORMAT_R32_SFLOAT,offsetof(fk::FireInstance,height)},{3,0,VK_FORMAT_R32_SFLOAT,offsetof(fk::FireInstance,seed)},{4,0,VK_FORMAT_R32_SFLOAT,offsetof(fk::FireInstance,intensity)},{5,0,VK_FORMAT_R32_SFLOAT,offsetof(fk::FireInstance,smokeAmt)}};
    auto fVI = vks::initializers::pipelineVertexInputStateCreateInfo(fB,fA);
    mkG(pbrPipeLayout,hdrRenderPass,"fire.vert.spv","fire.frag.spv",&fVI,&triIA,&rast,VK_TRUE,VK_FALSE,VK_COMPARE_OP_LESS_OR_EQUAL,&adB,&dyn,firePipeline);
    mkG(pbrPipeLayout,reflectRenderPass,"fire.vert.spv","fire.frag.spv",&fVI,&triIA,&rast,VK_TRUE,VK_FALSE,VK_COMPARE_OP_LESS_OR_EQUAL,&adB,&dyn,reflectFirePipeline);
    std::vector<VkVertexInputBindingDescription> pB={vks::initializers::vertexInputBindingDescription(0,sizeof(fk::ParticleVertex),VK_VERTEX_INPUT_RATE_INSTANCE)};
    std::vector<VkVertexInputAttributeDescription> pA={{0,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(fk::ParticleVertex,pos)},{1,0,VK_FORMAT_R32_SFLOAT,offsetof(fk::ParticleVertex,size)},{2,0,VK_FORMAT_R32G32B32A32_SFLOAT,offsetof(fk::ParticleVertex,color)},{3,0,VK_FORMAT_R32_UINT,offsetof(fk::ParticleVertex,kind)}};
    auto pVI = vks::initializers::pipelineVertexInputStateCreateInfo(pB,pA);
    mkG(billboardPipeLayout,hdrRenderPass,"particle.vert.spv","particle.frag.spv",&pVI,&triIA,&rast,VK_TRUE,VK_FALSE,VK_COMPARE_OP_LESS_OR_EQUAL,&alB,&dyn,particlePipeline);
    std::vector<VkVertexInputBindingDescription> lB={vks::initializers::vertexInputBindingDescription(0,sizeof(fk::LightningVertex),VK_VERTEX_INPUT_RATE_VERTEX)};
    std::vector<VkVertexInputAttributeDescription> lA={{0,0,VK_FORMAT_R32G32B32_SFLOAT,offsetof(fk::LightningVertex,pos)},{1,0,VK_FORMAT_R32_SFLOAT,offsetof(fk::LightningVertex,alpha)},{2,0,VK_FORMAT_R32G32B32A32_SFLOAT,offsetof(fk::LightningVertex,color)}};
    auto lVI = vks::initializers::pipelineVertexInputStateCreateInfo(lB,lA);
    mkG(billboardPipeLayout,hdrRenderPass,"lightning.vert.spv","lightning.frag.spv",&lVI,&lineIA,&rast,VK_TRUE,VK_FALSE,VK_COMPARE_OP_LESS_OR_EQUAL,&adB,&dyn,lightningPipeline);
    mkG(billboardPipeLayout,reflectRenderPass,"lightning.vert.spv","lightning.frag.spv",&lVI,&lineIA,&rast,VK_TRUE,VK_FALSE,VK_COMPARE_OP_LESS_OR_EQUAL,&adB,&dyn,reflectLightningPipeline);
    mkG(bloomPipeLayout,bloomDownRenderPass,"bloom_bright.vert.spv","bloom_down.frag.spv",&emptyVI,&triIA,&rast,VK_FALSE,VK_FALSE,VK_COMPARE_OP_ALWAYS,&noB,&dyn,bloomDownPipeline);
    mkG(bloomPipeLayout,bloomUpRenderPass,"bloom_bright.vert.spv","bloom_up.frag.spv",&emptyVI,&triIA,&rast,VK_FALSE,VK_FALSE,VK_COMPARE_OP_ALWAYS,&paB,&dyn,bloomUpPipeline);
    mkG(postPipeLayout,renderPass,"post.vert.spv","post.frag.spv",&emptyVI,&triIA,&rast,VK_FALSE,VK_FALSE,VK_COMPARE_OP_ALWAYS,&noB,&dyn,postPipeline);
}

void FrankensteinApp::initGameUI() {
    ui.maxConcurrentFrames = maxConcurrentFrames; ui.device = vulkanDevice; ui.queue = queue;
    ui.renderPass = renderPass; ui.colorFormat = swapChain.colorFormat; ui.depthFormat = depthFormat;
    ui.shaders = {loadGameShader("uioverlay.vert.spv",VK_SHADER_STAGE_VERTEX_BIT), loadGameShader("uioverlay.frag.spv",VK_SHADER_STAGE_FRAGMENT_BIT)};
    ui.prepare(); ui.visible = true; uiInitialized = true;
    ImGuiStyle& st = ImGui::GetStyle(); st.WindowRounding = 5.0f; st.FrameRounding = 4.0f; st.WindowBorderSize = 1.0f;
    st.Colors[ImGuiCol_WindowBg] = {0.032f,0.030f,0.052f,0.88f}; st.Colors[ImGuiCol_Border] = {0.68f,0.54f,0.30f,0.70f};
    st.Colors[ImGuiCol_Text] = {0.96f,0.93f,0.86f,1}; st.Colors[ImGuiCol_Button] = {0.24f,0.16f,0.30f,0.92f};
    st.Colors[ImGuiCol_ButtonHovered] = {0.45f,0.30f,0.55f,0.96f}; st.Colors[ImGuiCol_ButtonActive] = {0.60f,0.40f,0.72f,1};
}

void FrankensteinApp::prepare() {
    audio.init(); VulkanExampleBase::prepare(); autoDetectQuality();
    createSamplers(); createDummyTexture(); uploadProceduralTextures(); uploadProceduralMeshes();
    createDynamicBuffers(); createRenderPasses(); createStaticTargets(); createOffscreenTargets();
    createDescriptors(); createPipelines(); initGameUI(); prepared = true;
}

void FrankensteinApp::windowResized() {
    if (!prepared || width == 0 || height == 0) return;
    vkDeviceWaitIdle(device); destroyOffscreenTargets(); createOffscreenTargets(); updateOffscreenDescriptors();
}

void FrankensteinApp::keyPressed(uint32_t k) {
    if (k == KEY_E) pendingInput.interactPressed = true;
    if (k == FK_KEY_SPACE || k == FK_KEY_V) { pendingInput.jumpPressed = true; pendingInput.startPressed = true; }
    if (k == FK_KEY_TAB || k == KEY_Q) pendingInput.cyclePressed = true;
    if (k == KEY_ENTER) pendingInput.startPressed = true;
    if (k == KEY_ESCAPE || k == KEY_P) pendingInput.pausePressed = true;
    if (k == KEY_R) pendingInput.restartPressed = true;
    if (k == FK_KEY_F1) cycleQuality();
    if (k == FK_KEY_F2) pendingInput.debugWarpPressed = true;
    if (k == FK_KEY_M) pendingInput.mapTogglePressed = true;
}

void FrankensteinApp::gatherInput(fk::InputState& in) {
    in = pendingInput; pendingInput = {};
    in.up = isKeyDown(KEY_W) || isKeyDown(KEY_UP); in.down = isKeyDown(KEY_S) || isKeyDown(KEY_DOWN);
    in.left = isKeyDown(KEY_A) || isKeyDown(KEY_LEFT); in.right = isKeyDown(KEY_D) || isKeyDown(KEY_RIGHT);
    bool oDown = isKeyDown(FK_KEY_O);
    if (oDown && !gPrevODown) {
        gOrbitActive = !gOrbitActive; gHasLastMouse = false;
        game.toastText = gOrbitActive ? "Obrot kamery [O]: WLACZONY (ruszaj myszka)" : "Obrot kamery [O]: WYLACZONY";
        game.toastTimer = 2.0f;
    }
    gPrevODown = oDown;
    if (uiInitialized && !ImGui::GetIO().WantCaptureMouse && gOrbitActive) {
        if (gHasLastMouse) {
            float dx = glm::clamp(mouseState.position.x - gLastMouseX, -120.0f, 120.0f);
            float dy = glm::clamp(mouseState.position.y - gLastMouseY, -120.0f, 120.0f);
            gCamYaw -= dx * 0.0065f; gCamPitch = glm::clamp(gCamPitch + dy * 0.0050f, 0.28f, 1.32f);
        }
        gLastMouseX = mouseState.position.x; gLastMouseY = mouseState.position.y; gHasLastMouse = true; return;
    }
    gLastMouseX = mouseState.position.x; gLastMouseY = mouseState.position.y; gHasLastMouse = true;
    if (uiInitialized && hasValidViewProj && mouseState.buttons.left && !ImGui::GetIO().WantCaptureMouse && game.phase == fk::GamePhase::Playing && !game.showAutomap) {
        float wF = float(std::max(1u, width)), hF = float(std::max(1u, height));
        glm::mat4 invVP = glm::inverse(currentUBO.viewProj);
        glm::vec4 p0 = invVP * glm::vec4((mouseState.position.x/wF)*2.0f-1.0f, (mouseState.position.y/hF)*2.0f-1.0f, 0, 1); p0 /= p0.w;
        glm::vec4 p1 = invVP * glm::vec4((mouseState.position.x/wF)*2.0f-1.0f, (mouseState.position.y/hF)*2.0f-1.0f, 1, 1); p1 /= p1.w;
        glm::vec3 d = glm::vec3(p1 - p0);
        if (std::abs(d.y) > 1e-4f) { in.clickWorldPos = glm::vec3(p0) + d * ((game.playerBaseY - p0.y) / d.y); in.clickMoveActive = true; }
    }
}

void FrankensteinApp::updateFrameUBO(uint32_t frameIdx, float dt) {
    float wF = float(std::max(1u, width)), hF = float(std::max(1u, height)), aspect = wF / hF;
    glm::vec3 desired = game.playerPos + glm::vec3(0.0f, 0.85f + game.playerBaseY, -0.2f);
    camFollowPos = glm::mix(camFollowPos, desired, 1.0f - std::exp(-10.0f * std::max(dt, 0.001f)));
    glm::vec3 target = camFollowPos;
    float camDist = gCastleLoaded ? 46.83f : 26.8f, cp = std::cos(gCamPitch), sp = std::sin(gCamPitch);
    glm::vec3 camOff(std::sin(gCamYaw) * cp * camDist, sp * camDist, std::cos(gCamYaw) * cp * camDist);
    glm::vec3 camPos = target + camOff;
    gCamFwd = glm::normalize(camOff);
    gCamRight = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), gCamFwd));
    gCamUp = glm::cross(gCamFwd, gCamRight);

    float halfH = (gCastleLoaded ? 12.0f * gCastleZoom : 8.4f) * game.cameraZoomMul, halfW = halfH * aspect;
    glm::mat4 view = glm::lookAt(camPos, target, glm::vec3(0.0f, 1.0f, 0.0f));
    glm::mat4 proj = glm::orthoRH(-halfW, halfW, -halfH, halfH, 0.5f, gCastleLoaded ? 180.0f : 75.0f);
    proj[1][1] *= -1.0f;
    float mirrorY = gCastleLoaded ? -2.05f : ((game.playerBaseY > 1.2f) ? 2.0f : 0.0f);
    glm::mat4 refView = glm::lookAt(
        glm::vec3(camPos.x, 2.0f * mirrorY - camPos.y, camPos.z),
        glm::vec3(target.x, 2.0f * mirrorY - target.y, target.z),
        glm::vec3(0.0f, 1.0f, 0.0f));

    glm::vec3 moonDir = glm::normalize(glm::vec3(0.76f, 0.46f, 0.44f));
    float shH = gCastleLoaded ? 38.0f : 16.0f, tu = (shH * 2.0f) / float(fk::SHADOW_MAP_SIZE);
    glm::vec3 lR = glm::normalize(glm::cross(glm::vec3(0.0f, 1.0f, 0.0f), moonDir));
    glm::vec3 lU = glm::cross(moonDir, lR);
    glm::vec3 lT = lR * (std::floor(glm::dot(camFollowPos, lR) / tu) * tu)
                 + lU * (std::floor(glm::dot(camFollowPos, lU) / tu) * tu);
    glm::mat4 lV = glm::lookAt(lT + moonDir * (gCastleLoaded ? 62.0f : 26.0f), lT, glm::vec3(0.0f, 1.0f, 0.0f));
    glm::mat4 lP = glm::orthoRH(-shH, shH, -shH, shH, 1.0f, gCastleLoaded ? 150.0f : 56.0f);
    lP[1][1] *= -1.0f;

    currentUBO = {};
    currentUBO.view = view;
    currentUBO.proj = proj;
    currentUBO.invProj = glm::inverse(proj);
    currentUBO.viewProj = proj * view;
    currentUBO.lightViewProj = lP * lV;
    currentUBO.reflectViewProj = proj * refView;
    currentUBO.camPosTime = glm::vec4(camPos, game.totalTime);
    currentUBO.screenParams = glm::vec4(wF, hF, 1.0f / wF, 1.0f / hF);
    hasValidViewProj = true;
    currentUBO.moonDirIntensity = glm::vec4(moonDir, gCastleLoaded ? 2.65f : (game.currentOutdoor ? 2.65f : 0.48f));
    currentUBO.moonColorFlash = glm::vec4(0.56f, 0.68f, 1.0f, game.lightningFlash);
    currentUBO.ambientFogDensity = glm::vec4(gCastleLoaded ? glm::vec3(0.08f, 0.085f, 0.125f) : glm::vec3(0.028f, 0.036f, 0.072f), gCastleLoaded ? 0.004f : 0.014f);
    currentUBO.fogColorDarkness = glm::vec4(0.014f, 0.020f, 0.044f, 0.0f);
    currentUBO.playerPosLamp = glm::vec4(game.playerPos.x, game.playerBaseY + 1.0f, game.playerPos.z, game.hasLamp ? 1.0f : 0.0f);

    const bool isFast = (quality == fk::QualityLevel::Fast);
    const int maxLights = isFast ? 4 : static_cast<int>(fk::MAX_GPU_LIGHTS) - 2;
    int lCount = 0;
    auto pushL = [&](glm::vec3 p, glm::vec3 c, float i, float r) {
        if (lCount < maxLights) {
            currentUBO.lights[lCount].posRadius = glm::vec4(p, r);
            currentUBO.lights[lCount].colorIntensity = glm::vec4(c, i);
            lCount++;
        }
    };
    if (game.hasLamp)
        pushL(game.lampWorldPos, glm::vec3(1.0f, 0.68f, 0.28f), gCastleLoaded ? 9.5f : 7.8f, gCastleLoaded ? 16.5f : 11.5f);
    const auto& pool = gCastleLoaded ? getCastleLights() : game.world.lights;
    struct CL { float d2; const fk::LightDef* l; };
    std::vector<CL> cands; cands.reserve(pool.size());
    for (const auto& l : pool) {
        float d2 = (l.pos.x - camFollowPos.x) * (l.pos.x - camFollowPos.x) + (l.pos.z - camFollowPos.z) * (l.pos.z - camFollowPos.z);
        if (d2 < 65.0f * 65.0f) cands.push_back({d2, &l});
    }
    std::sort(cands.begin(), cands.end(), [](const CL& a, const CL& b) { return a.d2 < b.d2; });
    for (const auto& c : cands) {
        if (lCount >= maxLights) break;
        pushL(c.l->pos, c.l->color, c.l->intensity * 1.65f, c.l->radius * 1.15f);
    }
    glm::vec3 psPos = lCount > 0 ? glm::vec3(currentUBO.lights[0].posRadius) : glm::vec3(0.0f);
    float psRad = lCount > 0 ? currentUBO.lights[0].posRadius.w : 0.0f;
    currentUBO.pointShadowPosRad = glm::vec4(psPos, psRad);
    int packedW = (static_cast<int>(quality) << 1) | (hasWaterVisible ? 8 : 0) | ((gCastleLoaded && gWallCutaway) ? 16 : 0);
    currentUBO.counts = glm::ivec4(lCount, game.currentOutdoor ? 1 : 0, game.inSanctuary ? 1 : 0, packedW);
    memcpy(frameUBOs[frameIdx].mapped, &currentUBO, sizeof(fk::FrameUBO));
    reflectUBO = currentUBO;
    reflectUBO.view = refView;
    reflectUBO.viewProj = proj * refView;
    reflectUBO.camPosTime = glm::vec4(camPos.x, 2.0f * mirrorY - camPos.y, camPos.z, game.totalTime);
    memcpy(reflectUBOs[frameIdx].mapped, &reflectUBO, sizeof(fk::FrameUBO));
    if (quality == fk::QualityLevel::Ultra && psRad > 0.1f) {
        glm::mat4 pP = glm::perspectiveRH(glm::half_pi<float>(), 1.0f, 0.12f, psRad);
        const glm::vec3 ds[6] = { {1,0,0}, {-1,0,0}, {0,1,0}, {0,-1,0}, {0,0,1}, {0,0,-1} };
        const glm::vec3 us[6] = { {0,-1,0}, {0,-1,0}, {0,0,1}, {0,0,-1}, {0,-1,0}, {0,-1,0} };
        for (uint32_t f = 0; f < 6; ++f) {
            fk::PointFaceUBO pf{ pP * glm::lookAt(psPos, psPos + ds[f], us[f]), glm::vec4(psPos, psRad) };
            memcpy(pointFaceUBOs[frameIdx][f].mapped, &pf, sizeof(pf));
        }
    }
}

void FrankensteinApp::buildSceneDraws(float dt) {
    opaqueDraws.clear();
    alphaDraws.clear();
    fireInstances.clear();
    volItems.clear();
    gCastleOpaqueDraws.clear();
    gCastleAlphaDraws.clear();
    hasWaterVisible = false;

    const bool isFast = (quality == fk::QualityLevel::Fast);
    const uint32_t maxFires = isFast ? 8u : fk::MAX_FIRE_FLAMES;
    auto addFlame = [&](glm::vec3 p, float w, float h, float s, float it) {
        if (fireInstances.size() < maxFires) {
            fireInstances.push_back({ p, w, h, s, it, 1.0f });
        }
    };

    if (gCastleLoaded) {
        for (size_t i = 0; i < gCastleBatches.size(); ++i) {
            const auto& h = gCastleBatches[i].header;
            if (h.isRoof != 0 && !gShowRoofs) continue;
            glm::vec4 bc(h.tint[0], h.tint[1], h.tint[2], h.tint[3]);
            if (h.isWater != 0) {
                hasWaterVisible = true;
                bc.a = 0.85f;
                gCastleAlphaDraws.push_back({
                    i,
                    makePC(glm::mat4(1.0f), bc, glm::vec4(0.0f, 0.0f, 0.0f, float(h.texLayer)),
                           h.rough, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV, 0.0f, 0.35f),
                    false,
                    false
                });
            } else {
                float emScale = isFast ? 0.45f : 1.0f;
                glm::vec3 em = (h.emissive > 0.01f) ? (glm::vec3(bc) * h.emissive * emScale) : glm::vec3(0.0f);
                float flags = ((h.emissive > 0.01f) ? 0.0f : fk::MAT_FLAG_WORLD_UV) + 512.0f;
                bool casts = (h.emissive <= 0.01f);
                gCastleOpaqueDraws.push_back({
                    i,
                    makePC(glm::mat4(1.0f), bc, glm::vec4(em, float(h.texLayer)),
                           h.rough, h.metal, 1.0f, flags, 0.02f, 0.22f),
                    casts,
                    casts
                });
            }
        }
        if (!isFast) {
            for (const auto& l : getCastleLights()) {
                if (l.color.r > 0.9f && l.color.g < 0.7f) {
                    addFlame(l.pos - glm::vec3(0.0f, 0.35f, 0.0f), 0.65f, 1.05f, l.pos.x + l.pos.z, 1.85f);
                }
            }
        }
    } else {
        for (const auto& fl : game.world.floors) {
            float w = fl.maxX - fl.minX;
            float d = fl.maxZ - fl.minZ;
            float cx = 0.5f * (fl.minX + fl.maxX);
            float cz = 0.5f * (fl.minZ + fl.maxZ);
            if (!fl.isWater && !fl.isAbyss) {
                opaqueDraws.push_back({
                    fk::MESH_FLOOR_TILE,
                    makePC(makeTransform(glm::vec3(cx, fl.y, cz), 0.0f, glm::vec3(w, 1.0f, d)),
                           glm::vec4(fl.tint, 1.0f),
                           glm::vec4(0.0f, 0.0f, 0.0f, float(fl.texLayer)),
                           fl.rough, fl.metal, 1.0f, fk::MAT_FLAG_WORLD_UV),
                    false,
                    false
                });
            }
        }
        for (const auto& ws : game.world.walls) {
            opaqueDraws.push_back({
                fk::MESH_WALL_FULL,
                makePC(makeTransform(ws.pos, ws.yaw, glm::vec3(ws.length, ws.height / fk::WALL_HEIGHT, 1.0f)),
                       glm::vec4(ws.tint, 1.0f),
                       glm::vec4(0.0f, 0.0f, 0.0f, float(ws.texLayer)),
                       1.0f, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV),
                true,
                true
            });
        }
    }

    // ---- Obiekty gry (rysowane w starym i nowym zamku) ----
    auto addMesh = [&](fk::MeshId mesh, const glm::mat4& m, glm::vec3 color, fk::TextureLayer tex,
                       float rough = 0.8f, float metal = 0.0f, glm::vec3 emissive = glm::vec3(0.0f)) {
        opaqueDraws.push_back({ mesh, makePC(m, glm::vec4(color, 1.0f), glm::vec4(emissive, float(tex)), rough, metal) });
    };
    auto addGlass = [&](fk::MeshId mesh, const glm::mat4& m, glm::vec4 color, glm::vec3 emissive, float flags) {
        alphaDraws.push_back({ mesh, makePC(m, color, glm::vec4(emissive, float(fk::TEX_EMISSIVE_GLASS)), 0.15f, 0.0f, 1.0f, flags), false, false });
    };

    // Drzwi: otwarte znikaja, pekniete to kruszaca sie sciana, zamki maja kolor klucza
    for (const auto& d : game.world.doors) {
        if (d.state == fk::DoorState::Open) continue;
        const glm::mat4 m = makeTransform(d.pos, d.yaw);
        if (d.state == fk::DoorState::Cracked) {
            addMesh(fk::MESH_WALL_CRACKED, m, {0.70f, 0.66f, 0.62f}, fk::TEX_CRYPT_STONE, 0.95f);
            continue;
        }
        addMesh(fk::MESH_DOOR, m, {0.80f, 0.62f, 0.45f}, fk::TEX_WOOD_PLANKS);
        if (d.lockColor != fk::KeyColor::None) {
            const glm::vec3 c = fk::keyColorRGB(d.lockColor);
            addMesh(fk::MESH_UNIT_CUBE, glm::scale(glm::translate(m, {0.68f, 0.97f, 0.0f}), {0.30f, 0.44f, 0.44f}),
                    c, fk::TEX_BRASS, 0.35f, 0.6f, c * 0.35f);
        }
    }

    // Groby, cele, stoly (z potworem), cewki, konsola
    for (const auto& p : game.world.props) {
        const glm::mat4 m = makeTransform(p.pos, p.yaw, p.scale);
        switch (p.type) {
        case fk::PropType::Gravestone:
            addMesh(fk::MESH_GRAVESTONE, m, {0.72f, 0.74f, 0.78f}, fk::TEX_CRYPT_STONE, 0.9f);
            break;
        case fk::PropType::GraveMound:
            if (p.dug) {
                const glm::mat4 hole = glm::scale(glm::rotate(m, glm::half_pi<float>(), {0.0f, 1.0f, 0.0f}), {0.85f, 1.0f, 0.87f});
                addMesh(fk::MESH_DITCH, hole, {0.40f, 0.32f, 0.26f}, fk::TEX_GRAVEYARD_DIRT, 0.95f);
            } else {
                const float h = 1.0f - 0.7f * glm::clamp(p.digProgress, 0.0f, 1.0f);
                addMesh(fk::MESH_GRAVE_MOUND, glm::scale(m, {1.0f, h, 1.0f}),
                        p.isMarkedGrave ? glm::vec3(0.95f, 0.78f, 0.58f) : glm::vec3(0.62f, 0.52f, 0.44f),
                        fk::TEX_GRAVEYARD_DIRT, 0.95f);
            }
            break;
        case fk::PropType::PrisonCell:
            addMesh(fk::MESH_CELL_BARS, m, {0.55f, 0.56f, 0.62f}, fk::TEX_WROUGHT_IRON, 0.45f, 0.8f);
            break;
        case fk::PropType::OperatingSlab:
            addMesh(fk::MESH_OPERATING_SLAB, m, {0.70f, 0.72f, 0.76f}, fk::TEX_WROUGHT_IRON, 0.4f, 0.7f);
            if (glm::distance(p.pos, game.world.slabPos) < 0.1f) {
                // Potwor na pochylonym blacie glownego stolu; czesci maja pivoty w przestrzeni tulowia
                const glm::mat4 body = glm::translate(
                    glm::rotate(glm::translate(m, {0.0f, 0.98f, 0.0f}), -0.18f, {1.0f, 0.0f, 0.0f}), {0.0f, 0.10f, 0.0f});
                const glm::mat4 head = glm::translate(body, {0.0f, 0.14f, -0.50f});
                const glm::mat4 thighs = glm::translate(body, {0.0f, 0.14f, 0.04f});
                const glm::mat4 arms = glm::translate(body, {0.0f, 0.16f, -0.44f});
                const glm::vec3 skin(0.55f, 0.68f, 0.52f), coat(0.14f, 0.13f, 0.16f);
                addMesh(fk::MESH_FRANKIE_BODY, body, coat, fk::TEX_FABRIC);
                addMesh(fk::MESH_FRANKIE_HEAD, head, skin, fk::TEX_BONE_FLESH, 0.6f);
                addMesh(fk::MESH_FRANKIE_HAIR, head, {0.06f, 0.05f, 0.06f}, fk::TEX_FABRIC);
                addMesh(fk::MESH_FRANKIE_THIGHS, thighs, coat, fk::TEX_FABRIC);
                addMesh(fk::MESH_FRANKIE_SHINS, glm::translate(thighs, {0.0f, 0.0f, 0.48f}), coat, fk::TEX_FABRIC);
                addMesh(fk::MESH_FRANKIE_ARMS, arms, coat, fk::TEX_FABRIC);
                addMesh(fk::MESH_FRANKIE_HANDS, arms, skin, fk::TEX_BONE_FLESH, 0.6f);
            }
            break;
        case fk::PropType::TeslaCoil:
            addMesh(fk::MESH_TESLA_COIL, m, {0.95f, 0.70f, 0.40f}, fk::TEX_BRASS, 0.3f, 0.85f, {0.04f, 0.05f, 0.12f});
            break;
        case fk::PropType::SwitchConsole:
            addMesh(fk::MESH_SWITCH_CONSOLE, m, {0.80f, 0.62f, 0.38f}, fk::TEX_BRASS, 0.35f, 0.8f);
            break;
        default:
            break;
        }
    }

    // Wiezniowie
    for (const auto& pr : game.world.prisoners) {
        if (!pr.present || pr.freed) continue;
        addMesh(fk::MESH_PRISONER, makeTransform(pr.pos), {0.62f, 0.52f, 0.42f}, fk::TEX_FABRIC, 0.9f);
    }

    // Przedmioty: unosza sie i obracaja, organy stoja w sloikach
    for (size_t i = 0; i < game.world.pickups.size(); ++i) {
        const auto& pk = game.world.pickups[i];
        if (pk.collected || pk.hiddenInGrave || pk.item == fk::ItemType::None) continue;
        if (fk::isOrganItem(pk.item)) {
            const glm::mat4 jar = makeTransform(pk.pos);
            const auto organ = fk::MeshId(fk::MESH_ORGAN_HEART + uint32_t(fk::itemToOrgan(pk.item)));
            addMesh(organ, jar, {0.85f, 0.30f, 0.35f}, fk::TEX_BONE_FLESH, 0.4f, 0.0f, {0.12f, 0.02f, 0.03f});
            addGlass(fk::MESH_ORGAN_JAR, jar, {0.60f, 0.90f, 0.85f, 0.28f}, {0.02f, 0.06f, 0.05f}, 0.0f);
            continue;
        }
        const float phase = game.totalTime * 2.0f + float(i);
        const glm::mat4 m = makeTransform(pk.pos + glm::vec3(0.0f, 0.35f + 0.08f * std::sin(phase), 0.0f),
                                          game.totalTime * 1.2f + float(i));
        const fk::KeyColor kc = fk::itemToKeyColor(pk.item);
        if (kc != fk::KeyColor::None) {
            const glm::vec3 c = fk::keyColorRGB(kc);
            addMesh(fk::MESH_KEY, m, c, fk::TEX_BRASS, 0.25f, 0.7f, c * 0.30f);
            continue;
        }
        switch (pk.item) {
        case fk::ItemType::Spade:   addMesh(fk::MESH_SPADE, m, {0.80f, 0.70f, 0.55f}, fk::TEX_WOOD_PLANKS); break;
        case fk::ItemType::Pickaxe: addMesh(fk::MESH_PICKAXE, m, {0.72f, 0.74f, 0.80f}, fk::TEX_WROUGHT_IRON, 0.4f, 0.8f); break;
        case fk::ItemType::Lamp:    addMesh(fk::MESH_LAMP, m, {1.0f, 0.82f, 0.42f}, fk::TEX_BRASS, 0.25f, 0.88f, {0.42f, 0.26f, 0.06f}); break;
        case fk::ItemType::Elixir:  addMesh(fk::MESH_ELIXIR, m, {0.30f, 0.92f, 0.82f}, fk::TEX_EMISSIVE_GLASS, 0.15f, 0.0f, {0.05f, 0.35f, 0.30f}); break;
        case fk::ItemType::Fuse:    addMesh(fk::MESH_FUSE, m, {0.66f, 0.48f, 1.0f}, fk::TEX_EMISSIVE_GLASS, 0.2f, 0.2f, {0.22f, 0.10f, 0.45f}); break;
        default: break;
        }
    }

    // Duchy, szkielety, ghule. UWAGA: nazwa game.enemies zalozona (GameState jest w GameLogic.h)
    for (const auto& e : game.enemies) {
        if (e.hp <= 0) continue;
        const glm::vec3 flash(e.hitReactTimer > 0.0f ? 0.35f : 0.0f, 0.0f, 0.0f);
        switch (e.type) {
        case fk::EnemyType::Ghost: {
            const float lift = 0.10f + 0.12f * std::sin(game.totalTime * 2.2f + e.animPhase);
            addGlass(fk::MESH_GHOST, makeTransform(e.pos + glm::vec3(0.0f, lift, 0.0f), e.yaw),
                     {0.55f, 0.85f, 1.0f, 0.45f}, glm::vec3(0.10f, 0.22f, 0.34f) + flash, fk::MAT_FLAG_GHOST);
            break;
        }
        case fk::EnemyType::Skeleton:
        case fk::EnemyType::Ghoul: {
            const bool skel = (e.type == fk::EnemyType::Skeleton);
            const float bob = 0.04f * std::abs(std::sin(e.animPhase));
            addMesh(skel ? fk::MESH_SKELETON : fk::MESH_GHOUL, makeTransform(e.pos + glm::vec3(0.0f, bob, 0.0f), e.yaw),
                    skel ? glm::vec3(0.88f, 0.84f, 0.72f) : glm::vec3(0.42f, 0.52f, 0.36f),
                    fk::TEX_BONE_FLESH, 0.7f, 0.0f, flash);
            break;
        }
        }
    }

    // Postac Panny Mlodej
    float ww = game.walkWeight;
    float dtS = std::max(dt, 0.001f);
    float walkBob = 0.5f * (1.0f - std::cos(2.0f * game.playerWalkPhase)) * 0.058f * ww;
    float sB = glm::clamp(1.0f - std::exp(-12.0f * dtS), 0.06f, 0.65f);
    rigBodyPitch = glm::mix(rigBodyPitch, game.moveLean, sB);
    rigBodyTwist = glm::mix(rigBodyTwist, std::sin(game.playerWalkPhase) * 0.11f * ww, sB);
    rigBodyRoll  = glm::mix(rigBodyRoll, std::cos(game.playerWalkPhase) * 0.042f * ww, sB);
    rigBodyY     = glm::mix(rigBodyY, walkBob, sB);

    glm::mat4 baseM = makeTransform(
        game.playerPos + glm::vec3(0.0f, rigBodyY + game.playerBaseY + game.playerJumpY, 0.0f),
        game.playerYaw,
        glm::vec3(1.0f));
    glm::mat4 upperM = glm::translate(
        glm::rotate(
            glm::rotate(
                glm::rotate(
                    glm::translate(baseM, glm::vec3(0.0f, 0.98f, 0.0f)),
                    rigBodyTwist, glm::vec3(0.0f, 1.0f, 0.0f)),
                rigBodyPitch, glm::vec3(1.0f, 0.0f, 0.0f)),
            rigBodyRoll, glm::vec3(0.0f, 0.0f, 1.0f)),
        glm::vec3(0.0f, -0.98f, 0.0f));

    opaqueDraws.push_back({
        fk::MESH_BRIDE_DRESS,
        makePC(baseM, glm::vec4(0.88f, 0.86f, 0.92f, 1.0f), glm::vec4(0.03f, 0.03f, 0.06f, float(fk::TEX_FABRIC)),
               0.82f, 0.0f, 1.0f, fk::MAT_FLAG_VELVET, 0.0f, 0.65f, 0.02f)
    });
    opaqueDraws.push_back({
        fk::MESH_BRIDE_TORSO,
        makePC(upperM, glm::vec4(0.97f, 0.89f, 0.84f, 1.0f), glm::vec4(0.0f, 0.0f, 0.0f, float(fk::TEX_BONE_FLESH)),
               0.48f, 0.0f, 1.0f, fk::MAT_FLAG_SSS, 0.0f, 0.50f)
    });
    opaqueDraws.push_back({
        fk::MESH_BRIDE_HEAD,
        makePC(upperM, glm::vec4(0.98f, 0.90f, 0.85f, 1.0f), glm::vec4(0.0f, 0.0f, 0.0f, float(fk::TEX_BONE_FLESH)),
               0.44f, 0.0f, 1.0f, fk::MAT_FLAG_SSS, 0.0f, 0.55f)
    });
    opaqueDraws.push_back({
        fk::MESH_BRIDE_HAIR,
        makePC(upperM, glm::vec4(0.07f, 0.06f, 0.09f, 1.0f), glm::vec4(0.0f, 0.0f, 0.0f, float(fk::TEX_FABRIC)),
               0.50f, 0.16f)
    });
    opaqueDraws.push_back({
        fk::MESH_BRIDE_STREAK,
        makePC(upperM, glm::vec4(1.0f, 0.99f, 0.96f, 1.0f), glm::vec4(0.24f, 0.28f, 0.40f, float(fk::TEX_FABRIC)),
               0.40f, 0.0f)
    });

    if (game.hasLamp) {
        glm::mat4 lampM = glm::scale(
            glm::translate(upperM, glm::vec3(-0.29f, 0.58f, 0.23f)),
            glm::vec3(0.55f, 0.55f, 0.55f));
        glm::vec3 lw = glm::vec3(lampM * glm::vec4(0.0f, 0.24f, 0.0f, 1.0f));
        game.lampWorldPos = lw + glm::vec3(0.0f, 0.26f, 0.0f);
        opaqueDraws.push_back({
            fk::MESH_LAMP,
            makePC(lampM, glm::vec4(1.0f, 0.82f, 0.42f, 1.0f), glm::vec4(0.42f, 0.26f, 0.06f, float(fk::TEX_BRASS)),
                   0.25f, 0.88f)
        });
        addFlame(lw, 0.16f, 0.30f, 8.8f, 1.75f);
    } else {
        game.lampWorldPos = game.playerPos + glm::vec3(0.0f, 1.2f + game.playerBaseY + game.playerJumpY, 0.0f);
    }
}

void FrankensteinApp::recordCommandBuffer(VkCommandBuffer cmd, uint32_t frameIdx) {
    VK_CHECK_RESULT(vkResetCommandBuffer(cmd, 0));
    VkCommandBufferBeginInfo bi = vks::initializers::commandBufferBeginInfo();
    VK_CHECK_RESULT(vkBeginCommandBuffer(cmd, &bi));
    VkDeviceSize zero = 0;
    const bool isFast = (quality == fk::QualityLevel::Fast);

    auto drawMeshList = [&](const std::vector<fk::DrawCallItem>& list, VkPipelineLayout lay, bool shOnly, bool rfOnly, bool clipY0) {
        int last = -1;
        for (const auto& dc : list) {
            if ((shOnly && !dc.castsShadow) || (rfOnly && !dc.inReflection) || meshes[dc.mesh].indexCount == 0) continue;
            fk::ObjectPushConstants pc = clipY0 ? withFlag(dc.pc, fk::MAT_FLAG_CLIP_Y0) : dc.pc;
            vkCmdPushConstants(cmd, lay, VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
            if (int(dc.mesh) != last) { vkCmdBindVertexBuffers(cmd,0,1,&meshes[dc.mesh].vertexBuffer.buffer,&zero); vkCmdBindIndexBuffer(cmd,meshes[dc.mesh].indexBuffer.buffer,0,VK_INDEX_TYPE_UINT32); last=int(dc.mesh); }
            vkCmdDrawIndexed(cmd, meshes[dc.mesh].indexCount, 1, 0, 0, 0);
        }
    };
    auto drawCastleList = [&](const std::vector<CastleDrawItem>& list, VkPipelineLayout lay, bool shOnly, bool rfOnly, bool clipY0) {
        for (const auto& dc : list) {
            if ((shOnly && !dc.castsShadow) || (rfOnly && !dc.inReflection)) continue;
            const auto& cb = gCastleBatches[dc.batchIdx];
            if (cb.gpu.indexCount == 0) continue;
            fk::ObjectPushConstants pc = clipY0 ? withFlag(dc.pc, fk::MAT_FLAG_CLIP_Y0) : dc.pc;
            vkCmdPushConstants(cmd, lay, VK_SHADER_STAGE_VERTEX_BIT|VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
            vkCmdBindVertexBuffers(cmd, 0, 1, &cb.gpu.vertexBuffer.buffer, &zero);
            vkCmdBindIndexBuffer(cmd, cb.gpu.indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, cb.gpu.indexCount, 1, 0, 0, 0);
        }
    };

    uint32_t fCount = static_cast<uint32_t>(std::min<size_t>(fireInstances.size(), isFast ? 8u : fk::MAX_FIRE_FLAMES));
    if (fCount) memcpy(fireBuffers[frameIdx].mapped, fireInstances.data(), fCount*sizeof(fk::FireInstance));
    uint32_t pCount = static_cast<uint32_t>(std::min<size_t>(game.particleGPUVerts.size(), isFast ? 36u : fk::MAX_PARTICLES));
    if (pCount) memcpy(particleBuffers[frameIdx].mapped, game.particleGPUVerts.data(), pCount*sizeof(fk::ParticleVertex));
    uint32_t lCount = static_cast<uint32_t>(std::min<size_t>(game.lightningVerts.size(), fk::MAX_LIGHTNING_VERTS));
    if (lCount) memcpy(lightningBuffers[frameIdx].mapped, game.lightningVerts.data(), lCount*sizeof(fk::LightningVertex));

    // PASS 1: Cien ksiezyca (w trybie FAST tylko jednorazowe czyszczenie do 1.0 -> ogromny zysk FPS!)
    if (!isFast || !gFastShadowCleared) {
        VkClearValue sc{}; sc.depthStencil = {1.0f, 0};
        VkRenderPassBeginInfo rpbi = vks::initializers::renderPassBeginInfo();
        rpbi.renderPass=shadowRenderPass; rpbi.framebuffer=shadowFB; rpbi.renderArea={{0,0},{fk::SHADOW_MAP_SIZE,fk::SHADOW_MAP_SIZE}}; rpbi.clearValueCount=1; rpbi.pClearValues=&sc;
        vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
        if (!isFast) {
            VkViewport vp=vks::initializers::viewport(float(fk::SHADOW_MAP_SIZE),float(fk::SHADOW_MAP_SIZE),0,1); VkRect2D rc=vks::initializers::rect2D(fk::SHADOW_MAP_SIZE,fk::SHADOW_MAP_SIZE,0,0);
            vkCmdSetViewport(cmd,0,1,&vp); vkCmdSetScissor(cmd,0,1,&rc); vkCmdSetDepthBias(cmd,1.25f,0,1.75f);
            vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,shadowPipeline);
            vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pbrPipeLayout,0,1,&sceneDescSets[frameIdx],0,nullptr);
            drawCastleList(gCastleOpaqueDraws, pbrPipeLayout, true, false, false);
            drawMeshList(opaqueDraws, pbrPipeLayout, true, false, false);
        } else gFastShadowCleared = true;
        vkCmdEndRenderPass(cmd);
    }

    // PASS 2: Point Shadow (tylko ULTRA)
    if (quality == fk::QualityLevel::Ultra) {
        VkClearValue sc{}; sc.depthStencil = {1.0f, 0};
        VkViewport vp=vks::initializers::viewport(float(fk::POINT_SHADOW_SIZE),float(fk::POINT_SHADOW_SIZE),0,1); VkRect2D rc=vks::initializers::rect2D(fk::POINT_SHADOW_SIZE,fk::POINT_SHADOW_SIZE,0,0);
        uint32_t faces = !pointShadowStaticReady ? 6u : 2u;
        for (uint32_t k = 0; k < faces; ++k) {
            uint32_t f = (pointShadowFaceCursor + k) % 6u;
            VkRenderPassBeginInfo rpbi=vks::initializers::renderPassBeginInfo(); rpbi.renderPass=pointShadowRenderPass; rpbi.framebuffer=pointShadowRT.faceFBs[f]; rpbi.renderArea={{0,0},{fk::POINT_SHADOW_SIZE,fk::POINT_SHADOW_SIZE}}; rpbi.clearValueCount=1; rpbi.pClearValues=&sc;
            vkCmdBeginRenderPass(cmd,&rpbi,VK_SUBPASS_CONTENTS_INLINE);
            if (currentUBO.pointShadowPosRad.w > 0.1f) {
                vkCmdSetViewport(cmd,0,1,&vp); vkCmdSetScissor(cmd,0,1,&rc); vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pointShadowPipeline);
                vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pointShadowPipeLayout,0,1,&pointFaceDescSets[frameIdx][f],0,nullptr);
                drawCastleList(gCastleOpaqueDraws, pointShadowPipeLayout, true, false, false);
                drawMeshList(opaqueDraws, pointShadowPipeLayout, true, false, false);
            }
            vkCmdEndRenderPass(cmd);
        }
        pointShadowFaceCursor = (pointShadowFaceCursor + faces) % 6u; pointShadowStaticReady = true;
    }

    // PASS 3, 4 & 5: Prepass, SSAO i Odbicia (w trybie FAST calkowicie pomijane!)
    if (!isFast) {
        VkClearValue cl[2]={}; cl[0].color={{0,0,1,1}}; cl[1].depthStencil={1,0};
        VkRenderPassBeginInfo rpbi=vks::initializers::renderPassBeginInfo(); rpbi.renderPass=prepassRenderPass; rpbi.framebuffer=prepassFB; rpbi.renderArea={{0,0},{prepassNormalRT.width,prepassNormalRT.height}}; rpbi.clearValueCount=2; rpbi.pClearValues=cl;
        vkCmdBeginRenderPass(cmd,&rpbi,VK_SUBPASS_CONTENTS_INLINE);
        VkViewport vp=vks::initializers::viewport(float(prepassNormalRT.width),float(prepassNormalRT.height),0,1); VkRect2D rc=vks::initializers::rect2D(prepassNormalRT.width,prepassNormalRT.height,0,0);
        vkCmdSetViewport(cmd,0,1,&vp); vkCmdSetScissor(cmd,0,1,&rc); vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,prepassPipeline);
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pbrPipeLayout,0,1,&sceneDescSets[frameIdx],0,nullptr);
        drawCastleList(gCastleOpaqueDraws, pbrPipeLayout, false, false, false);
        drawMeshList(opaqueDraws, pbrPipeLayout, false, false, false);
        vkCmdEndRenderPass(cmd);
        VkViewport svp=vks::initializers::viewport(float(ssaoWidth),float(ssaoHeight),0,1); VkRect2D ssc=vks::initializers::rect2D(ssaoWidth,ssaoHeight,0,0);
        VkRenderPassBeginInfo srp=vks::initializers::renderPassBeginInfo(); srp.renderPass=ssaoRenderPass; srp.renderArea={{0,0},{ssaoWidth,ssaoHeight}};
        srp.framebuffer=ssaoFB; vkCmdBeginRenderPass(cmd,&srp,VK_SUBPASS_CONTENTS_INLINE); vkCmdSetViewport(cmd,0,1,&svp); vkCmdSetScissor(cmd,0,1,&ssc); vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,ssaoPipeline); vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,ssaoPipeLayout,0,1,&ssaoDescSets[frameIdx],0,nullptr); vkCmdDraw(cmd,3,1,0,0); vkCmdEndRenderPass(cmd);
        srp.framebuffer=ssaoBlurAFB; vkCmdBeginRenderPass(cmd,&srp,VK_SUBPASS_CONTENTS_INLINE); vkCmdSetViewport(cmd,0,1,&svp); vkCmdSetScissor(cmd,0,1,&ssc); vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,ssaoBlurPipeline); vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,ssaoBlurPipeLayout,0,1,&ssaoBlurADescSet,0,nullptr); fk::BlurPushConstants hB{{1.0f/float(ssaoWidth),0},1,0}; vkCmdPushConstants(cmd,ssaoBlurPipeLayout,VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof(hB),&hB); vkCmdDraw(cmd,3,1,0,0); vkCmdEndRenderPass(cmd);
        srp.framebuffer=ssaoBlurBFB; vkCmdBeginRenderPass(cmd,&srp,VK_SUBPASS_CONTENTS_INLINE); vkCmdSetViewport(cmd,0,1,&svp); vkCmdSetScissor(cmd,0,1,&ssc); vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,ssaoBlurPipeline); vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,ssaoBlurPipeLayout,0,1,&ssaoBlurBDescSet,0,nullptr); fk::BlurPushConstants vB{{0,1.0f/float(ssaoHeight)},1,0}; vkCmdPushConstants(cmd,ssaoBlurPipeLayout,VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof(vB),&vB); vkCmdDraw(cmd,3,1,0,0); vkCmdEndRenderPass(cmd);
        if (hasWaterVisible) {
            cl[0].color={{0.008f,0.01f,0.022f,1}}; rpbi.renderPass=reflectRenderPass; rpbi.framebuffer=reflectFB; rpbi.renderArea={{0,0},{reflectWidth,reflectHeight}};
            vkCmdBeginRenderPass(cmd,&rpbi,VK_SUBPASS_CONTENTS_INLINE);
            VkViewport rvp=vks::initializers::viewport(float(reflectWidth),float(reflectHeight),0,1); VkRect2D rsc=vks::initializers::rect2D(reflectWidth,reflectHeight,0,0);
            vkCmdSetViewport(cmd,0,1,&rvp); vkCmdSetScissor(cmd,0,1,&rsc);
            vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pbrPipeLayout,0,1,&reflectDescSets[frameIdx],0,nullptr);
            vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,reflectOpaquePipeline);
            drawCastleList(gCastleOpaqueDraws, pbrPipeLayout, false, true, true);
            drawMeshList(opaqueDraws, pbrPipeLayout, false, true, true);
            vkCmdEndRenderPass(cmd);
        }
    }

    // PASS 6: Main HDR Scene (w trybie FAST bez kosztownego sky.frag!)
    {
        VkClearValue cl[2]={}; cl[0].color={{0.008f,0.011f,0.025f,1}}; cl[1].depthStencil={1,0};
        VkRenderPassBeginInfo rpbi=vks::initializers::renderPassBeginInfo(); rpbi.renderPass=hdrRenderPass; rpbi.framebuffer=hdrFB; rpbi.renderArea={{0,0},{hdrColorRT.width,hdrColorRT.height}}; rpbi.clearValueCount=2; rpbi.pClearValues=cl;
        vkCmdBeginRenderPass(cmd,&rpbi,VK_SUBPASS_CONTENTS_INLINE);
        VkViewport vp=vks::initializers::viewport(float(hdrColorRT.width),float(hdrColorRT.height),0,1); VkRect2D rc=vks::initializers::rect2D(hdrColorRT.width,hdrColorRT.height,0,0);
        vkCmdSetViewport(cmd,0,1,&vp); vkCmdSetScissor(cmd,0,1,&rc);
        if (!isFast) {
            fk::SkyPushConstants skyPC{{game.totalTime,game.lightningFlash,game.currentOutdoor?1.0f:0.0f,0},{1,0,float(hdrColorRT.width)/float(hdrColorRT.height),game.currentOutdoor?1.0f:0.0f}};
            vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,skyPipeline); vkCmdPushConstants(cmd,skyPipeLayout,VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof(skyPC),&skyPC); vkCmdDraw(cmd,3,1,0,0);
        }
        vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pbrPipeLayout,0,1,&sceneDescSets[frameIdx],0,nullptr);
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pbrOpaquePipeline);
        drawCastleList(gCastleOpaqueDraws, pbrPipeLayout, false, false, false);
        drawMeshList(opaqueDraws, pbrPipeLayout, false, false, false);
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,pbrAlphaPipeline);
        drawCastleList(gCastleAlphaDraws, pbrPipeLayout, false, false, false);
        drawMeshList(alphaDraws, pbrPipeLayout, false, false, false);
        if (fCount) { vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,firePipeline); vkCmdBindVertexBuffers(cmd,0,1,&fireBuffers[frameIdx].buffer,&zero); vkCmdDraw(cmd,6,fCount,0,0); }
        if (pCount) { fk::BillboardsPushConstants bb{currentUBO.viewProj}; vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,particlePipeline); vkCmdPushConstants(cmd,billboardPipeLayout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(bb),&bb); vkCmdBindVertexBuffers(cmd,0,1,&particleBuffers[frameIdx].buffer,&zero); vkCmdDraw(cmd,6,pCount,0,0); }
        if (lCount) { fk::BillboardsPushConstants bb{currentUBO.viewProj}; vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,lightningPipeline); vkCmdPushConstants(cmd,billboardPipeLayout,VK_SHADER_STAGE_VERTEX_BIT,0,sizeof(bb),&bb); vkCmdBindVertexBuffers(cmd,0,1,&lightningBuffers[frameIdx].buffer,&zero); vkCmdDraw(cmd,lCount,1,0,0); }
        vkCmdEndRenderPass(cmd);
    }

    // PASS 7 & 8: Bloom (pomijany w trybie FAST!) + Composite + ImGui
    if (isFast) {
        if (!gFastBloomCleared) {
            transitionImage(cmd,bloomMips[0].image,VK_IMAGE_ASPECT_COLOR_BIT,VK_IMAGE_LAYOUT_UNDEFINED,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,0,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_ACCESS_TRANSFER_WRITE_BIT);
            VkClearColorValue z{}; VkImageSubresourceRange r{VK_IMAGE_ASPECT_COLOR_BIT,0,1,0,1}; vkCmdClearColorImage(cmd,bloomMips[0].image,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,&z,1,&r);
            transitionImage(cmd,bloomMips[0].image,VK_IMAGE_ASPECT_COLOR_BIT,VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_PIPELINE_STAGE_TRANSFER_BIT,VK_ACCESS_TRANSFER_WRITE_BIT,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_ACCESS_SHADER_READ_BIT);
            gFastBloomCleared = true;
        }
    } else {
        uint32_t mipCount = (quality == fk::QualityLevel::Ultra) ? fk::BLOOM_MIP_COUNT : 4u;
        for (uint32_t m = 0; m < mipCount; ++m) {
            const auto& dst = bloomMips[m];
            VkViewport vp=vks::initializers::viewport(float(dst.width),float(dst.height),0,1); VkRect2D rc=vks::initializers::rect2D(dst.width,dst.height,0,0);
            VkRenderPassBeginInfo rpbi=vks::initializers::renderPassBeginInfo(); rpbi.renderPass=bloomDownRenderPass; rpbi.framebuffer=bloomFBs[m]; rpbi.renderArea={{0,0},{dst.width,dst.height}};
            vkCmdBeginRenderPass(cmd,&rpbi,VK_SUBPASS_CONTENTS_INLINE); vkCmdSetViewport(cmd,0,1,&vp); vkCmdSetScissor(cmd,0,1,&rc);
            vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,bloomDownPipeline);
            VkDescriptorSet src=(m==0)?bloomSrcHDRSet:bloomMipSets[m-1]; uint32_t sW=(m==0)?hdrColorRT.width:bloomMips[m-1].width, sH=(m==0)?hdrColorRT.height:bloomMips[m-1].height;
            vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,bloomPipeLayout,0,1,&src,0,nullptr);
            fk::BloomPushConstants bpc{{1.0f/float(sW),1.0f/float(sH)},1.0f,(m==0)?1.0f:0.0f}; vkCmdPushConstants(cmd,bloomPipeLayout,VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof(bpc),&bpc); vkCmdDraw(cmd,3,1,0,0); vkCmdEndRenderPass(cmd);
        }
        for (int m = int(mipCount) - 2; m >= 0; --m) {
            const auto& dst = bloomMips[m]; const auto& src = bloomMips[m+1];
            transitionImage(cmd,dst.image,VK_IMAGE_ASPECT_COLOR_BIT,VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,VK_ACCESS_SHADER_READ_BIT,VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT,VK_ACCESS_COLOR_ATTACHMENT_READ_BIT|VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
            VkViewport vp=vks::initializers::viewport(float(dst.width),float(dst.height),0,1); VkRect2D rc=vks::initializers::rect2D(dst.width,dst.height,0,0);
            VkRenderPassBeginInfo rpbi=vks::initializers::renderPassBeginInfo(); rpbi.renderPass=bloomUpRenderPass; rpbi.framebuffer=bloomFBs[m]; rpbi.renderArea={{0,0},{dst.width,dst.height}};
            vkCmdBeginRenderPass(cmd,&rpbi,VK_SUBPASS_CONTENTS_INLINE); vkCmdSetViewport(cmd,0,1,&vp); vkCmdSetScissor(cmd,0,1,&rc);
            vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,bloomUpPipeline); vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,bloomPipeLayout,0,1,&bloomMipSets[m+1],0,nullptr);
            fk::BloomPushConstants bpc{{1.0f/float(src.width),1.0f/float(src.height)},1.25f,0.0f}; vkCmdPushConstants(cmd,bloomPipeLayout,VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof(bpc),&bpc); vkCmdDraw(cmd,3,1,0,0); vkCmdEndRenderPass(cmd);
        }
    }
    {
        VkClearValue cl[2]={}; cl[0].color={{0,0,0,1}}; cl[1].depthStencil={1,0};
        VkRenderPassBeginInfo rpbi=vks::initializers::renderPassBeginInfo(); rpbi.renderPass=renderPass; rpbi.framebuffer=frameBuffers[currentImageIndex]; rpbi.renderArea={{0,0},{width,height}}; rpbi.clearValueCount=2; rpbi.pClearValues=cl;
        vkCmdBeginRenderPass(cmd,&rpbi,VK_SUBPASS_CONTENTS_INLINE);
        VkViewport vp=vks::initializers::viewport(float(width),float(height),0,1); VkRect2D rc=vks::initializers::rect2D(width,height,0,0);
        vkCmdSetViewport(cmd,0,1,&vp); vkCmdSetScissor(cmd,0,1,&rc);
        float bpmNorm = glm::clamp((game.bpm-fk::BPM_BASE)/(fk::BPM_FATAL-fk::BPM_BASE), 0.0f, 1.0f);
        bool isSRGB = (swapChain.colorFormat==VK_FORMAT_B8G8R8A8_SRGB || swapChain.colorFormat==VK_FORMAT_R8G8B8A8_SRGB || swapChain.colorFormat==VK_FORMAT_A8B8G8R8_SRGB_PACK32);
        fk::PostPushConstants postPC{{bpmNorm,game.heartbeatPulse,game.lightningFlash,game.totalTime},{isSRGB?1.25f:-1.25f,isFast?0.0f:0.42f,0.46f,game.gameOverFade},{game.roomTransitionFade,0,0,0}};
        vkCmdBindPipeline(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,postPipeline); vkCmdBindDescriptorSets(cmd,VK_PIPELINE_BIND_POINT_GRAPHICS,postPipeLayout,0,1,&postDescSet,0,nullptr);
        vkCmdPushConstants(cmd,postPipeLayout,VK_SHADER_STAGE_FRAGMENT_BIT,0,sizeof(postPC),&postPC); vkCmdDraw(cmd,3,1,0,0);
        if (uiInitialized) ui.draw(cmd, frameIdx);
        vkCmdEndRenderPass(cmd);
    }
    VK_CHECK_RESULT(vkEndCommandBuffer(cmd));
}

void FrankensteinApp::updateGameHUD() {
    if (!uiInitialized) return;
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = {float(width), float(height)}; io.DeltaTime = std::max(frameTimer, 1.0f/240.0f);
    io.MousePos = {mouseState.position.x, mouseState.position.y};
    io.MouseDown[0] = mouseState.buttons.left; io.MouseDown[1] = mouseState.buttons.right; io.MouseDown[2] = mouseState.buttons.middle;
    ImGui::NewFrame();
    const float W = float(width), H = float(height);
    const ImGuiWindowFlags noD = ImGuiWindowFlags_NoTitleBar|ImGuiWindowFlags_NoResize|ImGuiWindowFlags_NoScrollbar|ImGuiWindowFlags_NoCollapse;

    if (game.phase == fk::GamePhase::Playing && !game.actionPrompt.empty()) {
        ImGui::SetNextWindowPos({W*0.5f, H-106}, ImGuiCond_Always, {0.5f, 1.0f});
        ImGui::Begin("##Prompt", nullptr, noD|ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored({1.0f, 0.90f, 0.52f, 1.0f}, "%s", game.actionPrompt.c_str());
        ImGui::End();
    }

    if (game.phase == fk::GamePhase::Title) {
        ImGui::SetNextWindowPos({W*0.5f,H*0.42f}, ImGuiCond_Always, {0.5f,0.5f}); ImGui::SetNextWindowSize({600,0});
        ImGui::Begin("##Title", nullptr, noD|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings);
        ImGui::SetWindowFontScale(1.7f); ImGui::TextColored({0.95f,0.88f,0.68f,1}, "BRIDE OF FRANKENSTEIN"); ImGui::SetWindowFontScale(1.0f);
        ImGui::Separator(); ImGui::TextWrapped("WASD/Click: Move | O + Mouse: Orbit Camera | SPACE: Jump | M: Map | F1: GFX | F2: Warp");
        ImGui::Spacing(); if (ImGui::Button("PLAY [ENTER / SPACE]", {-1, 38})) pendingInput.startPressed = true;
        ImGui::End();
    } else {
        ImGui::SetNextWindowPos({14,14}, ImGuiCond_Always); ImGui::SetNextWindowSize({246, gCastleLoaded ? 222.0f : 112.0f});
        ImGui::Begin("##ECG", nullptr, noD|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings);
        float bpmNorm = glm::clamp((game.bpm-fk::BPM_BASE)/(fk::BPM_FATAL-fk::BPM_BASE), 0.0f, 1.0f);
        ImVec4 ec = bpmNorm<0.4f ? ImVec4(0.28f,0.96f,0.62f,1) : ImVec4(1,0.76f,0.22f,1);
        ImGui::TextColored(ec, "PULSE: %.0f BPM", game.bpm);
        ImVec2 p0 = ImGui::GetCursorScreenPos(); float gw=222, gh=40; ImDrawList* dl=ImGui::GetWindowDrawList();
        dl->AddRectFilled(p0,{p0.x+gw,p0.y+gh},IM_COL32(6,10,14,235),4);
        const size_t N = game.ecgHistory.size();
        for (size_t i=1;i<N;++i) dl->AddLine({p0.x+(float(i-1)/float(N-1))*gw,p0.y+gh*0.62f-game.ecgHistory[(game.ecgWriteIdx+i-1)%N]*gh*0.5f},{p0.x+(float(i)/float(N-1))*gw,p0.y+gh*0.62f-game.ecgHistory[(game.ecgWriteIdx+i)%N]*gh*0.5f},ImGui::ColorConvertFloat4ToU32(ec),2);
        ImGui::SetCursorScreenPos({p0.x, p0.y+gh+5}); char qB[64]; snprintf(qB,sizeof(qB),"GFX [F1]: %s  %.0f FPS",fk::qualityName(quality),fpsSmooth);
        if (ImGui::Button(qB, {gw,22})) cycleQuality();
        if (gCastleLoaded) {
            if (ImGui::Button(gShowRoofs ? "DACHY: WLACZONE" : "DACHY: UKRYTE", {gw,22})) { gShowRoofs = !gShowRoofs; gCastleCutVer++; }
            if (ImGui::Button(gWallCutaway ? "WYC. SCIAN: ON" : "WYC. SCIAN: OFF", {gw,22})) { gWallCutaway = !gWallCutaway; gCastleCutVer++; }
            if (ImGui::Button(gOrbitActive ? "OBROT [O]: ON" : "OBROT [O]: OFF", {140,22})) { gOrbitActive = !gOrbitActive; gHasLastMouse = false; }
            ImGui::SameLine(); if (ImGui::Button("RESET", {74,22})) { gCamYaw = 0.785398f; gCamPitch = 0.563f; gCastleZoom = 1.0f; }
            if (ImGui::Button("ZOOM -", {107,22})) gCastleZoom = std::min(4.5f, gCastleZoom + 0.35f);
            ImGui::SameLine(); if (ImGui::Button("ZOOM +", {107,22})) gCastleZoom = std::max(0.55f, gCastleZoom - 0.35f);
        }
        ImGui::End();

        ImGui::SetNextWindowPos({W*0.5f,14}, ImGuiCond_Always, {0.5f,0}); ImGui::SetNextWindowSize({700,0}, ImGuiCond_Always);
        ImGui::Begin("##Organs", nullptr, noD|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings);
        for (int i=0;i<int(fk::OrganType::Count);++i) { if (i>0) ImGui::SameLine(0,22); ImGui::TextColored(game.organsCollected[i]?ImVec4(0.45f,1,0.72f,1):ImVec4(0.92f,0.87f,0.74f,0.92f),"%s %s",game.organsCollected[i]?"[+]":"[ ]",fk::organName(static_cast<fk::OrganType>(i))); }
        ImGui::Separator(); ImGui::TextColored({1,0.88f,0.5f,1}, "%s", game.objectiveText.c_str()); ImGui::End();

        ImGui::SetNextWindowPos({W-14,14}, ImGuiCond_Always, {1,0}); ImGui::SetNextWindowSize({176,174});
        ImGui::Begin("##Map", nullptr, noD|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored({0.92f,0.84f,0.62f,1}, "CASTLE MAP [M]");
        ImVec2 mp = ImGui::GetCursorScreenPos(), mSz(158,134); ImDrawList* mdl = ImGui::GetWindowDrawList();
        mdl->AddRectFilled(mp,{mp.x+mSz.x,mp.y+mSz.y},IM_COL32(10,12,18,225),4);
        drawWorldMapRegion(mdl, game, {mp.x+mSz.x*0.5f,mp.y+mSz.y*0.5f}, mSz, gCastleLoaded?1.15f:2.2f, {game.playerPos.x,game.playerPos.z}, false);
        mdl->AddRect(mp,{mp.x+mSz.x,mp.y+mSz.y},IM_COL32(180,152,92,200),4,0,1.4f); ImGui::End();

        if (game.showAutomap && game.phase == fk::GamePhase::Playing) {
            float mw=std::min(W-80.0f,920.0f), mh=std::min(H-120.0f,620.0f);
            ImGui::SetNextWindowPos({W*0.5f,H*0.5f}, ImGuiCond_Always, {0.5f,0.5f}); ImGui::SetNextWindowSize({mw,mh});
            ImGui::Begin("##FullMap", nullptr, noD|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings);
            ImGui::TextColored({0.96f,0.88f,0.64f,1}, "PLAN ZAMCZYSKA FRANKENSTEINA  |  [M] Zamknij");
            ImVec2 fp=ImGui::GetCursorScreenPos(), fSz(mw-24,mh-46); ImDrawList* fdl=ImGui::GetWindowDrawList();
            fdl->AddRectFilled(fp,{fp.x+fSz.x,fp.y+fSz.y},IM_COL32(12,14,20,240),6);
            drawWorldMapRegion(fdl, game, {fp.x+fSz.x*0.5f,fp.y+fSz.y*0.5f}, fSz, gCastleLoaded?std::min(fSz.x/160.0f,fSz.y/128.0f):std::min(fSz.x/116.0f,fSz.y/88.0f), {2,-5}, true);
            ImGui::End();
        }

        ImGui::SetNextWindowPos({14,H-14}, ImGuiCond_Always, {0,1}); ImGui::SetNextWindowSize({332,88});
        ImGui::Begin("##Room", nullptr, noD|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored({0.96f,0.90f,0.72f,1}, "%s", game.currentZoneName.c_str());
        ImGui::TextColored({0.72f,0.76f,0.90f,0.95f}, "Y: %.1fm  |  %s  [F2: Warp]", game.playerBaseY, fk::zoneName(game.currentZoneType));
        ImVec2 tp=ImGui::GetCursorScreenPos(); ImDrawList* tdl=ImGui::GetWindowDrawList();
        const struct { bool has; fk::ItemType it; const char* lbl; } tools[4]={{game.hasSpade,fk::ItemType::Spade,"SPADE"},{game.hasPickaxe,fk::ItemType::Pickaxe,"PICK"},{game.hasLamp,fk::ItemType::Lamp,"LAMP"},{game.hasFuse,fk::ItemType::Fuse,"FUSE"}};
        for (int i=0;i<4;++i){ ImVec2 a(tp.x+i*78.0f,tp.y+3),b(a.x+72,a.y+30); tdl->AddRectFilled(a,b,tools[i].has?IM_COL32(42,36,22,235):IM_COL32(14,16,22,190),3); tdl->AddRect(a,b,tools[i].has?IM_COL32(235,195,96,240):IM_COL32(72,70,84,130),3); if (tools[i].has) drawItemIcon(tdl,tools[i].it,{a.x+15,a.y+15},22); tdl->AddText({a.x+28,a.y+8},tools[i].has?IM_COL32(255,240,195,255):IM_COL32(108,108,122,175),tools[i].lbl); }
        ImGui::End();

        fk::ItemType ai = logic.activeHeldItem(game);
        ImGui::SetNextWindowPos({W-14,H-14}, ImGuiCond_Always, {1,1}); ImGui::SetNextWindowSize({356,154});
        ImGui::Begin("##Inv", nullptr, noD|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored({0.95f,0.86f,0.56f,1}, "IN HAND [TAB]: %s", ai==fk::ItemType::None?"Empty":fk::itemName(ai));
        ImVec2 ip=ImGui::GetCursorScreenPos(); ImDrawList* idl=ImGui::GetWindowDrawList();
        for (int i=0;i<12;++i){ ImVec2 a(ip.x+(i%6)*54.0f,ip.y+4+(i/6)*61.0f),b(a.x+46,a.y+46); bool hs=i<int(game.inventory.size()),sl=hs&&i==game.selectedSlot; idl->AddRectFilled(a,b,sl?IM_COL32(58,46,26,245):IM_COL32(14,16,24,215),4); idl->AddRect(a,b,sl?IM_COL32(255,214,92,255):IM_COL32(115,102,74,170),4); if (hs) drawItemIcon(idl,game.inventory[i],{a.x+23,a.y+20},34); }
        ImGui::End();

        if (game.toastTimer > 0.0f && !game.toastText.empty()) {
            ImGui::SetNextWindowPos({W*0.5f,H-114}, ImGuiCond_Always, {0.5f,1});
            ImGui::Begin("##Toast", nullptr, noD|ImGuiWindowFlags_AlwaysAutoResize|ImGuiWindowFlags_NoMove|ImGuiWindowFlags_NoSavedSettings);
            ImGui::TextColored({0.95f,0.92f,0.86f,1}, "%s", game.toastText.c_str()); ImGui::End();
        }
    }
    ImGui::Render(); ui.update(currentBuffer);
}

void FrankensteinApp::render() {
    if (!prepared) return;
    float dt = std::max(frameTimer, 1.0f / 240.0f);
    fpsSmooth = fpsSmooth * 0.9f + (1.0f / dt) * 0.1f;
    fk::InputState in{}; gatherInput(in); logic.update(game, in, dt);
    VK_CHECK_RESULT(vkWaitForFences(device, 1, &waitFences[currentBuffer], VK_TRUE, UINT64_MAX));
    VkResult acq = swapChain.acquireNextImage(presentCompleteSemaphores[currentBuffer], currentImageIndex);
    if (acq == VK_ERROR_OUT_OF_DATE_KHR) { windowResize(); return; }
    else if (acq != VK_SUCCESS && acq != VK_SUBOPTIMAL_KHR) VK_CHECK_RESULT(acq);
    VK_CHECK_RESULT(vkResetFences(device, 1, &waitFences[currentBuffer]));
    buildSceneDraws(dt); updateFrameUBO(currentBuffer, dt); updateGameHUD();
    recordCommandBuffer(drawCmdBuffers[currentBuffer], currentBuffer); submitFrame(false);
    fk::AudioFrameInput audioIn{game.bpm, game.coilHumLevel, game.ghostThreatLevel, false};
    audio.submitFrame(audioIn, game.audioEvents, game.audioEventCount);
    game.audioEventCount = 0; game.ghostThreatLevel = 0.0f;
}
