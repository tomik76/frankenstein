#include "Renderer.h"

#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>

#if defined(_WIN32)
constexpr uint32_t FK_KEY_TAB = VK_TAB;
constexpr uint32_t FK_KEY_F1  = VK_F1;
constexpr uint32_t FK_KEY_F2  = VK_F2;
constexpr uint32_t FK_KEY_V   = 0x56;
#elif defined(VK_USE_PLATFORM_WAYLAND_KHR)
constexpr uint32_t FK_KEY_TAB = KEY_TAB;
constexpr uint32_t FK_KEY_F1  = KEY_F1;
constexpr uint32_t FK_KEY_F2  = KEY_F2;
constexpr uint32_t FK_KEY_V   = KEY_V;
#else
constexpr uint32_t FK_KEY_TAB = 0x17;
constexpr uint32_t FK_KEY_F1  = 0x43;
constexpr uint32_t FK_KEY_F2  = 0x44;
constexpr uint32_t FK_KEY_V   = 0x37;
#endif

namespace {

inline float smooth01(float x) {
    x = glm::clamp(x, 0.0f, 1.0f);
    return x * x * (3.0f - 2.0f * x);
}

inline glm::mat4 makeTransform(glm::vec3 pos, float yaw = 0.0f, glm::vec3 scale = glm::vec3(1.0f)) {
    glm::mat4 m(1.0f);
    m = glm::translate(m, pos);
    m = glm::rotate(m, yaw, glm::vec3(0.0f, 1.0f, 0.0f));
    m = glm::scale(m, scale);
    return m;
}

inline fk::ObjectPushConstants makePC(
    glm::mat4 model, glm::vec4 baseColor, glm::vec4 emissiveLayer,
    float roughMul = 1.0f, float metalMul = 1.0f, float uvScale = 1.0f,
    float flags = 0.0f, float pomScale = 0.0f, float rimStrength = 0.25f, float swayAmp = 0.0f)
{
    fk::ObjectPushConstants pc{};
    pc.model = model; pc.baseColor = baseColor; pc.emissiveLayer = emissiveLayer;
    pc.matParams = glm::vec4(roughMul, metalMul, uvScale, flags);
    pc.extra = glm::vec4(pomScale, rimStrength, 0.0f, swayAmp);
    return pc;
}

inline fk::ObjectPushConstants withFlag(fk::ObjectPushConstants pc, float flagBit) {
    int f = static_cast<int>(pc.matParams.w + 0.5f) | static_cast<int>(flagBit + 0.5f);
    pc.matParams.w = static_cast<float>(f);
    return pc;
}

inline bool worldToScreen(const glm::vec3& wp, const glm::mat4& viewProj, float W, float H, ImVec2& outPos) {
    glm::vec4 c = viewProj * glm::vec4(wp, 1.0f);
    if (std::abs(c.w) < 1e-5f) return false;
    glm::vec3 ndc(c.x / c.w, c.y / c.w, c.z / c.w);
    if (ndc.x < -1.1f || ndc.x > 1.1f || ndc.y < -1.1f || ndc.y > 1.1f) return false;
    outPos.x = (ndc.x * 0.5f + 0.5f) * W;
    outPos.y = (ndc.y * 0.5f + 0.5f) * H;
    return true;
}

inline glm::vec3 roomDoorWorldPos(const fk::RoomData& r, fk::Direction d) {
    if (r.shape == fk::RoomShape::CircularTower) {
        switch (d) {
            case fk::Direction::North: return {0.0f, 0.0f, -r.towerRadius};
            case fk::Direction::South: return {0.0f, 0.0f,  r.towerRadius};
            case fk::Direction::East:  return { r.towerRadius, 0.0f, 0.0f};
            case fk::Direction::West:  return {-r.towerRadius, 0.0f, 0.0f};
        }
    }
    switch (d) {
        case fk::Direction::North: return {0.0f, 0.0f, r.minZ};
        case fk::Direction::South: return {0.0f, 0.0f, r.maxZ};
        case fk::Direction::East:  return {r.maxX, 0.0f, 0.0f};
        case fk::Direction::West:  return {r.minX, 0.0f, 0.0f};
    }
    return {0.0f, 0.0f, 0.0f};
}

inline const char* romanStr(int v) { return (v == 1) ? "I" : (v == 2 ? "II" : "III"); }

void drawItemIcon(ImDrawList* dl, fk::ItemType item, ImVec2 c, float s) {
    const ImU32 dark = IM_COL32(20, 18, 26, 220);
    fk::KeyColor kc = fk::itemToKeyColor(item);
    if (kc != fk::KeyColor::None) {
        glm::vec3 rgb = fk::keyColorRGB(kc);
        ImU32 col = ImGui::ColorConvertFloat4ToU32(ImVec4(rgb.r, rgb.g, rgb.b, 1.0f));
        dl->AddCircle(ImVec2(c.x - s * 0.20f, c.y - s * 0.04f), s * 0.19f, col, 16, 3.0f);
        dl->AddLine(ImVec2(c.x - s * 0.02f, c.y - s * 0.04f), ImVec2(c.x + s * 0.34f, c.y - s * 0.04f), col, 3.2f);
        dl->AddLine(ImVec2(c.x + s * 0.20f, c.y - s * 0.04f), ImVec2(c.x + s * 0.20f, c.y + s * 0.16f), col, 2.8f);
        dl->AddLine(ImVec2(c.x + s * 0.31f, c.y - s * 0.04f), ImVec2(c.x + s * 0.31f, c.y + s * 0.12f), col, 2.8f);
    } else if (item == fk::ItemType::Spade) {
        ImU32 wood = IM_COL32(182, 132, 82, 255), steel = IM_COL32(208, 218, 232, 255);
        dl->AddLine(ImVec2(c.x - s * 0.28f, c.y - s * 0.30f), ImVec2(c.x + s * 0.08f, c.y + s * 0.08f), wood, 3.5f);
        dl->AddLine(ImVec2(c.x - s * 0.36f, c.y - s * 0.22f), ImVec2(c.x - s * 0.20f, c.y - s * 0.38f), wood, 3.0f);
        dl->AddTriangleFilled(ImVec2(c.x + s * 0.02f, c.y + s * 0.14f), ImVec2(c.x + s * 0.18f, c.y - s * 0.02f), ImVec2(c.x + s * 0.36f, c.y + s * 0.34f), steel);
        dl->AddTriangleFilled(ImVec2(c.x + s * 0.00f, c.y + s * 0.12f), ImVec2(c.x + s * 0.16f, c.y - s * 0.04f), ImVec2(c.x + s * 0.06f, c.y + s * 0.06f), dark);
    } else if (item == fk::ItemType::Pickaxe) {
        ImU32 wood = IM_COL32(182, 132, 82, 255), steel = IM_COL32(205, 218, 240, 255);
        dl->AddLine(ImVec2(c.x - s * 0.24f, c.y + s * 0.30f), ImVec2(c.x + s * 0.20f, c.y - s * 0.20f), wood, 3.6f);
        dl->AddLine(ImVec2(c.x - s * 0.16f, c.y - s * 0.28f), ImVec2(c.x + s * 0.22f, c.y - s * 0.22f), steel, 4.0f);
        dl->AddLine(ImVec2(c.x + s * 0.22f, c.y - s * 0.22f), ImVec2(c.x + s * 0.36f, c.y + s * 0.06f), steel, 3.5f);
        dl->AddLine(ImVec2(c.x - s * 0.16f, c.y - s * 0.28f), ImVec2(c.x - s * 0.32f, c.y - s * 0.12f), steel, 3.2f);
    } else if (item == fk::ItemType::Lamp) {
        ImU32 brass = IM_COL32(226, 178, 86, 255), glow = IM_COL32(255, 210, 96, 255);
        dl->AddCircleFilled(ImVec2(c.x, c.y + s * 0.04f), s * 0.22f, IM_COL32(255, 165, 50, 90));
        dl->AddRectFilled(ImVec2(c.x - s * 0.16f, c.y - s * 0.12f), ImVec2(c.x + s * 0.16f, c.y + s * 0.22f), glow, 3.0f);
        dl->AddRect(ImVec2(c.x - s * 0.19f, c.y - s * 0.14f), ImVec2(c.x + s * 0.19f, c.y + s * 0.24f), brass, 2.0f, 0, 2.5f);
        dl->AddCircle(ImVec2(c.x, c.y - s * 0.24f), s * 0.10f, brass, 12, 2.2f);
        dl->AddLine(ImVec2(c.x - s * 0.24f, c.y + s * 0.26f), ImVec2(c.x + s * 0.24f, c.y + s * 0.26f), brass, 3.0f);
    } else if (item == fk::ItemType::Elixir) {
        ImU32 glass = IM_COL32(72, 236, 210, 255), cork = IM_COL32(180, 130, 82, 255);
        dl->AddCircleFilled(ImVec2(c.x, c.y + s * 0.10f), s * 0.22f, glass, 16);
        dl->AddRectFilled(ImVec2(c.x - s * 0.08f, c.y - s * 0.22f), ImVec2(c.x + s * 0.08f, c.y - s * 0.04f), glass);
        dl->AddRectFilled(ImVec2(c.x - s * 0.10f, c.y - s * 0.30f), ImVec2(c.x + s * 0.10f, c.y - s * 0.20f), cork);
        dl->AddCircleFilled(ImVec2(c.x - s * 0.07f, c.y + s * 0.03f), s * 0.055f, IM_COL32(230, 255, 250, 220));
    } else if (item == fk::ItemType::Fuse) {
        ImU32 brass = IM_COL32(235, 196, 86, 255), arc = IM_COL32(168, 122, 255, 255);
        dl->AddRectFilled(ImVec2(c.x - s * 0.14f, c.y - s * 0.22f), ImVec2(c.x + s * 0.14f, c.y + s * 0.22f), arc, 2.0f);
        dl->AddRectFilled(ImVec2(c.x - s * 0.17f, c.y - s * 0.30f), ImVec2(c.x + s * 0.17f, c.y - s * 0.16f), brass, 2.0f);
        dl->AddRectFilled(ImVec2(c.x - s * 0.17f, c.y + s * 0.16f), ImVec2(c.x + s * 0.17f, c.y + s * 0.30f), brass, 2.0f);
        dl->AddLine(ImVec2(c.x - s * 0.05f, c.y - s * 0.12f), ImVec2(c.x + s * 0.06f, c.y), IM_COL32(255, 255, 255, 240), 2.0f);
        dl->AddLine(ImVec2(c.x + s * 0.06f, c.y), ImVec2(c.x - s * 0.04f, c.y + s * 0.12f), IM_COL32(255, 255, 255, 240), 2.0f);
    }
}

} // namespace

FrankensteinApp::FrankensteinApp() : VulkanExampleBase() {
    title = "Bride of Frankenstein";
    name = "frankenstein";
    apiVersion = VK_API_VERSION_1_0;
    settings.overlay = false;
    settings.vsync = true;
    width = 1280;
    height = 720;
    logic.init(game);
}

FrankensteinApp::~FrankensteinApp() {
    if (device != VK_NULL_HANDLE) vkDeviceWaitIdle(device);
    if (uiInitialized) { ui.freeResources(); uiInitialized = false; }

    destroyOffscreenTargets();
    destroyRenderTarget(shadowRT);
    if (shadowFB != VK_NULL_HANDLE) vkDestroyFramebuffer(device, shadowFB, nullptr);
    for (uint32_t f = 0; f < 6; ++f) {
        if (pointShadowRT.faceFBs[f] != VK_NULL_HANDLE) vkDestroyFramebuffer(device, pointShadowRT.faceFBs[f], nullptr);
        if (pointShadowRT.faceViews[f] != VK_NULL_HANDLE) vkDestroyImageView(device, pointShadowRT.faceViews[f], nullptr);
    }
    if (pointShadowRT.cubeView != VK_NULL_HANDLE) vkDestroyImageView(device, pointShadowRT.cubeView, nullptr);
    if (pointShadowRT.image != VK_NULL_HANDLE) vkDestroyImage(device, pointShadowRT.image, nullptr);
    if (pointShadowRT.memory != VK_NULL_HANDLE) vkFreeMemory(device, pointShadowRT.memory, nullptr);
    destroyRenderTarget(dummyBlackTex);

    auto dRP = [&](VkRenderPass& rp) { if (rp != VK_NULL_HANDLE) { vkDestroyRenderPass(device, rp, nullptr); rp = VK_NULL_HANDLE; } };
    dRP(shadowRenderPass); dRP(pointShadowRenderPass); dRP(prepassRenderPass); dRP(ssaoRenderPass);
    dRP(reflectRenderPass); dRP(hdrRenderPass); dRP(bloomDownRenderPass); dRP(bloomUpRenderPass);

    auto dPipe = [&](VkPipeline& p) { if (p != VK_NULL_HANDLE) { vkDestroyPipeline(device, p, nullptr); p = VK_NULL_HANDLE; } };
    auto dLay  = [&](VkPipelineLayout& l) { if (l != VK_NULL_HANDLE) { vkDestroyPipelineLayout(device, l, nullptr); l = VK_NULL_HANDLE; } };
    dPipe(shadowPipeline); dPipe(pointShadowPipeline); dPipe(prepassPipeline); dPipe(ssaoPipeline); dPipe(ssaoBlurPipeline);
    dPipe(pbrOpaquePipeline); dPipe(pbrAlphaPipeline); dPipe(reflectOpaquePipeline); dPipe(reflectAlphaPipeline);
    dPipe(skyPipeline); dPipe(reflectSkyPipeline); dPipe(volPipeline); dPipe(firePipeline); dPipe(reflectFirePipeline);
    dPipe(particlePipeline); dPipe(lightningPipeline); dPipe(reflectLightningPipeline);
    dPipe(bloomDownPipeline); dPipe(bloomUpPipeline); dPipe(postPipeline);
    dLay(pbrPipeLayout); dLay(pointShadowPipeLayout); dLay(ssaoPipeLayout); dLay(ssaoBlurPipeLayout);
    dLay(skyPipeLayout); dLay(volPipeLayout); dLay(billboardPipeLayout); dLay(bloomPipeLayout); dLay(postPipeLayout);

    if (gameDescPool != VK_NULL_HANDLE) vkDestroyDescriptorPool(device, gameDescPool, nullptr);
    auto dDSL = [&](VkDescriptorSetLayout& l) { if (l != VK_NULL_HANDLE) { vkDestroyDescriptorSetLayout(device, l, nullptr); l = VK_NULL_HANDLE; } };
    dDSL(sceneSetLayout); dDSL(pointFaceSetLayout); dDSL(ssaoSetLayout); dDSL(ssaoBlurSetLayout);
    dDSL(volSetLayout); dDSL(tex1SetLayout); dDSL(postSetLayout);

    for (auto& m : meshes) { m.vertexBuffer.destroy(); m.indexBuffer.destroy(); }
    for (uint32_t i = 0; i < maxConcurrentFrames; ++i) {
        frameUBOs[i].destroy(); reflectUBOs[i].destroy();
        for (uint32_t f = 0; f < 6; ++f) pointFaceUBOs[i][f].destroy();
        fireBuffers[i].destroy(); particleBuffers[i].destroy(); lightningBuffers[i].destroy();
    }
    destroyTextureArray(albedoArray); destroyTextureArray(normalArray); destroyTextureArray(ormArray);
    if (pbrSampler != VK_NULL_HANDLE) vkDestroySampler(device, pbrSampler, nullptr);
    if (shadowSampler != VK_NULL_HANDLE) vkDestroySampler(device, shadowSampler, nullptr);
    if (linearClampSampler != VK_NULL_HANDLE) vkDestroySampler(device, linearClampSampler, nullptr);
}

void FrankensteinApp::autoDetectQuality() {
    std::string gpu = deviceProperties.deviceName;
    for (char& ch : gpu) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    if (deviceProperties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ||
        deviceProperties.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU ||
        gpu.find("kabini") != std::string::npos || gpu.find("hd 8") != std::string::npos ||
        gpu.find("hd 7") != std::string::npos || gpu.find("hd 6") != std::string::npos ||
        gpu.find("hd 4") != std::string::npos || gpu.find("llvmpipe") != std::string::npos ||
        gpu.find("swiftshader") != std::string::npos) quality = fk::QualityLevel::Fast;
    else if (gpu.find("760m") != std::string::npos || gpu.find("750") != std::string::npos ||
             gpu.find("660") != std::string::npos || gpu.find("650") != std::string::npos ||
             gpu.find("gtx 7") != std::string::npos || gpu.find("gtx 6") != std::string::npos ||
             gpu.find("gt ") != std::string::npos) quality = fk::QualityLevel::Balanced;
    else quality = fk::QualityLevel::Ultra;
}

void FrankensteinApp::cycleQuality() {
    quality = static_cast<fk::QualityLevel>((static_cast<int>(quality) + 1) % 3);
    game.toastText = std::string("Graphics Mode: ") + fk::qualityName(quality) + " [F1 to cycle]";
    game.toastTimer = 2.4f;
}

void FrankensteinApp::getEnabledFeatures() {
    if (deviceFeatures.samplerAnisotropy) enabledFeatures.samplerAnisotropy = VK_TRUE;
    if (deviceFeatures.depthBiasClamp) enabledFeatures.depthBiasClamp = VK_TRUE;
}

void FrankensteinApp::transitionImage(
    VkCommandBuffer cmd, VkImage img, VkImageAspectFlags aspect,
    VkImageLayout oldLayout, VkImageLayout newLayout,
    VkPipelineStageFlags srcStage, VkAccessFlags srcAccess,
    VkPipelineStageFlags dstStage, VkAccessFlags dstAccess, uint32_t layerCount)
{
    VkImageMemoryBarrier b{};
    b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.srcAccessMask = srcAccess; b.dstAccessMask = dstAccess;
    b.oldLayout = oldLayout; b.newLayout = newLayout;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img; b.subresourceRange = { aspect, 0, 1, 0, layerCount };
    vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &b);
}

void FrankensteinApp::createImage2D(fk::RenderTarget& rt, uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags usage, VkImageAspectFlags aspect) {
    rt.width = std::max(1u, w); rt.height = std::max(1u, h); rt.format = fmt;
    VkImageCreateInfo ci{}; ci.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ci.imageType = VK_IMAGE_TYPE_2D; ci.format = fmt; ci.extent = { rt.width, rt.height, 1 };
    ci.mipLevels = 1; ci.arrayLayers = 1; ci.samples = VK_SAMPLE_COUNT_1_BIT;
    ci.tiling = VK_IMAGE_TILING_OPTIMAL; ci.usage = usage;
    ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE; ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VK_CHECK_RESULT(vkCreateImage(device, &ci, nullptr, &rt.image));
    VkMemoryRequirements req{}; vkGetImageMemoryRequirements(device, rt.image, &req);
    VkMemoryAllocateInfo mai{}; mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = req.size; mai.memoryTypeIndex = vulkanDevice->getMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VK_CHECK_RESULT(vkAllocateMemory(device, &mai, nullptr, &rt.memory));
    VK_CHECK_RESULT(vkBindImageMemory(device, rt.image, rt.memory, 0));
    VkImageViewCreateInfo vi{}; vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = rt.image; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = fmt;
    vi.subresourceRange = { aspect, 0, 1, 0, 1 };
    VK_CHECK_RESULT(vkCreateImageView(device, &vi, nullptr, &rt.view));
}

void FrankensteinApp::destroyRenderTarget(fk::RenderTarget& rt) {
    if (rt.view != VK_NULL_HANDLE) { vkDestroyImageView(device, rt.view, nullptr); rt.view = VK_NULL_HANDLE; }
    if (rt.image != VK_NULL_HANDLE) { vkDestroyImage(device, rt.image, nullptr); rt.image = VK_NULL_HANDLE; }
    if (rt.memory != VK_NULL_HANDLE) { vkFreeMemory(device, rt.memory, nullptr); rt.memory = VK_NULL_HANDLE; }
}

void FrankensteinApp::createDummyTexture() {
    createImage2D(dummyBlackTex, 1, 1, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    VkCommandBuffer cmd = vulkanDevice->createCommandBuffer(VK_COMMAND_BUFFER_LEVEL_PRIMARY, true);
    transitionImage(cmd, dummyBlackTex.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
    VkClearColorValue zero{}; VkImageSubresourceRange range{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    vkCmdClearColorImage(cmd, dummyBlackTex.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero, 1, &range);
    transitionImage(cmd, dummyBlackTex.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
    vulkanDevice->flushCommandBuffer(cmd, queue, true);
}

void FrankensteinApp::createTextureArray(fk::TextureArrayGPU& tex, const void* data, VkDeviceSize dataSize, uint32_t w, uint32_t h, uint32_t layers, VkFormat fmt) {
    tex.format = fmt;
    vks::Buffer staging;
    VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &staging, dataSize, const_cast<void*>(data)));
    VkImageCreateInfo ci{}; ci.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO; ci.imageType = VK_IMAGE_TYPE_2D; ci.format = fmt;
    ci.extent = { w, h, 1 }; ci.mipLevels = 1; ci.arrayLayers = layers; ci.samples = VK_SAMPLE_COUNT_1_BIT;
    ci.tiling = VK_IMAGE_TILING_OPTIMAL; ci.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE; ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VK_CHECK_RESULT(vkCreateImage(device, &ci, nullptr, &tex.image));
    VkMemoryRequirements req{}; vkGetImageMemoryRequirements(device, tex.image, &req);
    VkMemoryAllocateInfo mai{}; mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = req.size; mai.memoryTypeIndex = vulkanDevice->getMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VK_CHECK_RESULT(vkAllocateMemory(device, &mai, nullptr, &tex.memory));
    VK_CHECK_RESULT(vkBindImageMemory(device, tex.image, tex.memory, 0));
    VkCommandBuffer cmd = vulkanDevice->createCommandBuffer(VK_COMMAND_BUFFER_LEVEL_PRIMARY, true);
    transitionImage(cmd, tex.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, layers);
    std::vector<VkBufferImageCopy> regions(layers);
    VkDeviceSize layerBytes = static_cast<VkDeviceSize>(w) * h * 4;
    for (uint32_t i = 0; i < layers; ++i) {
        regions[i] = {}; regions[i].bufferOffset = layerBytes * i;
        regions[i].imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, i, 1 }; regions[i].imageExtent = { w, h, 1 };
    }
    vkCmdCopyBufferToImage(cmd, staging.buffer, tex.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, static_cast<uint32_t>(regions.size()), regions.data());
    transitionImage(cmd, tex.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT, layers);
    vulkanDevice->flushCommandBuffer(cmd, queue, true);
    staging.destroy();
    VkImageViewCreateInfo vi{}; vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = tex.image; vi.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY; vi.format = fmt;
    vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, layers };
    VK_CHECK_RESULT(vkCreateImageView(device, &vi, nullptr, &tex.view));
}

void FrankensteinApp::destroyTextureArray(fk::TextureArrayGPU& tex) {
    if (tex.view != VK_NULL_HANDLE) { vkDestroyImageView(device, tex.view, nullptr); tex.view = VK_NULL_HANDLE; }
    if (tex.image != VK_NULL_HANDLE) { vkDestroyImage(device, tex.image, nullptr); tex.image = VK_NULL_HANDLE; }
    if (tex.memory != VK_NULL_HANDLE) { vkFreeMemory(device, tex.memory, nullptr); tex.memory = VK_NULL_HANDLE; }
}

void FrankensteinApp::createSamplers() {
    VkSamplerCreateInfo pbrInfo = vks::initializers::samplerCreateInfo();
    pbrInfo.magFilter = VK_FILTER_LINEAR; pbrInfo.minFilter = VK_FILTER_LINEAR; pbrInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    pbrInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT; pbrInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT; pbrInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    pbrInfo.anisotropyEnable = enabledFeatures.samplerAnisotropy;
    pbrInfo.maxAnisotropy = enabledFeatures.samplerAnisotropy ? std::min(8.0f, deviceProperties.limits.maxSamplerAnisotropy) : 1.0f;
    VK_CHECK_RESULT(vkCreateSampler(device, &pbrInfo, nullptr, &pbrSampler));

    VkSamplerCreateInfo shInfo = vks::initializers::samplerCreateInfo();
    shInfo.magFilter = VK_FILTER_LINEAR; shInfo.minFilter = VK_FILTER_LINEAR; shInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    shInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER; shInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER; shInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    shInfo.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE; shInfo.compareEnable = VK_TRUE; shInfo.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    VK_CHECK_RESULT(vkCreateSampler(device, &shInfo, nullptr, &shadowSampler));

    VkSamplerCreateInfo linInfo = vks::initializers::samplerCreateInfo();
    linInfo.magFilter = VK_FILTER_LINEAR; linInfo.minFilter = VK_FILTER_LINEAR; linInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    linInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE; linInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE; linInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VK_CHECK_RESULT(vkCreateSampler(device, &linInfo, nullptr, &linearClampSampler));
}

void FrankensteinApp::uploadProceduralTextures() {
    fk::ProceduralTextureSet set = fk::generateProceduralTextures(512);
    const VkDeviceSize totalBytes = static_cast<VkDeviceSize>(set.width) * set.height * 4 * set.layers;
    createTextureArray(albedoArray, set.albedo.data(), totalBytes, set.width, set.height, set.layers, VK_FORMAT_R8G8B8A8_SRGB);
    createTextureArray(normalArray, set.normal.data(), totalBytes, set.width, set.height, set.layers, VK_FORMAT_R8G8B8A8_UNORM);
    createTextureArray(ormArray,    set.orm.data(),    totalBytes, set.width, set.height, set.layers, VK_FORMAT_R8G8B8A8_UNORM);
}

void FrankensteinApp::uploadProceduralMeshes() {
    fk::ProceduralMeshSet set = fk::generateProceduralMeshes();
    for (uint32_t i = 0; i < fk::MESH_COUNT; ++i) {
        const auto& md = set.meshes[i]; if (md.vertices.empty() || md.indices.empty()) continue;
        VkDeviceSize vSize = md.vertices.size() * sizeof(fk::Vertex), iSize = md.indices.size() * sizeof(uint32_t);
        vks::Buffer vStage, iStage;
        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &vStage, vSize, const_cast<fk::Vertex*>(md.vertices.data())));
        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &iStage, iSize, const_cast<uint32_t*>(md.indices.data())));
        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &meshes[i].vertexBuffer, vSize));
        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &meshes[i].indexBuffer, iSize));
        vulkanDevice->copyBuffer(&vStage, &meshes[i].vertexBuffer, queue); vulkanDevice->copyBuffer(&iStage, &meshes[i].indexBuffer, queue);
        vStage.destroy(); iStage.destroy(); meshes[i].indexCount = static_cast<uint32_t>(md.indices.size());
    }
}

void FrankensteinApp::createDynamicBuffers() {
    for (uint32_t i = 0; i < maxConcurrentFrames; ++i) {
        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &frameUBOs[i], sizeof(fk::FrameUBO)));
        VK_CHECK_RESULT(frameUBOs[i].map());
        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &reflectUBOs[i], sizeof(fk::FrameUBO)));
        VK_CHECK_RESULT(reflectUBOs[i].map());
        for (uint32_t f = 0; f < 6; ++f) {
            VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &pointFaceUBOs[i][f], sizeof(fk::PointFaceUBO)));
            VK_CHECK_RESULT(pointFaceUBOs[i][f].map());
        }
        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &fireBuffers[i], sizeof(fk::FireInstance) * fk::MAX_FIRE_FLAMES));
        VK_CHECK_RESULT(fireBuffers[i].map());
        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &particleBuffers[i], sizeof(fk::ParticleVertex) * fk::MAX_PARTICLES));
        VK_CHECK_RESULT(particleBuffers[i].map());
        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &lightningBuffers[i], sizeof(fk::LightningVertex) * fk::MAX_LIGHTNING_VERTS));
        VK_CHECK_RESULT(lightningBuffers[i].map());
    }
}

void FrankensteinApp::createRenderPasses() {
    auto makeDepthOnlyRP = [&](VkRenderPass& outRP) {
        VkAttachmentDescription att{ 0, VK_FORMAT_D32_SFLOAT, VK_SAMPLE_COUNT_1_BIT, VK_ATTACHMENT_LOAD_OP_CLEAR, VK_ATTACHMENT_STORE_OP_STORE, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL };
        VkAttachmentReference depthRef{ 0, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };
        VkSubpassDescription sub{}; sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS; sub.pDepthStencilAttachment = &depthRef;
        std::array<VkSubpassDependency, 2> deps = {{
            { VK_SUBPASS_EXTERNAL, 0, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, 0 },
            { 0, VK_SUBPASS_EXTERNAL, VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, 0 }
        }};
        VkRenderPassCreateInfo rpci{ VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, nullptr, 0, 1, &att, 1, &sub, 2, deps.data() };
        VK_CHECK_RESULT(vkCreateRenderPass(device, &rpci, nullptr, &outRP));
    };
    makeDepthOnlyRP(shadowRenderPass); makeDepthOnlyRP(pointShadowRenderPass);

    {
        std::array<VkAttachmentDescription, 2> atts = {{
            { 0, VK_FORMAT_R16G16B16A16_SFLOAT, VK_SAMPLE_COUNT_1_BIT, VK_ATTACHMENT_LOAD_OP_CLEAR, VK_ATTACHMENT_STORE_OP_STORE, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { 0, VK_FORMAT_D32_SFLOAT, VK_SAMPLE_COUNT_1_BIT, VK_ATTACHMENT_LOAD_OP_CLEAR, VK_ATTACHMENT_STORE_OP_STORE, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL }
        }};
        VkAttachmentReference cRef{ 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL }, dRef{ 1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };
        VkSubpassDescription sub{}; sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS; sub.colorAttachmentCount = 1; sub.pColorAttachments = &cRef; sub.pDepthStencilAttachment = &dRef;
        std::array<VkSubpassDependency, 2> deps = {{
            { VK_SUBPASS_EXTERNAL, 0, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, 0 },
            { 0, VK_SUBPASS_EXTERNAL, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, 0 }
        }};
        VkRenderPassCreateInfo rpci{ VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, nullptr, 0, 2, atts.data(), 1, &sub, 2, deps.data() };
        VK_CHECK_RESULT(vkCreateRenderPass(device, &rpci, nullptr, &prepassRenderPass));
    }
    auto makeColorOnlyRP = [&](VkRenderPass& outRP, VkFormat fmt, VkAttachmentLoadOp loadOp, VkImageLayout initLayout) {
        VkAttachmentDescription att{ 0, fmt, VK_SAMPLE_COUNT_1_BIT, loadOp, VK_ATTACHMENT_STORE_OP_STORE, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, initLayout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkAttachmentReference cRef{ 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
        VkSubpassDescription sub{}; sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS; sub.colorAttachmentCount = 1; sub.pColorAttachments = &cRef;
        std::array<VkSubpassDependency, 2> deps = {{
            { VK_SUBPASS_EXTERNAL, 0, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | (loadOp == VK_ATTACHMENT_LOAD_OP_LOAD ? VK_ACCESS_COLOR_ATTACHMENT_READ_BIT : 0u), 0 },
            { 0, VK_SUBPASS_EXTERNAL, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, 0 }
        }};
        VkRenderPassCreateInfo rpci{ VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, nullptr, 0, 1, &att, 1, &sub, 2, deps.data() };
        VK_CHECK_RESULT(vkCreateRenderPass(device, &rpci, nullptr, &outRP));
    };
    makeColorOnlyRP(ssaoRenderPass, VK_FORMAT_R8_UNORM, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED);
    makeColorOnlyRP(bloomDownRenderPass, VK_FORMAT_R16G16B16A16_SFLOAT, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED);
    makeColorOnlyRP(bloomUpRenderPass, VK_FORMAT_R16G16B16A16_SFLOAT, VK_ATTACHMENT_LOAD_OP_LOAD, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

    auto makeHDRRP = [&](VkRenderPass& outRP) {
        std::array<VkAttachmentDescription, 2> atts = {{
            { 0, VK_FORMAT_R16G16B16A16_SFLOAT, VK_SAMPLE_COUNT_1_BIT, VK_ATTACHMENT_LOAD_OP_CLEAR, VK_ATTACHMENT_STORE_OP_STORE, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
            { 0, VK_FORMAT_D32_SFLOAT, VK_SAMPLE_COUNT_1_BIT, VK_ATTACHMENT_LOAD_OP_CLEAR, VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL }
        }};
        VkAttachmentReference cRef{ 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL }, dRef{ 1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };
        VkSubpassDescription sub{}; sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS; sub.colorAttachmentCount = 1; sub.pColorAttachments = &cRef; sub.pDepthStencilAttachment = &dRef;
        std::array<VkSubpassDependency, 2> deps = {{
            { VK_SUBPASS_EXTERNAL, 0, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, 0 },
            { 0, VK_SUBPASS_EXTERNAL, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, 0 }
        }};
        VkRenderPassCreateInfo rpci{ VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO, nullptr, 0, 2, atts.data(), 1, &sub, 2, deps.data() };
        VK_CHECK_RESULT(vkCreateRenderPass(device, &rpci, nullptr, &outRP));
    };
    makeHDRRP(reflectRenderPass); makeHDRRP(hdrRenderPass);
}

void FrankensteinApp::createStaticTargets() {
    createImage2D(shadowRT, fk::SHADOW_MAP_SIZE, fk::SHADOW_MAP_SIZE, VK_FORMAT_D32_SFLOAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
    VkFramebufferCreateInfo fbci = vks::initializers::framebufferCreateInfo();
    fbci.renderPass = shadowRenderPass; fbci.attachmentCount = 1; fbci.pAttachments = &shadowRT.view;
    fbci.width = fk::SHADOW_MAP_SIZE; fbci.height = fk::SHADOW_MAP_SIZE; fbci.layers = 1;
    VK_CHECK_RESULT(vkCreateFramebuffer(device, &fbci, nullptr, &shadowFB));

    pointShadowRT.size = fk::POINT_SHADOW_SIZE;
    VkImageCreateInfo ci{}; ci.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO; ci.flags = VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
    ci.imageType = VK_IMAGE_TYPE_2D; ci.format = VK_FORMAT_D32_SFLOAT; ci.extent = { pointShadowRT.size, pointShadowRT.size, 1 };
    ci.mipLevels = 1; ci.arrayLayers = 6; ci.samples = VK_SAMPLE_COUNT_1_BIT; ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    ci.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE; ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VK_CHECK_RESULT(vkCreateImage(device, &ci, nullptr, &pointShadowRT.image));
    VkMemoryRequirements req{}; vkGetImageMemoryRequirements(device, pointShadowRT.image, &req);
    VkMemoryAllocateInfo mai{}; mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = req.size; mai.memoryTypeIndex = vulkanDevice->getMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VK_CHECK_RESULT(vkAllocateMemory(device, &mai, nullptr, &pointShadowRT.memory));
    VK_CHECK_RESULT(vkBindImageMemory(device, pointShadowRT.image, pointShadowRT.memory, 0));

    VkCommandBuffer cmd = vulkanDevice->createCommandBuffer(VK_COMMAND_BUFFER_LEVEL_PRIMARY, true);
    transitionImage(cmd, pointShadowRT.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, 6);
    VkClearDepthStencilValue dClear{ 1.0f, 0 }; VkImageSubresourceRange dRange{ VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 6 };
    vkCmdClearDepthStencilImage(cmd, pointShadowRT.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &dClear, 1, &dRange);
    transitionImage(cmd, pointShadowRT.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT, 6);
    vulkanDevice->flushCommandBuffer(cmd, queue, true);

    VkImageViewCreateInfo cvi{}; cvi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    cvi.image = pointShadowRT.image; cvi.viewType = VK_IMAGE_VIEW_TYPE_CUBE; cvi.format = VK_FORMAT_D32_SFLOAT;
    cvi.subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 6 };
    VK_CHECK_RESULT(vkCreateImageView(device, &cvi, nullptr, &pointShadowRT.cubeView));
    for (uint32_t f = 0; f < 6; ++f) {
        VkImageViewCreateInfo fvi{}; fvi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        fvi.image = pointShadowRT.image; fvi.viewType = VK_IMAGE_VIEW_TYPE_2D; fvi.format = VK_FORMAT_D32_SFLOAT;
        fvi.subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, f, 1 };
        VK_CHECK_RESULT(vkCreateImageView(device, &fvi, nullptr, &pointShadowRT.faceViews[f]));
        VkFramebufferCreateInfo ffb = vks::initializers::framebufferCreateInfo();
        ffb.renderPass = pointShadowRenderPass; ffb.attachmentCount = 1; ffb.pAttachments = &pointShadowRT.faceViews[f];
        ffb.width = pointShadowRT.size; ffb.height = pointShadowRT.size; ffb.layers = 1;
        VK_CHECK_RESULT(vkCreateFramebuffer(device, &ffb, nullptr, &pointShadowRT.faceFBs[f]));
    }
}

void FrankensteinApp::clearOffscreenDefaults() {
    VkCommandBuffer cmd = vulkanDevice->createCommandBuffer(VK_COMMAND_BUFFER_LEVEL_PRIMARY, true);
    VkImageSubresourceRange cRange{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 }, dRange{ VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1 };
    auto clearCol = [&](VkImage img, float r, float g, float b, float a) {
        transitionImage(cmd, img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
        VkClearColorValue v{}; v.float32[0] = r; v.float32[1] = g; v.float32[2] = b; v.float32[3] = a;
        vkCmdClearColorImage(cmd, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &v, 1, &cRange);
        transitionImage(cmd, img, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
    };
    clearCol(prepassNormalRT.image, 0, 0, 1, 1); clearCol(ssaoBlurBRT.image, 1, 1, 1, 1); clearCol(reflectColorRT.image, 0, 0, 0, 1);
    transitionImage(cmd, prepassDepthRT.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
    VkClearDepthStencilValue dv{ 1.0f, 0 };
    vkCmdClearDepthStencilImage(cmd, prepassDepthRT.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &dv, 1, &dRange);
    transitionImage(cmd, prepassDepthRT.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
    vulkanDevice->flushCommandBuffer(cmd, queue, true);
}

void FrankensteinApp::createOffscreenTargets() {
    uint32_t w = std::max(1u, width), h = std::max(1u, height);
    ssaoWidth = std::max(1u, w / 2); ssaoHeight = std::max(1u, h / 2);
    reflectWidth = std::max(1u, w / 2); reflectHeight = std::max(1u, h / 2);
    createImage2D(prepassNormalRT, w, h, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    createImage2D(prepassDepthRT, w, h, VK_FORMAT_D32_SFLOAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
    createImage2D(ssaoRT, ssaoWidth, ssaoHeight, VK_FORMAT_R8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    createImage2D(ssaoBlurART, ssaoWidth, ssaoHeight, VK_FORMAT_R8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    createImage2D(ssaoBlurBRT, ssaoWidth, ssaoHeight, VK_FORMAT_R8_UNORM, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    createImage2D(reflectColorRT, reflectWidth, reflectHeight, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    createImage2D(reflectDepthRT, reflectWidth, reflectHeight, VK_FORMAT_D32_SFLOAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
    createImage2D(hdrColorRT, w, h, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    createImage2D(hdrDepthRT, w, h, VK_FORMAT_D32_SFLOAT, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
    uint32_t mw = std::max(1u, w / 2), mh = std::max(1u, h / 2);
    for (uint32_t m = 0; m < fk::BLOOM_MIP_COUNT; ++m) {
        createImage2D(bloomMips[m], mw, mh, VK_FORMAT_R16G16B16A16_SFLOAT, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
        mw = std::max(1u, mw / 2); mh = std::max(1u, mh / 2);
    }
    clearOffscreenDefaults(); createFramebuffers();
}

void FrankensteinApp::createFramebuffers() {
    auto mk2 = [&](VkRenderPass rp, VkImageView c, VkImageView d, uint32_t w, uint32_t h, VkFramebuffer& out) {
        std::array<VkImageView, 2> atts = { c, d };
        VkFramebufferCreateInfo fb = vks::initializers::framebufferCreateInfo();
        fb.renderPass = rp; fb.attachmentCount = 2; fb.pAttachments = atts.data(); fb.width = w; fb.height = h; fb.layers = 1;
        VK_CHECK_RESULT(vkCreateFramebuffer(device, &fb, nullptr, &out));
    };
    auto mk1 = [&](VkRenderPass rp, VkImageView v, uint32_t w, uint32_t h, VkFramebuffer& out) {
        VkFramebufferCreateInfo fb = vks::initializers::framebufferCreateInfo();
        fb.renderPass = rp; fb.attachmentCount = 1; fb.pAttachments = &v; fb.width = w; fb.height = h; fb.layers = 1;
        VK_CHECK_RESULT(vkCreateFramebuffer(device, &fb, nullptr, &out));
    };
    mk2(prepassRenderPass, prepassNormalRT.view, prepassDepthRT.view, prepassNormalRT.width, prepassNormalRT.height, prepassFB);
    mk1(ssaoRenderPass, ssaoRT.view, ssaoWidth, ssaoHeight, ssaoFB);
    mk1(ssaoRenderPass, ssaoBlurART.view, ssaoWidth, ssaoHeight, ssaoBlurAFB);
    mk1(ssaoRenderPass, ssaoBlurBRT.view, ssaoWidth, ssaoHeight, ssaoBlurBFB);
    mk2(reflectRenderPass, reflectColorRT.view, reflectDepthRT.view, reflectWidth, reflectHeight, reflectFB);
    mk2(hdrRenderPass, hdrColorRT.view, hdrDepthRT.view, hdrColorRT.width, hdrColorRT.height, hdrFB);
    for (uint32_t m = 0; m < fk::BLOOM_MIP_COUNT; ++m) mk1(bloomDownRenderPass, bloomMips[m].view, bloomMips[m].width, bloomMips[m].height, bloomFBs[m]);
}

void FrankensteinApp::destroyOffscreenTargets() {
    auto dFB = [&](VkFramebuffer& fb) { if (fb != VK_NULL_HANDLE) { vkDestroyFramebuffer(device, fb, nullptr); fb = VK_NULL_HANDLE; } };
    dFB(prepassFB); dFB(ssaoFB); dFB(ssaoBlurAFB); dFB(ssaoBlurBFB); dFB(reflectFB); dFB(hdrFB);
    for (uint32_t m = 0; m < fk::BLOOM_MIP_COUNT; ++m) dFB(bloomFBs[m]);
    destroyRenderTarget(prepassNormalRT); destroyRenderTarget(prepassDepthRT);
    destroyRenderTarget(ssaoRT); destroyRenderTarget(ssaoBlurART); destroyRenderTarget(ssaoBlurBRT);
    destroyRenderTarget(reflectColorRT); destroyRenderTarget(reflectDepthRT);
    destroyRenderTarget(hdrColorRT); destroyRenderTarget(hdrDepthRT);
    for (uint32_t m = 0; m < fk::BLOOM_MIP_COUNT; ++m) destroyRenderTarget(bloomMips[m]);
}
void FrankensteinApp::createDescriptors() {
    std::vector<VkDescriptorSetLayoutBinding> sceneB = {
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0),
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 1),
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 2),
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 3),
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 4),
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 5),
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 6),
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 7),
    };
    auto slci = vks::initializers::descriptorSetLayoutCreateInfo(sceneB);
    VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &slci, nullptr, &sceneSetLayout));

    auto pfBind = vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0);
    auto pflci = vks::initializers::descriptorSetLayoutCreateInfo(&pfBind, 1);
    VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &pflci, nullptr, &pointFaceSetLayout));

    std::vector<VkDescriptorSetLayoutBinding> ssaoB = {
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_SHADER_STAGE_FRAGMENT_BIT, 0),
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 1),
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 2),
    };
    auto ssaoLci = vks::initializers::descriptorSetLayoutCreateInfo(ssaoB);
    VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &ssaoLci, nullptr, &ssaoSetLayout));

    std::vector<VkDescriptorSetLayoutBinding> blurB = {
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 0),
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 1),
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 2),
    };
    auto blurLci = vks::initializers::descriptorSetLayoutCreateInfo(blurB);
    VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &blurLci, nullptr, &ssaoBlurSetLayout));

    std::vector<VkDescriptorSetLayoutBinding> volB = {
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0),
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 1),
    };
    auto volLci = vks::initializers::descriptorSetLayoutCreateInfo(volB);
    VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &volLci, nullptr, &volSetLayout));

    auto tex1Bind = vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 0);
    auto t1Lci = vks::initializers::descriptorSetLayoutCreateInfo(&tex1Bind, 1);
    VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &t1Lci, nullptr, &tex1SetLayout));

    std::vector<VkDescriptorSetLayoutBinding> postB = {
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 0),
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 1),
    };
    auto postLci = vks::initializers::descriptorSetLayoutCreateInfo(postB);
    VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &postLci, nullptr, &postSetLayout));

    std::vector<VkDescriptorPoolSize> poolSizes = {
        vks::initializers::descriptorPoolSize(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, maxConcurrentFrames * 12 + 8),
        vks::initializers::descriptorPoolSize(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, maxConcurrentFrames * 20 + 32),
    };
    auto dpci = vks::initializers::descriptorPoolCreateInfo(poolSizes, maxConcurrentFrames * 10 + 16);
    VK_CHECK_RESULT(vkCreateDescriptorPool(device, &dpci, nullptr, &gameDescPool));

    for (uint32_t i = 0; i < maxConcurrentFrames; ++i) {
        auto sAi = vks::initializers::descriptorSetAllocateInfo(gameDescPool, &sceneSetLayout, 1);
        VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &sAi, &sceneDescSets[i]));
        VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &sAi, &reflectDescSets[i]));
        for (uint32_t f = 0; f < 6; ++f) {
            auto pAi = vks::initializers::descriptorSetAllocateInfo(gameDescPool, &pointFaceSetLayout, 1);
            VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &pAi, &pointFaceDescSets[i][f]));
            VkDescriptorBufferInfo pbInfo{ pointFaceUBOs[i][f].buffer, 0, sizeof(fk::PointFaceUBO) };
            auto pw = vks::initializers::writeDescriptorSet(pointFaceDescSets[i][f], VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 0, &pbInfo);
            vkUpdateDescriptorSets(device, 1, &pw, 0, nullptr);
        }
        auto ssAi = vks::initializers::descriptorSetAllocateInfo(gameDescPool, &ssaoSetLayout, 1);
        VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &ssAi, &ssaoDescSets[i]));
        auto vAi = vks::initializers::descriptorSetAllocateInfo(gameDescPool, &volSetLayout, 1);
        VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &vAi, &volDescSets[i]));
    }
    auto blAi = vks::initializers::descriptorSetAllocateInfo(gameDescPool, &ssaoBlurSetLayout, 1);
    VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &blAi, &ssaoBlurADescSet));
    VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &blAi, &ssaoBlurBDescSet));
    auto t1Ai = vks::initializers::descriptorSetAllocateInfo(gameDescPool, &tex1SetLayout, 1);
    VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &t1Ai, &bloomSrcHDRSet));
    for (uint32_t m = 0; m < fk::BLOOM_MIP_COUNT; ++m) VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &t1Ai, &bloomMipSets[m]));
    auto poAi = vks::initializers::descriptorSetAllocateInfo(gameDescPool, &postSetLayout, 1);
    VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &poAi, &postDescSet));
    updateOffscreenDescriptors();
}

void FrankensteinApp::updateOffscreenDescriptors() {
    VkDescriptorImageInfo albInfo{ pbrSampler, albedoArray.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo nrmInfo{ pbrSampler, normalArray.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo ormInfo{ pbrSampler, ormArray.view,    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo shInfo{ shadowSampler, shadowRT.view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo pshInfo{ linearClampSampler, pointShadowRT.cubeView, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo ssaoOutInfo{ linearClampSampler, ssaoBlurBRT.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo reflInfo{ linearClampSampler, reflectColorRT.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo dummyInfo{ linearClampSampler, dummyBlackTex.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo preDInfo{ linearClampSampler, prepassDepthRT.view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo preNInfo{ linearClampSampler, prepassNormalRT.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo ssaoRawInfo{ linearClampSampler, ssaoRT.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo ssaoAInfo{ linearClampSampler, ssaoBlurART.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo hdrInfo{ linearClampSampler, hdrColorRT.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo bloom0Info{ linearClampSampler, bloomMips[0].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };

    std::vector<VkWriteDescriptorSet> writes;
    for (uint32_t i = 0; i < maxConcurrentFrames; ++i) {
        VkDescriptorBufferInfo fBuf{ frameUBOs[i].buffer, 0, sizeof(fk::FrameUBO) };
        VkDescriptorBufferInfo rBuf{ reflectUBOs[i].buffer, 0, sizeof(fk::FrameUBO) };
        writes.push_back(vks::initializers::writeDescriptorSet(sceneDescSets[i], VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 0, &fBuf));
        writes.push_back(vks::initializers::writeDescriptorSet(sceneDescSets[i], VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, &albInfo));
        writes.push_back(vks::initializers::writeDescriptorSet(sceneDescSets[i], VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2, &nrmInfo));
        writes.push_back(vks::initializers::writeDescriptorSet(sceneDescSets[i], VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 3, &ormInfo));
        writes.push_back(vks::initializers::writeDescriptorSet(sceneDescSets[i], VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4, &shInfo));
        writes.push_back(vks::initializers::writeDescriptorSet(sceneDescSets[i], VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 5, &pshInfo));
        writes.push_back(vks::initializers::writeDescriptorSet(sceneDescSets[i], VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 6, &ssaoOutInfo));
        writes.push_back(vks::initializers::writeDescriptorSet(sceneDescSets[i], VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 7, &reflInfo));

        writes.push_back(vks::initializers::writeDescriptorSet(reflectDescSets[i], VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 0, &rBuf));
        writes.push_back(vks::initializers::writeDescriptorSet(reflectDescSets[i], VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, &albInfo));
        writes.push_back(vks::initializers::writeDescriptorSet(reflectDescSets[i], VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2, &nrmInfo));
        writes.push_back(vks::initializers::writeDescriptorSet(reflectDescSets[i], VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 3, &ormInfo));
        writes.push_back(vks::initializers::writeDescriptorSet(reflectDescSets[i], VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4, &shInfo));
        writes.push_back(vks::initializers::writeDescriptorSet(reflectDescSets[i], VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 5, &pshInfo));
        writes.push_back(vks::initializers::writeDescriptorSet(reflectDescSets[i], VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 6, &ssaoOutInfo));
        writes.push_back(vks::initializers::writeDescriptorSet(reflectDescSets[i], VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 7, &dummyInfo));

        writes.push_back(vks::initializers::writeDescriptorSet(ssaoDescSets[i], VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 0, &fBuf));
        writes.push_back(vks::initializers::writeDescriptorSet(ssaoDescSets[i], VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, &preDInfo));
        writes.push_back(vks::initializers::writeDescriptorSet(ssaoDescSets[i], VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2, &preNInfo));
        writes.push_back(vks::initializers::writeDescriptorSet(volDescSets[i], VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 0, &fBuf));
        writes.push_back(vks::initializers::writeDescriptorSet(volDescSets[i], VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, &preDInfo));
    }
    writes.push_back(vks::initializers::writeDescriptorSet(ssaoBlurADescSet, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 0, &ssaoRawInfo));
    writes.push_back(vks::initializers::writeDescriptorSet(ssaoBlurADescSet, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, &preDInfo));
    writes.push_back(vks::initializers::writeDescriptorSet(ssaoBlurADescSet, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2, &preNInfo));
    writes.push_back(vks::initializers::writeDescriptorSet(ssaoBlurBDescSet, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 0, &ssaoAInfo));
    writes.push_back(vks::initializers::writeDescriptorSet(ssaoBlurBDescSet, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, &preDInfo));
    writes.push_back(vks::initializers::writeDescriptorSet(ssaoBlurBDescSet, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2, &preNInfo));
    writes.push_back(vks::initializers::writeDescriptorSet(bloomSrcHDRSet, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 0, &hdrInfo));
    std::array<VkDescriptorImageInfo, fk::BLOOM_MIP_COUNT> mipInfos{};
    for (uint32_t m = 0; m < fk::BLOOM_MIP_COUNT; ++m) {
        mipInfos[m] = { linearClampSampler, bloomMips[m].view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        writes.push_back(vks::initializers::writeDescriptorSet(bloomMipSets[m], VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 0, &mipInfos[m]));
    }
    writes.push_back(vks::initializers::writeDescriptorSet(postDescSet, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 0, &hdrInfo));
    writes.push_back(vks::initializers::writeDescriptorSet(postDescSet, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, &bloom0Info));
    vkUpdateDescriptorSets(device, static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
}

VkPipelineShaderStageCreateInfo FrankensteinApp::loadGameShader(const std::string& filename, VkShaderStageFlagBits stage) {
    return loadShader("shaders/spv/" + filename, stage);
}

void FrankensteinApp::createPipelines() {
    std::vector<VkDynamicState> dynStates = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    auto dynState = vks::initializers::pipelineDynamicStateCreateInfo(dynStates);
    auto vpState = vks::initializers::pipelineViewportStateCreateInfo(1, 1);
    auto msState = vks::initializers::pipelineMultisampleStateCreateInfo(VK_SAMPLE_COUNT_1_BIT);
    auto triIA = vks::initializers::pipelineInputAssemblyStateCreateInfo(VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST, 0, VK_FALSE);
    auto lineIA = vks::initializers::pipelineInputAssemblyStateCreateInfo(VK_PRIMITIVE_TOPOLOGY_LINE_LIST, 0, VK_FALSE);
    auto noBlendAtt = vks::initializers::pipelineColorBlendAttachmentState(0xF, VK_FALSE);
    auto noBlend = vks::initializers::pipelineColorBlendStateCreateInfo(1, &noBlendAtt);

    VkPipelineColorBlendAttachmentState alphaAtt{ VK_TRUE, VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, VK_BLEND_OP_ADD, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA, VK_BLEND_OP_ADD, 0xF };
    VkPipelineColorBlendAttachmentState addAtt{ VK_TRUE, VK_BLEND_FACTOR_SRC_ALPHA, VK_BLEND_FACTOR_ONE, VK_BLEND_OP_ADD, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ONE, VK_BLEND_OP_ADD, 0xF };
    VkPipelineColorBlendAttachmentState pureAddAtt{ VK_TRUE, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ONE, VK_BLEND_OP_ADD, VK_BLEND_FACTOR_ONE, VK_BLEND_FACTOR_ONE, VK_BLEND_OP_ADD, 0xF };
    auto alphaBlend = vks::initializers::pipelineColorBlendStateCreateInfo(1, &alphaAtt);
    auto addBlend = vks::initializers::pipelineColorBlendStateCreateInfo(1, &addAtt);
    auto pureAddBlend = vks::initializers::pipelineColorBlendStateCreateInfo(1, &pureAddAtt);

    std::vector<VkVertexInputBindingDescription> meshBind = { vks::initializers::vertexInputBindingDescription(0, sizeof(fk::Vertex), VK_VERTEX_INPUT_RATE_VERTEX) };
    std::vector<VkVertexInputAttributeDescription> meshAttr = {
        vks::initializers::vertexInputAttributeDescription(0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(fk::Vertex, pos)),
        vks::initializers::vertexInputAttributeDescription(0, 1, VK_FORMAT_R32G32B32_SFLOAT, offsetof(fk::Vertex, normal)),
        vks::initializers::vertexInputAttributeDescription(0, 2, VK_FORMAT_R32G32_SFLOAT, offsetof(fk::Vertex, uv)),
        vks::initializers::vertexInputAttributeDescription(0, 3, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(fk::Vertex, tangent)),
    };
    auto meshVI = vks::initializers::pipelineVertexInputStateCreateInfo(meshBind, meshAttr);
    auto emptyVI = vks::initializers::pipelineVertexInputStateCreateInfo();
    auto rastNone = vks::initializers::pipelineRasterizationStateCreateInfo(VK_POLYGON_MODE_FILL, VK_CULL_MODE_NONE, VK_FRONT_FACE_CLOCKWISE);

    {
        auto pc = vks::initializers::pushConstantRange(VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, sizeof(fk::ObjectPushConstants), 0);
        auto lci = vks::initializers::pipelineLayoutCreateInfo(&sceneSetLayout, 1);
        lci.pushConstantRangeCount = 1; lci.pPushConstantRanges = &pc;
        VK_CHECK_RESULT(vkCreatePipelineLayout(device, &lci, nullptr, &pbrPipeLayout));
    }
    {
        std::array<VkPipelineShaderStageCreateInfo, 2> st = { loadGameShader("shadow.vert.spv", VK_SHADER_STAGE_VERTEX_BIT), loadGameShader("shadow.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT) };
        auto rast = rastNone; rast.depthBiasEnable = VK_TRUE;
        auto ds = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_TRUE, VK_COMPARE_OP_LESS_OR_EQUAL);
        auto emptyCB = vks::initializers::pipelineColorBlendStateCreateInfo(0, nullptr);
        std::vector<VkDynamicState> shDyn = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_DEPTH_BIAS };
        auto shDynState = vks::initializers::pipelineDynamicStateCreateInfo(shDyn);
        auto pci = vks::initializers::pipelineCreateInfo(pbrPipeLayout, shadowRenderPass);
        pci.stageCount = 2; pci.pStages = st.data(); pci.pVertexInputState = &meshVI; pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rast; pci.pMultisampleState = &msState;
        pci.pDepthStencilState = &ds; pci.pColorBlendState = &emptyCB; pci.pDynamicState = &shDynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &shadowPipeline));
    }
    {
        auto pc = vks::initializers::pushConstantRange(VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, sizeof(fk::ObjectPushConstants), 0);
        auto lci = vks::initializers::pipelineLayoutCreateInfo(&pointFaceSetLayout, 1);
        lci.pushConstantRangeCount = 1; lci.pPushConstantRanges = &pc;
        VK_CHECK_RESULT(vkCreatePipelineLayout(device, &lci, nullptr, &pointShadowPipeLayout));
        std::array<VkPipelineShaderStageCreateInfo, 2> st = { loadGameShader("point_shadow.vert.spv", VK_SHADER_STAGE_VERTEX_BIT), loadGameShader("point_shadow.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT) };
        auto ds = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_TRUE, VK_COMPARE_OP_LESS_OR_EQUAL);
        auto emptyCB = vks::initializers::pipelineColorBlendStateCreateInfo(0, nullptr);
        auto pci = vks::initializers::pipelineCreateInfo(pointShadowPipeLayout, pointShadowRenderPass);
        pci.stageCount = 2; pci.pStages = st.data(); pci.pVertexInputState = &meshVI; pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rastNone; pci.pMultisampleState = &msState;
        pci.pDepthStencilState = &ds; pci.pColorBlendState = &emptyCB; pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &pointShadowPipeline));
    }
    {
        std::array<VkPipelineShaderStageCreateInfo, 2> st = { loadGameShader("prepass.vert.spv", VK_SHADER_STAGE_VERTEX_BIT), loadGameShader("prepass.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT) };
        auto ds = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_TRUE, VK_COMPARE_OP_LESS_OR_EQUAL);
        auto pci = vks::initializers::pipelineCreateInfo(pbrPipeLayout, prepassRenderPass);
        pci.stageCount = 2; pci.pStages = st.data(); pci.pVertexInputState = &meshVI; pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rastNone; pci.pMultisampleState = &msState;
        pci.pDepthStencilState = &ds; pci.pColorBlendState = &noBlend; pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &prepassPipeline));
    }
    {
        auto lci = vks::initializers::pipelineLayoutCreateInfo(&ssaoSetLayout, 1);
        VK_CHECK_RESULT(vkCreatePipelineLayout(device, &lci, nullptr, &ssaoPipeLayout));
        std::array<VkPipelineShaderStageCreateInfo, 2> st = { loadGameShader("bloom_bright.vert.spv", VK_SHADER_STAGE_VERTEX_BIT), loadGameShader("ssao.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT) };
        auto ds = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_FALSE, VK_FALSE, VK_COMPARE_OP_ALWAYS);
        auto pci = vks::initializers::pipelineCreateInfo(ssaoPipeLayout, ssaoRenderPass);
        pci.stageCount = 2; pci.pStages = st.data(); pci.pVertexInputState = &emptyVI; pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rastNone; pci.pMultisampleState = &msState;
        pci.pDepthStencilState = &ds; pci.pColorBlendState = &noBlend; pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &ssaoPipeline));
    }
    {
        auto pc = vks::initializers::pushConstantRange(VK_SHADER_STAGE_FRAGMENT_BIT, sizeof(fk::BlurPushConstants), 0);
        auto lci = vks::initializers::pipelineLayoutCreateInfo(&ssaoBlurSetLayout, 1);
        lci.pushConstantRangeCount = 1; lci.pPushConstantRanges = &pc;
        VK_CHECK_RESULT(vkCreatePipelineLayout(device, &lci, nullptr, &ssaoBlurPipeLayout));
        std::array<VkPipelineShaderStageCreateInfo, 2> st = { loadGameShader("bloom_bright.vert.spv", VK_SHADER_STAGE_VERTEX_BIT), loadGameShader("ssao_blur.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT) };
        auto ds = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_FALSE, VK_FALSE, VK_COMPARE_OP_ALWAYS);
        auto pci = vks::initializers::pipelineCreateInfo(ssaoBlurPipeLayout, ssaoRenderPass);
        pci.stageCount = 2; pci.pStages = st.data(); pci.pVertexInputState = &emptyVI; pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rastNone; pci.pMultisampleState = &msState;
        pci.pDepthStencilState = &ds; pci.pColorBlendState = &noBlend; pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &ssaoBlurPipeline));
    }
    {
        std::array<VkPipelineShaderStageCreateInfo, 2> st = { loadGameShader("pbr.vert.spv", VK_SHADER_STAGE_VERTEX_BIT), loadGameShader("pbr.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT) };
        auto dsO = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_TRUE, VK_COMPARE_OP_LESS_OR_EQUAL);
        auto dsA = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_FALSE, VK_COMPARE_OP_LESS_OR_EQUAL);
        auto pci = vks::initializers::pipelineCreateInfo(pbrPipeLayout, hdrRenderPass);
        pci.stageCount = 2; pci.pStages = st.data(); pci.pVertexInputState = &meshVI; pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rastNone; pci.pMultisampleState = &msState;
        pci.pDepthStencilState = &dsO; pci.pColorBlendState = &noBlend; pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &pbrOpaquePipeline));
        pci.pDepthStencilState = &dsA; pci.pColorBlendState = &alphaBlend;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &pbrAlphaPipeline));
        pci.renderPass = reflectRenderPass; pci.pDepthStencilState = &dsO; pci.pColorBlendState = &noBlend;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &reflectOpaquePipeline));
        pci.pDepthStencilState = &dsA; pci.pColorBlendState = &alphaBlend;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &reflectAlphaPipeline));
    }
    {
        auto pc = vks::initializers::pushConstantRange(VK_SHADER_STAGE_FRAGMENT_BIT, sizeof(fk::SkyPushConstants), 0);
        auto lci = vks::initializers::pipelineLayoutCreateInfo(0u);
        lci.pushConstantRangeCount = 1; lci.pPushConstantRanges = &pc;
        VK_CHECK_RESULT(vkCreatePipelineLayout(device, &lci, nullptr, &skyPipeLayout));
        std::array<VkPipelineShaderStageCreateInfo, 2> st = { loadGameShader("sky.vert.spv", VK_SHADER_STAGE_VERTEX_BIT), loadGameShader("sky.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT) };
        auto ds = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_FALSE, VK_FALSE, VK_COMPARE_OP_ALWAYS);
        auto pci = vks::initializers::pipelineCreateInfo(skyPipeLayout, hdrRenderPass);
        pci.stageCount = 2; pci.pStages = st.data(); pci.pVertexInputState = &emptyVI; pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rastNone; pci.pMultisampleState = &msState;
        pci.pDepthStencilState = &ds; pci.pColorBlendState = &noBlend; pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &skyPipeline));
        pci.renderPass = reflectRenderPass;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &reflectSkyPipeline));
    }
    {
        auto pc = vks::initializers::pushConstantRange(VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, sizeof(fk::VolumetricPushConstants), 0);
        auto lci = vks::initializers::pipelineLayoutCreateInfo(&volSetLayout, 1);
        lci.pushConstantRangeCount = 1; lci.pPushConstantRanges = &pc;
        VK_CHECK_RESULT(vkCreatePipelineLayout(device, &lci, nullptr, &volPipeLayout));
        std::array<VkPipelineShaderStageCreateInfo, 2> st = { loadGameShader("volumetric.vert.spv", VK_SHADER_STAGE_VERTEX_BIT), loadGameShader("volumetric.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT) };
        auto ds = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_FALSE, VK_COMPARE_OP_LESS_OR_EQUAL);
        auto pci = vks::initializers::pipelineCreateInfo(volPipeLayout, hdrRenderPass);
        pci.stageCount = 2; pci.pStages = st.data(); pci.pVertexInputState = &emptyVI; pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rastNone; pci.pMultisampleState = &msState;
        pci.pDepthStencilState = &ds; pci.pColorBlendState = &addBlend; pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &volPipeline));
    }
    {
        std::vector<VkVertexInputBindingDescription> bind = { vks::initializers::vertexInputBindingDescription(0, sizeof(fk::FireInstance), VK_VERTEX_INPUT_RATE_INSTANCE) };
        std::vector<VkVertexInputAttributeDescription> attr = {
            vks::initializers::vertexInputAttributeDescription(0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(fk::FireInstance, pos)),
            vks::initializers::vertexInputAttributeDescription(0, 1, VK_FORMAT_R32_SFLOAT, offsetof(fk::FireInstance, width)),
            vks::initializers::vertexInputAttributeDescription(0, 2, VK_FORMAT_R32_SFLOAT, offsetof(fk::FireInstance, height)),
            vks::initializers::vertexInputAttributeDescription(0, 3, VK_FORMAT_R32_SFLOAT, offsetof(fk::FireInstance, seed)),
            vks::initializers::vertexInputAttributeDescription(0, 4, VK_FORMAT_R32_SFLOAT, offsetof(fk::FireInstance, intensity)),
            vks::initializers::vertexInputAttributeDescription(0, 5, VK_FORMAT_R32_SFLOAT, offsetof(fk::FireInstance, smokeAmt)),
        };
        auto vi = vks::initializers::pipelineVertexInputStateCreateInfo(bind, attr);
        std::array<VkPipelineShaderStageCreateInfo, 2> st = { loadGameShader("fire.vert.spv", VK_SHADER_STAGE_VERTEX_BIT), loadGameShader("fire.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT) };
        auto ds = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_FALSE, VK_COMPARE_OP_LESS_OR_EQUAL);
        auto pci = vks::initializers::pipelineCreateInfo(pbrPipeLayout, hdrRenderPass);
        pci.stageCount = 2; pci.pStages = st.data(); pci.pVertexInputState = &vi; pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rastNone; pci.pMultisampleState = &msState;
        pci.pDepthStencilState = &ds; pci.pColorBlendState = &addBlend; pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &firePipeline));
        pci.renderPass = reflectRenderPass;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &reflectFirePipeline));
    }
    {
        auto pc = vks::initializers::pushConstantRange(VK_SHADER_STAGE_VERTEX_BIT, sizeof(fk::BillboardsPushConstants), 0);
        auto lci = vks::initializers::pipelineLayoutCreateInfo(0u);
        lci.pushConstantRangeCount = 1; lci.pPushConstantRanges = &pc;
        VK_CHECK_RESULT(vkCreatePipelineLayout(device, &lci, nullptr, &billboardPipeLayout));
    }
    {
        std::vector<VkVertexInputBindingDescription> bind = { vks::initializers::vertexInputBindingDescription(0, sizeof(fk::ParticleVertex), VK_VERTEX_INPUT_RATE_INSTANCE) };
        std::vector<VkVertexInputAttributeDescription> attr = {
            vks::initializers::vertexInputAttributeDescription(0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(fk::ParticleVertex, pos)),
            vks::initializers::vertexInputAttributeDescription(0, 1, VK_FORMAT_R32_SFLOAT, offsetof(fk::ParticleVertex, size)),
            vks::initializers::vertexInputAttributeDescription(0, 2, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(fk::ParticleVertex, color)),
            vks::initializers::vertexInputAttributeDescription(0, 3, VK_FORMAT_R32_UINT, offsetof(fk::ParticleVertex, kind)),
        };
        auto vi = vks::initializers::pipelineVertexInputStateCreateInfo(bind, attr);
        std::array<VkPipelineShaderStageCreateInfo, 2> st = { loadGameShader("particle.vert.spv", VK_SHADER_STAGE_VERTEX_BIT), loadGameShader("particle.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT) };
        auto ds = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_FALSE, VK_COMPARE_OP_LESS_OR_EQUAL);
        auto pci = vks::initializers::pipelineCreateInfo(billboardPipeLayout, hdrRenderPass);
        pci.stageCount = 2; pci.pStages = st.data(); pci.pVertexInputState = &vi; pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rastNone; pci.pMultisampleState = &msState;
        pci.pDepthStencilState = &ds; pci.pColorBlendState = &alphaBlend; pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &particlePipeline));
    }
    {
        std::vector<VkVertexInputBindingDescription> bind = { vks::initializers::vertexInputBindingDescription(0, sizeof(fk::LightningVertex), VK_VERTEX_INPUT_RATE_VERTEX) };
        std::vector<VkVertexInputAttributeDescription> attr = {
            vks::initializers::vertexInputAttributeDescription(0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(fk::LightningVertex, pos)),
            vks::initializers::vertexInputAttributeDescription(0, 1, VK_FORMAT_R32_SFLOAT, offsetof(fk::LightningVertex, alpha)),
            vks::initializers::vertexInputAttributeDescription(0, 2, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(fk::LightningVertex, color)),
        };
        auto vi = vks::initializers::pipelineVertexInputStateCreateInfo(bind, attr);
        std::array<VkPipelineShaderStageCreateInfo, 2> st = { loadGameShader("lightning.vert.spv", VK_SHADER_STAGE_VERTEX_BIT), loadGameShader("lightning.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT) };
        auto ds = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_FALSE, VK_COMPARE_OP_LESS_OR_EQUAL);
        auto pci = vks::initializers::pipelineCreateInfo(billboardPipeLayout, hdrRenderPass);
        pci.stageCount = 2; pci.pStages = st.data(); pci.pVertexInputState = &vi; pci.pInputAssemblyState = &lineIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rastNone; pci.pMultisampleState = &msState;
        pci.pDepthStencilState = &ds; pci.pColorBlendState = &addBlend; pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &lightningPipeline));
        pci.renderPass = reflectRenderPass;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &reflectLightningPipeline));
    }
    {
        auto pc = vks::initializers::pushConstantRange(VK_SHADER_STAGE_FRAGMENT_BIT, sizeof(fk::BloomPushConstants), 0);
        auto lci = vks::initializers::pipelineLayoutCreateInfo(&tex1SetLayout, 1);
        lci.pushConstantRangeCount = 1; lci.pPushConstantRanges = &pc;
        VK_CHECK_RESULT(vkCreatePipelineLayout(device, &lci, nullptr, &bloomPipeLayout));
        auto ds = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_FALSE, VK_FALSE, VK_COMPARE_OP_ALWAYS);
        std::array<VkPipelineShaderStageCreateInfo, 2> stD = { loadGameShader("bloom_bright.vert.spv", VK_SHADER_STAGE_VERTEX_BIT), loadGameShader("bloom_down.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT) };
        auto pci = vks::initializers::pipelineCreateInfo(bloomPipeLayout, bloomDownRenderPass);
        pci.stageCount = 2; pci.pStages = stD.data(); pci.pVertexInputState = &emptyVI; pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rastNone; pci.pMultisampleState = &msState;
        pci.pDepthStencilState = &ds; pci.pColorBlendState = &noBlend; pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &bloomDownPipeline));
        std::array<VkPipelineShaderStageCreateInfo, 2> stU = { loadGameShader("bloom_bright.vert.spv", VK_SHADER_STAGE_VERTEX_BIT), loadGameShader("bloom_up.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT) };
        pci.pStages = stU.data(); pci.renderPass = bloomUpRenderPass; pci.pColorBlendState = &pureAddBlend;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &bloomUpPipeline));
    }
    {
        auto pc = vks::initializers::pushConstantRange(VK_SHADER_STAGE_FRAGMENT_BIT, sizeof(fk::PostPushConstants), 0);
        auto lci = vks::initializers::pipelineLayoutCreateInfo(&postSetLayout, 1);
        lci.pushConstantRangeCount = 1; lci.pPushConstantRanges = &pc;
        VK_CHECK_RESULT(vkCreatePipelineLayout(device, &lci, nullptr, &postPipeLayout));
        std::array<VkPipelineShaderStageCreateInfo, 2> st = { loadGameShader("post.vert.spv", VK_SHADER_STAGE_VERTEX_BIT), loadGameShader("post.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT) };
        auto ds = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_FALSE, VK_FALSE, VK_COMPARE_OP_ALWAYS);
        auto pci = vks::initializers::pipelineCreateInfo(postPipeLayout, renderPass);
        pci.stageCount = 2; pci.pStages = st.data(); pci.pVertexInputState = &emptyVI; pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rastNone; pci.pMultisampleState = &msState;
        pci.pDepthStencilState = &ds; pci.pColorBlendState = &noBlend; pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &postPipeline));
    }
}

void FrankensteinApp::initGameUI() {
    ui.maxConcurrentFrames = maxConcurrentFrames; ui.device = vulkanDevice; ui.queue = queue;
    ui.renderPass = renderPass; ui.colorFormat = swapChain.colorFormat; ui.depthFormat = depthFormat;
    ui.shaders = { loadGameShader("uioverlay.vert.spv", VK_SHADER_STAGE_VERTEX_BIT), loadGameShader("uioverlay.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT) };
    ui.prepare(); ui.visible = true; uiInitialized = true;
    ImGuiStyle& st = ImGui::GetStyle();
    st.WindowRounding = 5.0f; st.FrameRounding = 4.0f; st.WindowBorderSize = 1.0f;
    st.Colors[ImGuiCol_WindowBg]      = ImVec4(0.032f, 0.030f, 0.052f, 0.88f);
    st.Colors[ImGuiCol_Border]        = ImVec4(0.68f, 0.54f, 0.30f, 0.70f);
    st.Colors[ImGuiCol_Text]          = ImVec4(0.96f, 0.93f, 0.86f, 1.0f);
    st.Colors[ImGuiCol_Button]        = ImVec4(0.24f, 0.16f, 0.30f, 0.92f);
    st.Colors[ImGuiCol_ButtonHovered] = ImVec4(0.45f, 0.30f, 0.55f, 0.96f);
    st.Colors[ImGuiCol_ButtonActive]  = ImVec4(0.60f, 0.40f, 0.72f, 1.0f);
}

void FrankensteinApp::prepare() {
    VulkanExampleBase::prepare();
    autoDetectQuality();
    createSamplers(); createDummyTexture(); uploadProceduralTextures(); uploadProceduralMeshes();
    createDynamicBuffers(); createRenderPasses(); createStaticTargets(); createOffscreenTargets();
    createDescriptors(); createPipelines(); initGameUI();
    prepared = true;
}

void FrankensteinApp::windowResized() {
    if (!prepared || width == 0 || height == 0) return;
    vkDeviceWaitIdle(device); destroyOffscreenTargets(); createOffscreenTargets(); updateOffscreenDescriptors();
}

void FrankensteinApp::keyPressed(uint32_t keyCode) {
    if (keyCode == KEY_E) pendingInput.interactPressed = true;
    if (keyCode == FK_KEY_V) { pendingInput.jumpPressed = true; pendingInput.startPressed = true; }
    if (keyCode == FK_KEY_TAB || keyCode == KEY_Q) pendingInput.cyclePressed = true;
    if (keyCode == KEY_ENTER) pendingInput.startPressed = true;
    if (keyCode == KEY_ESCAPE || keyCode == KEY_P) pendingInput.pausePressed = true;
    if (keyCode == KEY_R) pendingInput.restartPressed = true;
    if (keyCode == FK_KEY_F1) cycleQuality();
    if (keyCode == FK_KEY_F2) pendingInput.debugWarpPressed = true;
}

void FrankensteinApp::gatherInput(fk::InputState& in) {
    in = pendingInput; pendingInput = {};
    in.up = isKeyDown(KEY_W) || isKeyDown(KEY_UP); in.down = isKeyDown(KEY_S) || isKeyDown(KEY_DOWN);
    in.left = isKeyDown(KEY_A) || isKeyDown(KEY_LEFT); in.right = isKeyDown(KEY_D) || isKeyDown(KEY_RIGHT);
}

void FrankensteinApp::updateFrameUBO(uint32_t frameIdx) {
    const fk::RoomData& r = logic.activeRoom(game);
    float wF = static_cast<float>(std::max(1u, width)), hF = static_cast<float>(std::max(1u, height));
    float aspect = wF / hF;

    glm::vec3 shake(0.0f);
    if (game.cameraShakeTimer > 0.0f) {
        float fade = std::min(1.0f, game.cameraShakeTimer * 6.0f);
        shake.x = std::sin(game.totalTime * 68.0f) * game.cameraShakeAmp * fade;
        shake.z = std::cos(game.totalTime * 79.0f) * game.cameraShakeAmp * fade;
    }

    // Center dramatically on Frankie's operating slab during the 7-second Victory cutscene!
    glm::vec3 baseTarget(0.0f, 0.85f, -0.25f);
    if (game.phase == fk::GamePhase::Victory && r.hasFrankieSlab) {
        baseTarget = glm::mix(baseTarget, r.slabPos + glm::vec3(0.0f, 1.35f, 0.0f), glm::clamp(game.victoryTimer * 0.7f, 0.0f, 1.0f));
    }
    glm::vec3 target = baseTarget + glm::vec3(game.roomSlideOffset.x + shake.x, 0.0f, game.roomSlideOffset.y + shake.z);
    glm::vec3 camPos = target + glm::vec3(16.0f, 14.5f, 16.0f);
    float halfH = 7.35f * game.cameraZoomMul, halfW = halfH * aspect;

    glm::mat4 view = glm::lookAt(camPos, target, glm::vec3(0.0f, 1.0f, 0.0f));
    glm::mat4 proj = glm::orthoRH(-halfW, halfW, -halfH, halfH, 1.0f, 65.0f); proj[1][1] *= -1.0f;
    glm::mat4 refView = glm::lookAt(glm::vec3(camPos.x, -camPos.y, camPos.z), glm::vec3(target.x, -target.y, target.z), glm::vec3(0.0f, 1.0f, 0.0f));
    glm::mat4 refViewProj = proj * refView;

    glm::vec3 moonDir = glm::normalize(glm::vec3(0.76f, 0.46f, 0.44f));
    glm::mat4 lView = glm::lookAt(moonDir * 24.0f, glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    glm::mat4 lProj = glm::orthoRH(-12.0f, 12.0f, -12.0f, 12.0f, 2.0f, 48.0f); lProj[1][1] *= -1.0f;

    currentUBO = {};
    currentUBO.view = view; currentUBO.proj = proj; currentUBO.invProj = glm::inverse(proj);
    currentUBO.viewProj = proj * view; currentUBO.lightViewProj = lProj * lView; currentUBO.reflectViewProj = refViewProj;
    currentUBO.camPosTime = glm::vec4(camPos, game.totalTime);
    currentUBO.screenParams = glm::vec4(wF, hF, 1.0f / wF, 1.0f / hF);

    float moonInt = r.outdoor ? 2.65f : (r.zone == fk::ZoneType::Crypt ? 0.14f : 0.48f);
    currentUBO.moonDirIntensity = glm::vec4(moonDir, moonInt);
    currentUBO.moonColorFlash = glm::vec4(0.56f, 0.68f, 1.0f, game.lightningFlash);

    glm::vec3 ambient = r.outdoor ? glm::vec3(0.028f, 0.036f, 0.072f)
        : (r.zone == fk::ZoneType::Crypt ? glm::vec3(0.012f, 0.016f, 0.022f)
        : (r.zone == fk::ZoneType::Sanctuary ? glm::vec3(0.028f, 0.044f, 0.068f)
        : (r.zone == fk::ZoneType::TowerLab ? glm::vec3(0.038f, 0.034f, 0.076f)
        : glm::vec3(0.036f, 0.028f, 0.032f))));
    float fogDens = r.outdoor ? 0.016f : (r.zone == fk::ZoneType::Crypt ? 0.028f : 0.012f);
    currentUBO.ambientFogDensity = glm::vec4(ambient, fogDens);
    float darkness = (r.dark && !game.hasLamp) ? 0.92f : 0.0f;
    glm::vec3 fogCol = r.outdoor ? glm::vec3(0.014f, 0.020f, 0.044f) : (r.zone == fk::ZoneType::Crypt ? glm::vec3(0.008f, 0.012f, 0.016f) : glm::vec3(0.012f, 0.011f, 0.020f));
    currentUBO.fogColorDarkness = glm::vec4(fogCol, darkness);
    currentUBO.playerPosLamp = glm::vec4(game.playerPos, game.hasLamp ? 1.0f : 0.0f);

    int lCount = 0;
    auto pushLight = [&](glm::vec3 pos, glm::vec3 col, float inten, float rad) {
        if (lCount >= static_cast<int>(fk::MAX_GPU_LIGHTS)) return;
        currentUBO.lights[lCount].posRadius = glm::vec4(pos, rad);
        currentUBO.lights[lCount].colorIntensity = glm::vec4(col, inten);
        lCount++;
    };
    float py = game.playerBaseY + game.playerJumpY;
    if (game.hasLamp) {
        float flk = 1.0f + 0.07f * std::sin(game.totalTime * 11.0f) + 0.04f * std::sin(game.totalTime * 23.0f);
        pushLight(game.playerPos + glm::vec3(0.0f, 1.32f + py, 0.0f), glm::vec3(1.0f, 0.68f, 0.28f), 7.8f * flk, 11.5f);
    } else if (r.dark) {
        pushLight(game.playerPos + glm::vec3(0.0f, 1.2f + py, 0.0f), glm::vec3(0.55f, 0.62f, 0.90f), 1.6f, 4.4f);
    } else {
        pushLight(game.playerPos + glm::vec3(0.0f, 1.2f + py, 0.0f), glm::vec3(0.75f, 0.80f, 1.0f), 0.7f, 4.8f);
    }
    for (const auto& l : r.lights) {
        float flk = 1.0f;
        if (l.flicker > 0.01f) flk += 0.16f * std::sin(game.totalTime * (5.5f + l.flicker * 2.5f) + l.pos.x) + 0.09f * std::sin(game.totalTime * 17.0f + l.pos.z * 2.1f);
        float vb = (game.phase == fk::GamePhase::Victory && r.hasFrankieSlab) ? 2.15f : 1.0f;
        pushLight(l.pos, l.color, l.intensity * flk * vb * 1.65f, l.radius * 1.15f);
    }
    for (const auto& e : game.enemies) {
        if (e.type == fk::EnemyType::Ghost) pushLight(e.pos + glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.24f, 0.92f, 0.76f), 2.8f, 5.5f);
    }

    glm::vec3 psPos(0.0f); float psRad = 0.0f;
    if (game.hasLamp && lCount > 0) { psPos = glm::vec3(currentUBO.lights[0].posRadius); psRad = currentUBO.lights[0].posRadius.w; }
    else if (!r.lights.empty()) {
        size_t b = 0; for (size_t k = 1; k < r.lights.size(); ++k) if (r.lights[k].intensity > r.lights[b].intensity) b = k;
        psPos = r.lights[b].pos; psRad = r.lights[b].radius * 1.15f;
    }
    currentUBO.pointShadowPosRad = glm::vec4(psPos, psRad);
    int packedW = (game.phase == fk::GamePhase::Victory ? 1 : 0) | (static_cast<int>(quality) << 1);
    currentUBO.counts = glm::ivec4(lCount, r.outdoor ? 1 : 0, game.inSanctuary ? 1 : 0, packedW);
    memcpy(frameUBOs[frameIdx].mapped, &currentUBO, sizeof(fk::FrameUBO));

    reflectUBO = currentUBO; reflectUBO.view = refView; reflectUBO.viewProj = refViewProj;
    reflectUBO.camPosTime = glm::vec4(camPos.x, -camPos.y, camPos.z, game.totalTime);
    memcpy(reflectUBOs[frameIdx].mapped, &reflectUBO, sizeof(fk::FrameUBO));

    if (quality == fk::QualityLevel::Ultra && psRad > 0.1f) {
        glm::mat4 pProj = glm::perspectiveRH(glm::half_pi<float>(), 1.0f, 0.12f, psRad);
        const std::array<glm::vec3, 6> dirs = { glm::vec3(1,0,0), glm::vec3(-1,0,0), glm::vec3(0,1,0), glm::vec3(0,-1,0), glm::vec3(0,0,1), glm::vec3(0,0,-1) };
        const std::array<glm::vec3, 6> ups  = { glm::vec3(0,-1,0), glm::vec3(0,-1,0), glm::vec3(0,0,1), glm::vec3(0,0,-1), glm::vec3(0,-1,0), glm::vec3(0,-1,0) };
        for (uint32_t f = 0; f < 6; ++f) {
            fk::PointFaceUBO pfu{ pProj * glm::lookAt(psPos, psPos + dirs[f], ups[f]), glm::vec4(psPos, psRad) };
            memcpy(pointFaceUBOs[frameIdx][f].mapped, &pfu, sizeof(fk::PointFaceUBO));
        }
    }
}
void FrankensteinApp::buildSceneDraws(float dt) {
    opaqueDraws.clear(); alphaDraws.clear(); fireInstances.clear(); volItems.clear();

    const fk::RoomData& r = logic.activeRoom(game);
    auto addFlame = [&](glm::vec3 pos, float w, float h, float seed, float inten) {
        if (fireInstances.size() < fk::MAX_FIRE_FLAMES) fireInstances.push_back({ pos, w, h, seed, inten, 1.0f });
    };

    float floorTex = fk::TEX_FLAGSTONE, wallTex = fk::TEX_GOTHIC_BRICK;
    glm::vec3 floorTint(0.88f), wallTint(0.92f);
    if (r.zone == fk::ZoneType::Graveyard) { floorTex = fk::TEX_GRAVEYARD_DIRT; floorTint = {0.85f, 0.90f, 0.82f}; }
    else if (r.zone == fk::ZoneType::Crypt) { floorTex = fk::TEX_CRYPT_STONE; wallTex = fk::TEX_CRYPT_STONE; floorTint = {0.72f, 0.84f, 0.80f}; wallTint = {0.76f, 0.84f, 0.82f}; }
    else if (r.zone == fk::ZoneType::Sanctuary) { floorTex = fk::TEX_MARBLE; wallTex = fk::TEX_PLASTER; floorTint = {0.90f, 0.95f, 1.0f}; }
    else if (r.zone == fk::ZoneType::TowerLab) { floorTex = fk::TEX_MARBLE; floorTint = {0.82f, 0.84f, 0.92f}; }
    else if (r.id == fk::WorldData::roomId(3, 2)) { floorTex = fk::TEX_WOOD_PLANKS; floorTint = {0.62f, 0.44f, 0.30f}; wallTint = {0.88f, 0.80f, 0.72f}; }
    else if (r.id == fk::WorldData::roomId(3, 1)) { floorTex = fk::TEX_MARBLE; floorTint = {0.62f, 0.78f, 0.68f}; wallTint = {0.78f, 0.86f, 0.78f}; }

    if (r.shape == fk::RoomShape::CircularTower) {
        // TRUE ROUND TOWER & 20-STEP SPIRAL STAIRCASE!
        opaqueDraws.push_back({ fk::MESH_TOWER_WALL, makePC(glm::mat4(1.0f), {0.82f,0.80f,0.86f,1}, {0,0,0,fk::TEX_GOTHIC_BRICK}, 0.94f, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV, 0.02f, 0.24f), true, true });
        opaqueDraws.push_back({ fk::MESH_SPIRAL_STAIRCASE, makePC(glm::mat4(1.0f), {0.76f,0.78f,0.82f,1}, {0,0,0,fk::TEX_FLAGSTONE}, 0.90f, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV, 0.02f, 0.22f), true, true });
        // Warm wall braziers/torches hugging curved inner tower wall
        opaqueDraws.push_back({ fk::MESH_TORCH_STAND, makePC(makeTransform({-3.6f, 2.3f, -3.5f}, 0.75f), {0.65f,0.58f,0.52f,1}, {0,0,0,fk::TEX_WROUGHT_IRON}, 0.50f, 0.85f), false, true });
        addFlame({-3.3f, 2.75f, -3.2f}, 0.34f, 0.68f, 1.4f, 1.65f);
        opaqueDraws.push_back({ fk::MESH_TORCH_STAND, makePC(makeTransform({ 3.6f, 2.3f, -3.5f}, -0.75f), {0.65f,0.58f,0.52f,1}, {0,0,0,fk::TEX_WROUGHT_IRON}, 0.50f, 0.85f), false, true });
        addFlame({ 3.3f, 2.75f, -3.2f}, 0.34f, 0.68f, 3.8f, 1.65f);
    } else {
        float rw = r.maxX - r.minX, rd = r.maxZ - r.minZ;
        glm::vec3 skirtScale(rw / float(fk::ROOM_W), 1.0f, rd / float(fk::ROOM_D));
        opaqueDraws.push_back({ fk::MESH_DIORAMA_SKIRT, makePC(makeTransform({0,0,0}, 0.0f, skirtScale), {0.38f,0.36f,0.42f,1}, {0,0,0,fk::TEX_GOTHIC_BRICK}, 0.95f, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV, 0.0f, 0.1f), false, false });

        bool hasRoyalCarpet = (r.id == fk::WorldData::roomId(2,3) || r.id == fk::WorldData::roomId(3,3) || r.id == fk::WorldData::roomId(2,2));
        int tilesX = static_cast<int>(std::round(rw));
        int tilesZ = static_cast<int>(std::round(rd));
        for (int z = 0; z < tilesZ; ++z) {
            for (int x = 0; x < tilesX; ++x) {
                float wx = r.minX + (x + 0.5f), wz = r.minZ + (z + 0.5f);
                // Omit floor tiles directly inside an AbyssGap so the chasm truly drops into nothingness!
                bool skipGap = false;
                for (const auto& pr : r.props) {
                    if (pr.type == fk::PropType::AbyssGap && std::abs(wx - pr.pos.x) < pr.scale.x * 0.47f && std::abs(wz - pr.pos.z) < pr.scale.z * 0.47f) skipGap = true;
                }
                if (skipGap) continue;
                float tileTex = floorTex; glm::vec3 tint = floorTint;
                float roughM = (tileTex == static_cast<float>(fk::TEX_WOOD_PLANKS)) ? 1.25f : 0.95f;
                if (r.zone == fk::ZoneType::Graveyard && (std::abs(wx) < 1.6f || std::abs(wz) < 1.5f)) { tileTex = fk::TEX_FLAGSTONE; tint = {0.86f, 0.90f, 0.98f}; }
                else if (hasRoyalCarpet && (std::abs(wx) < 1.35f || std::abs(wz) < 1.25f)) { tileTex = fk::TEX_FABRIC; tint = {0.48f, 0.08f, 0.11f}; roughM = 1.15f; }
                opaqueDraws.push_back({ fk::MESH_FLOOR_TILE,
                    makePC(makeTransform({wx, 0.0f, wz}), glm::vec4(tint, 1.0f), glm::vec4(0,0,0,tileTex), roughM, (tileTex == static_cast<float>(fk::TEX_FABRIC) ? 0.0f : 1.0f), 1.0f, fk::MAT_FLAG_WORLD_UV, 0.03f, 0.12f),
                    false, false });
            }
        }

        for (float sx : { r.minX, r.maxX }) for (float sz : { r.minZ, r.maxZ }) {
            bool isFar = (sz < 0.0f && sx < 0.0f) || (sz < 0.0f && sx > 0.0f) || (sx < 0.0f && sz > 0.0f);
            opaqueDraws.push_back({ fk::MESH_BUTTRESS,
                makePC(makeTransform({sx, 0.0f, sz}, 0.0f, {0.82f, isFar ? 1.0f : 0.24f, 0.82f}), glm::vec4(wallTint * 0.92f, 1.0f), glm::vec4(0,0,0,wallTex), 0.95f, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV, 0.0f, 0.22f),
                isFar, isFar });
        }

        auto addWallRun = [&](fk::Direction d) {
            const auto& door = r.doors[static_cast<int>(d)];
            bool isNear = (d == fk::Direction::South || d == fk::Direction::East);
            bool horiz  = (d == fk::Direction::North || d == fk::Direction::South);
            int len = horiz ? tilesX : tilesZ;
            float wallYaw = horiz ? 0.0f : glm::half_pi<float>();
            fk::MeshId segMesh = isNear ? fk::MESH_WALL_CUTAWAY : fk::MESH_WALL_FULL;
            float flags = static_cast<float>(static_cast<int>(fk::MAT_FLAG_WORLD_UV) | (isNear ? static_cast<int>(fk::MAT_FLAG_CUTAWAY) : 0));

            for (int i = 0; i < len; ++i) {
                float coord = (horiz ? r.minX : r.minZ) + (i + 0.5f);
                if ((door.state != fk::DoorState::Solid) && (std::abs(coord) < fk::DOOR_HALF_W + 0.15f)) continue;
                glm::vec3 p = horiz ? glm::vec3(coord, 0.0f, (d == fk::Direction::North) ? r.minZ : r.maxZ)
                                    : glm::vec3((d == fk::Direction::West) ? r.minX : r.maxX, 0.0f, coord);
                opaqueDraws.push_back({ segMesh, makePC(makeTransform(p, wallYaw), glm::vec4(wallTint, 1.0f), glm::vec4(0,0,0,wallTex), 1.0f, 1.0f, 1.0f, flags, 0.03f, 0.18f), !isNear, !isNear });
                if (r.outdoor && !isNear) opaqueDraws.push_back({ fk::MESH_FENCE_SPIKES, makePC(makeTransform(p + glm::vec3(0, fk::WALL_HEIGHT + 0.12f, 0), wallYaw), {0.55f,0.58f,0.64f,1}, {0,0,0,fk::TEX_WROUGHT_IRON}, 0.42f, 0.92f, 1.0f, 0.0f, 0.0f, 0.35f), true, true });
            }
            if (door.state != fk::DoorState::Solid) {
                glm::vec3 dp = roomDoorWorldPos(r, d);
                if (!isNear) opaqueDraws.push_back({ fk::MESH_WALL_ARCH, makePC(makeTransform(dp, wallYaw), {0.95f,0.92f,0.98f,1}, {0,0,0,fk::TEX_GOTHIC_BRICK}, 0.95f, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV, 0.025f, 0.25f), true, true });
                if (door.state == fk::DoorState::Locked) {
                    glm::vec3 lc = fk::keyColorRGB(door.lockColor);
                    opaqueDraws.push_back({ fk::MESH_DOOR, makePC(makeTransform(dp, wallYaw, {1.0f, isNear ? 0.36f : 1.0f, 1.0f}), glm::vec4(lc * 0.62f, 1.0f), glm::vec4(lc * 0.14f, fk::TEX_WOOD_PLANKS), 0.72f, 0.25f, 1.0f, 0.0f, 0.0f, 0.45f), !isNear, !isNear });
                } else if (door.state == fk::DoorState::Cracked) {
                    opaqueDraws.push_back({ fk::MESH_WALL_CRACKED, makePC(makeTransform(dp, wallYaw, {1.0f, isNear ? 0.35f : 1.0f, 1.0f}), {0.76f,0.72f,0.68f,1}, {0.16f,0.11f,0.05f,fk::TEX_CRYPT_STONE}, 1.0f, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV, 0.02f, 0.25f), !isNear, !isNear });
                } else if (door.state == fk::DoorState::Open) {
                    opaqueDraws.push_back({ fk::MESH_THRESHOLD_STEP, makePC(makeTransform(dp, wallYaw), {0.86f,0.86f,0.92f,1}, {0.06f,0.08f,0.14f,fk::TEX_FLAGSTONE}, 0.72f, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV, 0.0f, 0.28f), false, true });
                }
            }
        };
        for (int d = 0; d < 4; ++d) addWallRun(static_cast<fk::Direction>(d));
    }

    if (quality < fk::QualityLevel::Fast && (r.zone == fk::ZoneType::Graveyard || r.zone == fk::ZoneType::Crypt || r.zone == fk::ZoneType::Sanctuary || r.zone == fk::ZoneType::TowerLab)) {
        glm::vec3 mCol = (r.zone == fk::ZoneType::Sanctuary) ? glm::vec3(0.28f,0.56f,0.72f) : (r.zone == fk::ZoneType::Crypt ? glm::vec3(0.16f,0.28f,0.26f) : (r.zone == fk::ZoneType::TowerLab ? glm::vec3(0.28f,0.24f,0.52f) : glm::vec3(0.18f,0.24f,0.38f)));
        volItems.push_back({ { glm::vec4(-1.8f, 0.22f, 1.2f, 5.2f), glm::vec4(mCol, 1.0f) } });
        volItems.push_back({ { glm::vec4( 2.2f, 0.34f,-1.6f, 4.8f), glm::vec4(mCol, 1.0f) } });
    }

    auto puzzleTgt = fk::GameLogic::puzzleTarget();
    for (const auto& pr : r.props) {
        glm::mat4 m = makeTransform(pr.pos, pr.yaw, pr.scale);
        switch (pr.type) {
            case fk::PropType::Gravestone: opaqueDraws.push_back({ fk::MESH_GRAVESTONE, makePC(m, {0.72f,0.74f,0.78f,1}, {0,0,0,fk::TEX_GOTHIC_BRICK}, 0.92f, 0.0f) }); break;
            case fk::PropType::GraveMound: {
                glm::vec3 col = pr.dug ? glm::vec3(0.08f,0.06f,0.04f) : (pr.isMarkedGrave ? glm::vec3(0.28f,0.20f,0.13f) : glm::vec3(0.24f,0.20f,0.16f));
                glm::vec3 em  = (pr.isMarkedGrave && !pr.dug) ? glm::vec3(0.07f,0.05f,0.01f) * (0.55f + 0.45f * std::sin(game.totalTime * 4.5f)) : glm::vec3(0.0f);
                opaqueDraws.push_back({ fk::MESH_GRAVE_MOUND, makePC(makeTransform(pr.pos, pr.yaw, {1, pr.dug ? 0.18f : (0.95f * (1.0f - pr.digProgress * 0.72f)), 1}), glm::vec4(col, 1), glm::vec4(em, fk::TEX_GRAVEYARD_DIRT), 1.0f, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV), false, true });
                break;
            }
            case fk::PropType::DeadTree: opaqueDraws.push_back({ fk::MESH_DEAD_TREE, makePC(m, {0.82f,0.78f,0.74f,1}, {0,0,0,fk::TEX_BARK}, 0.96f, 0.0f, 1.0f, 0.0f, 0.02f, 0.32f) }); break;
            case fk::PropType::Pillar: opaqueDraws.push_back({ fk::MESH_PILLAR, makePC(m, {0.82f,0.82f,0.88f,1}, {0,0,0,fk::TEX_GOTHIC_BRICK}, 0.92f, 0.0f) }); break;
            case fk::PropType::Buttress: opaqueDraws.push_back({ fk::MESH_BUTTRESS, makePC(m, {0.74f,0.76f,0.84f,1}, {0,0,0,fk::TEX_GOTHIC_BRICK}, 0.92f, 0.0f) }); break;
            case fk::PropType::Candelabra:
                opaqueDraws.push_back({ fk::MESH_CANDELABRA_STAND, makePC(m, {0.65f,0.60f,0.55f,1}, {0,0,0,fk::TEX_WROUGHT_IRON}, 0.42f, 0.90f) });
                opaqueDraws.push_back({ fk::MESH_CANDELABRA_WAX,   makePC(m, {0.98f,0.92f,0.78f,1}, {0.22f,0.12f,0.02f,fk::TEX_WAX}, 0.35f, 0.0f, 1.0f, fk::MAT_FLAG_SSS) });
                addFlame(pr.pos + glm::vec3(-0.34f * pr.scale.x, 1.91f * pr.scale.y, 0.0f), 0.16f, 0.36f, pr.pos.x * 1.7f + 0.3f, 1.35f);
                addFlame(pr.pos + glm::vec3( 0.00f,              2.01f * pr.scale.y, 0.0f), 0.18f, 0.42f, pr.pos.x * 1.7f + 1.9f, 1.55f);
                addFlame(pr.pos + glm::vec3( 0.34f * pr.scale.x, 1.89f * pr.scale.y, 0.0f), 0.16f, 0.34f, pr.pos.x * 1.7f + 3.4f, 1.30f);
                break;
            case fk::PropType::Torch:
                opaqueDraws.push_back({ fk::MESH_TORCH_STAND, makePC(m, {0.65f,0.58f,0.52f,1}, {0,0,0,fk::TEX_WROUGHT_IRON}, 0.50f, 0.85f), false, true });
                addFlame(pr.pos + glm::vec3(0.0f, 0.46f * pr.scale.y, 0.40f * pr.scale.z), 0.34f, 0.68f, pr.pos.x * 2.1f + pr.pos.z, 1.65f);
                break;
            case fk::PropType::Brazier:
                opaqueDraws.push_back({ fk::MESH_BRAZIER, makePC(m, {0.38f,0.36f,0.36f,1}, {0,0,0,fk::TEX_WROUGHT_IRON}, 0.38f, 0.92f) });
                addFlame(pr.pos + glm::vec3(0.0f, 1.05f * pr.scale.y, 0.0f), 0.72f * pr.scale.x, 1.18f * pr.scale.y, pr.pos.x * 1.3f + pr.pos.z * 0.7f, 1.95f);
                break;
            case fk::PropType::Crate: opaqueDraws.push_back({ fk::MESH_CRATE, makePC(m, {0.58f,0.40f,0.28f,1}, {0,0,0,fk::TEX_WOOD_PLANKS}, 1.30f, 0.0f) }); break;
            case fk::PropType::TeslaCoil: {
                float g = 0.55f + 0.45f * std::sin(game.totalTime * 14.0f + pr.pos.x);
                glm::vec3 em = glm::vec3(0.55f, 0.42f, 1.4f) * g;
                if (pr.dialIndex >= 0 && r.hasFrankieSlab) {
                    int lvl = game.coilLevels[pr.dialIndex];
                    em = (lvl == puzzleTgt[pr.dialIndex]) ? (glm::vec3(0.28f, 1.65f, 0.68f) * (0.75f + 0.25f * g))
                                                          : (glm::vec3(0.32f + lvl * 0.20f, 0.28f, 1.25f) * (0.4f + 0.25f * lvl));
                }
                opaqueDraws.push_back({ fk::MESH_TESLA_COIL, makePC(m, {0.90f,0.78f,0.56f,1}, glm::vec4(em, fk::TEX_BRASS), 0.28f, 0.94f, 1.0f, 0.0f, 0.0f, 0.65f) });
                break;
            }
            case fk::PropType::OperatingSlab: opaqueDraws.push_back({ fk::MESH_OPERATING_SLAB, makePC(m, {0.85f,0.88f,0.92f,1}, {0,0,0,fk::TEX_MARBLE}, 0.32f, 0.15f) }); break;
            case fk::PropType::SanctuaryArch: {
                float pulse = 0.72f + 0.28f * std::sin(game.totalTime * 2.4f);
                opaqueDraws.push_back({ fk::MESH_SANCTUARY_ARCH, makePC(m, {0.62f,0.72f,0.78f,1}, glm::vec4(glm::vec3(0.04f,0.16f,0.22f) * pulse, fk::TEX_MARBLE), 0.32f, 0.18f, 1.0f, fk::MAT_FLAG_WORLD_UV, 0.0f, 0.85f) });
                break;
            }
            case fk::PropType::PrisonCell: opaqueDraws.push_back({ fk::MESH_CELL_BARS, makePC(m, {0.58f,0.62f,0.68f,1}, {0,0,0,fk::TEX_WROUGHT_IRON}, 0.48f, 0.94f) }); break;
            case fk::PropType::SwitchConsole: {
                bool ready = game.organsPlaced && game.fusePlaced && game.puzzleSolved;
                glm::vec3 em = ready ? glm::vec3(0.38f, 1.65f, 0.58f) * (0.7f + 0.3f * std::sin(game.totalTime * 7.0f))
                                     : (game.fusePlaced ? glm::vec3(0.65f, 0.52f, 0.12f) : glm::vec3(0.68f, 0.12f, 0.08f));
                opaqueDraws.push_back({ fk::MESH_SWITCH_CONSOLE, makePC(m, {0.88f,0.78f,0.52f,1}, glm::vec4(em, fk::TEX_BRASS), 0.35f, 0.90f) });
                break;
            }
            case fk::PropType::Puddle: alphaDraws.push_back({ fk::MESH_PUDDLE, makePC(m, {0.5f,0.6f,0.85f,0.86f}, {0,0,0,fk::TEX_EMISSIVE_GLASS}, 0.06f, 0.0f, 1.0f, fk::MAT_FLAG_PUDDLE), false, false }); break;
            case fk::PropType::Moonbeam: if (quality < fk::QualityLevel::Fast) volItems.push_back({ { glm::vec4(pr.pos, pr.scale.x * 1.15f), glm::vec4(0.54f, 0.68f, 1.0f, 0.0f) } }); break;
            case fk::PropType::IronGate: opaqueDraws.push_back({ fk::MESH_IRON_GATE, makePC(m, {0.55f,0.58f,0.64f,1}, {0,0,0,fk::TEX_WROUGHT_IRON}, 0.45f, 0.92f) }); break;
            case fk::PropType::Sarcophagus: opaqueDraws.push_back({ fk::MESH_SARCOPHAGUS, makePC(m, {0.72f,0.74f,0.78f,1}, {0,0,0,fk::TEX_CRYPT_STONE}, 0.85f, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV) }); break;
            case fk::PropType::Rubble: opaqueDraws.push_back({ fk::MESH_RUBBLE, makePC(m, {0.68f,0.68f,0.72f,1}, {0,0,0,fk::TEX_CRYPT_STONE}, 0.94f, 0.0f) }); break;
            case fk::PropType::SkullPile: opaqueDraws.push_back({ fk::MESH_SKULL_PILE, makePC(m, {0.58f,0.52f,0.40f,1}, {0,0,0,fk::TEX_BONE_FLESH}, 0.82f, 0.0f, 1.0f, 0.0f) }); break;
            case fk::PropType::Bookshelf: opaqueDraws.push_back({ fk::MESH_BOOKSHELF, makePC(m, {0.38f,0.22f,0.14f,1}, {0,0,0,fk::TEX_WOOD_PLANKS}, 1.38f, 0.0f) }); break;
            case fk::PropType::ChainHang: opaqueDraws.push_back({ fk::MESH_CHAIN_HANG, makePC(m, {0.56f,0.58f,0.64f,1}, {0,0,0,fk::TEX_WROUGHT_IRON}, 0.42f, 0.92f), true, true }); break;
            case fk::PropType::CrossBroken: opaqueDraws.push_back({ fk::MESH_CROSS_BROKEN, makePC(m, {0.68f,0.70f,0.74f,1}, {0,0,0,fk::TEX_GOTHIC_BRICK}, 0.92f, 0.0f) }); break;
            case fk::PropType::Ditch: opaqueDraws.push_back({ fk::MESH_DITCH, makePC(m, {0.10f,0.08f,0.07f,1}, {0,0,0,fk::TEX_GRAVEYARD_DIRT}, 1.0f, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV, 0.0f, 0.08f), false, false }); break;
            case fk::PropType::WallMoss: opaqueDraws.push_back({ fk::MESH_WALL_MOSS, makePC(m, {0.16f,0.34f,0.15f,1}, {0,0,0,fk::TEX_GRAVEYARD_DIRT}, 1.15f, 0.0f, 1.0f, 0.0f, 0.0f, 0.14f), false, true }); break;
            case fk::PropType::FloorMoss: opaqueDraws.push_back({ fk::MESH_FLOOR_MOSS, makePC(m, {0.14f,0.30f,0.13f,1}, {0,0,0,fk::TEX_GRAVEYARD_DIRT}, 1.15f, 0.0f, 1.0f, 0.0f, 0.0f, 0.12f), false, false }); break;
            case fk::PropType::AbyssGap: opaqueDraws.push_back({ fk::MESH_ABYSS_GAP, makePC(m, {0.02f,0.02f,0.04f,1}, {0,0,0,fk::TEX_CRYPT_STONE}, 1.0f, 0.0f, 1.0f, fk::MAT_FLAG_UNLIT), false, false }); break;
            case fk::PropType::CrumblePillar: {
                if (pr.crumbleState == 2) break; // collapsed!
                glm::vec3 off(0.0f), em(0.0f);
                if (pr.crumbleState == 1) {
                    float urg = 1.0f - glm::clamp(pr.crumbleTimer / 1.15f, 0.0f, 1.0f);
                    off.x = std::sin(game.totalTime * 55.0f) * (0.04f + urg * 0.09f);
                    off.y = -urg * 0.18f;
                    em = glm::vec3(0.42f, 0.12f, 0.04f) * urg; // glowing fracture warning!
                }
                opaqueDraws.push_back({ fk::MESH_CRUMBLE_PILLAR, makePC(makeTransform(pr.pos + off, pr.yaw, pr.scale), {0.72f,0.70f,0.68f,1}, glm::vec4(em, fk::TEX_CRYPT_STONE), 0.90f, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV, 0.0f, 0.25f), true, false });
                break;
            }
        }
    }

    // Frankie + Installed 5 Organ Jars + 7-Second Revival Cutscene Animation!
    if (r.hasFrankieSlab) {
        if (game.organsPlaced) {
            const glm::vec3 jarCols[5] = { {0.92f,0.2f,0.24f}, {0.95f,0.72f,0.78f}, {0.96f,0.46f,0.56f}, {0.74f,0.32f,0.2f}, {0.62f,0.16f,0.28f} };
            for (int o = 0; o < 5; ++o) {
                float ang = -1.1f + o * 0.55f;
                glm::vec3 jp = r.slabPos + glm::vec3(std::sin(ang) * 1.65f, 0.12f + 0.05f * std::sin(game.totalTime * 3.0f + o), std::cos(ang) * 1.45f - 0.8f);
                glm::mat4 jm = makeTransform(jp, game.totalTime * 1.2f, {0.75f,0.75f,0.75f});
                opaqueDraws.push_back({ static_cast<fk::MeshId>(fk::MESH_ORGAN_HEART + o), makePC(jm, glm::vec4(jarCols[o], 1), glm::vec4(jarCols[o] * 1.2f, fk::TEX_BONE_FLESH), 0.30f, 0.0f, 1.0f, fk::MAT_FLAG_SSS) });
                alphaDraws.push_back({ fk::MESH_ORGAN_JAR, makePC(jm, {0.65f,0.94f,1.0f,0.34f}, {0.22f,0.68f,0.85f,fk::TEX_EMISSIVE_GLASS}, 0.10f, 0.1f), false, true });
            }
        }
bool isVic = (game.phase == fk::GamePhase::Victory);
        float vt = isVic ? game.victoryTimer : 0.0f;

        // 4-phase choreographed Karloff revival: Jolt -> Sit Up -> Stand Up -> Reach & Look!
        float joltT  = isVic ? smooth01(vt / 1.8f) : 0.0f;
        float sitT   = isVic ? smooth01((vt - 2.0f) / 1.7f) : 0.0f;
        float standT = isVic ? smooth01((vt - 3.7f) / 1.6f) : 0.0f;
        float idleT  = isVic ? smooth01((vt - 5.2f) / 0.8f) : 0.0f;

        float twitch = (isVic && vt < 3.6f) ? std::sin(vt * 24.0f) * 0.06f * (1.0f - standT) : 0.0f;
        float breath = idleT * std::sin(vt * 2.5f) * 0.025f;

        // Hip world position: rests on slab -> edges forward while sitting -> steps onto floor (y=1.04 -> boots at 0.0!)
        float hipY = 1.06f + 0.04f * sitT - 0.06f * standT + 0.16f * std::sin(standT * glm::pi<float>()) + breath;
        float hipZ = 0.42f * sitT + 1.32f * standT;
        glm::mat4 hipM = makeTransform(r.slabPos + glm::vec3(twitch * 0.35f, hipY, hipZ), twitch * 0.15f);

        // Torso curls to seated upright (1.42) then full tall stand (+PI/2)
        float torsoPitch = -0.18f + 0.16f * joltT + 1.44f * sitT + (glm::half_pi<float>() - 1.42f) * standT + breath * 1.4f;
        glm::mat4 torsoM = glm::rotate(hipM, torsoPitch, {1, 0, 0});

        // Thighs stay horizontal while sitting (0.0), then swing straight down (+PI/2) when standing!
        float thighPitch = -0.18f + 0.18f * sitT + glm::half_pi<float>() * standT;
        glm::mat4 thighM = glm::rotate(glm::translate(hipM, {0.0f, 0.14f, 0.04f}), thighPitch, {1, 0, 0});

        // Knees twitch slightly during jolt, bend 90 deg (+PI/2) while sitting, straighten (0.0) as he stands!
        float shinRelPitch = 0.28f * joltT * (1.0f - sitT) + glm::half_pi<float>() * sitT * (1.0f - standT);
        glm::mat4 shinM = glm::rotate(glm::translate(thighM, {0.0f, 0.0f, 0.48f}), shinRelPitch, {1, 0, 0});

        // Arms lift off slab during jolt, brace forward while sitting, raise outstretched in triumph when standing!
        float armRelPitch = -0.35f * joltT - 0.35f * sitT - 1.25f * standT + 0.48f * idleT + breath * 2.0f;
        glm::mat4 armsM = glm::rotate(glm::translate(torsoM, {0.0f, 0.16f, -0.44f}), armRelPitch, {1, 0, 0});

        // Head nods dazed during sit-up, lifts & slowly turns left/right around local spine (-Z) once alive!
        float headPitch = 0.22f * joltT * (1.0f - sitT) - 0.24f * sitT * (1.0f - standT) + 0.10f * idleT;
        float headTurn  = (isVic && standT > 0.7f) ? std::sin((vt - 4.8f) * 1.45f) * 0.48f * idleT : 0.0f;
        glm::mat4 headM = glm::rotate(glm::rotate(glm::translate(torsoM, {0.0f, 0.14f, -0.50f}), headPitch, {1, 0, 0}), headTurn, {0, 0, 1});

        glm::vec3 skinEm = isVic ? (glm::vec3(0.09f, 0.32f, 0.15f) * std::min(1.0f, vt * 0.45f)) : glm::vec3(0.0f);
        auto coatPC = [&](glm::mat4 mx) { return makePC(mx, {0.26f,0.30f,0.26f,1}, glm::vec4(skinEm * 0.15f, fk::TEX_FABRIC), 0.88f, 0.0f, 1.0f, fk::MAT_FLAG_VELVET, 0.0f, 0.55f); };
        auto skinPC = [&](glm::mat4 mx) { return makePC(mx, {0.58f,0.72f,0.52f,1}, glm::vec4(skinEm, fk::TEX_BONE_FLESH), 0.52f, 0.15f, 1.0f, fk::MAT_FLAG_SSS, 0.0f, 0.65f); };

        opaqueDraws.push_back({ fk::MESH_FRANKIE_BODY,   coatPC(torsoM) });
        opaqueDraws.push_back({ fk::MESH_FRANKIE_THIGHS, coatPC(thighM) });
        opaqueDraws.push_back({ fk::MESH_FRANKIE_SHINS,  coatPC(shinM)  });
        opaqueDraws.push_back({ fk::MESH_FRANKIE_ARMS,   coatPC(armsM)  });
        opaqueDraws.push_back({ fk::MESH_FRANKIE_HANDS,  skinPC(armsM)  });
        opaqueDraws.push_back({ fk::MESH_FRANKIE_HEAD,   skinPC(headM)  });
        opaqueDraws.push_back({ fk::MESH_FRANKIE_HAIR,   makePC(headM, {0.08f,0.07f,0.09f,1}, {0,0,0,fk::TEX_FABRIC}, 0.60f, 0.08f, 1.0f, 0.0f, 0.0f, 0.40f) });
    }
    if (r.prisoner.present && !r.prisoner.freed)
        opaqueDraws.push_back({ fk::MESH_PRISONER, makePC(makeTransform(r.prisoner.pos + glm::vec3(0, std::sin(game.totalTime * 2.2f) * 0.04f, 0)), {0.72f,0.68f,0.60f,1}, {0.10f,0.08f,0.05f,fk::TEX_FABRIC}, 0.9f, 0.0f, 1.0f, fk::MAT_FLAG_VELVET) });

    for (const auto& pk : r.pickups) {
        if (pk.collected) continue;
        glm::mat4 pm = makeTransform(pk.pos + glm::vec3(0, 0.28f + 0.10f * std::sin(game.totalTime * 3.0f + pk.pos.x), 0), game.totalTime * 1.8f, {1.22f,1.22f,1.22f});
        if (fk::isOrganItem(pk.item)) {
            fk::OrganType ot = fk::itemToOrgan(pk.item);
            glm::vec3 oc(0.92f,0.20f,0.24f);
            if (ot == fk::OrganType::Brain) oc = {0.95f,0.72f,0.78f}; else if (ot == fk::OrganType::Lungs) oc = {0.96f,0.46f,0.56f};
            else if (ot == fk::OrganType::Kidneys) oc = {0.74f,0.32f,0.20f}; else if (ot == fk::OrganType::Liver) oc = {0.62f,0.16f,0.28f};
            opaqueDraws.push_back({ static_cast<fk::MeshId>(fk::MESH_ORGAN_HEART + static_cast<int>(ot)), makePC(pm, glm::vec4(oc,1), glm::vec4(oc*1.15f, fk::TEX_BONE_FLESH), 0.30f, 0.0f, 1.0f, fk::MAT_FLAG_SSS, 0.0f, 0.65f) });
            alphaDraws.push_back({ fk::MESH_ORGAN_JAR, makePC(pm, {0.65f,0.94f,1,0.34f}, {0.22f,0.68f,0.85f,fk::TEX_EMISSIVE_GLASS}, 0.10f, 0.1f, 1.0f, 0.0f, 0.0f, 0.75f), false, true });
        } else if (fk::itemToKeyColor(pk.item) != fk::KeyColor::None) {
            glm::vec3 kc = fk::keyColorRGB(fk::itemToKeyColor(pk.item));
            opaqueDraws.push_back({ fk::MESH_KEY, makePC(pm, glm::vec4(kc,1), glm::vec4(kc*0.95f, fk::TEX_BRASS), 0.22f, 0.94f, 1.0f, 0.0f, 0.0f, 0.8f) });
        } else if (pk.item == fk::ItemType::Spade) opaqueDraws.push_back({ fk::MESH_SPADE, makePC(pm, {0.88f,0.84f,0.78f,1}, {0.28f,0.22f,0.14f,fk::TEX_WROUGHT_IRON}, 0.42f, 0.78f) });
        else if (pk.item == fk::ItemType::Pickaxe) opaqueDraws.push_back({ fk::MESH_PICKAXE, makePC(pm, {0.86f,0.88f,0.94f,1}, {0.24f,0.26f,0.34f,fk::TEX_WROUGHT_IRON}, 0.38f, 0.88f) });
        else if (pk.item == fk::ItemType::Lamp) { opaqueDraws.push_back({ fk::MESH_LAMP, makePC(pm, {0.95f,0.78f,0.42f,1}, {1.4f,0.92f,0.32f,fk::TEX_BRASS}, 0.28f, 0.88f) }); addFlame(pk.pos + glm::vec3(0, 0.46f, 0), 0.20f, 0.34f, 4.2f, 1.45f); }
        else if (pk.item == fk::ItemType::Elixir) opaqueDraws.push_back({ fk::MESH_ELIXIR, makePC(pm, {0.28f,0.96f,0.84f,1}, {0.35f,1.25f,1.05f,fk::TEX_EMISSIVE_GLASS}, 0.12f, 0.1f) });
        else if (pk.item == fk::ItemType::Fuse) opaqueDraws.push_back({ fk::MESH_FUSE, makePC(pm, {0.96f,0.84f,0.34f,1}, {0.85f,0.58f,1.55f,fk::TEX_BRASS}, 0.22f, 0.92f) });
    }

    for (const auto& e : game.enemies) {
        float bob = (e.type == fk::EnemyType::Ghost) ? 0.0f : std::abs(std::sin(e.animPhase)) * 0.08f;
        float recoil = glm::clamp(e.hitReactTimer / 0.90f, 0.0f, 1.0f);
        float cower = (e.stunTimer > 0.0f) ? std::max(0.45f * std::min(1.0f, e.stunTimer), recoil) : 0.0f;
        float scaleY = 1.0f - 0.36f * cower, scaleXZ = 1.0f + 0.22f * cower;
        float jitter = (cower > 0.0f) ? std::sin(game.totalTime * 48.0f) * 0.07f * (0.4f + recoil) : 0.0f;
        glm::mat4 em = glm::scale(glm::rotate(makeTransform(e.pos + glm::vec3(jitter, bob * (1.0f - cower), 0), (recoil > 0.1f) ? e.hitReactYaw : e.yaw), -0.48f * recoil, {1,0,0}), {scaleXZ, scaleY, scaleXZ});
        glm::vec3 hitFlash = (recoil > 0.45f) ? glm::vec3(1,0.85f,0.42f) * (recoil - 0.35f) : glm::vec3(0);
        if (e.type == fk::EnemyType::Ghost) alphaDraws.push_back({ fk::MESH_GHOST, makePC(em, {0.24f,0.68f,0.56f,0.72f}, glm::vec4(glm::vec3(0.08f,0.42f,0.34f)+hitFlash, fk::TEX_FABRIC), 0.5f, 0, 1, fk::MAT_FLAG_GHOST, 0, 0.9f, 0.07f), false, true });
        else if (e.type == fk::EnemyType::Skeleton) opaqueDraws.push_back({ fk::MESH_SKELETON, makePC(em, {0.68f,0.61f,0.48f,1}, glm::vec4(hitFlash*0.9f, fk::TEX_BONE_FLESH), 0.78f, 0, 1, 0, 0, 0.45f) });
        else opaqueDraws.push_back({ fk::MESH_GHOUL, makePC(em, {0.46f,0.60f,0.44f,1}, glm::vec4(glm::vec3(0.14f,0.06f,0.03f)+hitFlash*0.8f, fk::TEX_FABRIC), 0.85f, 0, 1, fk::MAT_FLAG_VELVET, 0, 0.45f) });
    }

    // SMOOTH DAMPED BRIDE ANIMATION RIG + SPIRAL STAIR HEIGHT!
    {
        const float PI = glm::pi<float>();
        float p = (game.playerAnimDuration > 0.01f && game.playerAnimTimer > 0.0f) ? glm::clamp(1.0f - (game.playerAnimTimer / game.playerAnimDuration), 0.0f, 1.0f) : 0.0f;
        float walkBob = game.playerMoving ? std::abs(std::sin(game.playerWalkPhase)) * 0.085f : std::sin(game.totalTime * 2.6f) * 0.018f;
        float tgtBodyY = walkBob, tgtBodyPitch = game.playerMoving ? 0.07f : 0.0f, tgtBodyTwist = game.playerMoving ? std::sin(game.playerWalkPhase) * 0.08f : 0.0f;
        float tgtDressSY = 1.0f, hairTiltZ = game.playerMoving ? std::sin(game.playerWalkPhase) * 0.06f : 0.0f;
        glm::vec3 tgtHandPos(0.28f, 0.84f, 0.24f); float tgtPitch = 1.00f, tgtRoll = -0.14f;

        if (!game.playerGrounded) { tgtDressSY = 1.0f + std::min(0.18f, game.playerJumpY * 0.14f); tgtBodyPitch = 0.10f; tgtHandPos = {0.30f,0.96f,0.22f}; tgtPitch = 0.55f; }
        else if (game.landSquashTimer > 0.0f) { float sq = game.landSquashTimer / 0.18f; tgtDressSY = 1.0f - 0.18f * sq; tgtBodyY -= 0.12f * sq; }
        if (game.combatReady && game.playerAnim != fk::PlayerAnim::Bash && game.playerAnim != fk::PlayerAnim::Pickup) { tgtHandPos = {0.30f,0.98f,0.26f}; tgtPitch = 0.20f; tgtRoll = -0.22f; tgtBodyPitch += 0.08f; }

        if (game.playerAnim == fk::PlayerAnim::Bash) {
            if (p < 0.34f) { float u = smooth01(p/0.34f); tgtBodyPitch = glm::mix(0.08f,-0.16f,u); tgtBodyTwist = glm::mix(0.0f,-0.34f,u); tgtHandPos = glm::mix(glm::vec3(0.30f,0.98f,0.26f), glm::vec3(0.32f,1.38f,0.08f), u); tgtPitch = glm::mix(0.20f,-1.10f,u); }
            else if (p < 0.56f) { float u = smooth01((p-0.34f)/0.22f); tgtBodyPitch = glm::mix(-0.16f,0.36f,u); tgtBodyTwist = glm::mix(-0.34f,0.36f,u); tgtHandPos = glm::mix(glm::vec3(0.32f,1.38f,0.08f), glm::vec3(0.22f,0.86f,0.52f), u); tgtPitch = glm::mix(-1.10f,1.65f,u); }
            else { float u = smooth01((p-0.56f)/0.44f); tgtBodyPitch = glm::mix(0.36f,0.08f,u); tgtBodyTwist = glm::mix(0.36f,0.0f,u); tgtHandPos = glm::mix(glm::vec3(0.22f,0.86f,0.52f), glm::vec3(0.28f,0.88f,0.26f), u); tgtPitch = glm::mix(1.65f,0.85f,u); }
            hairTiltZ += std::sin(p * PI * 2.0f) * 0.14f;
        } else if (game.playerAnim == fk::PlayerAnim::Swing) {
            if (p < 0.30f) { float u = smooth01(p/0.30f); tgtBodyPitch = glm::mix(0.0f,0.28f,u); tgtHandPos = glm::mix(glm::vec3(0.28f,0.84f,0.24f), glm::vec3(0.22f,0.66f,0.42f), u); tgtPitch = glm::mix(1.00f,1.48f,u); }
            else if (p < 0.58f) { float u = smooth01((p-0.30f)/0.28f); tgtBodyPitch = glm::mix(0.28f,0.10f,u); tgtBodyTwist = glm::mix(0.0f,-0.32f,u); tgtHandPos = glm::mix(glm::vec3(0.22f,0.66f,0.42f), glm::vec3(0.34f,0.90f,0.26f), u); tgtPitch = glm::mix(1.48f,0.68f,u); tgtRoll = glm::mix(-0.14f,-0.58f,u); }
            else { float u = smooth01((p-0.58f)/0.42f); tgtBodyPitch = glm::mix(0.10f,0.0f,u); tgtBodyTwist = glm::mix(-0.32f,0.0f,u); tgtHandPos = glm::mix(glm::vec3(0.34f,0.90f,0.26f), glm::vec3(0.28f,0.84f,0.24f), u); tgtPitch = glm::mix(0.68f,1.00f,u); tgtRoll = glm::mix(-0.58f,-0.14f,u); }
        } else if (game.playerAnim == fk::PlayerAnim::Pickup) { float b = std::sin(p*PI); tgtBodyY -= 0.24f*b; tgtBodyPitch += 0.82f*b; tgtDressSY = 1.0f-0.20f*b; tgtHandPos += glm::vec3(0,-0.38f*b,0.34f*b); tgtPitch = 1.15f; }
        else if (game.playerAnim == fk::PlayerAnim::Unlock) { float re = std::sin(p*PI); tgtBodyPitch += 0.16f*re; tgtHandPos += glm::vec3(-0.04f*re,0.16f*re,0.38f*re); tgtPitch = 1.48f*re; tgtRoll = p*3.14f; }
        else if (game.playerAnim == fk::PlayerAnim::Drink) { float ti = std::sin(p*PI); tgtBodyPitch -= 0.22f*ti; tgtHandPos += glm::vec3(-0.16f*ti,0.52f*ti,0.04f*ti); tgtPitch = -1.48f*ti; }
        else if (game.playerMoving) { tgtHandPos.z += std::sin(game.playerWalkPhase)*0.08f; tgtHandPos.y += std::abs(std::cos(game.playerWalkPhase))*0.03f; }

        float blend = glm::clamp(1.0f - std::exp(-18.0f * std::max(dt, 0.001f)), 0.08f, 0.65f);
        rigHandPos = glm::mix(rigHandPos, tgtHandPos, blend); rigItemPitch = glm::mix(rigItemPitch, tgtPitch, blend); rigItemRoll = glm::mix(rigItemRoll, tgtRoll, blend);
        rigBodyPitch = glm::mix(rigBodyPitch, tgtBodyPitch, blend); rigBodyTwist = glm::mix(rigBodyTwist, tgtBodyTwist, blend); rigBodyY = glm::mix(rigBodyY, tgtBodyY, blend); rigDressScaleY = glm::mix(rigDressScaleY, tgtDressSY, blend);

        glm::mat4 baseM  = makeTransform(game.playerPos + glm::vec3(0.0f, rigBodyY + game.playerBaseY + game.playerJumpY, 0.0f), game.playerYaw + rigBodyTwist);
        glm::mat4 upperM = glm::rotate(baseM, rigBodyPitch, {1,0,0});
        glm::mat4 dressM = glm::scale(baseM, {1.0f+(1.0f-rigDressScaleY)*0.45f, rigDressScaleY, 1.0f+(1.0f-rigDressScaleY)*0.45f});
        glm::mat4 hairM  = glm::rotate(upperM, hairTiltZ, {0,0,1});
        glm::vec3 invTint = (game.invulnTimer > 0.0f && (static_cast<int>(game.totalTime * 16.0f) & 1)) ? glm::vec3(1,0.42f,0.42f) : glm::vec3(1);

        opaqueDraws.push_back({ fk::MESH_BRIDE_DRESS,  makePC(dressM, glm::vec4(glm::vec3(0.88f,0.86f,0.92f)*invTint,1), {0.03f,0.03f,0.06f,fk::TEX_FABRIC}, 0.82f, 0, 1, fk::MAT_FLAG_VELVET, 0, 0.65f) });
        opaqueDraws.push_back({ fk::MESH_BRIDE_TORSO,  makePC(upperM, glm::vec4(glm::vec3(0.97f,0.89f,0.84f)*invTint,1), {0,0,0,fk::TEX_BONE_FLESH}, 0.48f, 0, 1, fk::MAT_FLAG_SSS, 0, 0.50f) });
        opaqueDraws.push_back({ fk::MESH_BRIDE_HEAD,   makePC(upperM, glm::vec4(glm::vec3(0.98f,0.90f,0.85f)*invTint,1), {0,0,0,fk::TEX_BONE_FLESH}, 0.44f, 0, 1, fk::MAT_FLAG_SSS, 0, 0.55f) });
        opaqueDraws.push_back({ fk::MESH_BRIDE_HAIR,   makePC(hairM,  glm::vec4(glm::vec3(0.07f,0.06f,0.09f)*invTint,1), {0,0,0,fk::TEX_FABRIC}, 0.50f, 0.16f, 1, 0, 0, 0.55f) });
        opaqueDraws.push_back({ fk::MESH_BRIDE_STREAK, makePC(hairM,  {1,0.99f,0.96f,1}, {0.24f,0.28f,0.40f,fk::TEX_FABRIC}, 0.40f, 0, 1, 0, 0, 0.80f) });

        fk::ItemType held = logic.activeHeldItem(game);
        if (held != fk::ItemType::None && held != fk::ItemType::Lamp) {
            glm::mat4 itemM = glm::rotate(glm::rotate(glm::translate(baseM, rigHandPos), rigItemPitch, {1,0,0}), rigItemRoll, {0,0,1});
            if (held == fk::ItemType::Spade) opaqueDraws.push_back({ fk::MESH_SPADE, makePC(glm::scale(glm::translate(itemM, {0,-0.46f,0}), {0.95f,0.95f,0.95f}), {0.92f,0.88f,0.82f,1}, {0.10f,0.09f,0.06f,fk::TEX_WROUGHT_IRON}, 0.36f, 0.82f, 1, 0, 0, 0.7f) });
            else if (held == fk::ItemType::Pickaxe) opaqueDraws.push_back({ fk::MESH_PICKAXE, makePC(glm::scale(glm::translate(itemM, {0,-0.40f,0}), {0.92f,0.92f,0.92f}), {0.88f,0.90f,0.96f,1}, {0.12f,0.14f,0.20f,fk::TEX_WROUGHT_IRON}, 0.34f, 0.90f, 1, 0, 0, 0.7f) });
            else if (fk::itemToKeyColor(held) != fk::KeyColor::None) { glm::vec3 kc = fk::keyColorRGB(fk::itemToKeyColor(held)); opaqueDraws.push_back({ fk::MESH_KEY, makePC(glm::scale(glm::translate(itemM, {0.14f,-0.34f,0}), {1.12f,1.12f,1.12f}), glm::vec4(kc,1), glm::vec4(kc*0.75f, fk::TEX_BRASS), 0.22f, 0.94f, 1, 0, 0, 0.85f) }); }
            else if (held == fk::ItemType::Elixir) opaqueDraws.push_back({ fk::MESH_ELIXIR, makePC(glm::scale(glm::translate(itemM, {0,-0.22f,0}), {0.92f,0.92f,0.92f}), {0.28f,0.98f,0.86f,1}, {0.28f,1.15f,0.98f,fk::TEX_EMISSIVE_GLASS}, 0.12f, 0.1f) });
            else if (held == fk::ItemType::Fuse) opaqueDraws.push_back({ fk::MESH_FUSE, makePC(glm::scale(glm::translate(itemM, {0,-0.30f,0}), {0.88f,0.88f,0.88f}), {0.98f,0.86f,0.36f,1}, {0.75f,0.48f,1.45f,fk::TEX_BRASS}, 0.22f, 0.92f) });
        }
        if (game.hasLamp) {
            glm::vec3 lw = glm::vec3(baseM * glm::vec4(-0.29f, 0.60f, 0.23f, 1.0f));
            opaqueDraws.push_back({ fk::MESH_LAMP, makePC(makeTransform(lw, game.playerYaw, {0.55f,0.55f,0.55f}), {1,0.82f,0.42f,1}, {0.42f,0.26f,0.06f,fk::TEX_BRASS}, 0.25f, 0.88f) });
            addFlame(lw + glm::vec3(0, 0.10f, 0), 0.16f, 0.30f, 8.8f, 1.75f);
        }
    }
}

void FrankensteinApp::recordCommandBuffer(VkCommandBuffer cmd, uint32_t frameIdx) {
    VK_CHECK_RESULT(vkResetCommandBuffer(cmd, 0));
    VkCommandBufferBeginInfo bi = vks::initializers::commandBufferBeginInfo();
    VK_CHECK_RESULT(vkBeginCommandBuffer(cmd, &bi));
    const fk::RoomData& r = logic.activeRoom(game);
    VkDeviceSize zero = 0;

    uint32_t fCount = static_cast<uint32_t>(std::min<size_t>(fireInstances.size(), fk::MAX_FIRE_FLAMES));
    if (fCount > 0) memcpy(fireBuffers[frameIdx].mapped, fireInstances.data(), fCount * sizeof(fk::FireInstance));
    uint32_t pCount = static_cast<uint32_t>(std::min<size_t>(game.particleGPUVerts.size(), (quality == fk::QualityLevel::Fast) ? 120u : fk::MAX_PARTICLES));
    if (pCount > 0) memcpy(particleBuffers[frameIdx].mapped, game.particleGPUVerts.data(), pCount * sizeof(fk::ParticleVertex));
    uint32_t lCount = static_cast<uint32_t>(std::min<size_t>(game.lightningVerts.size(), fk::MAX_LIGHTNING_VERTS));
    if (lCount > 0) memcpy(lightningBuffers[frameIdx].mapped, game.lightningVerts.data(), lCount * sizeof(fk::LightningVertex));

    // PASS 1: Moonlight Shadow
    {
        VkClearValue sc{}; sc.depthStencil = { 1.0f, 0 };
        VkRenderPassBeginInfo rpbi = vks::initializers::renderPassBeginInfo();
        rpbi.renderPass = shadowRenderPass; rpbi.framebuffer = shadowFB; rpbi.renderArea = { {0,0}, {fk::SHADOW_MAP_SIZE, fk::SHADOW_MAP_SIZE} }; rpbi.clearValueCount = 1; rpbi.pClearValues = &sc;
        vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
        VkViewport vp = vks::initializers::viewport(float(fk::SHADOW_MAP_SIZE), float(fk::SHADOW_MAP_SIZE), 0, 1); VkRect2D rc = vks::initializers::rect2D(fk::SHADOW_MAP_SIZE, fk::SHADOW_MAP_SIZE, 0, 0);
        vkCmdSetViewport(cmd, 0, 1, &vp); vkCmdSetScissor(cmd, 0, 1, &rc); vkCmdSetDepthBias(cmd, 1.25f, 0.0f, 1.75f);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, shadowPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pbrPipeLayout, 0, 1, &sceneDescSets[frameIdx], 0, nullptr);
        for (const auto& dc : opaqueDraws) {
            if (!dc.castsShadow || meshes[dc.mesh].indexCount == 0) continue;
            vkCmdPushConstants(cmd, pbrPipeLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(fk::ObjectPushConstants), &dc.pc);
            vkCmdBindVertexBuffers(cmd, 0, 1, &meshes[dc.mesh].vertexBuffer.buffer, &zero); vkCmdBindIndexBuffer(cmd, meshes[dc.mesh].indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, meshes[dc.mesh].indexCount, 1, 0, 0, 0);
        }
        vkCmdEndRenderPass(cmd);
    }

    // PASS 2: Cubemap Point Shadow (ULTRA)
    if (quality == fk::QualityLevel::Ultra) {
        VkClearValue sc{}; sc.depthStencil = { 1.0f, 0 };
        VkViewport vp = vks::initializers::viewport(float(fk::POINT_SHADOW_SIZE), float(fk::POINT_SHADOW_SIZE), 0, 1); VkRect2D rc = vks::initializers::rect2D(fk::POINT_SHADOW_SIZE, fk::POINT_SHADOW_SIZE, 0, 0);
        bool hasPL = (currentUBO.pointShadowPosRad.w > 0.1f);
        for (uint32_t f = 0; f < 6; ++f) {
            VkRenderPassBeginInfo rpbi = vks::initializers::renderPassBeginInfo();
            rpbi.renderPass = pointShadowRenderPass; rpbi.framebuffer = pointShadowRT.faceFBs[f]; rpbi.renderArea = { {0,0}, {fk::POINT_SHADOW_SIZE, fk::POINT_SHADOW_SIZE} }; rpbi.clearValueCount = 1; rpbi.pClearValues = &sc;
            vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
            if (hasPL) {
                vkCmdSetViewport(cmd, 0, 1, &vp); vkCmdSetScissor(cmd, 0, 1, &rc);
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pointShadowPipeline);
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pointShadowPipeLayout, 0, 1, &pointFaceDescSets[frameIdx][f], 0, nullptr);
                for (const auto& dc : opaqueDraws) {
                    if (!dc.castsShadow || meshes[dc.mesh].indexCount == 0) continue;
                    vkCmdPushConstants(cmd, pointShadowPipeLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(fk::ObjectPushConstants), &dc.pc);
                    vkCmdBindVertexBuffers(cmd, 0, 1, &meshes[dc.mesh].vertexBuffer.buffer, &zero); vkCmdBindIndexBuffer(cmd, meshes[dc.mesh].indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);
                    vkCmdDrawIndexed(cmd, meshes[dc.mesh].indexCount, 1, 0, 0, 0);
                }
            }
            vkCmdEndRenderPass(cmd);
        }
    }

    // PASS 3, 4 & 5: Prepass, SSAO & Planar Reflection (ULTRA & BALANCED)
    if (quality < fk::QualityLevel::Fast) {
        std::array<VkClearValue, 2> cl{}; cl[0].color = { {0,0,1,1} }; cl[1].depthStencil = { 1, 0 };
        VkRenderPassBeginInfo rpbi = vks::initializers::renderPassBeginInfo();
        rpbi.renderPass = prepassRenderPass; rpbi.framebuffer = prepassFB; rpbi.renderArea = { {0,0}, {prepassNormalRT.width, prepassNormalRT.height} }; rpbi.clearValueCount = 2; rpbi.pClearValues = cl.data();
        vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
        VkViewport vp = vks::initializers::viewport(float(prepassNormalRT.width), float(prepassNormalRT.height), 0, 1); VkRect2D rc = vks::initializers::rect2D(prepassNormalRT.width, prepassNormalRT.height, 0, 0);
        vkCmdSetViewport(cmd, 0, 1, &vp); vkCmdSetScissor(cmd, 0, 1, &rc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, prepassPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pbrPipeLayout, 0, 1, &sceneDescSets[frameIdx], 0, nullptr);
        for (const auto& dc : opaqueDraws) {
            if (meshes[dc.mesh].indexCount == 0) continue;
            vkCmdPushConstants(cmd, pbrPipeLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(fk::ObjectPushConstants), &dc.pc);
            vkCmdBindVertexBuffers(cmd, 0, 1, &meshes[dc.mesh].vertexBuffer.buffer, &zero); vkCmdBindIndexBuffer(cmd, meshes[dc.mesh].indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, meshes[dc.mesh].indexCount, 1, 0, 0, 0);
        }
        vkCmdEndRenderPass(cmd);

        VkViewport svp = vks::initializers::viewport(float(ssaoWidth), float(ssaoHeight), 0, 1); VkRect2D ssc = vks::initializers::rect2D(ssaoWidth, ssaoHeight, 0, 0);
        VkRenderPassBeginInfo srp = vks::initializers::renderPassBeginInfo(); srp.renderPass = ssaoRenderPass; srp.renderArea = { {0,0}, {ssaoWidth, ssaoHeight} };
        srp.framebuffer = ssaoFB; vkCmdBeginRenderPass(cmd, &srp, VK_SUBPASS_CONTENTS_INLINE); vkCmdSetViewport(cmd,0,1,&svp); vkCmdSetScissor(cmd,0,1,&ssc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ssaoPipeline); vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ssaoPipeLayout, 0, 1, &ssaoDescSets[frameIdx], 0, nullptr); vkCmdDraw(cmd,3,1,0,0); vkCmdEndRenderPass(cmd);
        srp.framebuffer = ssaoBlurAFB; vkCmdBeginRenderPass(cmd, &srp, VK_SUBPASS_CONTENTS_INLINE); vkCmdSetViewport(cmd,0,1,&svp); vkCmdSetScissor(cmd,0,1,&ssc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ssaoBlurPipeline); vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ssaoBlurPipeLayout, 0, 1, &ssaoBlurADescSet, 0, nullptr);
        fk::BlurPushConstants hB{{1.0f/float(ssaoWidth),0},1,0}; vkCmdPushConstants(cmd, ssaoBlurPipeLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(hB), &hB); vkCmdDraw(cmd,3,1,0,0); vkCmdEndRenderPass(cmd);
        srp.framebuffer = ssaoBlurBFB; vkCmdBeginRenderPass(cmd, &srp, VK_SUBPASS_CONTENTS_INLINE); vkCmdSetViewport(cmd,0,1,&svp); vkCmdSetScissor(cmd,0,1,&ssc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ssaoBlurPipeline); vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ssaoBlurPipeLayout, 0, 1, &ssaoBlurBDescSet, 0, nullptr);
        fk::BlurPushConstants vB{{0,1.0f/float(ssaoHeight)},1,0}; vkCmdPushConstants(cmd, ssaoBlurPipeLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(vB), &vB); vkCmdDraw(cmd,3,1,0,0); vkCmdEndRenderPass(cmd);

        std::array<VkClearValue, 2> rc2{}; rc2[0].color = { {0.008f,0.01f,0.022f,1} }; rc2[1].depthStencil = { 1, 0 };
        rpbi.renderPass = reflectRenderPass; rpbi.framebuffer = reflectFB; rpbi.renderArea = { {0,0}, {reflectWidth, reflectHeight} }; rpbi.pClearValues = rc2.data();
        vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
        VkViewport rvp = vks::initializers::viewport(float(reflectWidth), float(reflectHeight), 0, 1); VkRect2D rsc = vks::initializers::rect2D(reflectWidth, reflectHeight, 0, 0);
        vkCmdSetViewport(cmd, 0, 1, &rvp); vkCmdSetScissor(cmd, 0, 1, &rsc);
        fk::SkyPushConstants rSky{ glm::vec4(game.totalTime, game.lightningFlash, r.outdoor ? 1.0f : 0.0f, game.phase == fk::GamePhase::Victory ? 1.0f : 0.0f), glm::vec4(1, 1, float(reflectWidth)/float(reflectHeight), r.outdoor ? 1.0f : 0.0f) };
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, reflectSkyPipeline); vkCmdPushConstants(cmd, skyPipeLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(rSky), &rSky); vkCmdDraw(cmd,3,1,0,0);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pbrPipeLayout, 0, 1, &reflectDescSets[frameIdx], 0, nullptr);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, reflectOpaquePipeline);
        for (const auto& dc : opaqueDraws) { if (!dc.inReflection || meshes[dc.mesh].indexCount == 0) continue; fk::ObjectPushConstants rpc = withFlag(dc.pc, fk::MAT_FLAG_CLIP_Y0); vkCmdPushConstants(cmd, pbrPipeLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(rpc), &rpc); vkCmdBindVertexBuffers(cmd,0,1,&meshes[dc.mesh].vertexBuffer.buffer,&zero); vkCmdBindIndexBuffer(cmd,meshes[dc.mesh].indexBuffer.buffer,0,VK_INDEX_TYPE_UINT32); vkCmdDrawIndexed(cmd,meshes[dc.mesh].indexCount,1,0,0,0); }
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, reflectAlphaPipeline);
        for (const auto& dc : alphaDraws) { if (!dc.inReflection || meshes[dc.mesh].indexCount == 0) continue; fk::ObjectPushConstants rpc = withFlag(dc.pc, fk::MAT_FLAG_CLIP_Y0); vkCmdPushConstants(cmd, pbrPipeLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(rpc), &rpc); vkCmdBindVertexBuffers(cmd,0,1,&meshes[dc.mesh].vertexBuffer.buffer,&zero); vkCmdBindIndexBuffer(cmd,meshes[dc.mesh].indexBuffer.buffer,0,VK_INDEX_TYPE_UINT32); vkCmdDrawIndexed(cmd,meshes[dc.mesh].indexCount,1,0,0,0); }
        if (fCount > 0) { vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, reflectFirePipeline); vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pbrPipeLayout, 0, 1, &reflectDescSets[frameIdx], 0, nullptr); vkCmdBindVertexBuffers(cmd,0,1,&fireBuffers[frameIdx].buffer,&zero); vkCmdDraw(cmd,6,fCount,0,0); }
        if (lCount > 0) { fk::BillboardsPushConstants bbPC{ reflectUBO.viewProj }; vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, reflectLightningPipeline); vkCmdPushConstants(cmd, billboardPipeLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(bbPC), &bbPC); vkCmdBindVertexBuffers(cmd,0,1,&lightningBuffers[frameIdx].buffer,&zero); vkCmdDraw(cmd,lCount,1,0,0); }
        vkCmdEndRenderPass(cmd);
    }

    // PASS 6: Main HDR Scene
    {
        std::array<VkClearValue, 2> cl{}; cl[0].color = { {0.005f,0.006f,0.015f,1} }; cl[1].depthStencil = { 1, 0 };
        VkRenderPassBeginInfo rpbi = vks::initializers::renderPassBeginInfo();
        rpbi.renderPass = hdrRenderPass; rpbi.framebuffer = hdrFB; rpbi.renderArea = { {0,0}, {hdrColorRT.width, hdrColorRT.height} }; rpbi.clearValueCount = 2; rpbi.pClearValues = cl.data();
        vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
        VkViewport vp = vks::initializers::viewport(float(hdrColorRT.width), float(hdrColorRT.height), 0, 1); VkRect2D rc = vks::initializers::rect2D(hdrColorRT.width, hdrColorRT.height, 0, 0);
        vkCmdSetViewport(cmd, 0, 1, &vp); vkCmdSetScissor(cmd, 0, 1, &rc);
        fk::SkyPushConstants skyPC{ glm::vec4(game.totalTime, game.lightningFlash, r.outdoor ? 1.0f : 0.0f, game.phase == fk::GamePhase::Victory ? 1.0f : 0.0f), glm::vec4(1, 0, float(hdrColorRT.width)/float(hdrColorRT.height), r.outdoor ? 1.0f : 0.0f) };
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, skyPipeline); vkCmdPushConstants(cmd, skyPipeLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(skyPC), &skyPC); vkCmdDraw(cmd,3,1,0,0);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pbrPipeLayout, 0, 1, &sceneDescSets[frameIdx], 0, nullptr);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pbrOpaquePipeline);
        for (const auto& dc : opaqueDraws) { if (meshes[dc.mesh].indexCount == 0) continue; vkCmdPushConstants(cmd, pbrPipeLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(fk::ObjectPushConstants), &dc.pc); vkCmdBindVertexBuffers(cmd,0,1,&meshes[dc.mesh].vertexBuffer.buffer,&zero); vkCmdBindIndexBuffer(cmd,meshes[dc.mesh].indexBuffer.buffer,0,VK_INDEX_TYPE_UINT32); vkCmdDrawIndexed(cmd,meshes[dc.mesh].indexCount,1,0,0,0); }
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pbrAlphaPipeline);
        for (const auto& dc : alphaDraws) { if (meshes[dc.mesh].indexCount == 0) continue; vkCmdPushConstants(cmd, pbrPipeLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(fk::ObjectPushConstants), &dc.pc); vkCmdBindVertexBuffers(cmd,0,1,&meshes[dc.mesh].vertexBuffer.buffer,&zero); vkCmdBindIndexBuffer(cmd,meshes[dc.mesh].indexBuffer.buffer,0,VK_INDEX_TYPE_UINT32); vkCmdDrawIndexed(cmd,meshes[dc.mesh].indexCount,1,0,0,0); }
        if (!volItems.empty()) { vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, volPipeline); vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, volPipeLayout, 0, 1, &volDescSets[frameIdx], 0, nullptr); for (const auto& vi : volItems) { vkCmdPushConstants(cmd, volPipeLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(fk::VolumetricPushConstants), &vi.pc); vkCmdDraw(cmd,6,1,0,0); } }
        if (fCount > 0) { vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, firePipeline); vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pbrPipeLayout, 0, 1, &sceneDescSets[frameIdx], 0, nullptr); vkCmdBindVertexBuffers(cmd,0,1,&fireBuffers[frameIdx].buffer,&zero); vkCmdDraw(cmd,6,fCount,0,0); }
        if (pCount > 0) { fk::BillboardsPushConstants bbPC{ currentUBO.viewProj }; vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, particlePipeline); vkCmdPushConstants(cmd, billboardPipeLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(bbPC), &bbPC); vkCmdBindVertexBuffers(cmd,0,1,&particleBuffers[frameIdx].buffer,&zero); vkCmdDraw(cmd,6,pCount,0,0); }
        if (lCount > 0) { fk::BillboardsPushConstants bbPC{ currentUBO.viewProj }; vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, lightningPipeline); vkCmdPushConstants(cmd, billboardPipeLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(bbPC), &bbPC); vkCmdBindVertexBuffers(cmd,0,1,&lightningBuffers[frameIdx].buffer,&zero); vkCmdDraw(cmd,lCount,1,0,0); }
        vkCmdEndRenderPass(cmd);
    }

    // PASS 7 & 8: Bloom Pyramid + Composite + ImGui
    {
        uint32_t mipCount = (quality == fk::QualityLevel::Ultra) ? fk::BLOOM_MIP_COUNT : (quality == fk::QualityLevel::Balanced ? 4u : 3u);
        for (uint32_t m = 0; m < mipCount; ++m) {
            const auto& dst = bloomMips[m];
            VkViewport vp = vks::initializers::viewport(float(dst.width), float(dst.height), 0, 1); VkRect2D rc = vks::initializers::rect2D(dst.width, dst.height, 0, 0);
            VkRenderPassBeginInfo rpbi = vks::initializers::renderPassBeginInfo(); rpbi.renderPass = bloomDownRenderPass; rpbi.framebuffer = bloomFBs[m]; rpbi.renderArea = { {0,0}, {dst.width, dst.height} }; rpbi.clearValueCount = 0; rpbi.pClearValues = nullptr;
            vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE); vkCmdSetViewport(cmd,0,1,&vp); vkCmdSetScissor(cmd,0,1,&rc);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bloomDownPipeline);
            VkDescriptorSet srcSet = (m == 0) ? bloomSrcHDRSet : bloomMipSets[m - 1];
            uint32_t sW = (m == 0) ? hdrColorRT.width : bloomMips[m - 1].width, sH = (m == 0) ? hdrColorRT.height : bloomMips[m - 1].height;
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bloomPipeLayout, 0, 1, &srcSet, 0, nullptr);
            fk::BloomPushConstants bpc{{1.0f/float(sW),1.0f/float(sH)},1.0f,(m==0)?1.0f:0.0f}; vkCmdPushConstants(cmd, bloomPipeLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(bpc), &bpc);
            vkCmdDraw(cmd,3,1,0,0); vkCmdEndRenderPass(cmd);
        }
        for (int m = static_cast<int>(mipCount) - 2; m >= 0; --m) {
            const auto& dst = bloomMips[m]; const auto& src = bloomMips[m + 1];
            transitionImage(cmd, dst.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);
            VkViewport vp = vks::initializers::viewport(float(dst.width), float(dst.height), 0, 1); VkRect2D rc = vks::initializers::rect2D(dst.width, dst.height, 0, 0);
            VkRenderPassBeginInfo rpbi = vks::initializers::renderPassBeginInfo(); rpbi.renderPass = bloomUpRenderPass; rpbi.framebuffer = bloomFBs[m]; rpbi.renderArea = { {0,0}, {dst.width, dst.height} };
            vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE); vkCmdSetViewport(cmd,0,1,&vp); vkCmdSetScissor(cmd,0,1,&rc);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bloomUpPipeline); vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bloomPipeLayout, 0, 1, &bloomMipSets[m + 1], 0, nullptr);
            fk::BloomPushConstants bpc{{1.0f/float(src.width),1.0f/float(src.height)},1.25f,0.0f}; vkCmdPushConstants(cmd, bloomPipeLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(bpc), &bpc);
            vkCmdDraw(cmd,3,1,0,0); vkCmdEndRenderPass(cmd);
        }
        std::array<VkClearValue, 2> cl{}; cl[0].color = { {0,0,0,1} }; cl[1].depthStencil = { 1, 0 };
        VkRenderPassBeginInfo rpbi = vks::initializers::renderPassBeginInfo(); rpbi.renderPass = renderPass; rpbi.framebuffer = frameBuffers[currentImageIndex]; rpbi.renderArea = { {0,0}, {width, height} }; rpbi.clearValueCount = 2; rpbi.pClearValues = cl.data();
        vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
        VkViewport vp = vks::initializers::viewport(float(width), float(height), 0, 1); VkRect2D rc = vks::initializers::rect2D(width, height, 0, 0);
        vkCmdSetViewport(cmd,0,1,&vp); vkCmdSetScissor(cmd,0,1,&rc);
        float bpmNorm = glm::clamp((game.bpm - fk::BPM_BASE) / (fk::BPM_FATAL - fk::BPM_BASE), 0.0f, 1.0f);
        bool isSRGB = (swapChain.colorFormat == VK_FORMAT_B8G8R8A8_SRGB || swapChain.colorFormat == VK_FORMAT_R8G8B8A8_SRGB || swapChain.colorFormat == VK_FORMAT_A8B8G8R8_SRGB_PACK32);
        fk::PostPushConstants postPC{ glm::vec4(bpmNorm, game.heartbeatPulse, game.lightningFlash, game.totalTime), glm::vec4(isSRGB ? 1.25f : -1.25f, 0.42f, 0.46f, game.gameOverFade), glm::vec4(game.roomTransitionFade, 0, 0, 0) };
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, postPipeline); vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, postPipeLayout, 0, 1, &postDescSet, 0, nullptr);
        vkCmdPushConstants(cmd, postPipeLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(postPC), &postPC); vkCmdDraw(cmd,3,1,0,0);
        if (uiInitialized) ui.draw(cmd, frameIdx);
        vkCmdEndRenderPass(cmd);
    }
    VK_CHECK_RESULT(vkEndCommandBuffer(cmd));
}

void FrankensteinApp::updateGameHUD() {
    if (!uiInitialized) return;
    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(float(width), float(height)); io.DeltaTime = std::max(frameTimer, 1.0f / 240.0f);
    io.MousePos = ImVec2(mouseState.position.x, mouseState.position.y);
    io.MouseDown[0] = mouseState.buttons.left; io.MouseDown[1] = mouseState.buttons.right; io.MouseDown[2] = mouseState.buttons.middle;
    ImGui::NewFrame();

    const fk::RoomData& r = logic.activeRoom(game);
    const float W = float(width), H = float(height);
    const ImGuiWindowFlags noDecor = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse;

    if (game.phase == fk::GamePhase::Playing && game.roomTransitionFade < 0.35f) {
        ImGui::SetNextWindowPos({0,0}, ImGuiCond_Always); ImGui::SetNextWindowSize({W,H}, ImGuiCond_Always);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, {0,0,0,0}); ImGui::PushStyleColor(ImGuiCol_Border, {0,0,0,0});
        ImGui::Begin("##WorldMarkers", nullptr, noDecor | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImDrawList* wdl = ImGui::GetWindowDrawList();

        // Marked Grave DIG indicators & progress bar
        for (const auto& pr : r.props) {
            if (pr.type == fk::PropType::GraveMound && pr.isMarkedGrave && !pr.dug) {
                ImVec2 sp; float bob = std::sin(game.totalTime * 5.0f) * 5.0f;
                if (!worldToScreen(pr.pos + glm::vec3(0, 0.95f, 0), currentUBO.viewProj, W, H, sp)) continue;
                ImVec2 tip(sp.x, sp.y + bob);
                wdl->AddTriangleFilled({tip.x-8,tip.y-12}, {tip.x+8,tip.y-12}, tip, IM_COL32(255,214,72,235));
                if (pr.digProgress > 0.01f || glm::distance(glm::vec2(game.playerPos.x, game.playerPos.z), glm::vec2(pr.pos.x, pr.pos.z)) < 3.4f) {
                    float bw = 64.0f, bh = 9.0f; ImVec2 a(sp.x-bw*0.5f, sp.y-30), b(a.x+bw, a.y+bh);
                    wdl->AddRectFilled(a, b, IM_COL32(14,12,18,220), 3.0f);
                    wdl->AddRectFilled({a.x+1,a.y+1}, {a.x+1+(bw-2)*pr.digProgress,b.y-1}, IM_COL32(255,206,64,250), 2.0f);
                    wdl->AddRect(a, b, IM_COL32(240,200,100,240), 3.0f, 0, 1.2f);
                    char dBuf[24]; snprintf(dBuf, sizeof(dBuf), "DIG %d/3", static_cast<int>(std::round(pr.digProgress * 3.0f)));
                    ImVec2 ts = ImGui::CalcTextSize(dBuf);
                    wdl->AddText({sp.x-ts.x*0.5f+1,a.y-16}, IM_COL32(0,0,0,220), dBuf); wdl->AddText({sp.x-ts.x*0.5f,a.y-17}, IM_COL32(255,228,120,255), dBuf);
                } else {
                    ImVec2 ts = ImGui::CalcTextSize("DIG");
                    wdl->AddText({sp.x-ts.x*0.5f+1,sp.y+bob-29}, IM_COL32(0,0,0,210), "DIG"); wdl->AddText({sp.x-ts.x*0.5f,sp.y+bob-30}, IM_COL32(255,224,108,235), "DIG");
                }
            }
            // Finale Tower Lab Tesla Coil Labels (A/B/C: I/II/III + Target: II-III-I!)
            if (r.hasFrankieSlab && pr.type == fk::PropType::TeslaCoil && pr.dialIndex >= 0) {
                ImVec2 sp;
                if (worldToScreen(pr.pos + glm::vec3(0, 3.35f, 0), currentUBO.viewProj, W, H, sp)) {
                    auto tgt = fk::GameLogic::puzzleTarget();
                    int lvl = game.coilLevels[pr.dialIndex];
                    bool ok = (lvl == tgt[pr.dialIndex]);
                    char cBuf[32]; snprintf(cBuf, sizeof(cBuf), "%c: %s%s", char('A' + pr.dialIndex), romanStr(lvl), ok ? " [OK]" : "");
                    ImVec2 ts = ImGui::CalcTextSize(cBuf);
                    wdl->AddRectFilled({sp.x-ts.x*0.5f-6, sp.y-10}, {sp.x+ts.x*0.5f+6, sp.y+ts.y+4}, IM_COL32(12,14,22,220), 4.0f);
                    wdl->AddText({sp.x-ts.x*0.5f, sp.y-3}, ok ? IM_COL32(95,255,155,255) : IM_COL32(215,185,255,255), cBuf);
                }
            }
        }
        if (r.hasFrankieSlab) {
            ImVec2 cp;
            if (worldToScreen(r.switchPos + glm::vec3(0, 2.25f, 0), currentUBO.viewProj, W, H, cp)) {
                const char* cTxt = !game.fusePlaced ? "INSERT FUSE [E]" : (!game.puzzleSolved ? "TARGET: II - III - I" : "PULL LEVER [E]!");
                ImVec2 ts = ImGui::CalcTextSize(cTxt);
                wdl->AddRectFilled({cp.x-ts.x*0.5f-6, cp.y-6}, {cp.x+ts.x*0.5f+6, cp.y+ts.y+6}, IM_COL32(16,12,24,230), 4.0f);
                wdl->AddText({cp.x-ts.x*0.5f, cp.y}, game.puzzleSolved ? IM_COL32(95,255,155,255) : IM_COL32(255,216,96,255), cTxt);
            }
            if (!game.organsPlaced) {
                ImVec2 op;
                if (worldToScreen(r.slabPos + glm::vec3(0, 2.1f, 0), currentUBO.viewProj, W, H, op)) {
                    const char* oTxt = "[E] INSTALL 5 ORGANS";
                    ImVec2 ts = ImGui::CalcTextSize(oTxt);
                    wdl->AddRectFilled({op.x-ts.x*0.5f-6, op.y-6}, {op.x+ts.x*0.5f+6, op.y+ts.y+6}, IM_COL32(16,12,24,220), 4.0f);
                    wdl->AddText({op.x-ts.x*0.5f, op.y}, IM_COL32(255,228,120,255), oTxt);
                }
            }
        }
        if (game.slashTimer > 0.0f) {
            ImVec2 sc;
            if (worldToScreen(game.slashCenter, currentUBO.viewProj, W, H, sc)) {
                float u = game.slashTimer / 0.28f; int a = static_cast<int>(u * 235.0f);
                for (int k = 0; k < 10; ++k) {
                    float t0 = -1.2f + k * 0.24f, t1 = t0 + 0.24f, rad = 34.0f + (1.0f - u) * 18.0f;
                    wdl->AddLine({sc.x+std::cos(t0)*rad, sc.y+std::sin(t0)*rad*0.65f}, {sc.x+std::cos(t1)*rad, sc.y+std::sin(t1)*rad*0.65f}, IM_COL32(255,236,150,a), 5.0f*u+1.5f);
                }
            }
        }
        for (const auto& e : game.enemies) {
            ImVec2 hp;
            if (!worldToScreen(e.pos + glm::vec3(0, 2.05f, 0), currentUBO.viewProj, W, H, hp)) continue;
            if (e.stunTimer > 0.0f) for (int k = 0; k < 3; ++k) {
                float ang = game.totalTime * 6.5f + k * 2.094f;
                wdl->AddCircleFilled({hp.x+std::cos(ang)*16.0f, hp.y+std::sin(ang)*5.5f}, 3.8f, IM_COL32(255,232,92,250));
            }
            if (e.hp < 3) for (int h = 0; h < 3; ++h) {
                ImVec2 pc(hp.x - 14.0f + h * 14.0f, hp.y - 14.0f);
                wdl->AddCircleFilled(pc, 4.0f, (h < e.hp) ? IM_COL32(240,72,72,240) : IM_COL32(36,26,28,190));
                wdl->AddCircle(pc, 4.0f, IM_COL32(220,190,150,200), 8, 1.0f);
            }
        }
        if (game.bonkTimer > 0.0f && !game.bonkText.empty()) {
            ImVec2 bp;
            if (worldToScreen(game.bonkWorldPos + glm::vec3(0, (0.72f - game.bonkTimer) * 0.9f, 0), currentUBO.viewProj, W, H, bp)) {
                int al = static_cast<int>(std::min(1.0f, game.bonkTimer * 2.2f) * 255.0f);
                ImVec2 ts = ImGui::CalcTextSize(game.bonkText.c_str());
                wdl->AddText({bp.x-ts.x*0.5f+2, bp.y+2}, IM_COL32(0,0,0,al), game.bonkText.c_str());
                wdl->AddText({bp.x-ts.x*0.5f,   bp.y},   IM_COL32(255,224,72,al), game.bonkText.c_str());
            }
        }
        ImGui::End(); ImGui::PopStyleColor(2);
    }

    if (game.phase == fk::GamePhase::Title) {
        ImGui::SetNextWindowPos({W*0.5f, H*0.42f}, ImGuiCond_Always, {0.5f,0.5f}); ImGui::SetNextWindowSize({580,0});
        ImGui::Begin("##Title", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::SetWindowFontScale(1.75f); const char* t1 = "BRIDE OF FRANKENSTEIN";
        ImGui::SetCursorPosX((580.0f - ImGui::CalcTextSize(t1).x) * 0.5f); ImGui::TextColored({0.95f,0.88f,0.68f,1}, "%s", t1); ImGui::SetWindowFontScale(1.0f);
        ImGui::Spacing(); const char* sub = "Castle Frankenstein | 1987 Isometric Reimagining";
        ImGui::SetCursorPosX((580.0f - ImGui::CalcTextSize(sub).x) * 0.5f); ImGui::TextColored({0.75f,0.78f,0.92f,0.95f}, "%s", sub);
        ImGui::Separator(); ImGui::Spacing();
        ImGui::TextWrapped("Explore 36 rooms, narrow chasm tunnels, crumbling pillars & a round spiral tower. Gather 5 Organs + Fuse, solve the II-III-I coil puzzle, and watch Frankie awaken!");
        ImGui::Spacing(); ImGui::TextColored({0.86f,0.88f,0.98f,0.95f}, "WASD: Move | E: Action | SPACE: Jump | F1: GFX | F2: Stage Warp");
        ImGui::Spacing(); ImGui::SetCursorPosX((580.0f - 220.0f) * 0.5f);
        if (ImGui::Button("PLAY  [ENTER / SPACE]", {220, 40})) pendingInput.startPressed = true;
        ImGui::End();
    } else if (!(game.phase == fk::GamePhase::Victory && game.victoryTimer < 7.0f)) {
        // Hide HUD cleanly during the 7s cinematic lightning awakening cutscene!
        ImGui::SetNextWindowPos({14,14}, ImGuiCond_Always); ImGui::SetNextWindowSize({246,112});
        ImGui::Begin("##ECG", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        float bpmNorm = glm::clamp((game.bpm - fk::BPM_BASE) / (fk::BPM_FATAL - fk::BPM_BASE), 0.0f, 1.0f);
        ImVec4 ecgCol = bpmNorm < 0.4f ? ImVec4(0.28f,0.96f,0.62f,1) : (bpmNorm < 0.72f ? ImVec4(1,0.76f,0.22f,1) : ImVec4(1,0.22f,0.28f,1));
        ImGui::TextColored(ecgCol, "PULSE: %.0f BPM", game.bpm);
        if (game.inSanctuary) { ImGui::SameLine(); ImGui::TextColored({0.45f,0.96f,1,1}, " [CALM]"); }
        else if (r.dark && !game.hasLamp) { ImGui::SameLine(); ImGui::TextColored({1,0.45f,0.28f,1}, " [DARK]"); }
        ImVec2 p0 = ImGui::GetCursorScreenPos(); float gw = 222.0f, gh = 42.0f; ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(p0, {p0.x+gw, p0.y+gh}, IM_COL32(6,10,14,235), 4.0f);
        dl->AddLine({p0.x,p0.y+gh*0.62f}, {p0.x+gw,p0.y+gh*0.62f}, IM_COL32(48,72,68,120));
        const size_t N = game.ecgHistory.size();
        for (size_t i = 1; i < N; ++i) {
            float v0 = game.ecgHistory[(game.ecgWriteIdx+i-1)%N], v1 = game.ecgHistory[(game.ecgWriteIdx+i)%N];
            dl->AddLine({p0.x+(float(i-1)/float(N-1))*gw, p0.y+gh*0.62f-v0*gh*0.5f}, {p0.x+(float(i)/float(N-1))*gw, p0.y+gh*0.62f-v1*gh*0.5f}, ImGui::ColorConvertFloat4ToU32(ecgCol), 2.0f);
        }
        ImGui::SetCursorScreenPos({p0.x, p0.y+gh+5}); char qBuf[64]; snprintf(qBuf, sizeof(qBuf), "GFX [F1]: %s  %.0f FPS", fk::qualityName(quality), fpsSmooth);
        if (ImGui::Button(qBuf, {gw, 22})) cycleQuality();
        ImGui::End();

        ImGui::SetNextWindowPos({W*0.5f,14}, ImGuiCond_Always, {0.5f,0}); ImGui::SetNextWindowSize({496,72});
        ImGui::Begin("##Organs", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::SetCursorPosX(36.0f);
        for (int i = 0; i < static_cast<int>(fk::OrganType::Count); ++i) {
            bool got = game.organsCollected[i]; if (i > 0) ImGui::SameLine(0, 20);
            ImGui::TextColored(got ? ImVec4(0.45f,1,0.72f,1) : ImVec4(0.92f,0.87f,0.74f,0.92f), "%s %s", got ? "[+]" : "[ ]", fk::organName(static_cast<fk::OrganType>(i)));
        }
        ImGui::Separator(); ImGui::TextColored({1,0.88f,0.50f,0.98f}, "%s", game.objectiveText.c_str());
        ImGui::End();

        ImGui::SetNextWindowPos({W-14,14}, ImGuiCond_Always, {1,0}); ImGui::SetNextWindowSize({158,156});
        ImGui::Begin("##Map", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored({0.92f,0.84f,0.62f,1}, "CASTLE MAP");
        ImVec2 mp = ImGui::GetCursorScreenPos(); ImDrawList* mdl = ImGui::GetWindowDrawList();
        const float cell = 19.0f, gap = 3.5f;
        for (int gy = 0; gy < fk::GRID_H; ++gy) for (int gx = 0; gx < fk::GRID_W; ++gx) {
            int id = fk::WorldData::roomId(gx, gy); bool vis = game.visited[id]; const auto& rm = game.world.getRoom(id);
            ImVec2 a(mp.x+gx*(cell+gap), mp.y+gy*(cell+gap)), b(a.x+cell, a.y+cell), cen(a.x+cell*0.5f, a.y+cell*0.5f);
            ImU32 c = IM_COL32(18,20,28,175);
            if (vis) c = (rm.zone == fk::ZoneType::Graveyard) ? IM_COL32(42,72,54,240) : (rm.zone == fk::ZoneType::Castle ? IM_COL32(98,74,54,240) : (rm.zone == fk::ZoneType::Crypt ? IM_COL32(36,56,78,240) : (rm.zone == fk::ZoneType::Sanctuary ? IM_COL32(38,148,172,248) : IM_COL32(118,64,172,248))));
            else if (rm.hasFrankieSlab) c = IM_COL32(112,46,152,130 + static_cast<int>(80 * std::sin(game.totalTime * 4.0f)));
            mdl->AddRectFilled(a, b, c, (rm.shape == fk::RoomShape::CircularTower) ? 9.5f : 2.5f);
            if (vis) {
                if (gx+1 < fk::GRID_W && rm.doors[static_cast<int>(fk::Direction::East)].state != fk::DoorState::Solid) mdl->AddLine({b.x-1,cen.y}, {b.x+gap+1,cen.y}, rm.doors[static_cast<int>(fk::Direction::East)].state == fk::DoorState::Open ? IM_COL32(215,205,170,230) : IM_COL32(240,120,70,240), 2.5f);
                if (gy > 0 && rm.doors[static_cast<int>(fk::Direction::North)].state != fk::DoorState::Solid) mdl->AddLine({cen.x,a.y-gap-1}, {cen.x,a.y+1}, rm.doors[static_cast<int>(fk::Direction::North)].state == fk::DoorState::Open ? IM_COL32(215,205,170,230) : IM_COL32(240,120,70,240), 2.5f);
            }
            if (id == game.currentRoom) { mdl->AddRect(a, b, IM_COL32(255,224,128,255), 2.5f, 0, 2.2f); mdl->AddCircleFilled(cen, 3.5f, IM_COL32(255,255,255,255)); }
        }
        ImGui::End();

        ImGui::SetNextWindowPos({14,H-14}, ImGuiCond_Always, {0,1}); ImGui::SetNextWindowSize({332,88});
        ImGui::Begin("##Room", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored({0.96f,0.90f,0.72f,1}, "%s", r.name.c_str());
        ImGui::TextColored({0.72f,0.76f,0.90f,0.95f}, "%s  [F2: Warp]", fk::zoneName(r.zone));
        ImVec2 tp = ImGui::GetCursorScreenPos(); ImDrawList* tdl = ImGui::GetWindowDrawList();
        const struct { bool has; fk::ItemType it; const char* lbl; } tools[4] = {
            {game.hasSpade,fk::ItemType::Spade,"SPADE"}, {game.hasPickaxe,fk::ItemType::Pickaxe,"PICK"},
            {game.hasLamp,fk::ItemType::Lamp,"LAMP"}, {game.hasFuse,fk::ItemType::Fuse,"FUSE"}
        };
        for (int i = 0; i < 4; ++i) {
            ImVec2 a(tp.x+i*78.0f, tp.y+3.0f), b(a.x+72.0f, a.y+30.0f);
            tdl->AddRectFilled(a, b, tools[i].has ? IM_COL32(42,36,22,235) : IM_COL32(14,16,22,190), 3.0f);
            tdl->AddRect(a, b, tools[i].has ? IM_COL32(235,195,96,240) : IM_COL32(72,70,84,130), 3.0f, 0, tools[i].has ? 1.6f : 1.0f);
            if (tools[i].has) drawItemIcon(tdl, tools[i].it, {a.x+15,a.y+15}, 22.0f);
            tdl->AddText({a.x+28,a.y+8}, tools[i].has ? IM_COL32(255,240,195,255) : IM_COL32(108,108,122,175), tools[i].lbl);
        }
        ImGui::End();

        // 12-SLOT 2-ROW INVENTORY BAR (no items ever hidden off the bar!)
        fk::ItemType activeItem = logic.activeHeldItem(game);
        ImGui::SetNextWindowPos({W-14,H-14}, ImGuiCond_Always, {1,1}); ImGui::SetNextWindowSize({356,154});
        ImGui::Begin("##Inv", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored({0.95f,0.86f,0.56f,1}, "IN HAND [TAB]: %s%s",
            activeItem == fk::ItemType::None ? "Empty" : fk::itemName(activeItem),
            (game.combatReady && (activeItem == fk::ItemType::Spade || activeItem == fk::ItemType::Pickaxe)) ? " [COMBAT!]" : "");
        ImVec2 ip = ImGui::GetCursorScreenPos(); ImDrawList* idl = ImGui::GetWindowDrawList();
        const float slotSz = 46.0f, slotGap = 8.0f, rowStep = 61.0f;
        for (int i = 0; i < 12; ++i) {
            int col = i % 6, row = i / 6;
            ImVec2 a(ip.x + col * (slotSz + slotGap), ip.y + 4.0f + row * rowStep), b(a.x + slotSz, a.y + slotSz);
            bool hasS = (i < static_cast<int>(game.inventory.size())), sel = hasS && (i == game.selectedSlot);
            idl->AddRectFilled(a, b, sel ? IM_COL32(58,46,26,245) : IM_COL32(14,16,24,215), 4.0f);
            idl->AddRect(a, b, sel ? IM_COL32(255,214,92,255) : IM_COL32(115,102,74,170), 4.0f, 0, sel ? 2.6f : 1.0f);
            if (hasS) {
                fk::ItemType it = game.inventory[i];
                drawItemIcon(idl, it, {a.x+slotSz*0.5f, a.y+slotSz*0.44f}, 34.0f);
                const char* sn = fk::itemShortName(it); ImVec2 ts = ImGui::CalcTextSize(sn);
                idl->AddText({a.x+(slotSz-ts.x)*0.5f, b.y}, sel ? IM_COL32(255,238,160,255) : IM_COL32(205,200,188,220), sn);
            }
        }
        ImGui::End();

        if (game.roomBannerTimer > 0.0f && game.transitionState == 0) {
            float a = std::min(1.0f, game.roomBannerTimer * 0.85f);
            ImGui::SetNextWindowPos({W*0.5f,108}, ImGuiCond_Always, {0.5f,0});
            ImGui::Begin("##Banner", nullptr, noDecor | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
            ImGui::SetWindowFontScale(1.30f); ImGui::TextColored({0.98f,0.92f,0.72f,a}, "%s", r.name.c_str()); ImGui::SetWindowFontScale(1.0f);
            ImGui::End();
        }
        if (!game.actionPrompt.empty()) {
            ImGui::SetNextWindowPos({W*0.5f,H-106}, ImGuiCond_Always, {0.5f,1});
            ImGui::Begin("##Prompt", nullptr, noDecor | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
            ImGui::TextColored({1,0.90f,0.52f,1}, "%s", game.actionPrompt.c_str()); ImGui::End();
        }
        if (game.toastTimer > 0.0f && !game.toastText.empty()) {
            ImGui::SetNextWindowPos({W*0.5f,H-144}, ImGuiCond_Always, {0.5f,1});
            ImGui::Begin("##Toast", nullptr, noDecor | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
            ImGui::TextColored({0.95f,0.92f,0.86f,1}, "%s", game.toastText.c_str()); ImGui::End();
        }
    }

    if (game.phase == fk::GamePhase::Paused) {
        ImGui::SetNextWindowPos({W*0.5f,H*0.5f}, ImGuiCond_Always, {0.5f,0.5f}); ImGui::SetNextWindowSize({320,0});
        ImGui::Begin("##Paused", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored({0.95f,0.88f,0.68f,1}, "PAUSED"); ImGui::Separator();
        if (ImGui::Button("Resume  [ESC]", {-1,34})) pendingInput.pausePressed = true;
        if (ImGui::Button("Restart  [R]", {-1,34})) pendingInput.restartPressed = true;
        ImGui::End();
    } else if (game.phase == fk::GamePhase::Victory && game.victoryTimer >= 7.0f) {
        // Show Victory modal ONLY AFTER the full 7-second lightning awakening cutscene!
        ImGui::SetNextWindowPos({W*0.5f,H*0.5f}, ImGuiCond_Always, {0.5f,0.5f}); ImGui::SetNextWindowSize({460,0});
        ImGui::Begin("##Victory", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::SetWindowFontScale(1.6f); ImGui::TextColored({0.48f,1,0.72f,1}, "IT'S ALIVE!  IT'S ALIVE!"); ImGui::SetWindowFontScale(1.0f); ImGui::Separator();
        ImGui::TextWrapped("Lightning courses through the Tesla coils and Frankie rises from the slab! The Bride of Frankenstein has triumphed."); ImGui::Spacing();
        ImGui::Text("Rooms: %d / %d  |  Prisoners: %d / 3  |  Steps: %d", static_cast<int>(std::count(game.visited.begin(), game.visited.end(), true)), fk::ROOM_COUNT, game.prisonersFreed, game.stepCount);
        ImGui::Spacing(); if (ImGui::Button("PLAY AGAIN  [R]", {-1,38})) pendingInput.restartPressed = true;
        ImGui::End();
    } else if (game.phase == fk::GamePhase::GameOver) {
        ImGui::SetNextWindowPos({W*0.5f,H*0.5f}, ImGuiCond_Always, {0.5f,0.5f}); ImGui::SetNextWindowSize({420,0});
        ImGui::Begin("##GameOver", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::SetWindowFontScale(1.6f); ImGui::TextColored({1,0.25f,0.30f,1}, "CARDIAC ARREST"); ImGui::SetWindowFontScale(1.0f); ImGui::Separator();
        ImGui::TextWrapped("Your heart reached 200 BPM in Castle Frankenstein. Retreat to glowing Sanctuary Cloisters or carry Calming Elixirs."); ImGui::Spacing();
        if (ImGui::Button("TRY AGAIN  [R]", {-1,38})) pendingInput.restartPressed = true;
        ImGui::End();
    }

    ImGui::Render();
    ui.update(currentBuffer);
}

void FrankensteinApp::render() {
    if (!prepared) return;
    float dt = std::max(frameTimer, 1.0f / 240.0f);
    fpsSmooth = fpsSmooth * 0.9f + (1.0f / dt) * 0.1f;

    fk::InputState in{}; gatherInput(in);
    logic.update(game, in, dt);

    VK_CHECK_RESULT(vkWaitForFences(device, 1, &waitFences[currentBuffer], VK_TRUE, UINT64_MAX));
    VkResult acq = swapChain.acquireNextImage(presentCompleteSemaphores[currentBuffer], currentImageIndex);
    if (acq == VK_ERROR_OUT_OF_DATE_KHR) { windowResize(); return; }
    else if (acq != VK_SUCCESS && acq != VK_SUBOPTIMAL_KHR) VK_CHECK_RESULT(acq);
    VK_CHECK_RESULT(vkResetFences(device, 1, &waitFences[currentBuffer]));

    updateFrameUBO(currentBuffer);
    buildSceneDraws(dt);
    updateGameHUD();
    recordCommandBuffer(drawCmdBuffers[currentBuffer], currentBuffer);
    submitFrame(false);
}
