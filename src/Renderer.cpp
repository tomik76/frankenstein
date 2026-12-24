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
#elif defined(VK_USE_PLATFORM_WAYLAND_KHR)
constexpr uint32_t FK_KEY_TAB = KEY_TAB;
constexpr uint32_t FK_KEY_F1  = KEY_F1;
#else
constexpr uint32_t FK_KEY_TAB = 0x17; // X11/XCB Tab
constexpr uint32_t FK_KEY_F1  = 0x43; // X11/XCB F1
#endif

namespace {

inline glm::mat4 makeTransform(glm::vec3 pos, float yaw = 0.0f, glm::vec3 scale = glm::vec3(1.0f)) {
    glm::mat4 m(1.0f);
    m = glm::translate(m, pos);
    m = glm::rotate(m, yaw, glm::vec3(0.0f, 1.0f, 0.0f));
    m = glm::scale(m, scale);
    return m;
}

inline fk::ObjectPushConstants makePC(
    glm::mat4 model,
    glm::vec4 baseColor,
    glm::vec4 emissiveLayer,
    float roughMul = 1.0f,
    float metalMul = 1.0f,
    float uvScale = 1.0f,
    float flags = 0.0f,
    float pomScale = 0.0f,
    float rimStrength = 0.25f,
    float swayAmp = 0.0f)
{
    fk::ObjectPushConstants pc{};
    pc.model = model;
    pc.baseColor = baseColor;
    pc.emissiveLayer = emissiveLayer;
    pc.matParams = glm::vec4(roughMul, metalMul, uvScale, flags);
    pc.extra = glm::vec4(pomScale, rimStrength, 0.0f, swayAmp);
    return pc;
}

inline fk::ObjectPushConstants withFlag(fk::ObjectPushConstants pc, float flagBit) {
    int f = static_cast<int>(pc.matParams.w + 0.5f) | static_cast<int>(flagBit + 0.5f);
    pc.matParams.w = static_cast<float>(f);
    return pc;
}

// Project 3D world point to ImGui screen coordinates (Vulkan Y-flipped ortho matrix)
inline bool worldToScreen(const glm::vec3& wp, const glm::mat4& viewProj, float W, float H, ImVec2& outPos) {
    glm::vec4 c = viewProj * glm::vec4(wp, 1.0f);
    if (std::abs(c.w) < 1e-5f) return false;
    glm::vec3 ndc(c.x / c.w, c.y / c.w, c.z / c.w);
    if (ndc.x < -1.1f || ndc.x > 1.1f || ndc.y < -1.1f || ndc.y > 1.1f) return false;
    outPos.x = (ndc.x * 0.5f + 0.5f) * W;
    outPos.y = (ndc.y * 0.5f + 0.5f) * H;
    return true;
}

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
        ImU32 wood = IM_COL32(182, 132, 82, 255);
        ImU32 steel = IM_COL32(208, 218, 232, 255);
        dl->AddLine(ImVec2(c.x - s * 0.28f, c.y - s * 0.30f), ImVec2(c.x + s * 0.08f, c.y + s * 0.08f), wood, 3.5f);
        dl->AddLine(ImVec2(c.x - s * 0.36f, c.y - s * 0.22f), ImVec2(c.x - s * 0.20f, c.y - s * 0.38f), wood, 3.0f);
        dl->AddTriangleFilled(
            ImVec2(c.x + s * 0.02f, c.y + s * 0.14f),
            ImVec2(c.x + s * 0.18f, c.y - s * 0.02f),
            ImVec2(c.x + s * 0.36f, c.y + s * 0.34f), steel);
        dl->AddTriangleFilled(
            ImVec2(c.x + s * 0.00f, c.y + s * 0.12f),
            ImVec2(c.x + s * 0.16f, c.y - s * 0.04f),
            ImVec2(c.x + s * 0.06f, c.y + s * 0.06f), dark);
    } else if (item == fk::ItemType::Pickaxe) {
        ImU32 wood = IM_COL32(182, 132, 82, 255);
        ImU32 steel = IM_COL32(205, 218, 240, 255);
        dl->AddLine(ImVec2(c.x - s * 0.24f, c.y + s * 0.30f), ImVec2(c.x + s * 0.20f, c.y - s * 0.20f), wood, 3.6f);
        dl->AddLine(ImVec2(c.x - s * 0.16f, c.y - s * 0.28f), ImVec2(c.x + s * 0.22f, c.y - s * 0.22f), steel, 4.0f);
        dl->AddLine(ImVec2(c.x + s * 0.22f, c.y - s * 0.22f), ImVec2(c.x + s * 0.36f, c.y + s * 0.06f), steel, 3.5f);
        dl->AddLine(ImVec2(c.x - s * 0.16f, c.y - s * 0.28f), ImVec2(c.x - s * 0.32f, c.y - s * 0.12f), steel, 3.2f);
    } else if (item == fk::ItemType::Lamp) {
        ImU32 brass = IM_COL32(226, 178, 86, 255);
        ImU32 glow  = IM_COL32(255, 210, 96, 255);
        dl->AddCircleFilled(ImVec2(c.x, c.y + s * 0.04f), s * 0.22f, IM_COL32(255, 165, 50, 90));
        dl->AddRectFilled(ImVec2(c.x - s * 0.16f, c.y - s * 0.12f), ImVec2(c.x + s * 0.16f, c.y + s * 0.22f), glow, 3.0f);
        dl->AddRect(ImVec2(c.x - s * 0.19f, c.y - s * 0.14f), ImVec2(c.x + s * 0.19f, c.y + s * 0.24f), brass, 2.0f, 0, 2.5f);
        dl->AddCircle(ImVec2(c.x, c.y - s * 0.24f), s * 0.10f, brass, 12, 2.2f);
        dl->AddLine(ImVec2(c.x - s * 0.24f, c.y + s * 0.26f), ImVec2(c.x + s * 0.24f, c.y + s * 0.26f), brass, 3.0f);
    } else if (item == fk::ItemType::Elixir) {
        ImU32 glass = IM_COL32(72, 236, 210, 255);
        ImU32 cork  = IM_COL32(180, 130, 82, 255);
        dl->AddCircleFilled(ImVec2(c.x, c.y + s * 0.10f), s * 0.22f, glass, 16);
        dl->AddRectFilled(ImVec2(c.x - s * 0.08f, c.y - s * 0.22f), ImVec2(c.x + s * 0.08f, c.y - s * 0.04f), glass);
        dl->AddRectFilled(ImVec2(c.x - s * 0.10f, c.y - s * 0.30f), ImVec2(c.x + s * 0.10f, c.y - s * 0.20f), cork);
        dl->AddCircleFilled(ImVec2(c.x - s * 0.07f, c.y + s * 0.03f), s * 0.055f, IM_COL32(230, 255, 250, 220));
    } else if (item == fk::ItemType::Fuse) {
        ImU32 brass = IM_COL32(235, 196, 86, 255);
        ImU32 arc   = IM_COL32(168, 122, 255, 255);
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

    if (uiInitialized) {
        ui.freeResources();
        uiInitialized = false;
    }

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

    auto destroyRP = [&](VkRenderPass& rp) { if (rp != VK_NULL_HANDLE) { vkDestroyRenderPass(device, rp, nullptr); rp = VK_NULL_HANDLE; } };
    destroyRP(shadowRenderPass);
    destroyRP(pointShadowRenderPass);
    destroyRP(prepassRenderPass);
    destroyRP(ssaoRenderPass);
    destroyRP(reflectRenderPass);
    destroyRP(hdrRenderPass);
    destroyRP(bloomDownRenderPass);
    destroyRP(bloomUpRenderPass);

    auto destroyPipe = [&](VkPipeline& p) { if (p != VK_NULL_HANDLE) { vkDestroyPipeline(device, p, nullptr); p = VK_NULL_HANDLE; } };
    auto destroyLayout = [&](VkPipelineLayout& l) { if (l != VK_NULL_HANDLE) { vkDestroyPipelineLayout(device, l, nullptr); l = VK_NULL_HANDLE; } };

    destroyPipe(shadowPipeline);
    destroyPipe(pointShadowPipeline);
    destroyPipe(prepassPipeline);
    destroyPipe(ssaoPipeline);
    destroyPipe(ssaoBlurPipeline);
    destroyPipe(pbrOpaquePipeline);
    destroyPipe(pbrAlphaPipeline);
    destroyPipe(reflectOpaquePipeline);
    destroyPipe(reflectAlphaPipeline);
    destroyPipe(skyPipeline);
    destroyPipe(reflectSkyPipeline);
    destroyPipe(volPipeline);
    destroyPipe(firePipeline);
    destroyPipe(reflectFirePipeline);
    destroyPipe(particlePipeline);
    destroyPipe(lightningPipeline);
    destroyPipe(reflectLightningPipeline);
    destroyPipe(bloomDownPipeline);
    destroyPipe(bloomUpPipeline);
    destroyPipe(postPipeline);

    destroyLayout(pbrPipeLayout);
    destroyLayout(pointShadowPipeLayout);
    destroyLayout(ssaoPipeLayout);
    destroyLayout(ssaoBlurPipeLayout);
    destroyLayout(skyPipeLayout);
    destroyLayout(volPipeLayout);
    destroyLayout(billboardPipeLayout);
    destroyLayout(bloomPipeLayout);
    destroyLayout(postPipeLayout);

    if (gameDescPool != VK_NULL_HANDLE) vkDestroyDescriptorPool(device, gameDescPool, nullptr);
    auto destroyDSL = [&](VkDescriptorSetLayout& l) { if (l != VK_NULL_HANDLE) { vkDestroyDescriptorSetLayout(device, l, nullptr); l = VK_NULL_HANDLE; } };
    destroyDSL(sceneSetLayout);
    destroyDSL(pointFaceSetLayout);
    destroyDSL(ssaoSetLayout);
    destroyDSL(ssaoBlurSetLayout);
    destroyDSL(volSetLayout);
    destroyDSL(tex1SetLayout);
    destroyDSL(postSetLayout);

    for (auto& m : meshes) { m.vertexBuffer.destroy(); m.indexBuffer.destroy(); }
    for (uint32_t i = 0; i < maxConcurrentFrames; ++i) {
        frameUBOs[i].destroy();
        reflectUBOs[i].destroy();
        for (uint32_t f = 0; f < 6; ++f) pointFaceUBOs[i][f].destroy();
        fireBuffers[i].destroy();
        particleBuffers[i].destroy();
        lightningBuffers[i].destroy();
    }

    destroyTextureArray(albedoArray);
    destroyTextureArray(normalArray);
    destroyTextureArray(ormArray);

    if (pbrSampler != VK_NULL_HANDLE) vkDestroySampler(device, pbrSampler, nullptr);
    if (shadowSampler != VK_NULL_HANDLE) vkDestroySampler(device, shadowSampler, nullptr);
    if (linearClampSampler != VK_NULL_HANDLE) vkDestroySampler(device, linearClampSampler, nullptr);
}

void FrankensteinApp::autoDetectQuality() {
    std::string gpu = deviceProperties.deviceName;
    for (char& ch : gpu) ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));

    if (deviceProperties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU ||
        deviceProperties.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU ||
        gpu.find("kabini") != std::string::npos ||
        gpu.find("hd 8") != std::string::npos ||
        gpu.find("hd 7") != std::string::npos ||
        gpu.find("hd 6") != std::string::npos ||
        gpu.find("hd 4") != std::string::npos ||
        gpu.find("llvmpipe") != std::string::npos ||
        gpu.find("swiftshader") != std::string::npos) {
        quality = fk::QualityLevel::Fast;
    } else if (gpu.find("760m") != std::string::npos ||
               gpu.find("750") != std::string::npos ||
               gpu.find("660") != std::string::npos ||
               gpu.find("650") != std::string::npos ||
               gpu.find("gtx 7") != std::string::npos ||
               gpu.find("gtx 6") != std::string::npos ||
               gpu.find("gt ") != std::string::npos) {
        quality = fk::QualityLevel::Balanced;
    } else {
        quality = fk::QualityLevel::Ultra;
    }
}

void FrankensteinApp::cycleQuality() {
    int next = (static_cast<int>(quality) + 1) % 3;
    quality = static_cast<fk::QualityLevel>(next);
    game.toastText = std::string("Graphics Mode: ") + fk::qualityName(quality) + "  [F1 to cycle]";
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
    VkPipelineStageFlags dstStage, VkAccessFlags dstAccess,
    uint32_t layerCount)
{
    VkImageMemoryBarrier barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    barrier.srcAccessMask = srcAccess;
    barrier.dstAccessMask = dstAccess;
    barrier.oldLayout = oldLayout;
    barrier.newLayout = newLayout;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = img;
    barrier.subresourceRange = { aspect, 0, 1, 0, layerCount };
    vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
}

void FrankensteinApp::createImage2D(fk::RenderTarget& rt, uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags usage, VkImageAspectFlags aspect) {
    rt.width = std::max(1u, w);
    rt.height = std::max(1u, h);
    rt.format = fmt;

    VkImageCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ci.imageType = VK_IMAGE_TYPE_2D;
    ci.format = fmt;
    ci.extent = { rt.width, rt.height, 1 };
    ci.mipLevels = 1; ci.arrayLayers = 1;
    ci.samples = VK_SAMPLE_COUNT_1_BIT;
    ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    ci.usage = usage;
    ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VK_CHECK_RESULT(vkCreateImage(device, &ci, nullptr, &rt.image));

    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements(device, rt.image, &req);
    VkMemoryAllocateInfo mai{};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = req.size;
    mai.memoryTypeIndex = vulkanDevice->getMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VK_CHECK_RESULT(vkAllocateMemory(device, &mai, nullptr, &rt.memory));
    VK_CHECK_RESULT(vkBindImageMemory(device, rt.image, rt.memory, 0));

    VkImageViewCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = rt.image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = fmt;
    vi.subresourceRange = { aspect, 0, 1, 0, 1 };
    VK_CHECK_RESULT(vkCreateImageView(device, &vi, nullptr, &rt.view));
}

void FrankensteinApp::destroyRenderTarget(fk::RenderTarget& rt) {
    if (rt.view != VK_NULL_HANDLE) { vkDestroyImageView(device, rt.view, nullptr); rt.view = VK_NULL_HANDLE; }
    if (rt.image != VK_NULL_HANDLE) { vkDestroyImage(device, rt.image, nullptr); rt.image = VK_NULL_HANDLE; }
    if (rt.memory != VK_NULL_HANDLE) { vkFreeMemory(device, rt.memory, nullptr); rt.memory = VK_NULL_HANDLE; }
}

void FrankensteinApp::createDummyTexture() {
    createImage2D(dummyBlackTex, 1, 1, VK_FORMAT_R16G16B16A16_SFLOAT,
        VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);

    VkCommandBuffer cmd = vulkanDevice->createCommandBuffer(VK_COMMAND_BUFFER_LEVEL_PRIMARY, true);
    transitionImage(cmd, dummyBlackTex.image, VK_IMAGE_ASPECT_COLOR_BIT,
        VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
    VkClearColorValue zero{};
    VkImageSubresourceRange range{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    vkCmdClearColorImage(cmd, dummyBlackTex.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero, 1, &range);
    transitionImage(cmd, dummyBlackTex.image, VK_IMAGE_ASPECT_COLOR_BIT,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
    vulkanDevice->flushCommandBuffer(cmd, queue, true);
}

void FrankensteinApp::createTextureArray(fk::TextureArrayGPU& tex, const void* data, VkDeviceSize dataSize, uint32_t w, uint32_t h, uint32_t layers, VkFormat fmt) {
    tex.format = fmt;
    vks::Buffer staging;
    VK_CHECK_RESULT(vulkanDevice->createBuffer(
        VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
        &staging, dataSize, const_cast<void*>(data)));

    VkImageCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ci.imageType = VK_IMAGE_TYPE_2D;
    ci.format = fmt;
    ci.extent = { w, h, 1 };
    ci.mipLevels = 1; ci.arrayLayers = layers;
    ci.samples = VK_SAMPLE_COUNT_1_BIT;
    ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    ci.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VK_CHECK_RESULT(vkCreateImage(device, &ci, nullptr, &tex.image));

    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements(device, tex.image, &req);
    VkMemoryAllocateInfo mai{};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = req.size;
    mai.memoryTypeIndex = vulkanDevice->getMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VK_CHECK_RESULT(vkAllocateMemory(device, &mai, nullptr, &tex.memory));
    VK_CHECK_RESULT(vkBindImageMemory(device, tex.image, tex.memory, 0));

    VkCommandBuffer cmd = vulkanDevice->createCommandBuffer(VK_COMMAND_BUFFER_LEVEL_PRIMARY, true);
    transitionImage(cmd, tex.image, VK_IMAGE_ASPECT_COLOR_BIT,
        VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, layers);

    std::vector<VkBufferImageCopy> regions(layers);
    VkDeviceSize layerBytes = static_cast<VkDeviceSize>(w) * h * 4;
    for (uint32_t i = 0; i < layers; ++i) {
        regions[i] = {};
        regions[i].bufferOffset = layerBytes * i;
        regions[i].imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, i, 1 };
        regions[i].imageExtent = { w, h, 1 };
    }
    vkCmdCopyBufferToImage(cmd, staging.buffer, tex.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        static_cast<uint32_t>(regions.size()), regions.data());

    transitionImage(cmd, tex.image, VK_IMAGE_ASPECT_COLOR_BIT,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT, layers);

    vulkanDevice->flushCommandBuffer(cmd, queue, true);
    staging.destroy();

    VkImageViewCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = tex.image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY;
    vi.format = fmt;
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
    pbrInfo.magFilter = VK_FILTER_LINEAR; pbrInfo.minFilter = VK_FILTER_LINEAR;
    pbrInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    pbrInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    pbrInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    pbrInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    pbrInfo.anisotropyEnable = enabledFeatures.samplerAnisotropy;
    pbrInfo.maxAnisotropy = enabledFeatures.samplerAnisotropy ? std::min(8.0f, deviceProperties.limits.maxSamplerAnisotropy) : 1.0f;
    VK_CHECK_RESULT(vkCreateSampler(device, &pbrInfo, nullptr, &pbrSampler));

    VkSamplerCreateInfo shInfo = vks::initializers::samplerCreateInfo();
    shInfo.magFilter = VK_FILTER_LINEAR; shInfo.minFilter = VK_FILTER_LINEAR;
    shInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    shInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    shInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    shInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    shInfo.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
    shInfo.compareEnable = VK_TRUE; shInfo.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    VK_CHECK_RESULT(vkCreateSampler(device, &shInfo, nullptr, &shadowSampler));

    VkSamplerCreateInfo linInfo = vks::initializers::samplerCreateInfo();
    linInfo.magFilter = VK_FILTER_LINEAR; linInfo.minFilter = VK_FILTER_LINEAR;
    linInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    linInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    linInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    linInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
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
        const auto& md = set.meshes[i];
        if (md.vertices.empty() || md.indices.empty()) continue;
        VkDeviceSize vSize = md.vertices.size() * sizeof(fk::Vertex);
        VkDeviceSize iSize = md.indices.size() * sizeof(uint32_t);

        vks::Buffer vStage, iStage;
        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            &vStage, vSize, const_cast<fk::Vertex*>(md.vertices.data())));
        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            &iStage, iSize, const_cast<uint32_t*>(md.indices.data())));

        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &meshes[i].vertexBuffer, vSize));
        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
            VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &meshes[i].indexBuffer, iSize));

        vulkanDevice->copyBuffer(&vStage, &meshes[i].vertexBuffer, queue);
        vulkanDevice->copyBuffer(&iStage, &meshes[i].indexBuffer, queue);
        vStage.destroy();
        iStage.destroy();
        meshes[i].indexCount = static_cast<uint32_t>(md.indices.size());
    }
}

void FrankensteinApp::createDynamicBuffers() {
    for (uint32_t i = 0; i < maxConcurrentFrames; ++i) {
        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &frameUBOs[i], sizeof(fk::FrameUBO)));
        VK_CHECK_RESULT(frameUBOs[i].map());

        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &reflectUBOs[i], sizeof(fk::FrameUBO)));
        VK_CHECK_RESULT(reflectUBOs[i].map());

        for (uint32_t f = 0; f < 6; ++f) {
            VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &pointFaceUBOs[i][f], sizeof(fk::PointFaceUBO)));
            VK_CHECK_RESULT(pointFaceUBOs[i][f].map());
        }

        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &fireBuffers[i], sizeof(fk::FireInstance) * fk::MAX_FIRE_FLAMES));
        VK_CHECK_RESULT(fireBuffers[i].map());

        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &particleBuffers[i], sizeof(fk::ParticleVertex) * fk::MAX_PARTICLES));
        VK_CHECK_RESULT(particleBuffers[i].map());

        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &lightningBuffers[i], sizeof(fk::LightningVertex) * fk::MAX_LIGHTNING_VERTS));
        VK_CHECK_RESULT(lightningBuffers[i].map());
    }
}

void FrankensteinApp::createRenderPasses() {
    auto makeDepthOnlyRP = [&](VkRenderPass& outRP) {
        VkAttachmentDescription att{};
        att.format = VK_FORMAT_D32_SFLOAT; att.samples = VK_SAMPLE_COUNT_1_BIT;
        att.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR; att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        att.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE; att.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        att.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED; att.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;

        VkAttachmentReference depthRef{ 0, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };
        VkSubpassDescription sub{}; sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS; sub.pDepthStencilAttachment = &depthRef;

        std::array<VkSubpassDependency, 2> deps{};
        deps[0] = { VK_SUBPASS_EXTERNAL, 0, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, 0 };
        deps[1] = { 0, VK_SUBPASS_EXTERNAL, VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, 0 };

        VkRenderPassCreateInfo rpci{};
        rpci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpci.attachmentCount = 1; rpci.pAttachments = &att;
        rpci.subpassCount = 1; rpci.pSubpasses = &sub;
        rpci.dependencyCount = 2; rpci.pDependencies = deps.data();
        VK_CHECK_RESULT(vkCreateRenderPass(device, &rpci, nullptr, &outRP));
    };

    makeDepthOnlyRP(shadowRenderPass);
    makeDepthOnlyRP(pointShadowRenderPass);

    {
        std::array<VkAttachmentDescription, 2> atts{};
        atts[0] = { 0, VK_FORMAT_R16G16B16A16_SFLOAT, VK_SAMPLE_COUNT_1_BIT, VK_ATTACHMENT_LOAD_OP_CLEAR, VK_ATTACHMENT_STORE_OP_STORE, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        atts[1] = { 0, VK_FORMAT_D32_SFLOAT, VK_SAMPLE_COUNT_1_BIT, VK_ATTACHMENT_LOAD_OP_CLEAR, VK_ATTACHMENT_STORE_OP_STORE, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL };
        VkAttachmentReference cRef{ 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
        VkAttachmentReference dRef{ 1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };
        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = 1; sub.pColorAttachments = &cRef; sub.pDepthStencilAttachment = &dRef;

        std::array<VkSubpassDependency, 2> deps{};
        deps[0] = { VK_SUBPASS_EXTERNAL, 0, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, 0 };
        deps[1] = { 0, VK_SUBPASS_EXTERNAL, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, 0 };

        VkRenderPassCreateInfo rpci{};
        rpci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpci.attachmentCount = 2; rpci.pAttachments = atts.data();
        rpci.subpassCount = 1; rpci.pSubpasses = &sub;
        rpci.dependencyCount = 2; rpci.pDependencies = deps.data();
        VK_CHECK_RESULT(vkCreateRenderPass(device, &rpci, nullptr, &prepassRenderPass));
    }

    auto makeColorOnlyRP = [&](VkRenderPass& outRP, VkFormat fmt, VkAttachmentLoadOp loadOp, VkImageLayout initLayout) {
        VkAttachmentDescription att{ 0, fmt, VK_SAMPLE_COUNT_1_BIT, loadOp, VK_ATTACHMENT_STORE_OP_STORE, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, initLayout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkAttachmentReference cRef{ 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
        VkSubpassDescription sub{}; sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS; sub.colorAttachmentCount = 1; sub.pColorAttachments = &cRef;

        std::array<VkSubpassDependency, 2> deps{};
        deps[0] = { VK_SUBPASS_EXTERNAL, 0, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | (loadOp == VK_ATTACHMENT_LOAD_OP_LOAD ? VK_ACCESS_COLOR_ATTACHMENT_READ_BIT : 0u), 0 };
        deps[1] = { 0, VK_SUBPASS_EXTERNAL, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, 0 };

        VkRenderPassCreateInfo rpci{};
        rpci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpci.attachmentCount = 1; rpci.pAttachments = &att;
        rpci.subpassCount = 1; rpci.pSubpasses = &sub;
        rpci.dependencyCount = 2; rpci.pDependencies = deps.data();
        VK_CHECK_RESULT(vkCreateRenderPass(device, &rpci, nullptr, &outRP));
    };

    makeColorOnlyRP(ssaoRenderPass, VK_FORMAT_R8_UNORM, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED);
    makeColorOnlyRP(bloomDownRenderPass, VK_FORMAT_R16G16B16A16_SFLOAT, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED);
    makeColorOnlyRP(bloomUpRenderPass, VK_FORMAT_R16G16B16A16_SFLOAT, VK_ATTACHMENT_LOAD_OP_LOAD, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL);

    auto makeHDRRP = [&](VkRenderPass& outRP) {
        std::array<VkAttachmentDescription, 2> atts{};
        atts[0] = { 0, VK_FORMAT_R16G16B16A16_SFLOAT, VK_SAMPLE_COUNT_1_BIT, VK_ATTACHMENT_LOAD_OP_CLEAR, VK_ATTACHMENT_STORE_OP_STORE, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        atts[1] = { 0, VK_FORMAT_D32_SFLOAT, VK_SAMPLE_COUNT_1_BIT, VK_ATTACHMENT_LOAD_OP_CLEAR, VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };
        VkAttachmentReference cRef{ 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
        VkAttachmentReference dRef{ 1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };
        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = 1; sub.pColorAttachments = &cRef; sub.pDepthStencilAttachment = &dRef;

        std::array<VkSubpassDependency, 2> deps{};
        deps[0] = { VK_SUBPASS_EXTERNAL, 0, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, 0 };
        deps[1] = { 0, VK_SUBPASS_EXTERNAL, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, 0 };

        VkRenderPassCreateInfo rpci{};
        rpci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpci.attachmentCount = 2; rpci.pAttachments = atts.data();
        rpci.subpassCount = 1; rpci.pSubpasses = &sub;
        rpci.dependencyCount = 2; rpci.pDependencies = deps.data();
        VK_CHECK_RESULT(vkCreateRenderPass(device, &rpci, nullptr, &outRP));
    };

    makeHDRRP(reflectRenderPass);
    makeHDRRP(hdrRenderPass);
}

void FrankensteinApp::createStaticTargets() {
    createImage2D(shadowRT, fk::SHADOW_MAP_SIZE, fk::SHADOW_MAP_SIZE,
        VK_FORMAT_D32_SFLOAT,
        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
        VK_IMAGE_ASPECT_DEPTH_BIT);

    VkFramebufferCreateInfo fbci = vks::initializers::framebufferCreateInfo();
    fbci.renderPass = shadowRenderPass;
    fbci.attachmentCount = 1; fbci.pAttachments = &shadowRT.view;
    fbci.width = fk::SHADOW_MAP_SIZE; fbci.height = fk::SHADOW_MAP_SIZE; fbci.layers = 1;
    VK_CHECK_RESULT(vkCreateFramebuffer(device, &fbci, nullptr, &shadowFB));

    pointShadowRT.size = fk::POINT_SHADOW_SIZE;
    VkImageCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ci.flags = VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
    ci.imageType = VK_IMAGE_TYPE_2D; ci.format = VK_FORMAT_D32_SFLOAT;
    ci.extent = { pointShadowRT.size, pointShadowRT.size, 1 };
    ci.mipLevels = 1; ci.arrayLayers = 6; ci.samples = VK_SAMPLE_COUNT_1_BIT;
    ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    ci.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE; ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VK_CHECK_RESULT(vkCreateImage(device, &ci, nullptr, &pointShadowRT.image));

    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements(device, pointShadowRT.image, &req);
    VkMemoryAllocateInfo mai{};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = req.size;
    mai.memoryTypeIndex = vulkanDevice->getMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VK_CHECK_RESULT(vkAllocateMemory(device, &mai, nullptr, &pointShadowRT.memory));
    VK_CHECK_RESULT(vkBindImageMemory(device, pointShadowRT.image, pointShadowRT.memory, 0));

    VkCommandBuffer cmd = vulkanDevice->createCommandBuffer(VK_COMMAND_BUFFER_LEVEL_PRIMARY, true);
    transitionImage(cmd, pointShadowRT.image, VK_IMAGE_ASPECT_DEPTH_BIT,
        VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, 6);
    VkClearDepthStencilValue dClear{ 1.0f, 0 };
    VkImageSubresourceRange dRange{ VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 6 };
    vkCmdClearDepthStencilImage(cmd, pointShadowRT.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &dClear, 1, &dRange);
    transitionImage(cmd, pointShadowRT.image, VK_IMAGE_ASPECT_DEPTH_BIT,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT, 6);
    vulkanDevice->flushCommandBuffer(cmd, queue, true);

    VkImageViewCreateInfo cvi{};
    cvi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    cvi.image = pointShadowRT.image; cvi.viewType = VK_IMAGE_VIEW_TYPE_CUBE;
    cvi.format = VK_FORMAT_D32_SFLOAT; cvi.subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 6 };
    VK_CHECK_RESULT(vkCreateImageView(device, &cvi, nullptr, &pointShadowRT.cubeView));

    for (uint32_t f = 0; f < 6; ++f) {
        VkImageViewCreateInfo fvi{};
        fvi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        fvi.image = pointShadowRT.image; fvi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        fvi.format = VK_FORMAT_D32_SFLOAT; fvi.subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, f, 1 };
        VK_CHECK_RESULT(vkCreateImageView(device, &fvi, nullptr, &pointShadowRT.faceViews[f]));

        VkFramebufferCreateInfo ffb = vks::initializers::framebufferCreateInfo();
        ffb.renderPass = pointShadowRenderPass;
        ffb.attachmentCount = 1; ffb.pAttachments = &pointShadowRT.faceViews[f];
        ffb.width = pointShadowRT.size; ffb.height = pointShadowRT.size; ffb.layers = 1;
        VK_CHECK_RESULT(vkCreateFramebuffer(device, &ffb, nullptr, &pointShadowRT.faceFBs[f]));
    }
}

void FrankensteinApp::clearOffscreenDefaults() {
    VkCommandBuffer cmd = vulkanDevice->createCommandBuffer(VK_COMMAND_BUFFER_LEVEL_PRIMARY, true);
    VkImageSubresourceRange cRange{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    VkImageSubresourceRange dRange{ VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 1 };

    auto clearCol = [&](VkImage img, float r, float g, float b, float a) {
        transitionImage(cmd, img, VK_IMAGE_ASPECT_COLOR_BIT,
            VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
        VkClearColorValue v{}; v.float32[0] = r; v.float32[1] = g; v.float32[2] = b; v.float32[3] = a;
        vkCmdClearColorImage(cmd, img, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &v, 1, &cRange);
        transitionImage(cmd, img, VK_IMAGE_ASPECT_COLOR_BIT,
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
            VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
    };

    clearCol(prepassNormalRT.image, 0.0f, 0.0f, 1.0f, 1.0f);
    clearCol(ssaoBlurBRT.image, 1.0f, 1.0f, 1.0f, 1.0f);
    clearCol(reflectColorRT.image, 0.0f, 0.0f, 0.0f, 1.0f);

    transitionImage(cmd, prepassDepthRT.image, VK_IMAGE_ASPECT_DEPTH_BIT,
        VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
    VkClearDepthStencilValue dv{ 1.0f, 0 };
    vkCmdClearDepthStencilImage(cmd, prepassDepthRT.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &dv, 1, &dRange);
    transitionImage(cmd, prepassDepthRT.image, VK_IMAGE_ASPECT_DEPTH_BIT,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);

    vulkanDevice->flushCommandBuffer(cmd, queue, true);
}

void FrankensteinApp::createOffscreenTargets() {
    uint32_t w = std::max(1u, width);
    uint32_t h = std::max(1u, height);
    ssaoWidth = std::max(1u, w / 2); ssaoHeight = std::max(1u, h / 2);
    reflectWidth = std::max(1u, w / 2); reflectHeight = std::max(1u, h / 2);

    createImage2D(prepassNormalRT, w, h, VK_FORMAT_R16G16B16A16_SFLOAT,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    createImage2D(prepassDepthRT, w, h, VK_FORMAT_D32_SFLOAT,
        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);

    createImage2D(ssaoRT, ssaoWidth, ssaoHeight, VK_FORMAT_R8_UNORM,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    createImage2D(ssaoBlurART, ssaoWidth, ssaoHeight, VK_FORMAT_R8_UNORM,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    createImage2D(ssaoBlurBRT, ssaoWidth, ssaoHeight, VK_FORMAT_R8_UNORM,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT);

    createImage2D(reflectColorRT, reflectWidth, reflectHeight, VK_FORMAT_R16G16B16A16_SFLOAT,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    createImage2D(reflectDepthRT, reflectWidth, reflectHeight, VK_FORMAT_D32_SFLOAT,
        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);

    createImage2D(hdrColorRT, w, h, VK_FORMAT_R16G16B16A16_SFLOAT,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    createImage2D(hdrDepthRT, w, h, VK_FORMAT_D32_SFLOAT,
        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);

    uint32_t mw = std::max(1u, w / 2), mh = std::max(1u, h / 2);
    for (uint32_t m = 0; m < fk::BLOOM_MIP_COUNT; ++m) {
        createImage2D(bloomMips[m], mw, mh, VK_FORMAT_R16G16B16A16_SFLOAT,
            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
        mw = std::max(1u, mw / 2); mh = std::max(1u, mh / 2);
    }

    clearOffscreenDefaults();
    createFramebuffers();
}

void FrankensteinApp::createFramebuffers() {
    {
        std::array<VkImageView, 2> atts = { prepassNormalRT.view, prepassDepthRT.view };
        VkFramebufferCreateInfo fb = vks::initializers::framebufferCreateInfo();
        fb.renderPass = prepassRenderPass; fb.attachmentCount = 2; fb.pAttachments = atts.data();
        fb.width = prepassNormalRT.width; fb.height = prepassNormalRT.height; fb.layers = 1;
        VK_CHECK_RESULT(vkCreateFramebuffer(device, &fb, nullptr, &prepassFB));
    }
    auto makeSingleFB = [&](VkRenderPass rp, VkImageView v, uint32_t w, uint32_t h, VkFramebuffer& outFB) {
        VkFramebufferCreateInfo fb = vks::initializers::framebufferCreateInfo();
        fb.renderPass = rp; fb.attachmentCount = 1; fb.pAttachments = &v;
        fb.width = w; fb.height = h; fb.layers = 1;
        VK_CHECK_RESULT(vkCreateFramebuffer(device, &fb, nullptr, &outFB));
    };
    makeSingleFB(ssaoRenderPass, ssaoRT.view, ssaoWidth, ssaoHeight, ssaoFB);
    makeSingleFB(ssaoRenderPass, ssaoBlurART.view, ssaoWidth, ssaoHeight, ssaoBlurAFB);
    makeSingleFB(ssaoRenderPass, ssaoBlurBRT.view, ssaoWidth, ssaoHeight, ssaoBlurBFB);

    {
        std::array<VkImageView, 2> atts = { reflectColorRT.view, reflectDepthRT.view };
        VkFramebufferCreateInfo fb = vks::initializers::framebufferCreateInfo();
        fb.renderPass = reflectRenderPass; fb.attachmentCount = 2; fb.pAttachments = atts.data();
        fb.width = reflectWidth; fb.height = reflectHeight; fb.layers = 1;
        VK_CHECK_RESULT(vkCreateFramebuffer(device, &fb, nullptr, &reflectFB));
    }
    {
        std::array<VkImageView, 2> atts = { hdrColorRT.view, hdrDepthRT.view };
        VkFramebufferCreateInfo fb = vks::initializers::framebufferCreateInfo();
        fb.renderPass = hdrRenderPass; fb.attachmentCount = 2; fb.pAttachments = atts.data();
        fb.width = hdrColorRT.width; fb.height = hdrColorRT.height; fb.layers = 1;
        VK_CHECK_RESULT(vkCreateFramebuffer(device, &fb, nullptr, &hdrFB));
    }
    for (uint32_t m = 0; m < fk::BLOOM_MIP_COUNT; ++m) {
        makeSingleFB(bloomDownRenderPass, bloomMips[m].view, bloomMips[m].width, bloomMips[m].height, bloomFBs[m]);
    }
}

void FrankensteinApp::destroyOffscreenTargets() {
    auto destroyFB = [&](VkFramebuffer& fb) { if (fb != VK_NULL_HANDLE) { vkDestroyFramebuffer(device, fb, nullptr); fb = VK_NULL_HANDLE; } };
    destroyFB(prepassFB); destroyFB(ssaoFB); destroyFB(ssaoBlurAFB); destroyFB(ssaoBlurBFB);
    destroyFB(reflectFB); destroyFB(hdrFB);
    for (uint32_t m = 0; m < fk::BLOOM_MIP_COUNT; ++m) destroyFB(bloomFBs[m]);

    destroyRenderTarget(prepassNormalRT); destroyRenderTarget(prepassDepthRT);
    destroyRenderTarget(ssaoRT); destroyRenderTarget(ssaoBlurART); destroyRenderTarget(ssaoBlurBRT);
    destroyRenderTarget(reflectColorRT); destroyRenderTarget(reflectDepthRT);
    destroyRenderTarget(hdrColorRT); destroyRenderTarget(hdrDepthRT);
    for (uint32_t m = 0; m < fk::BLOOM_MIP_COUNT; ++m) destroyRenderTarget(bloomMips[m]);
}

void FrankensteinApp::createDescriptors() {
    std::vector<VkDescriptorSetLayoutBinding> sceneBindings = {
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0),
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 1),
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 2),
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 3),
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 4),
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 5),
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 6),
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 7),
    };
    auto slci = vks::initializers::descriptorSetLayoutCreateInfo(sceneBindings);
    VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &slci, nullptr, &sceneSetLayout));

    auto pfBind = vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0);
    auto pflci = vks::initializers::descriptorSetLayoutCreateInfo(&pfBind, 1);
    VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &pflci, nullptr, &pointFaceSetLayout));

    std::vector<VkDescriptorSetLayoutBinding> ssaoBindings = {
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_SHADER_STAGE_FRAGMENT_BIT, 0),
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 1),
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 2),
    };
    auto ssaoLci = vks::initializers::descriptorSetLayoutCreateInfo(ssaoBindings);
    VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &ssaoLci, nullptr, &ssaoSetLayout));

    std::vector<VkDescriptorSetLayoutBinding> blurBindings = {
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 0),
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 1),
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 2),
    };
    auto blurLci = vks::initializers::descriptorSetLayoutCreateInfo(blurBindings);
    VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &blurLci, nullptr, &ssaoBlurSetLayout));

    std::vector<VkDescriptorSetLayoutBinding> volBindings = {
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0),
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 1),
    };
    auto volLci = vks::initializers::descriptorSetLayoutCreateInfo(volBindings);
    VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &volLci, nullptr, &volSetLayout));

    auto tex1Bind = vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 0);
    auto t1Lci = vks::initializers::descriptorSetLayoutCreateInfo(&tex1Bind, 1);
    VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &t1Lci, nullptr, &tex1SetLayout));

    std::vector<VkDescriptorSetLayoutBinding> postBindings = {
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 0),
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 1),
    };
    auto postLci = vks::initializers::descriptorSetLayoutCreateInfo(postBindings);
    VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &postLci, nullptr, &postSetLayout));

    uint32_t maxSets = maxConcurrentFrames * 10 + 16;
    std::vector<VkDescriptorPoolSize> poolSizes = {
        vks::initializers::descriptorPoolSize(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, maxConcurrentFrames * 12 + 8),
        vks::initializers::descriptorPoolSize(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, maxConcurrentFrames * 20 + 32),
    };
    auto dpci = vks::initializers::descriptorPoolCreateInfo(poolSizes, maxSets);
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

    VkPipelineColorBlendAttachmentState alphaAtt{};
    alphaAtt.blendEnable = VK_TRUE;
    alphaAtt.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA; alphaAtt.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    alphaAtt.colorBlendOp = VK_BLEND_OP_ADD;
    alphaAtt.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE; alphaAtt.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    alphaAtt.alphaBlendOp = VK_BLEND_OP_ADD; alphaAtt.colorWriteMask = 0xF;
    auto alphaBlend = vks::initializers::pipelineColorBlendStateCreateInfo(1, &alphaAtt);

    VkPipelineColorBlendAttachmentState addAtt{};
    addAtt.blendEnable = VK_TRUE;
    addAtt.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA; addAtt.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
    addAtt.colorBlendOp = VK_BLEND_OP_ADD;
    addAtt.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE; addAtt.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    addAtt.alphaBlendOp = VK_BLEND_OP_ADD; addAtt.colorWriteMask = 0xF;
    auto addBlend = vks::initializers::pipelineColorBlendStateCreateInfo(1, &addAtt);

    VkPipelineColorBlendAttachmentState pureAddAtt{};
    pureAddAtt.blendEnable = VK_TRUE;
    pureAddAtt.srcColorBlendFactor = VK_BLEND_FACTOR_ONE; pureAddAtt.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
    pureAddAtt.colorBlendOp = VK_BLEND_OP_ADD;
    pureAddAtt.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE; pureAddAtt.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    pureAddAtt.alphaBlendOp = VK_BLEND_OP_ADD; pureAddAtt.colorWriteMask = 0xF;
    auto pureAddBlend = vks::initializers::pipelineColorBlendStateCreateInfo(1, &pureAddAtt);

    std::vector<VkVertexInputBindingDescription> meshBind = {
        vks::initializers::vertexInputBindingDescription(0, sizeof(fk::Vertex), VK_VERTEX_INPUT_RATE_VERTEX)
    };
    std::vector<VkVertexInputAttributeDescription> meshAttr = {
        vks::initializers::vertexInputAttributeDescription(0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(fk::Vertex, pos)),
        vks::initializers::vertexInputAttributeDescription(0, 1, VK_FORMAT_R32G32B32_SFLOAT, offsetof(fk::Vertex, normal)),
        vks::initializers::vertexInputAttributeDescription(0, 2, VK_FORMAT_R32G32_SFLOAT,    offsetof(fk::Vertex, uv)),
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
        std::array<VkPipelineShaderStageCreateInfo, 2> st = {
            loadGameShader("shadow.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadGameShader("shadow.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT),
        };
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
        std::array<VkPipelineShaderStageCreateInfo, 2> st = {
            loadGameShader("point_shadow.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadGameShader("point_shadow.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT),
        };
        auto ds = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_TRUE, VK_COMPARE_OP_LESS_OR_EQUAL);
        auto emptyCB = vks::initializers::pipelineColorBlendStateCreateInfo(0, nullptr);
        auto pci = vks::initializers::pipelineCreateInfo(pointShadowPipeLayout, pointShadowRenderPass);
        pci.stageCount = 2; pci.pStages = st.data(); pci.pVertexInputState = &meshVI; pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rastNone; pci.pMultisampleState = &msState;
        pci.pDepthStencilState = &ds; pci.pColorBlendState = &emptyCB; pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &pointShadowPipeline));
    }

    {
        std::array<VkPipelineShaderStageCreateInfo, 2> st = {
            loadGameShader("prepass.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadGameShader("prepass.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT),
        };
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
        std::array<VkPipelineShaderStageCreateInfo, 2> st = {
            loadGameShader("bloom_bright.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadGameShader("ssao.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT),
        };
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
        std::array<VkPipelineShaderStageCreateInfo, 2> st = {
            loadGameShader("bloom_bright.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadGameShader("ssao_blur.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT),
        };
        auto ds = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_FALSE, VK_FALSE, VK_COMPARE_OP_ALWAYS);
        auto pci = vks::initializers::pipelineCreateInfo(ssaoBlurPipeLayout, ssaoRenderPass);
        pci.stageCount = 2; pci.pStages = st.data(); pci.pVertexInputState = &emptyVI; pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rastNone; pci.pMultisampleState = &msState;
        pci.pDepthStencilState = &ds; pci.pColorBlendState = &noBlend; pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &ssaoBlurPipeline));
    }

    {
        std::array<VkPipelineShaderStageCreateInfo, 2> st = {
            loadGameShader("pbr.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadGameShader("pbr.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT),
        };
        auto dsOpaque = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_TRUE, VK_COMPARE_OP_LESS_OR_EQUAL);
        auto dsAlpha  = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_FALSE, VK_COMPARE_OP_LESS_OR_EQUAL);

        auto pci = vks::initializers::pipelineCreateInfo(pbrPipeLayout, hdrRenderPass);
        pci.stageCount = 2; pci.pStages = st.data(); pci.pVertexInputState = &meshVI; pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rastNone; pci.pMultisampleState = &msState;
        pci.pDepthStencilState = &dsOpaque; pci.pColorBlendState = &noBlend; pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &pbrOpaquePipeline));

        pci.pDepthStencilState = &dsAlpha; pci.pColorBlendState = &alphaBlend;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &pbrAlphaPipeline));

        pci.renderPass = reflectRenderPass; pci.pDepthStencilState = &dsOpaque; pci.pColorBlendState = &noBlend;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &reflectOpaquePipeline));

        pci.pDepthStencilState = &dsAlpha; pci.pColorBlendState = &alphaBlend;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &reflectAlphaPipeline));
    }

    {
        auto pc = vks::initializers::pushConstantRange(VK_SHADER_STAGE_FRAGMENT_BIT, sizeof(fk::SkyPushConstants), 0);
        auto lci = vks::initializers::pipelineLayoutCreateInfo(0u);
        lci.pushConstantRangeCount = 1; lci.pPushConstantRanges = &pc;
        VK_CHECK_RESULT(vkCreatePipelineLayout(device, &lci, nullptr, &skyPipeLayout));
        std::array<VkPipelineShaderStageCreateInfo, 2> st = {
            loadGameShader("sky.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadGameShader("sky.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT),
        };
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
        std::array<VkPipelineShaderStageCreateInfo, 2> st = {
            loadGameShader("volumetric.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadGameShader("volumetric.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT),
        };
        auto ds = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_FALSE, VK_COMPARE_OP_LESS_OR_EQUAL);
        auto pci = vks::initializers::pipelineCreateInfo(volPipeLayout, hdrRenderPass);
        pci.stageCount = 2; pci.pStages = st.data(); pci.pVertexInputState = &emptyVI; pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rastNone; pci.pMultisampleState = &msState;
        pci.pDepthStencilState = &ds; pci.pColorBlendState = &addBlend; pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &volPipeline));
    }

    {
        std::vector<VkVertexInputBindingDescription> bind = {
            vks::initializers::vertexInputBindingDescription(0, sizeof(fk::FireInstance), VK_VERTEX_INPUT_RATE_INSTANCE)
        };
        std::vector<VkVertexInputAttributeDescription> attr = {
            vks::initializers::vertexInputAttributeDescription(0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(fk::FireInstance, pos)),
            vks::initializers::vertexInputAttributeDescription(0, 1, VK_FORMAT_R32_SFLOAT,       offsetof(fk::FireInstance, width)),
            vks::initializers::vertexInputAttributeDescription(0, 2, VK_FORMAT_R32_SFLOAT,       offsetof(fk::FireInstance, height)),
            vks::initializers::vertexInputAttributeDescription(0, 3, VK_FORMAT_R32_SFLOAT,       offsetof(fk::FireInstance, seed)),
            vks::initializers::vertexInputAttributeDescription(0, 4, VK_FORMAT_R32_SFLOAT,       offsetof(fk::FireInstance, intensity)),
            vks::initializers::vertexInputAttributeDescription(0, 5, VK_FORMAT_R32_SFLOAT,       offsetof(fk::FireInstance, smokeAmt)),
        };
        auto vi = vks::initializers::pipelineVertexInputStateCreateInfo(bind, attr);
        std::array<VkPipelineShaderStageCreateInfo, 2> st = {
            loadGameShader("fire.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadGameShader("fire.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT),
        };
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
        std::vector<VkVertexInputBindingDescription> bind = {
            vks::initializers::vertexInputBindingDescription(0, sizeof(fk::ParticleVertex), VK_VERTEX_INPUT_RATE_INSTANCE)
        };
        std::vector<VkVertexInputAttributeDescription> attr = {
            vks::initializers::vertexInputAttributeDescription(0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(fk::ParticleVertex, pos)),
            vks::initializers::vertexInputAttributeDescription(0, 1, VK_FORMAT_R32_SFLOAT,       offsetof(fk::ParticleVertex, size)),
            vks::initializers::vertexInputAttributeDescription(0, 2, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(fk::ParticleVertex, color)),
            vks::initializers::vertexInputAttributeDescription(0, 3, VK_FORMAT_R32_UINT,         offsetof(fk::ParticleVertex, kind)),
        };
        auto vi = vks::initializers::pipelineVertexInputStateCreateInfo(bind, attr);
        std::array<VkPipelineShaderStageCreateInfo, 2> st = {
            loadGameShader("particle.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadGameShader("particle.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT),
        };
        auto ds = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_FALSE, VK_COMPARE_OP_LESS_OR_EQUAL);
        auto pci = vks::initializers::pipelineCreateInfo(billboardPipeLayout, hdrRenderPass);
        pci.stageCount = 2; pci.pStages = st.data(); pci.pVertexInputState = &vi; pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rastNone; pci.pMultisampleState = &msState;
        pci.pDepthStencilState = &ds; pci.pColorBlendState = &alphaBlend; pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &particlePipeline));
    }
    {
        std::vector<VkVertexInputBindingDescription> bind = {
            vks::initializers::vertexInputBindingDescription(0, sizeof(fk::LightningVertex), VK_VERTEX_INPUT_RATE_VERTEX)
        };
        std::vector<VkVertexInputAttributeDescription> attr = {
            vks::initializers::vertexInputAttributeDescription(0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(fk::LightningVertex, pos)),
            vks::initializers::vertexInputAttributeDescription(0, 1, VK_FORMAT_R32_SFLOAT,       offsetof(fk::LightningVertex, alpha)),
            vks::initializers::vertexInputAttributeDescription(0, 2, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(fk::LightningVertex, color)),
        };
        auto vi = vks::initializers::pipelineVertexInputStateCreateInfo(bind, attr);
        std::array<VkPipelineShaderStageCreateInfo, 2> st = {
            loadGameShader("lightning.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadGameShader("lightning.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT),
        };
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
        std::array<VkPipelineShaderStageCreateInfo, 2> stDown = {
            loadGameShader("bloom_bright.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadGameShader("bloom_down.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT),
        };
        auto pci = vks::initializers::pipelineCreateInfo(bloomPipeLayout, bloomDownRenderPass);
        pci.stageCount = 2; pci.pStages = stDown.data(); pci.pVertexInputState = &emptyVI; pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rastNone; pci.pMultisampleState = &msState;
        pci.pDepthStencilState = &ds; pci.pColorBlendState = &noBlend; pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &bloomDownPipeline));

        std::array<VkPipelineShaderStageCreateInfo, 2> stUp = {
            loadGameShader("bloom_bright.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadGameShader("bloom_up.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT),
        };
        pci.pStages = stUp.data(); pci.renderPass = bloomUpRenderPass; pci.pColorBlendState = &pureAddBlend;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &bloomUpPipeline));
    }

    {
        auto pc = vks::initializers::pushConstantRange(VK_SHADER_STAGE_FRAGMENT_BIT, sizeof(fk::PostPushConstants), 0);
        auto lci = vks::initializers::pipelineLayoutCreateInfo(&postSetLayout, 1);
        lci.pushConstantRangeCount = 1; lci.pPushConstantRanges = &pc;
        VK_CHECK_RESULT(vkCreatePipelineLayout(device, &lci, nullptr, &postPipeLayout));

        std::array<VkPipelineShaderStageCreateInfo, 2> st = {
            loadGameShader("post.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadGameShader("post.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT),
        };
        auto ds = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_FALSE, VK_FALSE, VK_COMPARE_OP_ALWAYS);
        auto pci = vks::initializers::pipelineCreateInfo(postPipeLayout, renderPass);
        pci.stageCount = 2; pci.pStages = st.data(); pci.pVertexInputState = &emptyVI; pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rastNone; pci.pMultisampleState = &msState;
        pci.pDepthStencilState = &ds; pci.pColorBlendState = &noBlend; pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &postPipeline));
    }
}

void FrankensteinApp::initGameUI() {
    ui.maxConcurrentFrames = maxConcurrentFrames;
    ui.device = vulkanDevice;
    ui.queue = queue;
    ui.renderPass = renderPass;
    ui.colorFormat = swapChain.colorFormat;
    ui.depthFormat = depthFormat;
    ui.shaders = {
        loadGameShader("uioverlay.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
        loadGameShader("uioverlay.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT),
    };
    ui.prepare();
    ui.visible = true;
    uiInitialized = true;

    ImGuiStyle& st = ImGui::GetStyle();
    st.WindowRounding = 5.0f;
    st.FrameRounding = 4.0f;
    st.WindowBorderSize = 1.0f;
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

    createSamplers();
    createDummyTexture();
    uploadProceduralTextures();
    uploadProceduralMeshes();
    createDynamicBuffers();
    createRenderPasses();
    createStaticTargets();
    createOffscreenTargets();
    createDescriptors();
    createPipelines();
    initGameUI();

    prepared = true;
}

void FrankensteinApp::windowResized() {
    if (!prepared || width == 0 || height == 0) return;
    vkDeviceWaitIdle(device);
    destroyOffscreenTargets();
    createOffscreenTargets();
    updateOffscreenDescriptors();
}

void FrankensteinApp::keyPressed(uint32_t keyCode) {
    if (keyCode == KEY_E || keyCode == KEY_SPACE) pendingInput.interactPressed = true;
    if (keyCode == FK_KEY_TAB || keyCode == KEY_Q) pendingInput.cyclePressed = true;
    if (keyCode == KEY_ENTER || keyCode == KEY_SPACE) pendingInput.startPressed = true;
    if (keyCode == KEY_ESCAPE || keyCode == KEY_P) pendingInput.pausePressed = true;
    if (keyCode == KEY_R) pendingInput.restartPressed = true;
    if (keyCode == FK_KEY_F1) cycleQuality();
}

void FrankensteinApp::gatherInput(fk::InputState& in) {
    in = pendingInput;
    pendingInput = {};
    in.up    = isKeyDown(KEY_W) || isKeyDown(KEY_UP);
    in.down  = isKeyDown(KEY_S) || isKeyDown(KEY_DOWN);
    in.left  = isKeyDown(KEY_A) || isKeyDown(KEY_LEFT);
    in.right = isKeyDown(KEY_D) || isKeyDown(KEY_RIGHT);
}

void FrankensteinApp::updateFrameUBO(uint32_t frameIdx) {
    const fk::RoomData& r = logic.activeRoom(game);
    float wF = static_cast<float>(std::max(1u, width));
    float hF = static_cast<float>(std::max(1u, height));
    float aspect = wF / hF;

    glm::vec3 shake(0.0f);
    if (game.cameraShakeTimer > 0.0f) {
        float fade = game.cameraShakeTimer * 6.0f;
        shake.x = std::sin(game.totalTime * 68.0f) * game.cameraShakeAmp * std::min(1.0f, fade);
        shake.z = std::cos(game.totalTime * 79.0f) * game.cameraShakeAmp * std::min(1.0f, fade);
    }

    glm::vec3 target(game.roomSlideOffset.x + shake.x, 0.85f, -0.25f + game.roomSlideOffset.y + shake.z);
    glm::vec3 camPos = target + glm::vec3(16.0f, 14.5f, 16.0f);
    float halfH = 7.35f;
    float halfW = halfH * aspect;

    glm::mat4 view = glm::lookAt(camPos, target, glm::vec3(0.0f, 1.0f, 0.0f));
    glm::mat4 proj = glm::orthoRH(-halfW, halfW, -halfH, halfH, 1.0f, 65.0f);
    proj[1][1] *= -1.0f;

    glm::vec3 refCamPos(camPos.x, -camPos.y, camPos.z);
    glm::vec3 refTarget(target.x, -target.y, target.z);
    glm::mat4 refView = glm::lookAt(refCamPos, refTarget, glm::vec3(0.0f, 1.0f, 0.0f));
    glm::mat4 refViewProj = proj * refView;

    glm::vec3 moonDir = glm::normalize(glm::vec3(0.76f, 0.46f, 0.44f));
    glm::mat4 lView = glm::lookAt(moonDir * 24.0f, glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    glm::mat4 lProj = glm::orthoRH(-12.0f, 12.0f, -12.0f, 12.0f, 2.0f, 48.0f);
    lProj[1][1] *= -1.0f;

    currentUBO = {};
    currentUBO.view = view;
    currentUBO.proj = proj;
    currentUBO.invProj = glm::inverse(proj);
    currentUBO.viewProj = proj * view;
    currentUBO.lightViewProj = lProj * lView;
    currentUBO.reflectViewProj = refViewProj;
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
    glm::vec3 fogCol = r.outdoor ? glm::vec3(0.014f, 0.020f, 0.044f)
        : (r.zone == fk::ZoneType::Crypt ? glm::vec3(0.008f, 0.012f, 0.016f) : glm::vec3(0.012f, 0.011f, 0.020f));
    currentUBO.fogColorDarkness = glm::vec4(fogCol, darkness);
    currentUBO.playerPosLamp = glm::vec4(game.playerPos, game.hasLamp ? 1.0f : 0.0f);

    int lCount = 0;
    auto pushLight = [&](glm::vec3 pos, glm::vec3 col, float inten, float rad) {
        if (lCount >= static_cast<int>(fk::MAX_GPU_LIGHTS)) return;
        currentUBO.lights[lCount].posRadius = glm::vec4(pos, rad);
        currentUBO.lights[lCount].colorIntensity = glm::vec4(col, inten);
        lCount++;
    };

    if (game.hasLamp) {
        float flk = 1.0f + 0.07f * std::sin(game.totalTime * 11.0f) + 0.04f * std::sin(game.totalTime * 23.0f);
        pushLight(game.playerPos + glm::vec3(0.0f, 1.32f, 0.0f), glm::vec3(1.0f, 0.68f, 0.28f), 7.8f * flk, 11.5f);
    } else if (r.dark) {
        pushLight(game.playerPos + glm::vec3(0.0f, 1.2f, 0.0f), glm::vec3(0.55f, 0.62f, 0.90f), 1.6f, 4.4f);
    } else {
        pushLight(game.playerPos + glm::vec3(0.0f, 1.2f, 0.0f), glm::vec3(0.75f, 0.80f, 1.0f), 0.7f, 4.8f);
    }

    for (const auto& l : r.lights) {
        float flk = 1.0f;
        if (l.flicker > 0.01f) {
            flk += 0.16f * std::sin(game.totalTime * (5.5f + l.flicker * 2.5f) + l.pos.x);
            flk += 0.09f * std::sin(game.totalTime * 17.0f + l.pos.z * 2.1f);
        }
        float victoryBoost = (game.phase == fk::GamePhase::Victory && r.hasFrankieSlab) ? 1.85f : 1.0f;
        pushLight(l.pos, l.color, l.intensity * flk * victoryBoost * 1.65f, l.radius * 1.15f);
    }
    for (const auto& e : game.enemies) {
        if (e.type == fk::EnemyType::Ghost) {
            pushLight(e.pos + glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.24f, 0.92f, 0.76f), 2.8f, 5.5f);
        }
    }

    glm::vec3 psPos(0.0f);
    float psRad = 0.0f;
    if (game.hasLamp && lCount > 0) {
        psPos = glm::vec3(currentUBO.lights[0].posRadius);
        psRad = currentUBO.lights[0].posRadius.w;
    } else if (!r.lights.empty()) {
        size_t bestIdx = 0;
        for (size_t k = 1; k < r.lights.size(); ++k) {
            if (r.lights[k].intensity > r.lights[bestIdx].intensity) bestIdx = k;
        }
        psPos = r.lights[bestIdx].pos;
        psRad = r.lights[bestIdx].radius * 1.15f;
    }
    currentUBO.pointShadowPosRad = glm::vec4(psPos, psRad);

    int packedW = (game.phase == fk::GamePhase::Victory ? 1 : 0) | (static_cast<int>(quality) << 1);
    currentUBO.counts = glm::ivec4(lCount, r.outdoor ? 1 : 0, game.inSanctuary ? 1 : 0, packedW);
    memcpy(frameUBOs[frameIdx].mapped, &currentUBO, sizeof(fk::FrameUBO));

    reflectUBO = currentUBO;
    reflectUBO.view = refView;
    reflectUBO.viewProj = refViewProj;
    reflectUBO.camPosTime = glm::vec4(refCamPos, game.totalTime);
    memcpy(reflectUBOs[frameIdx].mapped, &reflectUBO, sizeof(fk::FrameUBO));

    if (quality == fk::QualityLevel::Ultra && psRad > 0.1f) {
        glm::mat4 pProj = glm::perspectiveRH(glm::half_pi<float>(), 1.0f, 0.12f, psRad);
        const std::array<glm::vec3, 6> dirs = {
            glm::vec3( 1, 0, 0), glm::vec3(-1, 0, 0),
            glm::vec3( 0, 1, 0), glm::vec3( 0,-1, 0),
            glm::vec3( 0, 0, 1), glm::vec3( 0, 0,-1)
        };
        const std::array<glm::vec3, 6> ups = {
            glm::vec3(0,-1, 0), glm::vec3(0,-1, 0),
            glm::vec3(0, 0, 1), glm::vec3(0, 0,-1),
            glm::vec3(0,-1, 0), glm::vec3(0,-1, 0)
        };
        for (uint32_t f = 0; f < 6; ++f) {
            fk::PointFaceUBO pfu{};
            pfu.faceViewProj = pProj * glm::lookAt(psPos, psPos + dirs[f], ups[f]);
            pfu.lightPosRadius = glm::vec4(psPos, psRad);
            memcpy(pointFaceUBOs[frameIdx][f].mapped, &pfu, sizeof(fk::PointFaceUBO));
        }
    }
}

void FrankensteinApp::buildSceneDraws() {
    opaqueDraws.clear();
    alphaDraws.clear();
    fireInstances.clear();
    volItems.clear();

    const fk::RoomData& r = logic.activeRoom(game);
    auto addFlame = [&](glm::vec3 pos, float width, float height, float seed, float intensity) {
        if (fireInstances.size() < fk::MAX_FIRE_FLAMES) {
            fireInstances.push_back({ pos, width, height, seed, intensity, 1.0f });
        }
    };

    float floorTex = fk::TEX_FLAGSTONE;
    float wallTex  = fk::TEX_GOTHIC_BRICK;
    glm::vec3 floorTint(0.88f), wallTint(0.92f);
    if (r.zone == fk::ZoneType::Graveyard) { floorTex = fk::TEX_GRAVEYARD_DIRT; floorTint = {0.85f, 0.90f, 0.82f}; }
    else if (r.zone == fk::ZoneType::Crypt) { floorTex = fk::TEX_CRYPT_STONE; wallTex = fk::TEX_CRYPT_STONE; floorTint = {0.75f, 0.84f, 0.82f}; }
    else if (r.zone == fk::ZoneType::Sanctuary) { floorTex = fk::TEX_MARBLE; wallTex = fk::TEX_PLASTER; floorTint = {0.90f, 0.95f, 1.0f}; }
    else if (r.zone == fk::ZoneType::TowerLab) { floorTex = fk::TEX_MARBLE; floorTint = {0.82f, 0.84f, 0.92f}; }

    opaqueDraws.push_back({ fk::MESH_DIORAMA_SKIRT,
        makePC(glm::mat4(1.0f), {0.38f,0.36f,0.42f,1}, {0,0,0,fk::TEX_GOTHIC_BRICK}, 0.95f, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV, 0.0f, 0.1f),
        false, false });

    for (int z = 0; z < fk::ROOM_D; ++z) {
        for (int x = 0; x < fk::ROOM_W; ++x) {
            float wx = fk::ROOM_MIN_X + (x + 0.5f) * fk::TILE_SIZE;
            float wz = fk::ROOM_MIN_Z + (z + 0.5f) * fk::TILE_SIZE;
            float tileTex = floorTex;
            glm::vec3 tint = floorTint;
            if (r.zone == fk::ZoneType::Graveyard && (std::abs(wx) < 1.6f || std::abs(wz) < 1.5f)) {
                tileTex = fk::TEX_FLAGSTONE; tint = {0.86f, 0.90f, 0.98f};
            }
            opaqueDraws.push_back({ fk::MESH_FLOOR_TILE,
                makePC(makeTransform({wx, 0.0f, wz}), glm::vec4(tint, 1.0f), glm::vec4(0,0,0,tileTex), 0.95f, 1.0f, 1.0f, fk::MAT_FLAG_WORLD_UV, 0.03f, 0.12f),
                false, false });
        }
    }

    for (float sx : { fk::ROOM_MIN_X, fk::ROOM_MAX_X }) {
        for (float sz : { fk::ROOM_MIN_Z, fk::ROOM_MAX_Z }) {
            bool isFarCorner = (sz < 0.0f && sx < 0.0f) || (sz < 0.0f && sx > 0.0f) || (sx < 0.0f && sz > 0.0f);
            float sy = isFarCorner ? 1.0f : 0.24f;
            opaqueDraws.push_back({ fk::MESH_BUTTRESS,
                makePC(makeTransform({sx, 0.0f, sz}, 0.0f, {0.82f, sy, 0.82f}), glm::vec4(wallTint * 0.92f, 1.0f), glm::vec4(0,0,0,wallTex), 0.95f, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV, 0.0f, 0.22f),
                isFarCorner, isFarCorner });
        }
    }

    auto addWallRun = [&](fk::Direction d) {
        const auto& door = r.doors[static_cast<int>(d)];
        bool isNear = (d == fk::Direction::South || d == fk::Direction::East);
        bool horiz  = (d == fk::Direction::North || d == fk::Direction::South);
        int len = horiz ? fk::ROOM_W : fk::ROOM_D;
        float wallYaw = horiz ? 0.0f : glm::half_pi<float>();
        fk::MeshId segMesh = isNear ? fk::MESH_WALL_CUTAWAY : fk::MESH_WALL_FULL;
        float flags = static_cast<float>(static_cast<int>(fk::MAT_FLAG_WORLD_UV) | (isNear ? static_cast<int>(fk::MAT_FLAG_CUTAWAY) : 0));

        for (int i = 0; i < len; ++i) {
            float coord = (horiz ? fk::ROOM_MIN_X : fk::ROOM_MIN_Z) + (i + 0.5f) * fk::TILE_SIZE;
            if ((door.state != fk::DoorState::Solid) && (std::abs(coord) < fk::DOOR_HALF_W + 0.15f)) continue;
            glm::vec3 p = horiz
                ? glm::vec3(coord, 0.0f, (d == fk::Direction::North) ? fk::ROOM_MIN_Z : fk::ROOM_MAX_Z)
                : glm::vec3((d == fk::Direction::West) ? fk::ROOM_MIN_X : fk::ROOM_MAX_X, 0.0f, coord);

            opaqueDraws.push_back({ segMesh,
                makePC(makeTransform(p, wallYaw), glm::vec4(wallTint, 1.0f), glm::vec4(0,0,0,wallTex), 1.0f, 1.0f, 1.0f, flags, 0.03f, 0.18f),
                !isNear, !isNear });

            if (r.outdoor && !isNear) {
                opaqueDraws.push_back({ fk::MESH_FENCE_SPIKES,
                    makePC(makeTransform(p + glm::vec3(0.0f, fk::WALL_HEIGHT + 0.12f, 0.0f), wallYaw),
                        {0.55f, 0.58f, 0.64f, 1.0f}, {0,0,0,fk::TEX_WROUGHT_IRON}, 0.42f, 0.92f, 1.0f, 0.0f, 0.0f, 0.35f),
                    true, true });
            }
        }

        if (door.state != fk::DoorState::Solid) {
            glm::vec3 dp = fk::WorldData::doorPosition(d);
            if (!isNear) {
                opaqueDraws.push_back({ fk::MESH_WALL_ARCH,
                    makePC(makeTransform(dp, wallYaw), glm::vec4(0.95f, 0.92f, 0.98f, 1.0f), glm::vec4(0,0,0,fk::TEX_GOTHIC_BRICK), 0.95f, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV, 0.025f, 0.25f),
                    true, true });
            }
            if (door.state == fk::DoorState::Locked) {
                glm::vec3 lc = fk::keyColorRGB(door.lockColor);
                float doorScaleY = isNear ? 0.36f : 1.0f;
                opaqueDraws.push_back({ fk::MESH_DOOR,
                    makePC(makeTransform(dp, wallYaw, {1.0f, doorScaleY, 1.0f}),
                        glm::vec4(lc * 0.85f, 1.0f), glm::vec4(lc * 0.34f, fk::TEX_WOOD_PLANKS), 0.60f, 0.45f, 1.0f, 0.0f, 0.0f, 0.55f),
                    !isNear, !isNear });
            } else if (door.state == fk::DoorState::Cracked) {
                float crScaleY = isNear ? 0.35f : 1.0f;
                opaqueDraws.push_back({ fk::MESH_WALL_CRACKED,
                    makePC(makeTransform(dp, wallYaw, {1.0f, crScaleY, 1.0f}),
                        glm::vec4(0.76f, 0.72f, 0.68f, 1.0f), glm::vec4(0.18f, 0.12f, 0.05f, fk::TEX_CRYPT_STONE), 1.0f, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV, 0.02f, 0.25f),
                    !isNear, !isNear });
            } else if (door.state == fk::DoorState::Open) {
                opaqueDraws.push_back({ fk::MESH_THRESHOLD_STEP,
                    makePC(makeTransform(dp, wallYaw), glm::vec4(0.86f, 0.86f, 0.92f, 1.0f), glm::vec4(0.06f, 0.08f, 0.14f, fk::TEX_FLAGSTONE), 0.72f, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV, 0.0f, 0.28f),
                    false, true });
            }
        }
    };
    for (int d = 0; d < 4; ++d) addWallRun(static_cast<fk::Direction>(d));

    if (quality < fk::QualityLevel::Fast &&
        (r.zone == fk::ZoneType::Graveyard || r.zone == fk::ZoneType::Crypt || r.zone == fk::ZoneType::Sanctuary || r.zone == fk::ZoneType::TowerLab)) {
        glm::vec3 mCol = (r.zone == fk::ZoneType::Sanctuary) ? glm::vec3(0.28f, 0.56f, 0.72f)
                       : (r.zone == fk::ZoneType::Crypt ? glm::vec3(0.16f, 0.28f, 0.26f)
                       : (r.zone == fk::ZoneType::TowerLab ? glm::vec3(0.28f, 0.24f, 0.52f)
                       : glm::vec3(0.18f, 0.24f, 0.38f)));
        volItems.push_back({ { glm::vec4(-1.8f, 0.22f,  1.2f, 5.2f), glm::vec4(mCol, 1.0f) } });
        volItems.push_back({ { glm::vec4( 2.2f, 0.34f, -1.6f, 4.8f), glm::vec4(mCol, 1.0f) } });
    }

    for (const auto& pr : r.props) {
        glm::mat4 m = makeTransform(pr.pos, pr.yaw, pr.scale);
        switch (pr.type) {
            case fk::PropType::Gravestone:
                opaqueDraws.push_back({ fk::MESH_GRAVESTONE, makePC(m, {0.72f,0.74f,0.78f,1}, {0,0,0,fk::TEX_GOTHIC_BRICK}, 0.92f, 0.0f) });
                break;
            case fk::PropType::GraveMound: {
                // Mound visibly flattens step-by-step as you dig (0/3 -> 1/3 -> 2/3 -> 3/3)!
                glm::vec3 col = pr.dug ? glm::vec3(0.16f,0.11f,0.08f) : (pr.isMarkedGrave ? glm::vec3(0.36f,0.26f,0.17f) : glm::vec3(0.26f,0.22f,0.18f));
                glm::vec3 em  = (pr.isMarkedGrave && !pr.dug) ? glm::vec3(0.22f, 0.16f, 0.035f) * (0.55f + 0.45f * std::sin(game.totalTime * 4.5f)) : glm::vec3(0.0f);
                float sy = pr.dug ? 0.25f : (0.95f * (1.0f - pr.digProgress * 0.68f));
                opaqueDraws.push_back({ fk::MESH_GRAVE_MOUND, makePC(makeTransform(pr.pos, pr.yaw, {1, sy, 1}), glm::vec4(col, 1), glm::vec4(em, fk::TEX_GRAVEYARD_DIRT), 1.0f, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV), false, true });
                break;
            }
            case fk::PropType::DeadTree:
                opaqueDraws.push_back({ fk::MESH_DEAD_TREE, makePC(m, {0.82f,0.78f,0.74f,1}, {0,0,0,fk::TEX_BARK}, 0.96f, 0.0f, 1.0f, 0.0f, 0.02f, 0.32f) });
                break;
            case fk::PropType::Pillar:
                opaqueDraws.push_back({ fk::MESH_PILLAR, makePC(m, {0.82f,0.82f,0.88f,1}, {0,0,0,fk::TEX_GOTHIC_BRICK}, 0.88f, 0.0f) });
                break;
            case fk::PropType::Buttress:
                opaqueDraws.push_back({ fk::MESH_BUTTRESS, makePC(m, {0.74f,0.76f,0.84f,1}, {0,0,0,fk::TEX_GOTHIC_BRICK}, 0.90f, 0.0f) });
                break;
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
                opaqueDraws.push_back({ fk::MESH_BRAZIER, makePC(m, {0.38f,0.36f,0.36f,1}, {0.0f,0.0f,0.0f,fk::TEX_WROUGHT_IRON}, 0.38f, 0.92f) });
                addFlame(pr.pos + glm::vec3(0.0f, 1.05f * pr.scale.y, 0.0f), 0.72f * pr.scale.x, 1.18f * pr.scale.y, pr.pos.x * 1.3f + pr.pos.z * 0.7f, 1.95f);
                break;
            case fk::PropType::Crate:
                opaqueDraws.push_back({ fk::MESH_CRATE, makePC(m, {0.85f,0.72f,0.58f,1}, {0,0,0,fk::TEX_WOOD_PLANKS}, 0.88f, 0.0f) });
                break;
            case fk::PropType::TeslaCoil: {
                float arcGlow = 0.55f + 0.45f * std::sin(game.totalTime * 14.0f + pr.pos.x);
                opaqueDraws.push_back({ fk::MESH_TESLA_COIL, makePC(m, {0.90f,0.78f,0.56f,1}, glm::vec4(glm::vec3(0.55f,0.42f,1.4f) * arcGlow, fk::TEX_BRASS), 0.28f, 0.94f, 1.0f, 0.0f, 0.0f, 0.65f) });
                break;
            }
            case fk::PropType::OperatingSlab:
                opaqueDraws.push_back({ fk::MESH_OPERATING_SLAB, makePC(m, {0.85f,0.88f,0.92f,1}, {0,0,0,fk::TEX_MARBLE}, 0.32f, 0.15f) });
                break;
            case fk::PropType::SanctuaryArch: {
                float pulse = 0.72f + 0.28f * std::sin(game.totalTime * 2.4f);
                opaqueDraws.push_back({ fk::MESH_SANCTUARY_ARCH, makePC(m, {0.62f,0.72f,0.78f,1}, glm::vec4(glm::vec3(0.04f,0.16f,0.22f) * pulse, fk::TEX_MARBLE), 0.32f, 0.18f, 1.0f, fk::MAT_FLAG_WORLD_UV, 0.0f, 0.85f) });
                break;
            }
            case fk::PropType::PrisonCell:
                opaqueDraws.push_back({ fk::MESH_CELL_BARS, makePC(m, {0.58f,0.62f,0.68f,1}, {0,0,0,fk::TEX_WROUGHT_IRON}, 0.48f, 0.94f) });
                break;
            case fk::PropType::SwitchConsole: {
                bool ready = (logic.organCount(game) == 5 && game.hasFuse);
                glm::vec3 em = ready ? glm::vec3(0.45f, 1.4f, 0.55f) * (0.7f + 0.3f * std::sin(game.totalTime * 6.0f)) : glm::vec3(0.65f, 0.12f, 0.08f);
                opaqueDraws.push_back({ fk::MESH_SWITCH_CONSOLE, makePC(m, {0.88f,0.78f,0.52f,1}, glm::vec4(em, fk::TEX_BRASS), 0.35f, 0.90f) });
                break;
            }
            case fk::PropType::Puddle:
                alphaDraws.push_back({ fk::MESH_PUDDLE, makePC(m, {0.5f,0.6f,0.85f,0.86f}, {0,0,0,fk::TEX_EMISSIVE_GLASS}, 0.06f, 0.0f, 1.0f, fk::MAT_FLAG_PUDDLE), false, false });
                break;
            case fk::PropType::Moonbeam:
                if (quality < fk::QualityLevel::Fast) volItems.push_back({ { glm::vec4(pr.pos, pr.scale.x * 1.15f), glm::vec4(0.54f, 0.68f, 1.0f, 0.0f) } });
                break;
            case fk::PropType::IronGate:
                opaqueDraws.push_back({ fk::MESH_IRON_GATE, makePC(m, {0.55f,0.58f,0.64f,1}, {0,0,0,fk::TEX_WROUGHT_IRON}, 0.45f, 0.92f) });
                break;
            case fk::PropType::Sarcophagus:
                opaqueDraws.push_back({ fk::MESH_SARCOPHAGUS, makePC(m, {0.72f,0.74f,0.78f,1}, {0,0,0,fk::TEX_CRYPT_STONE}, 0.85f, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV) });
                break;
            case fk::PropType::Rubble:
                opaqueDraws.push_back({ fk::MESH_RUBBLE, makePC(m, {0.68f,0.68f,0.72f,1}, {0,0,0,fk::TEX_CRYPT_STONE}, 0.94f, 0.0f) });
                break;
            case fk::PropType::SkullPile:
                opaqueDraws.push_back({ fk::MESH_SKULL_PILE, makePC(m, {0.58f,0.52f,0.40f,1}, {0,0,0,fk::TEX_BONE_FLESH}, 0.82f, 0.0f, 1.0f, 0.0f) });
                break;
            case fk::PropType::Bookshelf:
                opaqueDraws.push_back({ fk::MESH_BOOKSHELF, makePC(m, {0.62f,0.46f,0.34f,1}, {0,0,0,fk::TEX_WOOD_PLANKS}, 0.86f, 0.0f) });
                break;
            case fk::PropType::ChainHang:
                opaqueDraws.push_back({ fk::MESH_CHAIN_HANG, makePC(m, {0.56f,0.58f,0.64f,1}, {0,0,0,fk::TEX_WROUGHT_IRON}, 0.42f, 0.92f), true, true });
                break;
            case fk::PropType::CrossBroken:
                opaqueDraws.push_back({ fk::MESH_CROSS_BROKEN, makePC(m, {0.68f,0.70f,0.74f,1}, {0,0,0,fk::TEX_GOTHIC_BRICK}, 0.92f, 0.0f) });
                break;
        }
    }

    if (r.hasFrankieSlab) {
        float twitch = (game.phase == fk::GamePhase::Victory) ? std::sin(game.victoryTimer * 9.0f) * 0.18f : 0.0f;
        float riseY = (game.phase == fk::GamePhase::Victory) ? std::min(0.6f, game.victoryTimer * 0.12f) : 0.0f;
        glm::mat4 fm = makeTransform(r.slabPos + glm::vec3(0.0f, 1.06f + riseY, 0.0f), twitch * 0.2f);
        glm::vec3 aliveEm = (game.phase == fk::GamePhase::Victory) ? glm::vec3(0.48f, 1.35f, 0.72f) * 0.85f : glm::vec3(0.0f);
        opaqueDraws.push_back({ fk::MESH_FRANKIE_BODY, makePC(fm, {0.42f,0.56f,0.40f,1}, glm::vec4(aliveEm, fk::TEX_FABRIC), 0.85f, 0.0f, 1.0f, fk::MAT_FLAG_VELVET) });
        opaqueDraws.push_back({ fk::MESH_FRANKIE_HEAD, makePC(fm, {0.56f,0.70f,0.50f,1}, glm::vec4(aliveEm * 1.2f, fk::TEX_BONE_FLESH), 0.55f, 0.15f, 1.0f, fk::MAT_FLAG_SSS) });
    }

    if (r.prisoner.present && !r.prisoner.freed) {
        float sway = std::sin(game.totalTime * 2.2f) * 0.04f;
        opaqueDraws.push_back({ fk::MESH_PRISONER, makePC(makeTransform(r.prisoner.pos + glm::vec3(0, sway, 0)), {0.72f,0.68f,0.60f,1}, {0.10f,0.08f,0.05f,fk::TEX_FABRIC}, 0.9f, 0.0f, 1.0f, fk::MAT_FLAG_VELVET) });
    }

    for (const auto& pk : r.pickups) {
        if (pk.collected) continue;
        float bob = 0.28f + 0.10f * std::sin(game.totalTime * 3.0f + pk.pos.x);
        float spin = game.totalTime * 1.8f;
        glm::mat4 pm = makeTransform(pk.pos + glm::vec3(0, bob, 0), spin, glm::vec3(1.22f));

        if (fk::isOrganItem(pk.item)) {
            fk::OrganType ot = fk::itemToOrgan(pk.item);
            fk::MeshId orgMesh = static_cast<fk::MeshId>(fk::MESH_ORGAN_HEART + static_cast<int>(ot));
            glm::vec3 orgCol(0.92f, 0.20f, 0.24f);
            if (ot == fk::OrganType::Brain)   orgCol = {0.95f, 0.72f, 0.78f};
            if (ot == fk::OrganType::Lungs)   orgCol = {0.96f, 0.46f, 0.56f};
            if (ot == fk::OrganType::Kidneys) orgCol = {0.74f, 0.32f, 0.20f};
            if (ot == fk::OrganType::Liver)   orgCol = {0.62f, 0.16f, 0.28f};
            opaqueDraws.push_back({ orgMesh, makePC(pm, glm::vec4(orgCol, 1), glm::vec4(orgCol * 1.15f, fk::TEX_BONE_FLESH), 0.30f, 0.0f, 1.0f, fk::MAT_FLAG_SSS, 0.0f, 0.65f) });
            alphaDraws.push_back({ fk::MESH_ORGAN_JAR, makePC(pm, {0.65f,0.94f,1.0f,0.34f}, {0.22f,0.68f,0.85f,fk::TEX_EMISSIVE_GLASS}, 0.10f, 0.1f, 1.0f, 0.0f, 0.0f, 0.75f), false, true });
        } else if (fk::itemToKeyColor(pk.item) != fk::KeyColor::None) {
            glm::vec3 kc = fk::keyColorRGB(fk::itemToKeyColor(pk.item));
            opaqueDraws.push_back({ fk::MESH_KEY, makePC(pm, glm::vec4(kc, 1), glm::vec4(kc * 1.25f, fk::TEX_BRASS), 0.22f, 0.94f, 1.0f, 0.0f, 0.0f, 0.8f) });
        } else if (pk.item == fk::ItemType::Spade) {
            opaqueDraws.push_back({ fk::MESH_SPADE, makePC(pm, {0.88f,0.84f,0.78f,1}, {0.32f,0.26f,0.16f,fk::TEX_WROUGHT_IRON}, 0.42f, 0.78f) });
        } else if (pk.item == fk::ItemType::Pickaxe) {
            opaqueDraws.push_back({ fk::MESH_PICKAXE, makePC(pm, {0.86f,0.88f,0.94f,1}, {0.26f,0.28f,0.36f,fk::TEX_WROUGHT_IRON}, 0.38f, 0.88f) });
        } else if (pk.item == fk::ItemType::Lamp) {
            opaqueDraws.push_back({ fk::MESH_LAMP, makePC(pm, {0.95f,0.78f,0.42f,1}, {1.4f,0.92f,0.32f,fk::TEX_BRASS}, 0.28f, 0.88f) });
            addFlame(pk.pos + glm::vec3(0.0f, bob + 0.18f, 0.0f), 0.20f, 0.34f, 4.2f, 1.45f);
        } else if (pk.item == fk::ItemType::Elixir) {
            opaqueDraws.push_back({ fk::MESH_ELIXIR, makePC(pm, {0.28f,0.96f,0.84f,1}, {0.35f,1.25f,1.05f,fk::TEX_EMISSIVE_GLASS}, 0.12f, 0.1f) });
        } else if (pk.item == fk::ItemType::Fuse) {
            opaqueDraws.push_back({ fk::MESH_FUSE, makePC(pm, {0.96f,0.84f,0.34f,1}, {0.85f,0.58f,1.55f,fk::TEX_BRASS}, 0.22f, 0.92f) });
        }
    }

    // Enemies with visceral squash/cower/recoil reaction when bonked!
    const float PI = glm::pi<float>();
    for (const auto& e : game.enemies) {
        float bob = (e.type == fk::EnemyType::Ghost) ? 0.0f : std::abs(std::sin(e.animPhase)) * 0.08f;
        float recoil = glm::clamp(e.hitReactTimer / 0.90f, 0.0f, 1.0f);
        float cower = (e.stunTimer > 0.0f) ? std::max(0.45f * std::min(1.0f, e.stunTimer), recoil) : 0.0f;
        float scaleY = 1.0f - 0.36f * cower;
        float scaleXZ = 1.0f + 0.22f * cower;
        float jitter = (cower > 0.0f) ? std::sin(game.totalTime * 48.0f) * 0.07f * (0.4f + recoil) : 0.0f;
        float backTilt = -0.48f * recoil;

        glm::mat4 em = makeTransform(e.pos + glm::vec3(jitter, bob * (1.0f - cower), 0.0f), (recoil > 0.1f) ? e.hitReactYaw : e.yaw);
        em = glm::rotate(em, backTilt, glm::vec3(1.0f, 0.0f, 0.0f));
        em = glm::scale(em, glm::vec3(scaleXZ, scaleY, scaleXZ));

        glm::vec3 hitFlash = (recoil > 0.45f) ? glm::vec3(1.0f, 0.85f, 0.42f) * (recoil - 0.35f) : glm::vec3(0.0f);

        if (e.type == fk::EnemyType::Ghost) {
            alphaDraws.push_back({ fk::MESH_GHOST,
                makePC(em, {0.24f,0.68f,0.56f,0.72f}, glm::vec4(glm::vec3(0.08f,0.42f,0.34f) + hitFlash, fk::TEX_FABRIC), 0.5f, 0.0f, 1.0f, fk::MAT_FLAG_GHOST, 0.0f, 0.9f, 0.07f),
                false, true });
        } else if (e.type == fk::EnemyType::Skeleton) {
            opaqueDraws.push_back({ fk::MESH_SKELETON,
                makePC(em, {0.68f,0.61f,0.48f,1.0f}, glm::vec4(hitFlash * 0.9f, fk::TEX_BONE_FLESH), 0.78f, 0.0f, 1.0f, 0.0f, 0.0f, 0.45f) });
        } else {
            opaqueDraws.push_back({ fk::MESH_GHOUL,
                makePC(em, {0.46f,0.60f,0.44f,1.0f}, glm::vec4(glm::vec3(0.14f,0.06f,0.03f) + hitFlash * 0.8f, fk::TEX_FABRIC), 0.85f, 0.0f, 1.0f, fk::MAT_FLAG_VELVET, 0.0f, 0.45f) });
        }
    }

    // ========================================================================
    // Sculpted Bride of Frankenstein + NATURAL LOW Tool Grip + Bash/Dig Stances!
    // ========================================================================
    {
        float p = (game.playerAnimDuration > 0.01f && game.playerAnimTimer > 0.0f)
            ? glm::clamp(1.0f - (game.playerAnimTimer / game.playerAnimDuration), 0.0f, 1.0f) : 0.0f;

        float walkBob = game.playerMoving ? std::abs(std::sin(game.playerWalkPhase)) * 0.085f : std::sin(game.totalTime * 2.6f) * 0.018f;
        float bodyY = walkBob;
        float bodyPitch = game.playerMoving ? 0.07f : 0.0f;
        float bodyTwist = game.playerMoving ? std::sin(game.playerWalkPhase) * 0.09f : 0.0f;
        float dressScaleY = 1.0f;
        float hairTiltZ = game.playerMoving ? std::sin(game.playerWalkPhase) * 0.06f : 0.0f;

        // Matches her newly sculpted right hand at (+0.28, 0.84, +0.24)
        glm::vec3 handPos(0.28f, 0.84f, 0.24f);
        // Natural relaxed LOW carry: blade down near ground, NOT sticking above head!
        float itemPitch = 1.05f;
        float itemRoll  = -0.18f;
        float itemYaw   = 0.0f;

        // Automatic battle-ready stance when an enemy approaches!
        if (game.combatReady && game.playerAnim != fk::PlayerAnim::Bash && game.playerAnim != fk::PlayerAnim::Pickup) {
            handPos = glm::vec3(0.32f, 1.06f, 0.30f);
            itemPitch = 0.08f; // raised poised vertically ready to bonk heads!
            itemRoll = -0.32f;
            bodyPitch += 0.10f;
        }

        if (game.playerAnim == fk::PlayerAnim::Bash) {
            // High overhead wind-up -> explosive smash straight onto enemy's head!
            if (p < 0.30f) {
                float u = p / 0.30f;
                bodyPitch -= 0.18f * u;
                bodyTwist -= 0.42f * u;
                handPos = glm::vec3(0.30f + 0.08f * u, 1.06f + 0.56f * u, 0.22f - 0.18f * u);
                itemPitch = -1.35f * u + 0.15f * (1.0f - u);
            } else if (p < 0.54f) {
                float u = (p - 0.30f) / 0.24f;
                bodyPitch += 0.42f * u - 0.18f * (1.0f - u);
                bodyTwist += 0.44f * u - 0.42f * (1.0f - u);
                handPos = glm::vec3(0.38f - 0.18f * u, 1.62f * (1.0f - u) + 0.92f * u, 0.04f + 0.62f * u);
                itemPitch = -1.35f * (1.0f - u) + 1.88f * u;
            } else {
                float u = (p - 0.54f) / 0.46f;
                bodyPitch += 0.42f * (1.0f - u);
                bodyTwist += 0.44f * (1.0f - u);
                handPos = glm::vec3(0.20f * (1.0f - u) + 0.30f * u, 0.92f * (1.0f - u) + 1.02f * u, 0.66f * (1.0f - u) + 0.28f * u);
                itemPitch = 1.88f * (1.0f - u) + 0.22f * u;
            }
            hairTiltZ += std::sin(p * PI * 2.0f) * 0.16f;
        } else if (game.playerAnim == fk::PlayerAnim::Swing) {
            // Natural low digging / scooping arc toward the grave dirt!
            if (p < 0.32f) {
                float u = p / 0.32f;
                bodyPitch += 0.12f * u;
                handPos += glm::vec3(0.02f * u, 0.18f * u, -0.06f * u);
                itemPitch = 0.55f * u + 1.05f * (1.0f - u);
            } else if (p < 0.60f) {
                float u = (p - 0.32f) / 0.28f;
                bodyPitch += 0.42f * u + 0.12f * (1.0f - u);
                bodyY -= 0.14f * u;
                handPos += glm::vec3(-0.04f * u, -0.26f * u, 0.38f * u);
                itemPitch = 0.55f * (1.0f - u) + 1.65f * u;
            } else {
                float u = (p - 0.60f) / 0.40f;
                bodyPitch += 0.42f * (1.0f - u);
                bodyY -= 0.14f * (1.0f - u);
                handPos += glm::vec3(-0.04f * (1.0f - u), -0.26f * (1.0f - u), 0.38f * (1.0f - u));
                itemPitch = 1.65f * (1.0f - u) + 1.05f * u;
            }
        } else if (game.playerAnim == fk::PlayerAnim::Pickup) {
            float bend = std::sin(p * PI);
            bodyY -= 0.26f * bend;
            bodyPitch += 0.85f * bend;
            dressScaleY = 1.0f - 0.22f * bend;
            handPos += glm::vec3(0.0f, -0.45f * bend, 0.38f * bend);
            itemPitch = 1.15f;
        } else if (game.playerAnim == fk::PlayerAnim::Unlock) {
            float reach = std::sin(p * PI);
            bodyPitch += 0.16f * reach;
            handPos += glm::vec3(-0.06f * reach, 0.18f * reach, 0.44f * reach);
            itemPitch = 1.50f * reach;
            itemRoll = p * 3.14f;
        } else if (game.playerAnim == fk::PlayerAnim::Drink) {
            float tilt = std::sin(p * PI);
            bodyPitch -= 0.22f * tilt;
            handPos += glm::vec3(-0.18f * tilt, 0.56f * tilt, 0.06f * tilt);
            itemPitch = -1.55f * tilt;
        } else if (game.playerMoving) {
            handPos.z += std::sin(game.playerWalkPhase) * 0.10f;
            handPos.y += std::abs(std::cos(game.playerWalkPhase)) * 0.04f;
        }

        glm::mat4 baseM  = makeTransform(game.playerPos + glm::vec3(0.0f, bodyY, 0.0f), game.playerYaw + bodyTwist);
        glm::mat4 upperM = glm::rotate(baseM, bodyPitch, glm::vec3(1.0f, 0.0f, 0.0f));
        glm::mat4 dressM = glm::scale(baseM, glm::vec3(1.0f, dressScaleY, 1.0f));
        glm::mat4 hairM  = glm::rotate(upperM, hairTiltZ, glm::vec3(0.0f, 0.0f, 1.0f));

        glm::vec3 invTint = (game.invulnTimer > 0.0f && (static_cast<int>(game.totalTime * 16.0f) & 1))
            ? glm::vec3(1.0f, 0.42f, 0.42f) : glm::vec3(1.0f);

        // Rich sculpted Bride materials (porcelain SSS skin, raven glossy hair, silver streaks, ivory velvet gown)
        opaqueDraws.push_back({ fk::MESH_BRIDE_DRESS,  makePC(dressM, glm::vec4(glm::vec3(0.88f,0.86f,0.92f) * invTint, 1), glm::vec4(0.03f,0.03f,0.06f,fk::TEX_FABRIC), 0.82f, 0.0f, 1.0f, fk::MAT_FLAG_VELVET, 0.0f, 0.65f) });
        opaqueDraws.push_back({ fk::MESH_BRIDE_TORSO,  makePC(upperM, glm::vec4(glm::vec3(0.97f,0.89f,0.84f) * invTint, 1), glm::vec4(0,0,0,fk::TEX_BONE_FLESH), 0.48f, 0.0f, 1.0f, fk::MAT_FLAG_SSS, 0.0f, 0.50f) });
        opaqueDraws.push_back({ fk::MESH_BRIDE_HEAD,   makePC(upperM, glm::vec4(glm::vec3(0.98f,0.90f,0.85f) * invTint, 1), glm::vec4(0,0,0,fk::TEX_BONE_FLESH), 0.44f, 0.0f, 1.0f, fk::MAT_FLAG_SSS, 0.0f, 0.55f) });
        opaqueDraws.push_back({ fk::MESH_BRIDE_HAIR,   makePC(hairM,  glm::vec4(glm::vec3(0.07f,0.06f,0.09f) * invTint, 1), glm::vec4(0,0,0,fk::TEX_FABRIC), 0.50f, 0.16f, 1.0f, 0.0f, 0.0f, 0.55f) });
        opaqueDraws.push_back({ fk::MESH_BRIDE_STREAK, makePC(hairM,  glm::vec4(glm::vec3(1.0f,0.99f,0.96f), 1), glm::vec4(0.24f,0.28f,0.40f,fk::TEX_FABRIC), 0.40f, 0.0f, 1.0f, 0.0f, 0.0f, 0.80f) });

        // Held item pivoted at EXACT shaft midpoint inside her right hand!
        fk::ItemType held = logic.activeHeldItem(game);
        if (held != fk::ItemType::None && held != fk::ItemType::Lamp) {
            glm::mat4 itemM = glm::translate(baseM, handPos);
            itemM = glm::rotate(itemM, itemYaw, glm::vec3(0, 1, 0));
            itemM = glm::rotate(itemM, itemPitch, glm::vec3(1, 0, 0));
            itemM = glm::rotate(itemM, itemRoll, glm::vec3(0, 0, 1));

            if (held == fk::ItemType::Spade) {
                itemM = glm::translate(itemM, glm::vec3(0.0f, -0.46f, 0.0f));
                itemM = glm::scale(itemM, glm::vec3(0.95f));
                opaqueDraws.push_back({ fk::MESH_SPADE, makePC(itemM, {0.92f,0.88f,0.82f,1}, {0.10f,0.09f,0.06f,fk::TEX_WROUGHT_IRON}, 0.36f, 0.82f, 1.0f, 0.0f, 0.0f, 0.7f) });
            } else if (held == fk::ItemType::Pickaxe) {
                itemM = glm::translate(itemM, glm::vec3(0.0f, -0.40f, 0.0f));
                itemM = glm::scale(itemM, glm::vec3(0.92f));
                opaqueDraws.push_back({ fk::MESH_PICKAXE, makePC(itemM, {0.88f,0.90f,0.96f,1}, {0.12f,0.14f,0.20f,fk::TEX_WROUGHT_IRON}, 0.34f, 0.90f, 1.0f, 0.0f, 0.0f, 0.7f) });
            } else if (fk::itemToKeyColor(held) != fk::KeyColor::None) {
                glm::vec3 kc = fk::keyColorRGB(fk::itemToKeyColor(held));
                itemM = glm::translate(itemM, glm::vec3(0.18f, -0.34f, 0.0f));
                itemM = glm::scale(itemM, glm::vec3(1.15f));
                opaqueDraws.push_back({ fk::MESH_KEY, makePC(itemM, glm::vec4(kc, 1), glm::vec4(kc * 0.95f, fk::TEX_BRASS), 0.20f, 0.94f, 1.0f, 0.0f, 0.0f, 0.85f) });
            } else if (held == fk::ItemType::Elixir) {
                itemM = glm::translate(itemM, glm::vec3(0.0f, -0.22f, 0.0f));
                itemM = glm::scale(itemM, glm::vec3(0.92f));
                opaqueDraws.push_back({ fk::MESH_ELIXIR, makePC(itemM, {0.28f,0.98f,0.86f,1}, {0.28f,1.15f,0.98f,fk::TEX_EMISSIVE_GLASS}, 0.12f, 0.1f) });
            } else if (held == fk::ItemType::Fuse) {
                itemM = glm::translate(itemM, glm::vec3(0.0f, -0.30f, 0.0f));
                itemM = glm::scale(itemM, glm::vec3(0.88f));
                opaqueDraws.push_back({ fk::MESH_FUSE, makePC(itemM, {0.98f,0.86f,0.36f,1}, {0.75f,0.48f,1.45f,fk::TEX_BRASS}, 0.22f, 0.92f) });
            }
        }

        // Storm Lamp hangs naturally from her sculpted left hand ring!
        if (game.hasLamp) {
            glm::vec3 lampWorld = glm::vec3(baseM * glm::vec4(-0.29f, 0.60f, 0.23f, 1.0f));
            glm::mat4 lm = makeTransform(lampWorld, game.playerYaw, glm::vec3(0.55f));
            opaqueDraws.push_back({ fk::MESH_LAMP, makePC(lm, {1.0f,0.82f,0.42f,1}, {0.42f,0.26f,0.06f,fk::TEX_BRASS}, 0.25f, 0.88f) });
            addFlame(lampWorld + glm::vec3(0.0f, 0.10f, 0.0f), 0.16f, 0.30f, 8.8f, 1.75f);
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

    uint32_t pCap = (quality == fk::QualityLevel::Fast) ? 120u : fk::MAX_PARTICLES;
    uint32_t pCount = static_cast<uint32_t>(std::min<size_t>(game.particleGPUVerts.size(), pCap));
    if (pCount > 0) memcpy(particleBuffers[frameIdx].mapped, game.particleGPUVerts.data(), pCount * sizeof(fk::ParticleVertex));

    uint32_t lCount = static_cast<uint32_t>(std::min<size_t>(game.lightningVerts.size(), fk::MAX_LIGHTNING_VERTS));
    if (lCount > 0) memcpy(lightningBuffers[frameIdx].mapped, game.lightningVerts.data(), lCount * sizeof(fk::LightningVertex));

    // PASS 1: Moonlight Shadow Map
    {
        VkClearValue shClear{}; shClear.depthStencil = { 1.0f, 0 };
        VkRenderPassBeginInfo rpbi = vks::initializers::renderPassBeginInfo();
        rpbi.renderPass = shadowRenderPass; rpbi.framebuffer = shadowFB;
        rpbi.renderArea = { {0, 0}, {fk::SHADOW_MAP_SIZE, fk::SHADOW_MAP_SIZE} };
        rpbi.clearValueCount = 1; rpbi.pClearValues = &shClear;

        vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
        VkViewport vp = vks::initializers::viewport(float(fk::SHADOW_MAP_SIZE), float(fk::SHADOW_MAP_SIZE), 0.0f, 1.0f);
        VkRect2D sc = vks::initializers::rect2D(fk::SHADOW_MAP_SIZE, fk::SHADOW_MAP_SIZE, 0, 0);
        vkCmdSetViewport(cmd, 0, 1, &vp); vkCmdSetScissor(cmd, 0, 1, &sc);
        vkCmdSetDepthBias(cmd, 1.25f, 0.0f, 1.75f);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, shadowPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pbrPipeLayout, 0, 1, &sceneDescSets[frameIdx], 0, nullptr);
        for (const auto& dc : opaqueDraws) {
            if (!dc.castsShadow) continue;
            const auto& m = meshes[dc.mesh]; if (m.indexCount == 0) continue;
            vkCmdPushConstants(cmd, pbrPipeLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(fk::ObjectPushConstants), &dc.pc);
            vkCmdBindVertexBuffers(cmd, 0, 1, &m.vertexBuffer.buffer, &zero);
            vkCmdBindIndexBuffer(cmd, m.indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, m.indexCount, 1, 0, 0, 0);
        }
        vkCmdEndRenderPass(cmd);
    }

    // PASS 2: Point-Light Cubemap Shadow (ULTRA only)
    if (quality == fk::QualityLevel::Ultra) {
        VkClearValue shClear{}; shClear.depthStencil = { 1.0f, 0 };
        VkViewport vp = vks::initializers::viewport(float(fk::POINT_SHADOW_SIZE), float(fk::POINT_SHADOW_SIZE), 0.0f, 1.0f);
        VkRect2D sc = vks::initializers::rect2D(fk::POINT_SHADOW_SIZE, fk::POINT_SHADOW_SIZE, 0, 0);
        bool hasPointLight = (currentUBO.pointShadowPosRad.w > 0.1f);
        for (uint32_t f = 0; f < 6; ++f) {
            VkRenderPassBeginInfo rpbi = vks::initializers::renderPassBeginInfo();
            rpbi.renderPass = pointShadowRenderPass; rpbi.framebuffer = pointShadowRT.faceFBs[f];
            rpbi.renderArea = { {0, 0}, {fk::POINT_SHADOW_SIZE, fk::POINT_SHADOW_SIZE} };
            rpbi.clearValueCount = 1; rpbi.pClearValues = &shClear;
            vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
            if (hasPointLight) {
                vkCmdSetViewport(cmd, 0, 1, &vp); vkCmdSetScissor(cmd, 0, 1, &sc);
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pointShadowPipeline);
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pointShadowPipeLayout, 0, 1, &pointFaceDescSets[frameIdx][f], 0, nullptr);
                for (const auto& dc : opaqueDraws) {
                    if (!dc.castsShadow) continue;
                    const auto& m = meshes[dc.mesh]; if (m.indexCount == 0) continue;
                    vkCmdPushConstants(cmd, pointShadowPipeLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(fk::ObjectPushConstants), &dc.pc);
                    vkCmdBindVertexBuffers(cmd, 0, 1, &m.vertexBuffer.buffer, &zero);
                    vkCmdBindIndexBuffer(cmd, m.indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);
                    vkCmdDrawIndexed(cmd, m.indexCount, 1, 0, 0, 0);
                }
            }
            vkCmdEndRenderPass(cmd);
        }
    }

    // PASS 3 & 4: Prepass + SSAO + Blur (ULTRA & BALANCED)
    if (quality < fk::QualityLevel::Fast) {
        std::array<VkClearValue, 2> clears{};
        clears[0].color = { {0.0f, 0.0f, 1.0f, 1.0f} }; clears[1].depthStencil = { 1.0f, 0 };
        VkRenderPassBeginInfo rpbi = vks::initializers::renderPassBeginInfo();
        rpbi.renderPass = prepassRenderPass; rpbi.framebuffer = prepassFB;
        rpbi.renderArea = { {0, 0}, {prepassNormalRT.width, prepassNormalRT.height} };
        rpbi.clearValueCount = 2; rpbi.pClearValues = clears.data();
        vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
        VkViewport vp = vks::initializers::viewport(float(prepassNormalRT.width), float(prepassNormalRT.height), 0.0f, 1.0f);
        VkRect2D sc = vks::initializers::rect2D(prepassNormalRT.width, prepassNormalRT.height, 0, 0);
        vkCmdSetViewport(cmd, 0, 1, &vp); vkCmdSetScissor(cmd, 0, 1, &sc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, prepassPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pbrPipeLayout, 0, 1, &sceneDescSets[frameIdx], 0, nullptr);
        for (const auto& dc : opaqueDraws) {
            const auto& m = meshes[dc.mesh]; if (m.indexCount == 0) continue;
            vkCmdPushConstants(cmd, pbrPipeLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(fk::ObjectPushConstants), &dc.pc);
            vkCmdBindVertexBuffers(cmd, 0, 1, &m.vertexBuffer.buffer, &zero);
            vkCmdBindIndexBuffer(cmd, m.indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, m.indexCount, 1, 0, 0, 0);
        }
        vkCmdEndRenderPass(cmd);

        VkViewport svp = vks::initializers::viewport(float(ssaoWidth), float(ssaoHeight), 0.0f, 1.0f);
        VkRect2D ssc = vks::initializers::rect2D(ssaoWidth, ssaoHeight, 0, 0);
        VkRenderPassBeginInfo srp = vks::initializers::renderPassBeginInfo();
        srp.renderPass = ssaoRenderPass; srp.renderArea = { {0, 0}, {ssaoWidth, ssaoHeight} };

        srp.framebuffer = ssaoFB;
        vkCmdBeginRenderPass(cmd, &srp, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdSetViewport(cmd, 0, 1, &svp); vkCmdSetScissor(cmd, 0, 1, &ssc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ssaoPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ssaoPipeLayout, 0, 1, &ssaoDescSets[frameIdx], 0, nullptr);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRenderPass(cmd);

        srp.framebuffer = ssaoBlurAFB;
        vkCmdBeginRenderPass(cmd, &srp, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdSetViewport(cmd, 0, 1, &svp); vkCmdSetScissor(cmd, 0, 1, &ssc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ssaoBlurPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ssaoBlurPipeLayout, 0, 1, &ssaoBlurADescSet, 0, nullptr);
        fk::BlurPushConstants hBlur{ {1.0f / float(ssaoWidth), 0.0f}, 1.0f, 0.0f };
        vkCmdPushConstants(cmd, ssaoBlurPipeLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(hBlur), &hBlur);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRenderPass(cmd);

        srp.framebuffer = ssaoBlurBFB;
        vkCmdBeginRenderPass(cmd, &srp, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdSetViewport(cmd, 0, 1, &svp); vkCmdSetScissor(cmd, 0, 1, &ssc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ssaoBlurPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ssaoBlurPipeLayout, 0, 1, &ssaoBlurBDescSet, 0, nullptr);
        fk::BlurPushConstants vBlur{ {0.0f, 1.0f / float(ssaoHeight)}, 1.0f, 0.0f };
        vkCmdPushConstants(cmd, ssaoBlurPipeLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(vBlur), &vBlur);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRenderPass(cmd);
    }

    // PASS 5: Planar Mirror Reflection (ULTRA & BALANCED)
    if (quality < fk::QualityLevel::Fast) {
        std::array<VkClearValue, 2> clears{};
        clears[0].color = { {0.008f, 0.010f, 0.022f, 1.0f} }; clears[1].depthStencil = { 1.0f, 0 };
        VkRenderPassBeginInfo rpbi = vks::initializers::renderPassBeginInfo();
        rpbi.renderPass = reflectRenderPass; rpbi.framebuffer = reflectFB;
        rpbi.renderArea = { {0, 0}, {reflectWidth, reflectHeight} };
        rpbi.clearValueCount = 2; rpbi.pClearValues = clears.data();
        vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
        VkViewport vp = vks::initializers::viewport(float(reflectWidth), float(reflectHeight), 0.0f, 1.0f);
        VkRect2D sc = vks::initializers::rect2D(reflectWidth, reflectHeight, 0, 0);
        vkCmdSetViewport(cmd, 0, 1, &vp); vkCmdSetScissor(cmd, 0, 1, &sc);

        fk::SkyPushConstants rSky{};
        rSky.params0 = glm::vec4(game.totalTime, game.lightningFlash, r.outdoor ? 1.0f : 0.0f, game.phase == fk::GamePhase::Victory ? 1.0f : 0.0f);
        rSky.params1 = glm::vec4(1.0f, 1.0f, float(reflectWidth) / float(reflectHeight), r.outdoor ? 1.0f : 0.0f);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, reflectSkyPipeline);
        vkCmdPushConstants(cmd, skyPipeLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(rSky), &rSky);
        vkCmdDraw(cmd, 3, 1, 0, 0);

        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pbrPipeLayout, 0, 1, &reflectDescSets[frameIdx], 0, nullptr);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, reflectOpaquePipeline);
        for (const auto& dc : opaqueDraws) {
            if (!dc.inReflection) continue;
            const auto& m = meshes[dc.mesh]; if (m.indexCount == 0) continue;
            fk::ObjectPushConstants rpc = withFlag(dc.pc, fk::MAT_FLAG_CLIP_Y0);
            vkCmdPushConstants(cmd, pbrPipeLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(fk::ObjectPushConstants), &rpc);
            vkCmdBindVertexBuffers(cmd, 0, 1, &m.vertexBuffer.buffer, &zero);
            vkCmdBindIndexBuffer(cmd, m.indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, m.indexCount, 1, 0, 0, 0);
        }

        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, reflectAlphaPipeline);
        for (const auto& dc : alphaDraws) {
            if (!dc.inReflection) continue;
            const auto& m = meshes[dc.mesh]; if (m.indexCount == 0) continue;
            fk::ObjectPushConstants rpc = withFlag(dc.pc, fk::MAT_FLAG_CLIP_Y0);
            vkCmdPushConstants(cmd, pbrPipeLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(fk::ObjectPushConstants), &rpc);
            vkCmdBindVertexBuffers(cmd, 0, 1, &m.vertexBuffer.buffer, &zero);
            vkCmdBindIndexBuffer(cmd, m.indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, m.indexCount, 1, 0, 0, 0);
        }

        if (fCount > 0) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, reflectFirePipeline);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pbrPipeLayout, 0, 1, &reflectDescSets[frameIdx], 0, nullptr);
            vkCmdBindVertexBuffers(cmd, 0, 1, &fireBuffers[frameIdx].buffer, &zero);
            vkCmdDraw(cmd, 6, fCount, 0, 0);
        }
        if (lCount > 0) {
            fk::BillboardsPushConstants bbPC{ reflectUBO.viewProj };
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, reflectLightningPipeline);
            vkCmdPushConstants(cmd, billboardPipeLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(bbPC), &bbPC);
            vkCmdBindVertexBuffers(cmd, 0, 1, &lightningBuffers[frameIdx].buffer, &zero);
            vkCmdDraw(cmd, lCount, 1, 0, 0);
        }
        vkCmdEndRenderPass(cmd);
    }

    // PASS 6: Main HDR Scene
    {
        std::array<VkClearValue, 2> clears{};
        clears[0].color = { {0.005f, 0.006f, 0.015f, 1.0f} }; clears[1].depthStencil = { 1.0f, 0 };
        VkRenderPassBeginInfo rpbi = vks::initializers::renderPassBeginInfo();
        rpbi.renderPass = hdrRenderPass; rpbi.framebuffer = hdrFB;
        rpbi.renderArea = { {0, 0}, {hdrColorRT.width, hdrColorRT.height} };
        rpbi.clearValueCount = 2; rpbi.pClearValues = clears.data();
        vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
        VkViewport vp = vks::initializers::viewport(float(hdrColorRT.width), float(hdrColorRT.height), 0.0f, 1.0f);
        VkRect2D sc = vks::initializers::rect2D(hdrColorRT.width, hdrColorRT.height, 0, 0);
        vkCmdSetViewport(cmd, 0, 1, &vp); vkCmdSetScissor(cmd, 0, 1, &sc);

        fk::SkyPushConstants skyPC{};
        skyPC.params0 = glm::vec4(game.totalTime, game.lightningFlash, r.outdoor ? 1.0f : 0.0f, game.phase == fk::GamePhase::Victory ? 1.0f : 0.0f);
        skyPC.params1 = glm::vec4(1.0f, 0.0f, float(hdrColorRT.width) / float(hdrColorRT.height), r.outdoor ? 1.0f : 0.0f);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, skyPipeline);
        vkCmdPushConstants(cmd, skyPipeLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(skyPC), &skyPC);
        vkCmdDraw(cmd, 3, 1, 0, 0);

        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pbrPipeLayout, 0, 1, &sceneDescSets[frameIdx], 0, nullptr);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pbrOpaquePipeline);
        for (const auto& dc : opaqueDraws) {
            const auto& m = meshes[dc.mesh]; if (m.indexCount == 0) continue;
            vkCmdPushConstants(cmd, pbrPipeLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(fk::ObjectPushConstants), &dc.pc);
            vkCmdBindVertexBuffers(cmd, 0, 1, &m.vertexBuffer.buffer, &zero);
            vkCmdBindIndexBuffer(cmd, m.indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, m.indexCount, 1, 0, 0, 0);
        }

        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pbrAlphaPipeline);
        for (const auto& dc : alphaDraws) {
            const auto& m = meshes[dc.mesh]; if (m.indexCount == 0) continue;
            vkCmdPushConstants(cmd, pbrPipeLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(fk::ObjectPushConstants), &dc.pc);
            vkCmdBindVertexBuffers(cmd, 0, 1, &m.vertexBuffer.buffer, &zero);
            vkCmdBindIndexBuffer(cmd, m.indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, m.indexCount, 1, 0, 0, 0);
        }

        if (!volItems.empty()) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, volPipeline);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, volPipeLayout, 0, 1, &volDescSets[frameIdx], 0, nullptr);
            for (const auto& vi : volItems) {
                vkCmdPushConstants(cmd, volPipeLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(fk::VolumetricPushConstants), &vi.pc);
                vkCmdDraw(cmd, 6, 1, 0, 0);
            }
        }

        if (fCount > 0) {
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, firePipeline);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pbrPipeLayout, 0, 1, &sceneDescSets[frameIdx], 0, nullptr);
            vkCmdBindVertexBuffers(cmd, 0, 1, &fireBuffers[frameIdx].buffer, &zero);
            vkCmdDraw(cmd, 6, fCount, 0, 0);
        }

        if (pCount > 0) {
            fk::BillboardsPushConstants bbPC{ currentUBO.viewProj };
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, particlePipeline);
            vkCmdPushConstants(cmd, billboardPipeLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(bbPC), &bbPC);
            vkCmdBindVertexBuffers(cmd, 0, 1, &particleBuffers[frameIdx].buffer, &zero);
            vkCmdDraw(cmd, 6, pCount, 0, 0);
        }

        if (lCount > 0) {
            fk::BillboardsPushConstants bbPC{ currentUBO.viewProj };
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, lightningPipeline);
            vkCmdPushConstants(cmd, billboardPipeLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(bbPC), &bbPC);
            vkCmdBindVertexBuffers(cmd, 0, 1, &lightningBuffers[frameIdx].buffer, &zero);
            vkCmdDraw(cmd, lCount, 1, 0, 0);
        }

        vkCmdEndRenderPass(cmd);
    }

    // PASS 7: Dual-Kawase HDR Bloom
    {
        uint32_t mipCount = (quality == fk::QualityLevel::Ultra) ? fk::BLOOM_MIP_COUNT
                          : (quality == fk::QualityLevel::Balanced ? 4u : 3u);
        for (uint32_t m = 0; m < mipCount; ++m) {
            const auto& dst = bloomMips[m];
            VkViewport vp = vks::initializers::viewport(float(dst.width), float(dst.height), 0.0f, 1.0f);
            VkRect2D sc = vks::initializers::rect2D(dst.width, dst.height, 0, 0);
            VkRenderPassBeginInfo rpbi = vks::initializers::renderPassBeginInfo();
            rpbi.renderPass = bloomDownRenderPass; rpbi.framebuffer = bloomFBs[m];
            rpbi.renderArea = { {0, 0}, {dst.width, dst.height} };
            vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
            vkCmdSetViewport(cmd, 0, 1, &vp); vkCmdSetScissor(cmd, 0, 1, &sc);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bloomDownPipeline);
            VkDescriptorSet srcSet = (m == 0) ? bloomSrcHDRSet : bloomMipSets[m - 1];
            uint32_t srcW = (m == 0) ? hdrColorRT.width : bloomMips[m - 1].width;
            uint32_t srcH = (m == 0) ? hdrColorRT.height : bloomMips[m - 1].height;
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bloomPipeLayout, 0, 1, &srcSet, 0, nullptr);
            fk::BloomPushConstants bpc{ {1.0f / float(srcW), 1.0f / float(srcH)}, 1.0f, (m == 0) ? 1.0f : 0.0f };
            vkCmdPushConstants(cmd, bloomPipeLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(bpc), &bpc);
            vkCmdDraw(cmd, 3, 1, 0, 0);
            vkCmdEndRenderPass(cmd);
        }

        for (int m = static_cast<int>(mipCount) - 2; m >= 0; --m) {
            const auto& dst = bloomMips[m];
            const auto& src = bloomMips[m + 1];
            transitionImage(cmd, dst.image, VK_IMAGE_ASPECT_COLOR_BIT,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT,
                VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);

            VkViewport vp = vks::initializers::viewport(float(dst.width), float(dst.height), 0.0f, 1.0f);
            VkRect2D sc = vks::initializers::rect2D(dst.width, dst.height, 0, 0);
            VkRenderPassBeginInfo rpbi = vks::initializers::renderPassBeginInfo();
            rpbi.renderPass = bloomUpRenderPass; rpbi.framebuffer = bloomFBs[m];
            rpbi.renderArea = { {0, 0}, {dst.width, dst.height} };
            vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
            vkCmdSetViewport(cmd, 0, 1, &vp); vkCmdSetScissor(cmd, 0, 1, &sc);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bloomUpPipeline);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bloomPipeLayout, 0, 1, &bloomMipSets[m + 1], 0, nullptr);
            fk::BloomPushConstants bpc{ {1.0f / float(src.width), 1.0f / float(src.height)}, 1.25f, 0.0f };
            vkCmdPushConstants(cmd, bloomPipeLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(bpc), &bpc);
            vkCmdDraw(cmd, 3, 1, 0, 0);
            vkCmdEndRenderPass(cmd);
        }
    }

    // PASS 8: Swapchain Composite + ImGui HUD
    {
        std::array<VkClearValue, 2> clears{};
        clears[0].color = { {0.0f, 0.0f, 0.0f, 1.0f} }; clears[1].depthStencil = { 1.0f, 0 };
        VkRenderPassBeginInfo rpbi = vks::initializers::renderPassBeginInfo();
        rpbi.renderPass = renderPass; rpbi.framebuffer = frameBuffers[currentImageIndex];
        rpbi.renderArea = { {0, 0}, {width, height} };
        rpbi.clearValueCount = 2; rpbi.pClearValues = clears.data();
        vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
        VkViewport vp = vks::initializers::viewport(float(width), float(height), 0.0f, 1.0f);
        VkRect2D sc = vks::initializers::rect2D(width, height, 0, 0);
        vkCmdSetViewport(cmd, 0, 1, &vp); vkCmdSetScissor(cmd, 0, 1, &sc);

        float bpmNorm = glm::clamp((game.bpm - fk::BPM_BASE) / (fk::BPM_FATAL - fk::BPM_BASE), 0.0f, 1.0f);
        bool isSRGB = (swapChain.colorFormat == VK_FORMAT_B8G8R8A8_SRGB ||
                       swapChain.colorFormat == VK_FORMAT_R8G8B8A8_SRGB ||
                       swapChain.colorFormat == VK_FORMAT_A8B8G8R8_SRGB_PACK32);
        float exposure = isSRGB ? 1.25f : -1.25f;
        fk::PostPushConstants postPC{};
        postPC.params0 = glm::vec4(bpmNorm, game.heartbeatPulse, game.lightningFlash, game.totalTime);
        postPC.params1 = glm::vec4(exposure, 0.42f, 0.46f, game.gameOverFade);
        postPC.params2 = glm::vec4(game.roomTransitionFade, 0.0f, 0.0f, 0.0f);

        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, postPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, postPipeLayout, 0, 1, &postDescSet, 0, nullptr);
        vkCmdPushConstants(cmd, postPipeLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(postPC), &postPC);
        vkCmdDraw(cmd, 3, 1, 0, 0);

        if (uiInitialized) ui.draw(cmd, frameIdx);
        vkCmdEndRenderPass(cmd);
    }

    VK_CHECK_RESULT(vkEndCommandBuffer(cmd));
}

void FrankensteinApp::updateGameHUD() {
    if (!uiInitialized) return;

    ImGuiIO& io = ImGui::GetIO();
    io.DisplaySize = ImVec2(static_cast<float>(width), static_cast<float>(height));
    io.DeltaTime = std::max(frameTimer, 1.0f / 240.0f);
    io.MousePos = ImVec2(mouseState.position.x, mouseState.position.y);
    io.MouseDown[0] = mouseState.buttons.left;
    io.MouseDown[1] = mouseState.buttons.right;
    io.MouseDown[2] = mouseState.buttons.middle;

    ImGui::NewFrame();

    const fk::RoomData& r = logic.activeRoom(game);
    const float W = static_cast<float>(width);
    const float H = static_cast<float>(height);
    const ImGuiWindowFlags noDecor = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse;

    // ------------------------------------------------------------------------
    // Diegetic 3D->2D World Markers: DIG HERE [E] + Progress Bar, Dizzy Stars, HP & BONK!
    // ------------------------------------------------------------------------
    if (game.phase == fk::GamePhase::Playing && game.roomTransitionFade < 0.35f) {
        ImGui::SetNextWindowPos(ImVec2(0, 0), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(W, H), ImGuiCond_Always);
        ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
        ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.0f, 0.0f, 0.0f, 0.0f));
        ImGui::Begin("##WorldMarkers", nullptr, noDecor | ImGuiWindowFlags_NoInputs | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImDrawList* wdl = ImGui::GetWindowDrawList();

        // 1. Marked Grave Digging Marker & Progress Bar
        for (const auto& pr : r.props) {
            if (pr.type != fk::PropType::GraveMound || !pr.isMarkedGrave || pr.dug) continue;
            ImVec2 sp;
            float bob = std::sin(game.totalTime * 5.0f) * 5.0f;
            if (!worldToScreen(pr.pos + glm::vec3(0.0f, 0.95f, 0.0f), currentUBO.viewProj, W, H, sp)) continue;

            float dPlayer = glm::distance(glm::vec2(game.playerPos.x, game.playerPos.z), glm::vec2(pr.pos.x, pr.pos.z));
            ImVec2 tip(sp.x, sp.y + bob);
            wdl->AddTriangleFilled(ImVec2(tip.x - 8, tip.y - 12), ImVec2(tip.x + 8, tip.y - 12), tip, IM_COL32(255, 214, 72, 235));

            if (pr.digProgress > 0.01f || dPlayer < 3.4f) {
                float bw = 64.0f, bh = 9.0f;
                ImVec2 a(sp.x - bw * 0.5f, sp.y - 30.0f);
                ImVec2 b(a.x + bw, a.y + bh);
                wdl->AddRectFilled(a, b, IM_COL32(14, 12, 18, 220), 3.0f);
                wdl->AddRectFilled(ImVec2(a.x + 1, a.y + 1), ImVec2(a.x + 1 + (bw - 2) * pr.digProgress, b.y - 1), IM_COL32(255, 206, 64, 250), 2.0f);
                wdl->AddRect(a, b, IM_COL32(240, 200, 100, 240), 3.0f, 0, 1.2f);
                int step = static_cast<int>(std::round(pr.digProgress * 3.0f));
                char dBuf[24];
                snprintf(dBuf, sizeof(dBuf), "DIG %d/3", step);
                ImVec2 ts = ImGui::CalcTextSize(dBuf);
                wdl->AddText(ImVec2(sp.x - ts.x * 0.5f + 1, a.y - 16), IM_COL32(0, 0, 0, 220), dBuf);
                wdl->AddText(ImVec2(sp.x - ts.x * 0.5f,     a.y - 17), IM_COL32(255, 228, 120, 255), dBuf);
            } else {
                const char* lbl = "DIG";
                ImVec2 ts = ImGui::CalcTextSize(lbl);
                wdl->AddText(ImVec2(sp.x - ts.x * 0.5f + 1, sp.y + bob - 29), IM_COL32(0, 0, 0, 210), lbl);
                wdl->AddText(ImVec2(sp.x - ts.x * 0.5f,     sp.y + bob - 30), IM_COL32(255, 224, 108, 235), lbl);
            }
        }

        // 2. Stunned Enemy Dizzy Stars & Injured HP Pips
        for (const auto& e : game.enemies) {
            ImVec2 hpPos;
            if (!worldToScreen(e.pos + glm::vec3(0.0f, 2.05f, 0.0f), currentUBO.viewProj, W, H, hpPos)) continue;
            if (e.stunTimer > 0.0f) {
                for (int k = 0; k < 3; ++k) {
                    float ang = game.totalTime * 6.5f + static_cast<float>(k) * 2.094f;
                    ImVec2 st(hpPos.x + std::cos(ang) * 16.0f, hpPos.y + std::sin(ang) * 5.5f);
                    wdl->AddCircleFilled(st, 3.8f, IM_COL32(255, 232, 92, 250));
                }
            }
            if (e.hp < 3) {
                for (int h = 0; h < 3; ++h) {
                    ImVec2 pc(hpPos.x - 14.0f + h * 14.0f, hpPos.y - 14.0f);
                    wdl->AddCircleFilled(pc, 4.0f, (h < e.hp) ? IM_COL32(240, 72, 72, 240) : IM_COL32(36, 26, 28, 190));
                    wdl->AddCircle(pc, 4.0f, IM_COL32(220, 190, 150, 200), 8, 1.0f);
                }
            }
        }

        // 3. Rising BONK! / SMASHED! Impact Popup
        if (game.bonkTimer > 0.0f && !game.bonkText.empty()) {
            ImVec2 bp;
            float rise = (0.72f - game.bonkTimer) * 0.9f;
            if (worldToScreen(game.bonkWorldPos + glm::vec3(0.0f, rise, 0.0f), currentUBO.viewProj, W, H, bp)) {
                int alpha = static_cast<int>(std::min(1.0f, game.bonkTimer * 2.2f) * 255.0f);
                ImVec2 ts = ImGui::CalcTextSize(game.bonkText.c_str());
                wdl->AddText(ImVec2(bp.x - ts.x * 0.5f + 2, bp.y + 2), IM_COL32(0, 0, 0, alpha), game.bonkText.c_str());
                wdl->AddText(ImVec2(bp.x - ts.x * 0.5f,     bp.y),     IM_COL32(255, 224, 72, alpha), game.bonkText.c_str());
            }
        }

        ImGui::End();
        ImGui::PopStyleColor(2);
    }

    if (game.phase == fk::GamePhase::Title) {
        ImGui::SetNextWindowPos(ImVec2(W * 0.5f, H * 0.42f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(540, 0));
        ImGui::Begin("##Title", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::SetWindowFontScale(1.75f);
        const char* t1 = "BRIDE OF FRANKENSTEIN";
        ImGui::SetCursorPosX((540.0f - ImGui::CalcTextSize(t1).x) * 0.5f);
        ImGui::TextColored(ImVec4(0.95f, 0.88f, 0.68f, 1.0f), "%s", t1);
        ImGui::SetWindowFontScale(1.0f);
        ImGui::Spacing();
        const char* sub = "Castle Frankenstein  •  1987 Isometric Reimagining";
        ImGui::SetCursorPosX((540.0f - ImGui::CalcTextSize(sub).x) * 0.5f);
        ImGui::TextColored(ImVec4(0.75f, 0.78f, 0.92f, 0.95f), "%s", sub);
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::TextWrapped("Explore 36 gothic rooms. Walk onto items to collect them automatically. Dig sparkling graves (3 hits) and bash enemies on the head with [E]! Gather 5 Organs & the Tesla Fuse.");
        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.86f, 0.88f, 0.98f, 0.95f), "WASD: Move  |  E/Space: Dig/Bash/Use  |  Tab: Item  |  F1: Quality  |  Esc: Pause");
        ImGui::Spacing();
        ImGui::SetCursorPosX((540.0f - 220.0f) * 0.5f);
        if (ImGui::Button("PLAY  [ENTER / SPACE]", ImVec2(220, 40))) pendingInput.startPressed = true;
        ImGui::End();
    } else {
        // TOP-LEFT: ECG + Quality Pill
        ImGui::SetNextWindowPos(ImVec2(14, 14), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(246, 112));
        ImGui::Begin("##ECG", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        float bpmNorm = glm::clamp((game.bpm - fk::BPM_BASE) / (fk::BPM_FATAL - fk::BPM_BASE), 0.0f, 1.0f);
        ImVec4 ecgCol = bpmNorm < 0.4f ? ImVec4(0.28f, 0.96f, 0.62f, 1.0f)
                      : (bpmNorm < 0.72f ? ImVec4(1.0f, 0.76f, 0.22f, 1.0f) : ImVec4(1.0f, 0.22f, 0.28f, 1.0f));
        ImGui::TextColored(ecgCol, "PULSE: %.0f BPM", game.bpm);
        if (game.inSanctuary) { ImGui::SameLine(); ImGui::TextColored(ImVec4(0.45f, 0.96f, 1.0f, 1.0f), " [CALM]"); }
        else if (r.dark && !game.hasLamp) { ImGui::SameLine(); ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.28f, 1.0f), " [DARK]"); }
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        float gw = 222.0f, gh = 42.0f;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(p0, ImVec2(p0.x + gw, p0.y + gh), IM_COL32(6, 10, 14, 235), 4.0f);
        dl->AddLine(ImVec2(p0.x, p0.y + gh * 0.62f), ImVec2(p0.x + gw, p0.y + gh * 0.62f), IM_COL32(48, 72, 68, 120));
        const size_t N = game.ecgHistory.size();
        for (size_t i = 1; i < N; ++i) {
            float v0 = game.ecgHistory[(game.ecgWriteIdx + i - 1) % N];
            float v1 = game.ecgHistory[(game.ecgWriteIdx + i) % N];
            dl->AddLine(
                ImVec2(p0.x + (float(i - 1) / float(N - 1)) * gw, p0.y + gh * 0.62f - v0 * (gh * 0.50f)),
                ImVec2(p0.x + (float(i) / float(N - 1)) * gw,     p0.y + gh * 0.62f - v1 * (gh * 0.50f)),
                ImGui::ColorConvertFloat4ToU32(ecgCol), 2.0f);
        }
        ImGui::SetCursorScreenPos(ImVec2(p0.x, p0.y + gh + 5.0f));
        char qBuf[64];
        snprintf(qBuf, sizeof(qBuf), "GFX [F1]: %s   %.0f FPS", fk::qualityName(quality), fpsSmooth);
        if (ImGui::Button(qBuf, ImVec2(gw, 22.0f))) cycleQuality();
        ImGui::End();

        // TOP-CENTER: Organs + Dynamic Objective
        ImGui::SetNextWindowPos(ImVec2(W * 0.5f, 14), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
        ImGui::SetNextWindowSize(ImVec2(468, 72));
        ImGui::Begin("##Organs", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::SetCursorPosX(28.0f);
        for (int i = 0; i < static_cast<int>(fk::OrganType::Count); ++i) {
            bool got = game.organsCollected[i];
            if (i > 0) ImGui::SameLine(0.0f, 18.0f);
            ImVec4 col = got ? ImVec4(0.45f, 1.0f, 0.72f, 1.0f) : ImVec4(0.92f, 0.87f, 0.74f, 0.92f);
            ImGui::TextColored(col, "%s %s", got ? "[+]" : "[ ]", fk::organName(static_cast<fk::OrganType>(i)));
        }
        ImGui::Separator();
        ImGui::TextColored(ImVec4(1.0f, 0.88f, 0.50f, 0.98f), "%s", game.objectiveText.c_str());
        ImGui::End();

        // TOP-RIGHT: Map with Corridors
        ImGui::SetNextWindowPos(ImVec2(W - 14, 14), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
        ImGui::SetNextWindowSize(ImVec2(158, 156));
        ImGui::Begin("##Map", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored(ImVec4(0.92f, 0.84f, 0.62f, 1.0f), "CASTLE MAP");
        ImVec2 mp = ImGui::GetCursorScreenPos();
        ImDrawList* mdl = ImGui::GetWindowDrawList();
        const float cell = 19.0f, gap = 3.5f;
        for (int gy = 0; gy < fk::GRID_H; ++gy) {
            for (int gx = 0; gx < fk::GRID_W; ++gx) {
                int id = fk::WorldData::roomId(gx, gy);
                bool vis = game.visited[id];
                const auto& rm = game.world.getRoom(id);
                ImVec2 a(mp.x + gx * (cell + gap), mp.y + gy * (cell + gap));
                ImVec2 b(a.x + cell, a.y + cell);
                ImVec2 cen(a.x + cell * 0.5f, a.y + cell * 0.5f);
                ImU32 c = IM_COL32(18, 20, 28, 175);
                if (vis) {
                    if (rm.zone == fk::ZoneType::Graveyard) c = IM_COL32(42, 72, 54, 240);
                    else if (rm.zone == fk::ZoneType::Castle) c = IM_COL32(98, 74, 54, 240);
                    else if (rm.zone == fk::ZoneType::Crypt) c = IM_COL32(36, 56, 78, 240);
                    else if (rm.zone == fk::ZoneType::Sanctuary) c = IM_COL32(38, 148, 172, 248);
                    else c = IM_COL32(118, 64, 172, 248);
                } else if (rm.hasFrankieSlab) {
                    int pulse = 130 + static_cast<int>(80 * std::sin(game.totalTime * 4.0f));
                    c = IM_COL32(112, 46, 152, pulse);
                }
                mdl->AddRectFilled(a, b, c, 2.5f);
                if (vis) {
                    if (gx + 1 < fk::GRID_W && rm.doors[static_cast<int>(fk::Direction::East)].state != fk::DoorState::Solid) {
                        ImU32 dc = (rm.doors[static_cast<int>(fk::Direction::East)].state == fk::DoorState::Open)
                            ? IM_COL32(215, 205, 170, 230) : IM_COL32(240, 120, 70, 240);
                        mdl->AddLine(ImVec2(b.x - 1, cen.y), ImVec2(b.x + gap + 1, cen.y), dc, 2.5f);
                    }
                    if (gy > 0 && rm.doors[static_cast<int>(fk::Direction::North)].state != fk::DoorState::Solid) {
                        ImU32 dc = (rm.doors[static_cast<int>(fk::Direction::North)].state == fk::DoorState::Open)
                            ? IM_COL32(215, 205, 170, 230) : IM_COL32(240, 120, 70, 240);
                        mdl->AddLine(ImVec2(cen.x, a.y - gap - 1), ImVec2(cen.x, a.y + 1), dc, 2.5f);
                    }
                }
                if (id == game.currentRoom) {
                    mdl->AddRect(a, b, IM_COL32(255, 224, 128, 255), 2.5f, 0, 2.2f);
                    mdl->AddCircleFilled(cen, 3.5f, IM_COL32(255, 255, 255, 255));
                }
            }
        }
        ImGui::End();

        // BOTTOM-LEFT: Room + Tool Badges
        ImGui::SetNextWindowPos(ImVec2(14, H - 14), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
        ImGui::SetNextWindowSize(ImVec2(290, 86));
        ImGui::Begin("##Room", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored(ImVec4(0.96f, 0.90f, 0.72f, 1.0f), "%s", r.name.c_str());
        ImGui::TextColored(ImVec4(0.72f, 0.76f, 0.90f, 0.95f), "%s", fk::zoneName(r.zone));
        ImVec2 tp = ImGui::GetCursorScreenPos();
        ImDrawList* tdl = ImGui::GetWindowDrawList();
        const struct { bool has; fk::ItemType it; const char* lbl; } tools[4] = {
            { game.hasSpade,   fk::ItemType::Spade,   "SPADE" },
            { game.hasPickaxe, fk::ItemType::Pickaxe, "PICK" },
            { game.hasLamp,    fk::ItemType::Lamp,    "LAMP" },
            { game.hasFuse,    fk::ItemType::Fuse,    "FUSE" },
        };
        for (int i = 0; i < 4; ++i) {
            ImVec2 a(tp.x + i * 68.0f, tp.y + 3.0f), b(a.x + 62.0f, a.y + 30.0f);
            tdl->AddRectFilled(a, b, tools[i].has ? IM_COL32(42, 36, 22, 235) : IM_COL32(14, 16, 22, 190), 3.0f);
            tdl->AddRect(a, b, tools[i].has ? IM_COL32(235, 195, 96, 240) : IM_COL32(72, 70, 84, 130), 3.0f, 0, tools[i].has ? 1.6f : 1.0f);
            if (tools[i].has) drawItemIcon(tdl, tools[i].it, ImVec2(a.x + 15.0f, a.y + 15.0f), 22.0f);
            tdl->AddText(ImVec2(a.x + 28.0f, a.y + 8.0f), tools[i].has ? IM_COL32(255, 240, 195, 255) : IM_COL32(108, 108, 122, 175), tools[i].lbl);
        }
        ImGui::End();

        // BOTTOM-RIGHT: Icon-Slot Inventory Bar
        fk::ItemType activeItem = logic.activeHeldItem(game);
        ImGui::SetNextWindowPos(ImVec2(W - 14, H - 14), ImGuiCond_Always, ImVec2(1.0f, 1.0f));
        ImGui::SetNextWindowSize(ImVec2(416, 98));
        ImGui::Begin("##Inv", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored(ImVec4(0.95f, 0.86f, 0.56f, 1.0f), "IN HAND [TAB]: %s%s",
            activeItem == fk::ItemType::None ? "Empty" : fk::itemName(activeItem),
            (game.combatReady && (activeItem == fk::ItemType::Spade || activeItem == fk::ItemType::Pickaxe)) ? "  [COMBAT!]" : "");
        ImVec2 ip = ImGui::GetCursorScreenPos();
        ImDrawList* idl = ImGui::GetWindowDrawList();
        const int maxVis = 7;
        const float slotSz = 48.0f, slotGap = 8.0f;
        for (int i = 0; i < maxVis; ++i) {
            ImVec2 a(ip.x + i * (slotSz + slotGap), ip.y + 4.0f), b(a.x + slotSz, a.y + slotSz);
            bool hasSlot = (i < static_cast<int>(game.inventory.size()));
            bool sel = hasSlot && (i == game.selectedSlot);
            idl->AddRectFilled(a, b, sel ? IM_COL32(58, 46, 26, 245) : IM_COL32(14, 16, 24, 215), 4.0f);
            idl->AddRect(a, b, sel ? IM_COL32(255, 214, 92, 255) : IM_COL32(115, 102, 74, 170), 4.0f, 0, sel ? 2.6f : 1.0f);
            if (hasSlot) {
                fk::ItemType it = game.inventory[i];
                drawItemIcon(idl, it, ImVec2(a.x + slotSz * 0.5f, a.y + slotSz * 0.42f), 36.0f);
                const char* sn = fk::itemShortName(it);
                ImVec2 ts = ImGui::CalcTextSize(sn);
                idl->AddText(ImVec2(a.x + (slotSz - ts.x) * 0.5f, b.y + 1.0f),
                    sel ? IM_COL32(255, 238, 160, 255) : IM_COL32(205, 200, 188, 220), sn);
            }
        }
        ImGui::End();

        // Room Entry Banner (clean translucent gothic box, no NoBackground flag)
        if (game.roomBannerTimer > 0.0f && game.transitionState == 0) {
            float a = std::min(1.0f, game.roomBannerTimer * 0.85f);
            ImGui::SetNextWindowPos(ImVec2(W * 0.5f, 108), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
            ImGui::Begin("##Banner", nullptr, noDecor | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
            ImGui::SetWindowFontScale(1.30f);
            ImGui::TextColored(ImVec4(0.98f, 0.92f, 0.72f, a), "%s", r.name.c_str());
            ImGui::SetWindowFontScale(1.0f);
            ImGui::End();
        }

        if (!game.actionPrompt.empty()) {
            ImGui::SetNextWindowPos(ImVec2(W * 0.5f, H - 106), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
            ImGui::Begin("##Prompt", nullptr, noDecor | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
            ImGui::TextColored(ImVec4(1.0f, 0.90f, 0.52f, 1.0f), "%s", game.actionPrompt.c_str());
            ImGui::End();
        }
        if (game.toastTimer > 0.0f && !game.toastText.empty()) {
            ImGui::SetNextWindowPos(ImVec2(W * 0.5f, H - 144), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
            ImGui::Begin("##Toast", nullptr, noDecor | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
            ImGui::TextColored(ImVec4(0.95f, 0.92f, 0.86f, 1.0f), "%s", game.toastText.c_str());
            ImGui::End();
        }
    }

    if (game.phase == fk::GamePhase::Paused) {
        ImGui::SetNextWindowPos(ImVec2(W * 0.5f, H * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(320, 0));
        ImGui::Begin("##Paused", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored(ImVec4(0.95f, 0.88f, 0.68f, 1.0f), "PAUSED");
        ImGui::Separator();
        if (ImGui::Button("Resume  [ESC]", ImVec2(-1, 34))) pendingInput.pausePressed = true;
        if (ImGui::Button("Restart  [R]", ImVec2(-1, 34))) pendingInput.restartPressed = true;
        ImGui::End();
    } else if (game.phase == fk::GamePhase::Victory) {
        ImGui::SetNextWindowPos(ImVec2(W * 0.5f, H * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(460, 0));
        ImGui::Begin("##Victory", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::SetWindowFontScale(1.6f);
        ImGui::TextColored(ImVec4(0.48f, 1.0f, 0.72f, 1.0f), "IT'S ALIVE!  IT'S ALIVE!");
        ImGui::SetWindowFontScale(1.0f);
        ImGui::Separator();
        ImGui::TextWrapped("Lightning courses through the Tesla coils and Frankie opens his eyes! The Bride of Frankenstein has succeeded.");
        ImGui::Spacing();
        ImGui::Text("Rooms Visited: %d / %d   •   Prisoners Freed: %d / 3   •   Steps: %d",
            static_cast<int>(std::count(game.visited.begin(), game.visited.end(), true)),
            fk::ROOM_COUNT, game.prisonersFreed, game.stepCount);
        ImGui::Spacing();
        if (ImGui::Button("PLAY AGAIN  [R]", ImVec2(-1, 38))) pendingInput.restartPressed = true;
        ImGui::End();
    } else if (game.phase == fk::GamePhase::GameOver) {
        ImGui::SetNextWindowPos(ImVec2(W * 0.5f, H * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(420, 0));
        ImGui::Begin("##GameOver", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::SetWindowFontScale(1.6f);
        ImGui::TextColored(ImVec4(1.0f, 0.25f, 0.30f, 1.0f), "CARDIAC ARREST");
        ImGui::SetWindowFontScale(1.0f);
        ImGui::Separator();
        ImGui::TextWrapped("Your heart reached 200 BPM in the depths of Castle Frankenstein. Retreat to the glowing Sanctuary Cloisters or carry Calming Elixirs.");
        ImGui::Spacing();
        if (ImGui::Button("TRY AGAIN  [R]", ImVec2(-1, 38))) pendingInput.restartPressed = true;
        ImGui::End();
    }

    ImGui::Render();
    ui.update(currentBuffer);
}

void FrankensteinApp::render() {
    if (!prepared) return;

    float dt = std::max(frameTimer, 1.0f / 240.0f);
    fpsSmooth = fpsSmooth * 0.9f + (1.0f / dt) * 0.1f;

    fk::InputState in{};
    gatherInput(in);
    logic.update(game, in, dt);

    VK_CHECK_RESULT(vkWaitForFences(device, 1, &waitFences[currentBuffer], VK_TRUE, UINT64_MAX));

    VkResult acq = swapChain.acquireNextImage(presentCompleteSemaphores[currentBuffer], currentImageIndex);
    if (acq == VK_ERROR_OUT_OF_DATE_KHR) {
        windowResize();
        return;
    } else if (acq != VK_SUCCESS && acq != VK_SUBOPTIMAL_KHR) {
        VK_CHECK_RESULT(acq);
    }

    VK_CHECK_RESULT(vkResetFences(device, 1, &waitFences[currentBuffer]));

    updateFrameUBO(currentBuffer);
    buildSceneDraws();
    updateGameHUD();
    recordCommandBuffer(drawCmdBuffers[currentBuffer], currentBuffer);

    submitFrame(false);
}
