#include "Renderer.h"

#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <cstring>

#if defined(_WIN32)
constexpr uint32_t FK_KEY_TAB = VK_TAB;
#elif defined(VK_USE_PLATFORM_WAYLAND_KHR)
constexpr uint32_t FK_KEY_TAB = KEY_TAB;
#else
constexpr uint32_t FK_KEY_TAB = 0x17; // X11/XCB Tab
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
    float cutawayAlpha = 1.0f,
    float rimStrength = 0.25f,
    float swayAmp = 0.0f)
{
    fk::ObjectPushConstants pc{};
    pc.model = model;
    pc.baseColor = baseColor;
    pc.emissiveLayer = emissiveLayer;
    pc.matParams = glm::vec4(roughMul, metalMul, uvScale, flags);
    pc.extra = glm::vec4(cutawayAlpha, rimStrength, 0.0f, swayAmp);
    return pc;
}

} // namespace

FrankensteinApp::FrankensteinApp() : VulkanExampleBase() {
    title = "Bride of Frankenstein";
    name = "frankenstein";
    apiVersion = VK_API_VERSION_1_3;
    settings.overlay = false; // We drive this->ui directly for a clean diegetic gothic HUD
    settings.vsync = true;
    width = 1280;
    height = 720;

    // Vulkan 1.3 synchronization2 feature chain
    enabledVk13Features = {};
    enabledVk13Features.sType = VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES;
    enabledVk13Features.synchronization2 = VK_TRUE;
    deviceCreatepNextChain = &enabledVk13Features;

    logic.init(game);
}

FrankensteinApp::~FrankensteinApp() {
    if (device != VK_NULL_HANDLE) {
        vkDeviceWaitIdle(device);
    }

    if (uiInitialized) {
        ui.freeResources();
        uiInitialized = false;
    }

    destroyOffscreenTargets();
    destroyRenderTarget(shadowRT);
    if (shadowFB != VK_NULL_HANDLE) vkDestroyFramebuffer(device, shadowFB, nullptr);
    if (shadowRenderPass != VK_NULL_HANDLE) vkDestroyRenderPass(device, shadowRenderPass, nullptr);
    if (hdrRenderPass != VK_NULL_HANDLE) vkDestroyRenderPass(device, hdrRenderPass, nullptr);
    if (bloomRenderPass != VK_NULL_HANDLE) vkDestroyRenderPass(device, bloomRenderPass, nullptr);

    auto destroyPipe = [&](VkPipeline& p) {
        if (p != VK_NULL_HANDLE) { vkDestroyPipeline(device, p, nullptr); p = VK_NULL_HANDLE; }
    };
    auto destroyLayout = [&](VkPipelineLayout& l) {
        if (l != VK_NULL_HANDLE) { vkDestroyPipelineLayout(device, l, nullptr); l = VK_NULL_HANDLE; }
    };

    destroyPipe(shadowPipeline);
    destroyPipe(pbrOpaquePipeline);
    destroyPipe(pbrAlphaPipeline);
    destroyPipe(skyPipeline);
    destroyPipe(particlePipeline);
    destroyPipe(lightningPipeline);
    destroyPipe(bloomBrightPipeline);
    destroyPipe(bloomBlurPipeline);
    destroyPipe(postPipeline);

    destroyLayout(pbrPipeLayout);
    destroyLayout(skyPipeLayout);
    destroyLayout(billboardPipeLayout);
    destroyLayout(bloomBrightPipeLayout);
    destroyLayout(bloomBlurPipeLayout);
    destroyLayout(postPipeLayout);

    if (gameDescPool != VK_NULL_HANDLE) vkDestroyDescriptorPool(device, gameDescPool, nullptr);
    if (sceneSetLayout != VK_NULL_HANDLE) vkDestroyDescriptorSetLayout(device, sceneSetLayout, nullptr);
    if (tex1SetLayout != VK_NULL_HANDLE) vkDestroyDescriptorSetLayout(device, tex1SetLayout, nullptr);
    if (postSetLayout != VK_NULL_HANDLE) vkDestroyDescriptorSetLayout(device, postSetLayout, nullptr);

    for (auto& m : meshes) {
        m.vertexBuffer.destroy();
        m.indexBuffer.destroy();
    }
    for (uint32_t i = 0; i < maxConcurrentFrames; ++i) {
        frameUBOs[i].destroy();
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

void FrankensteinApp::getEnabledFeatures() {
    if (deviceFeatures.samplerAnisotropy) {
        enabledFeatures.samplerAnisotropy = VK_TRUE;
    }
    if (deviceFeatures.depthBiasClamp) {
        enabledFeatures.depthBiasClamp = VK_TRUE;
    }
}

void FrankensteinApp::transitionImage2(
    VkCommandBuffer cmd, VkImage img, VkImageAspectFlags aspect,
    VkImageLayout oldLayout, VkImageLayout newLayout,
    VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess,
    VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess,
    uint32_t layerCount)
{
    VkImageMemoryBarrier2 barrier{};
    barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2;
    barrier.srcStageMask = srcStage;
    barrier.srcAccessMask = srcAccess;
    barrier.dstStageMask = dstStage;
    barrier.dstAccessMask = dstAccess;
    barrier.oldLayout = oldLayout;
    barrier.newLayout = newLayout;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.image = img;
    barrier.subresourceRange = { aspect, 0, 1, 0, layerCount };

    VkDependencyInfo dep{};
    dep.sType = VK_STRUCTURE_TYPE_DEPENDENCY_INFO;
    dep.imageMemoryBarrierCount = 1;
    dep.pImageMemoryBarriers = &barrier;
    vkCmdPipelineBarrier2(cmd, &dep);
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
    ci.mipLevels = 1;
    ci.arrayLayers = 1;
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
    ci.mipLevels = 1;
    ci.arrayLayers = layers;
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
    transitionImage2(cmd, tex.image, VK_IMAGE_ASPECT_COLOR_BIT,
        VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        VK_PIPELINE_STAGE_2_NONE, 0,
        VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
        layers);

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

    transitionImage2(cmd, tex.image, VK_IMAGE_ASPECT_COLOR_BIT,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_2_COPY_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
        VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT, VK_ACCESS_2_SHADER_SAMPLED_READ_BIT,
        layers);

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
    pbrInfo.magFilter = VK_FILTER_LINEAR;
    pbrInfo.minFilter = VK_FILTER_LINEAR;
    pbrInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    pbrInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    pbrInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    pbrInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT;
    pbrInfo.anisotropyEnable = enabledFeatures.samplerAnisotropy;
    pbrInfo.maxAnisotropy = enabledFeatures.samplerAnisotropy ? std::min(8.0f, deviceProperties.limits.maxSamplerAnisotropy) : 1.0f;
    VK_CHECK_RESULT(vkCreateSampler(device, &pbrInfo, nullptr, &pbrSampler));

    VkSamplerCreateInfo shInfo = vks::initializers::samplerCreateInfo();
    shInfo.magFilter = VK_FILTER_LINEAR;
    shInfo.minFilter = VK_FILTER_LINEAR;
    shInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    shInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    shInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    shInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    shInfo.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
    shInfo.compareEnable = VK_TRUE;
    shInfo.compareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
    VK_CHECK_RESULT(vkCreateSampler(device, &shInfo, nullptr, &shadowSampler));

    VkSamplerCreateInfo linInfo = vks::initializers::samplerCreateInfo();
    linInfo.magFilter = VK_FILTER_LINEAR;
    linInfo.minFilter = VK_FILTER_LINEAR;
    linInfo.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    linInfo.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    linInfo.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    linInfo.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    VK_CHECK_RESULT(vkCreateSampler(device, &linInfo, nullptr, &linearClampSampler));
}

void FrankensteinApp::uploadProceduralTextures() {
    fk::ProceduralTextureSet set = fk::generateProceduralTextures(256);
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
        VK_CHECK_RESULT(vulkanDevice->createBuffer(
            VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            &frameUBOs[i], sizeof(fk::FrameUBO)));
        VK_CHECK_RESULT(frameUBOs[i].map());

        VK_CHECK_RESULT(vulkanDevice->createBuffer(
            VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            &particleBuffers[i], sizeof(fk::ParticleVertex) * fk::MAX_PARTICLES));
        VK_CHECK_RESULT(particleBuffers[i].map());

        VK_CHECK_RESULT(vulkanDevice->createBuffer(
            VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            &lightningBuffers[i], sizeof(fk::LightningVertex) * fk::MAX_LIGHTNING_VERTS));
        VK_CHECK_RESULT(lightningBuffers[i].map());
    }
}

void FrankensteinApp::createRenderPasses() {
    // 1. Shadow depth-only render pass
    {
        VkAttachmentDescription att{};
        att.format = VK_FORMAT_D32_SFLOAT;
        att.samples = VK_SAMPLE_COUNT_1_BIT;
        att.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        att.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        att.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        att.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        att.finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;

        VkAttachmentReference depthRef{ 0, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };
        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.pDepthStencilAttachment = &depthRef;

        std::array<VkSubpassDependency, 2> deps{};
        deps[0].srcSubpass = VK_SUBPASS_EXTERNAL;
        deps[0].dstSubpass = 0;
        deps[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        deps[0].dstStageMask = VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
        deps[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
        deps[0].dstAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

        deps[1].srcSubpass = 0;
        deps[1].dstSubpass = VK_SUBPASS_EXTERNAL;
        deps[1].srcStageMask = VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT;
        deps[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        deps[1].srcAccessMask = VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
        deps[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

        VkRenderPassCreateInfo rpci{};
        rpci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpci.attachmentCount = 1;
        rpci.pAttachments = &att;
        rpci.subpassCount = 1;
        rpci.pSubpasses = &sub;
        rpci.dependencyCount = static_cast<uint32_t>(deps.size());
        rpci.pDependencies = deps.data();
        VK_CHECK_RESULT(vkCreateRenderPass(device, &rpci, nullptr, &shadowRenderPass));
    }

    // 2. HDR Scene render pass (RGBA16F + D32F)
    {
        std::array<VkAttachmentDescription, 2> atts{};
        atts[0].format = VK_FORMAT_R16G16B16A16_SFLOAT;
        atts[0].samples = VK_SAMPLE_COUNT_1_BIT;
        atts[0].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        atts[0].storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        atts[0].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        atts[0].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        atts[0].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        atts[0].finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        atts[1].format = VK_FORMAT_D32_SFLOAT;
        atts[1].samples = VK_SAMPLE_COUNT_1_BIT;
        atts[1].loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
        atts[1].storeOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        atts[1].stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        atts[1].stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        atts[1].initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        atts[1].finalLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL;

        VkAttachmentReference colorRef{ 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
        VkAttachmentReference depthRef{ 1, VK_IMAGE_LAYOUT_DEPTH_STENCIL_ATTACHMENT_OPTIMAL };
        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = 1;
        sub.pColorAttachments = &colorRef;
        sub.pDepthStencilAttachment = &depthRef;

        std::array<VkSubpassDependency, 2> deps{};
        deps[0].srcSubpass = VK_SUBPASS_EXTERNAL;
        deps[0].dstSubpass = 0;
        deps[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        deps[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT;
        deps[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
        deps[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;

        deps[1].srcSubpass = 0;
        deps[1].dstSubpass = VK_SUBPASS_EXTERNAL;
        deps[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        deps[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        deps[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        deps[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

        VkRenderPassCreateInfo rpci{};
        rpci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpci.attachmentCount = static_cast<uint32_t>(atts.size());
        rpci.pAttachments = atts.data();
        rpci.subpassCount = 1;
        rpci.pSubpasses = &sub;
        rpci.dependencyCount = static_cast<uint32_t>(deps.size());
        rpci.pDependencies = deps.data();
        VK_CHECK_RESULT(vkCreateRenderPass(device, &rpci, nullptr, &hdrRenderPass));
    }

    // 3. Bloom color-only render pass (RGBA16F)
    {
        VkAttachmentDescription att{};
        att.format = VK_FORMAT_R16G16B16A16_SFLOAT;
        att.samples = VK_SAMPLE_COUNT_1_BIT;
        att.loadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        att.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        att.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        att.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
        att.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        VkAttachmentReference colorRef{ 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = 1;
        sub.pColorAttachments = &colorRef;

        std::array<VkSubpassDependency, 2> deps{};
        deps[0].srcSubpass = VK_SUBPASS_EXTERNAL;
        deps[0].dstSubpass = 0;
        deps[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        deps[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        deps[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
        deps[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

        deps[1].srcSubpass = 0;
        deps[1].dstSubpass = VK_SUBPASS_EXTERNAL;
        deps[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
        deps[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
        deps[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
        deps[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

        VkRenderPassCreateInfo rpci{};
        rpci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpci.attachmentCount = 1;
        rpci.pAttachments = &att;
        rpci.subpassCount = 1;
        rpci.pSubpasses = &sub;
        rpci.dependencyCount = static_cast<uint32_t>(deps.size());
        rpci.pDependencies = deps.data();
        VK_CHECK_RESULT(vkCreateRenderPass(device, &rpci, nullptr, &bloomRenderPass));
    }
}

void FrankensteinApp::createShadowTarget() {
    createImage2D(shadowRT, fk::SHADOW_MAP_SIZE, fk::SHADOW_MAP_SIZE,
        VK_FORMAT_D32_SFLOAT,
        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
        VK_IMAGE_ASPECT_DEPTH_BIT);

    VkFramebufferCreateInfo fbci = vks::initializers::framebufferCreateInfo();
    fbci.renderPass = shadowRenderPass;
    fbci.attachmentCount = 1;
    fbci.pAttachments = &shadowRT.view;
    fbci.width = fk::SHADOW_MAP_SIZE;
    fbci.height = fk::SHADOW_MAP_SIZE;
    fbci.layers = 1;
    VK_CHECK_RESULT(vkCreateFramebuffer(device, &fbci, nullptr, &shadowFB));
}

void FrankensteinApp::createOffscreenTargets() {
    uint32_t w = std::max(1u, width);
    uint32_t h = std::max(1u, height);
    bloomWidth = std::max(1u, w / 2);
    bloomHeight = std::max(1u, h / 2);

    createImage2D(hdrColorRT, w, h, VK_FORMAT_R16G16B16A16_SFLOAT,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    createImage2D(hdrDepthRT, w, h, VK_FORMAT_D32_SFLOAT,
        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);

    createImage2D(bloomBrightRT, bloomWidth, bloomHeight, VK_FORMAT_R16G16B16A16_SFLOAT,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    createImage2D(bloomBlurART, bloomWidth, bloomHeight, VK_FORMAT_R16G16B16A16_SFLOAT,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    createImage2D(bloomBlurBRT, bloomWidth, bloomHeight, VK_FORMAT_R16G16B16A16_SFLOAT,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);

    createFramebuffers();
}

void FrankensteinApp::createFramebuffers() {
    std::array<VkImageView, 2> hdrAtts = { hdrColorRT.view, hdrDepthRT.view };
    VkFramebufferCreateInfo fbci = vks::initializers::framebufferCreateInfo();
    fbci.renderPass = hdrRenderPass;
    fbci.attachmentCount = 2;
    fbci.pAttachments = hdrAtts.data();
    fbci.width = hdrColorRT.width;
    fbci.height = hdrColorRT.height;
    fbci.layers = 1;
    VK_CHECK_RESULT(vkCreateFramebuffer(device, &fbci, nullptr, &hdrFB));

    auto makeBloomFB = [&](VkImageView v, VkFramebuffer& outFB) {
        VkFramebufferCreateInfo bfb = vks::initializers::framebufferCreateInfo();
        bfb.renderPass = bloomRenderPass;
        bfb.attachmentCount = 1;
        bfb.pAttachments = &v;
        bfb.width = bloomWidth;
        bfb.height = bloomHeight;
        bfb.layers = 1;
        VK_CHECK_RESULT(vkCreateFramebuffer(device, &bfb, nullptr, &outFB));
    };
    makeBloomFB(bloomBrightRT.view, bloomBrightFB);
    makeBloomFB(bloomBlurART.view, bloomBlurAFB);
    makeBloomFB(bloomBlurBRT.view, bloomBlurBFB);
}

void FrankensteinApp::destroyOffscreenTargets() {
    auto destroyFB = [&](VkFramebuffer& fb) {
        if (fb != VK_NULL_HANDLE) { vkDestroyFramebuffer(device, fb, nullptr); fb = VK_NULL_HANDLE; }
    };
    destroyFB(hdrFB);
    destroyFB(bloomBrightFB);
    destroyFB(bloomBlurAFB);
    destroyFB(bloomBlurBFB);

    destroyRenderTarget(hdrColorRT);
    destroyRenderTarget(hdrDepthRT);
    destroyRenderTarget(bloomBrightRT);
    destroyRenderTarget(bloomBlurART);
    destroyRenderTarget(bloomBlurBRT);
}

void FrankensteinApp::createDescriptors() {
    // Layouts
    std::vector<VkDescriptorSetLayoutBinding> sceneBindings = {
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0),
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 1),
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 2),
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 3),
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 4),
    };
    VkDescriptorSetLayoutCreateInfo slci = vks::initializers::descriptorSetLayoutCreateInfo(sceneBindings);
    VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &slci, nullptr, &sceneSetLayout));

    auto tex1Binding = vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 0);
    VkDescriptorSetLayoutCreateInfo t1ci = vks::initializers::descriptorSetLayoutCreateInfo(&tex1Binding, 1);
    VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &t1ci, nullptr, &tex1SetLayout));

    std::vector<VkDescriptorSetLayoutBinding> postBindings = {
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 0),
        vks::initializers::descriptorSetLayoutBinding(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, VK_SHADER_STAGE_FRAGMENT_BIT, 1),
    };
    VkDescriptorSetLayoutCreateInfo plci = vks::initializers::descriptorSetLayoutCreateInfo(postBindings);
    VK_CHECK_RESULT(vkCreateDescriptorSetLayout(device, &plci, nullptr, &postSetLayout));

    // Pool
    std::vector<VkDescriptorPoolSize> poolSizes = {
        vks::initializers::descriptorPoolSize(VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, maxConcurrentFrames + 2),
        vks::initializers::descriptorPoolSize(VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, maxConcurrentFrames * 4 + 10),
    };
    VkDescriptorPoolCreateInfo dpci = vks::initializers::descriptorPoolCreateInfo(poolSizes, maxConcurrentFrames + 6);
    VK_CHECK_RESULT(vkCreateDescriptorPool(device, &dpci, nullptr, &gameDescPool));

    // Allocate scene sets
    for (uint32_t i = 0; i < maxConcurrentFrames; ++i) {
        VkDescriptorSetAllocateInfo ai = vks::initializers::descriptorSetAllocateInfo(gameDescPool, &sceneSetLayout, 1);
        VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &ai, &sceneDescSets[i]));

        VkDescriptorBufferInfo bufInfo{ frameUBOs[i].buffer, 0, sizeof(fk::FrameUBO) };
        VkDescriptorImageInfo albInfo{ pbrSampler, albedoArray.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo nrmInfo{ pbrSampler, normalArray.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo ormInfo{ pbrSampler, ormArray.view,    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkDescriptorImageInfo shInfo{ shadowSampler, shadowRT.view, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL };

        std::vector<VkWriteDescriptorSet> writes = {
            vks::initializers::writeDescriptorSet(sceneDescSets[i], VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 0, &bufInfo),
            vks::initializers::writeDescriptorSet(sceneDescSets[i], VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, &albInfo),
            vks::initializers::writeDescriptorSet(sceneDescSets[i], VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2, &nrmInfo),
            vks::initializers::writeDescriptorSet(sceneDescSets[i], VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 3, &ormInfo),
            vks::initializers::writeDescriptorSet(sceneDescSets[i], VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4, &shInfo),
        };
        vkUpdateDescriptorSets(device, static_cast<uint32_t>(writes.size()), writes.data(), 0, nullptr);
    }

    // Allocate bloom + post setss
    VkDescriptorSetAllocateInfo bAi = vks::initializers::descriptorSetAllocateInfo(gameDescPool, &tex1SetLayout, 1);
    VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &bAi, &bloomBrightDescSet));
    VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &bAi, &bloomBlurADescSet));
    VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &bAi, &bloomBlurBDescSet));

    VkDescriptorSetAllocateInfo pAi = vks::initializers::descriptorSetAllocateInfo(gameDescPool, &postSetLayout, 1);
    VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &pAi, &postDescSet));

    updateOffscreenDescriptors();
}

void FrankensteinApp::updateOffscreenDescriptors() {
    VkDescriptorImageInfo hdrInfo{ linearClampSampler, hdrColorRT.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo brInfo { linearClampSampler, bloomBrightRT.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo baInfo { linearClampSampler, bloomBlurART.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
    VkDescriptorImageInfo bbInfo { linearClampSampler, bloomBlurBRT.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };

    std::vector<VkWriteDescriptorSet> writes = {
        vks::initializers::writeDescriptorSet(bloomBrightDescSet, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 0, &hdrInfo),
        vks::initializers::writeDescriptorSet(bloomBlurADescSet,  VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 0, &brInfo),
        vks::initializers::writeDescriptorSet(bloomBlurBDescSet,  VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 0, &baInfo),
        vks::initializers::writeDescriptorSet(postDescSet,        VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 0, &hdrInfo),
        vks::initializers::writeDescriptorSet(postDescSet,        VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, &bbInfo),
    };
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
    alphaAtt.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    alphaAtt.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    alphaAtt.colorBlendOp = VK_BLEND_OP_ADD;
    alphaAtt.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    alphaAtt.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    alphaAtt.alphaBlendOp = VK_BLEND_OP_ADD;
    alphaAtt.colorWriteMask = 0xF;
    auto alphaBlend = vks::initializers::pipelineColorBlendStateCreateInfo(1, &alphaAtt);

    VkPipelineColorBlendAttachmentState addAtt{};
    addAtt.blendEnable = VK_TRUE;
    addAtt.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    addAtt.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
    addAtt.colorBlendOp = VK_BLEND_OP_ADD;
    addAtt.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    addAtt.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    addAtt.alphaBlendOp = VK_BLEND_OP_ADD;
    addAtt.colorWriteMask = 0xF;
    auto addBlend = vks::initializers::pipelineColorBlendStateCreateInfo(1, &addAtt);

    // Vertex input for mesh (fk::Vertex)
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

    // 1. PBR + Shadow Pipeline Layout
    {
        auto pc = vks::initializers::pushConstantRange(VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, sizeof(fk::ObjectPushConstants), 0);
        auto lci = vks::initializers::pipelineLayoutCreateInfo(&sceneSetLayout, 1);
        lci.pushConstantRangeCount = 1;
        lci.pPushConstantRanges = &pc;
        VK_CHECK_RESULT(vkCreatePipelineLayout(device, &lci, nullptr, &pbrPipeLayout));
    }

    // Shadow Pipeline
    {
        std::array<VkPipelineShaderStageCreateInfo, 2> stages = {
            loadGameShader("shadow.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadGameShader("shadow.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT),
        };
        auto rast = vks::initializers::pipelineRasterizationStateCreateInfo(VK_POLYGON_MODE_FILL, VK_CULL_MODE_NONE, VK_FRONT_FACE_CLOCKWISE);
        rast.depthBiasEnable = VK_TRUE;
        auto ds = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_TRUE, VK_COMPARE_OP_LESS_OR_EQUAL);
        auto emptyCB = vks::initializers::pipelineColorBlendStateCreateInfo(0, nullptr);
        std::vector<VkDynamicState> shDyn = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_DEPTH_BIAS };
        auto shDynState = vks::initializers::pipelineDynamicStateCreateInfo(shDyn);

        auto pci = vks::initializers::pipelineCreateInfo(pbrPipeLayout, shadowRenderPass);
        pci.stageCount = static_cast<uint32_t>(stages.size());
        pci.pStages = stages.data();
        pci.pVertexInputState = &meshVI;
        pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState;
        pci.pRasterizationState = &rast;
        pci.pMultisampleState = &msState;
        pci.pDepthStencilState = &ds;
        pci.pColorBlendState = &emptyCB;
        pci.pDynamicState = &shDynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &shadowPipeline));
    }

    // PBR Opaque & Alpha Pipelines
    {
        std::array<VkPipelineShaderStageCreateInfo, 2> stages = {
            loadGameShader("pbr.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadGameShader("pbr.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT),
        };
        auto rastOpaque = vks::initializers::pipelineRasterizationStateCreateInfo(VK_POLYGON_MODE_FILL, VK_CULL_MODE_BACK_BIT, VK_FRONT_FACE_CLOCKWISE);
        auto dsOpaque = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_TRUE, VK_COMPARE_OP_LESS_OR_EQUAL);

        auto pci = vks::initializers::pipelineCreateInfo(pbrPipeLayout, hdrRenderPass);
        pci.stageCount = static_cast<uint32_t>(stages.size());
        pci.pStages = stages.data();
        pci.pVertexInputState = &meshVI;
        pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState;
        pci.pRasterizationState = &rastOpaque;
        pci.pMultisampleState = &msState;
        pci.pDepthStencilState = &dsOpaque;
        pci.pColorBlendState = &noBlend;
        pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &pbrOpaquePipeline));

        auto rastAlpha = vks::initializers::pipelineRasterizationStateCreateInfo(VK_POLYGON_MODE_FILL, VK_CULL_MODE_NONE, VK_FRONT_FACE_CLOCKWISE);
        auto dsAlpha = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_FALSE, VK_COMPARE_OP_LESS_OR_EQUAL);
        pci.pRasterizationState = &rastAlpha;
        pci.pDepthStencilState = &dsAlpha;
        pci.pColorBlendState = &alphaBlend;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &pbrAlphaPipeline));
    }

    // Sky Pipeline
    {
        auto pc = vks::initializers::pushConstantRange(VK_SHADER_STAGE_FRAGMENT_BIT, sizeof(fk::SkyPushConstants), 0);
        auto lci = vks::initializers::pipelineLayoutCreateInfo(0u);
        lci.pushConstantRangeCount = 1;
        lci.pPushConstantRanges = &pc;
        VK_CHECK_RESULT(vkCreatePipelineLayout(device, &lci, nullptr, &skyPipeLayout));

        std::array<VkPipelineShaderStageCreateInfo, 2> stages = {
            loadGameShader("sky.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadGameShader("sky.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT),
        };
        auto rast = vks::initializers::pipelineRasterizationStateCreateInfo(VK_POLYGON_MODE_FILL, VK_CULL_MODE_NONE, VK_FRONT_FACE_CLOCKWISE);
        auto ds = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_FALSE, VK_FALSE, VK_COMPARE_OP_ALWAYS);

        auto pci = vks::initializers::pipelineCreateInfo(skyPipeLayout, hdrRenderPass);
        pci.stageCount = static_cast<uint32_t>(stages.size());
        pci.pStages = stages.data();
        pci.pVertexInputState = &emptyVI;
        pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState;
        pci.pRasterizationState = &rast;
        pci.pMultisampleState = &msState;
        pci.pDepthStencilState = &ds;
        pci.pColorBlendState = &noBlend;
        pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &skyPipeline));
    }

    // Particle & Lightning Pipeline Layout
    {
        auto pc = vks::initializers::pushConstantRange(VK_SHADER_STAGE_VERTEX_BIT, sizeof(fk::BillboardsPushConstants), 0);
        auto lci = vks::initializers::pipelineLayoutCreateInfo(0u);
        lci.pushConstantRangeCount = 1;
        lci.pPushConstantRanges = &pc;
        VK_CHECK_RESULT(vkCreatePipelineLayout(device, &lci, nullptr, &billboardPipeLayout));
    }

    // Particle Pipeline (instanced 6-vertex quads)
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
        std::array<VkPipelineShaderStageCreateInfo, 2> stages = {
            loadGameShader("particle.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadGameShader("particle.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT),
        };
        auto rast = vks::initializers::pipelineRasterizationStateCreateInfo(VK_POLYGON_MODE_FILL, VK_CULL_MODE_NONE, VK_FRONT_FACE_CLOCKWISE);
        auto ds = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_FALSE, VK_COMPARE_OP_LESS_OR_EQUAL);

        auto pci = vks::initializers::pipelineCreateInfo(billboardPipeLayout, hdrRenderPass);
        pci.stageCount = static_cast<uint32_t>(stages.size());
        pci.pStages = stages.data();
        pci.pVertexInputState = &vi;
        pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState;
        pci.pRasterizationState = &rast;
        pci.pMultisampleState = &msState;
        pci.pDepthStencilState = &ds;
        pci.pColorBlendState = &alphaBlend;
        pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &particlePipeline));
    }

    // Lightning Pipeline (additive line list)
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
        std::array<VkPipelineShaderStageCreateInfo, 2> stages = {
            loadGameShader("lightning.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadGameShader("lightning.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT),
        };
        auto rast = vks::initializers::pipelineRasterizationStateCreateInfo(VK_POLYGON_MODE_FILL, VK_CULL_MODE_NONE, VK_FRONT_FACE_CLOCKWISE);
        auto ds = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_FALSE, VK_COMPARE_OP_LESS_OR_EQUAL);

        auto pci = vks::initializers::pipelineCreateInfo(billboardPipeLayout, hdrRenderPass);
        pci.stageCount = static_cast<uint32_t>(stages.size());
        pci.pStages = stages.data();
        pci.pVertexInputState = &vi;
        pci.pInputAssemblyState = &lineIA;
        pci.pViewportState = &vpState;
        pci.pRasterizationState = &rast;
        pci.pMultisampleState = &msState;
        pci.pDepthStencilState = &ds;
        pci.pColorBlendState = &addBlend;
        pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &lightningPipeline));
    }

    // Bloom Bright Pipeline
    {
        auto lci = vks::initializers::pipelineLayoutCreateInfo(&tex1SetLayout, 1);
        VK_CHECK_RESULT(vkCreatePipelineLayout(device, &lci, nullptr, &bloomBrightPipeLayout));
        std::array<VkPipelineShaderStageCreateInfo, 2> stages = {
            loadGameShader("bloom_bright.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadGameShader("bloom_bright.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT),
        };
        auto rast = vks::initializers::pipelineRasterizationStateCreateInfo(VK_POLYGON_MODE_FILL, VK_CULL_MODE_NONE, VK_FRONT_FACE_CLOCKWISE);
        auto ds = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_FALSE, VK_FALSE, VK_COMPARE_OP_ALWAYS);

        auto pci = vks::initializers::pipelineCreateInfo(bloomBrightPipeLayout, bloomRenderPass);
        pci.stageCount = static_cast<uint32_t>(stages.size());
        pci.pStages = stages.data();
        pci.pVertexInputState = &emptyVI;
        pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState;
        pci.pRasterizationState = &rast;
        pci.pMultisampleState = &msState;
        pci.pDepthStencilState = &ds;
        pci.pColorBlendState = &noBlend;
        pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &bloomBrightPipeline));
    }

    // Bloom Blur Pipeline
    {
        auto pc = vks::initializers::pushConstantRange(VK_SHADER_STAGE_FRAGMENT_BIT, sizeof(fk::BlurPushConstants), 0);
        auto lci = vks::initializers::pipelineLayoutCreateInfo(&tex1SetLayout, 1);
        lci.pushConstantRangeCount = 1;
        lci.pPushConstantRanges = &pc;
        VK_CHECK_RESULT(vkCreatePipelineLayout(device, &lci, nullptr, &bloomBlurPipeLayout));
        std::array<VkPipelineShaderStageCreateInfo, 2> stages = {
            loadGameShader("bloom_bright.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadGameShader("bloom_blur.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT),
        };
        auto rast = vks::initializers::pipelineRasterizationStateCreateInfo(VK_POLYGON_MODE_FILL, VK_CULL_MODE_NONE, VK_FRONT_FACE_CLOCKWISE);
        auto ds = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_FALSE, VK_FALSE, VK_COMPARE_OP_ALWAYS);

        auto pci = vks::initializers::pipelineCreateInfo(bloomBlurPipeLayout, bloomRenderPass);
        pci.stageCount = static_cast<uint32_t>(stages.size());
        pci.pStages = stages.data();
        pci.pVertexInputState = &emptyVI;
        pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState;
        pci.pRasterizationState = &rast;
        pci.pMultisampleState = &msState;
        pci.pDepthStencilState = &ds;
        pci.pColorBlendState = &noBlend;
        pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &bloomBlurPipeline));
    }

    // Final Post Composite Pipeline (renders into VulkanExampleBase swapchain renderPass)
    {
        auto pc = vks::initializers::pushConstantRange(VK_SHADER_STAGE_FRAGMENT_BIT, sizeof(fk::PostPushConstants), 0);
        auto lci = vks::initializers::pipelineLayoutCreateInfo(&postSetLayout, 1);
        lci.pushConstantRangeCount = 1;
        lci.pPushConstantRanges = &pc;
        VK_CHECK_RESULT(vkCreatePipelineLayout(device, &lci, nullptr, &postPipeLayout));
        std::array<VkPipelineShaderStageCreateInfo, 2> stages = {
            loadGameShader("post.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadGameShader("post.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT),
        };
        auto rast = vks::initializers::pipelineRasterizationStateCreateInfo(VK_POLYGON_MODE_FILL, VK_CULL_MODE_NONE, VK_FRONT_FACE_CLOCKWISE);
        auto ds = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_FALSE, VK_FALSE, VK_COMPARE_OP_ALWAYS);

        auto pci = vks::initializers::pipelineCreateInfo(postPipeLayout, renderPass);
        pci.stageCount = static_cast<uint32_t>(stages.size());
        pci.pStages = stages.data();
        pci.pVertexInputState = &emptyVI;
        pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState;
        pci.pRasterizationState = &rast;
        pci.pMultisampleState = &msState;
        pci.pDepthStencilState = &ds;
        pci.pColorBlendState = &noBlend;
        pci.pDynamicState = &dynState;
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

    // Moody gothic ImGui styling
    ImGuiStyle& st = ImGui::GetStyle();
    st.WindowRounding = 6.0f;
    st.FrameRounding = 4.0f;
    st.WindowBorderSize = 1.0f;
    st.Colors[ImGuiCol_WindowBg] = ImVec4(0.05f, 0.05f, 0.08f, 0.78f);
    st.Colors[ImGuiCol_Border]   = ImVec4(0.36f, 0.34f, 0.48f, 0.55f);
    st.Colors[ImGuiCol_Text]     = ImVec4(0.92f, 0.91f, 0.96f, 1.0f);
    st.Colors[ImGuiCol_Button]   = ImVec4(0.24f, 0.16f, 0.34f, 0.85f);
    st.Colors[ImGuiCol_ButtonHovered] = ImVec4(0.42f, 0.28f, 0.62f, 0.95f);
    st.Colors[ImGuiCol_ButtonActive]  = ImVec4(0.55f, 0.36f, 0.78f, 1.0f);
}

void FrankensteinApp::prepare() {
    VulkanExampleBase::prepare();

    createSamplers();
    uploadProceduralTextures();
    uploadProceduralMeshes();
    createDynamicBuffers();
    createRenderPasses();
    createShadowTarget();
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
    float aspect = static_cast<float>(std::max(1u, width)) / static_cast<float>(std::max(1u, height));

    // True isometric telephoto orthographic camera
    glm::vec3 target(0.0f, 0.85f, -0.25f);
    glm::vec3 camPos = target + glm::vec3(16.0f, 14.5f, 16.0f);
    float halfH = 7.4f;
    float halfW = halfH * aspect;

    glm::mat4 view = glm::lookAt(camPos, target, glm::vec3(0.0f, 1.0f, 0.0f));
    glm::mat4 proj = glm::ortho(-halfW, halfW, -halfH, halfH, 1.0f, 65.0f);
    proj[1][1] *= -1.0f; // Vulkan clip Y flip

    // Moonlight shadow matrix
    glm::vec3 moonDir = glm::normalize(glm::vec3(-0.48f, 0.82f, -0.32f));
    glm::mat4 lView = glm::lookAt(moonDir * 24.0f, glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.0f, 1.0f, 0.0f));
    glm::mat4 lProj = glm::ortho(-12.0f, 12.0f, -12.0f, 12.0f, 2.0f, 48.0f);
    lProj[1][1] *= -1.0f;

    currentUBO = {};
    currentUBO.view = view;
    currentUBO.proj = proj;
    currentUBO.viewProj = proj * view;
    currentUBO.lightViewProj = lProj * lView;
    currentUBO.camPosTime = glm::vec4(camPos, game.totalTime);

    float moonInt = r.outdoor ? 1.55f : (r.zone == fk::ZoneType::Crypt ? 0.18f : 0.45f);
    currentUBO.moonDirIntensity = glm::vec4(moonDir, moonInt);
    currentUBO.moonColorFlash = glm::vec4(0.54f, 0.65f, 0.98f, game.lightningFlash);

    glm::vec3 ambient = r.outdoor ? glm::vec3(0.08f, 0.10f, 0.18f)
        : (r.zone == fk::ZoneType::Crypt ? glm::vec3(0.04f, 0.05f, 0.07f)
        : (r.zone == fk::ZoneType::Sanctuary ? glm::vec3(0.11f, 0.16f, 0.22f)
        : (r.zone == fk::ZoneType::TowerLab ? glm::vec3(0.09f, 0.08f, 0.16f)
        : glm::vec3(0.10f, 0.08f, 0.09f))));
    float fogDens = r.outdoor ? 0.022f : (r.zone == fk::ZoneType::Crypt ? 0.036f : 0.016f);
    currentUBO.ambientFogDensity = glm::vec4(ambient, fogDens);

    float darkness = (r.dark && !game.hasLamp) ? 0.90f : 0.0f;
    glm::vec3 fogCol = r.outdoor ? glm::vec3(0.045f, 0.058f, 0.11f)
        : (r.zone == fk::ZoneType::Crypt ? glm::vec3(0.022f, 0.030f, 0.038f) : glm::vec3(0.038f, 0.036f, 0.052f));
    currentUBO.fogColorDarkness = glm::vec4(fogCol, darkness);
    currentUBO.playerPosLamp = glm::vec4(game.playerPos, game.hasLamp ? 1.0f : 0.0f);

    // Pack dynamic lights (player storm lamp first so it's always active!)
    int lCount = 0;
    auto pushLight = [&](glm::vec3 pos, glm::vec3 col, float inten, float rad) {
        if (lCount >= static_cast<int>(fk::MAX_GPU_LIGHTS)) return;
        currentUBO.lights[lCount].posRadius = glm::vec4(pos, rad);
        currentUBO.lights[lCount].colorIntensity = glm::vec4(col, inten);
        lCount++;
    };

    if (game.hasLamp) {
        float flk = 1.0f + 0.06f * std::sin(game.totalTime * 11.0f) + 0.04f * std::sin(game.totalTime * 23.0f);
        pushLight(game.playerPos + glm::vec3(0.0f, 1.35f, 0.0f), glm::vec3(1.0f, 0.78f, 0.42f), 4.8f * flk, 10.5f);
    } else if (r.dark) {
        pushLight(game.playerPos + glm::vec3(0.0f, 1.2f, 0.0f), glm::vec3(0.55f, 0.60f, 0.85f), 1.4f, 4.2f);
    } else {
        pushLight(game.playerPos + glm::vec3(0.0f, 1.2f, 0.0f), glm::vec3(0.75f, 0.80f, 1.0f), 1.1f, 5.2f);
    }

    for (const auto& l : r.lights) {
        float flk = 1.0f;
        if (l.flicker > 0.01f) {
            flk += 0.14f * std::sin(game.totalTime * (5.5f + l.flicker * 2.5f) + l.pos.x);
            flk += 0.08f * std::sin(game.totalTime * 17.0f + l.pos.z * 2.1f);
        }
        float victoryBoost = (game.phase == fk::GamePhase::Victory && r.hasFrankieSlab) ? 1.8f : 1.0f;
        pushLight(l.pos, l.color, l.intensity * flk * victoryBoost, l.radius);
    }
    for (const auto& e : game.enemies) {
        if (e.type == fk::EnemyType::Ghost) {
            pushLight(e.pos + glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.28f, 0.95f, 0.78f), 2.2f, 5.2f);
        }
    }

    currentUBO.counts = glm::ivec4(
        lCount,
        r.outdoor ? 1 : 0,
        game.inSanctuary ? 1 : 0,
        game.phase == fk::GamePhase::Victory ? 1 : 0
    );

    memcpy(frameUBOs[frameIdx].mapped, &currentUBO, sizeof(fk::FrameUBO));
}

void FrankensteinApp::buildSceneDraws() {
    opaqueDraws.clear();
    alphaDraws.clear();

    const fk::RoomData& r = logic.activeRoom(game);

    // Choose room floor & wall texture layers by zone
    float floorTex = fk::TEX_FLAGSTONE;
    float wallTex  = fk::TEX_GOTHIC_BRICK;
    glm::vec3 floorTint(0.85f);
    glm::vec3 wallTint(0.88f);
    if (r.zone == fk::ZoneType::Graveyard) {
        floorTex = fk::TEX_GRAVEYARD_DIRT;
        wallTex  = fk::TEX_GOTHIC_BRICK;
        floorTint = glm::vec3(0.82f, 0.88f, 0.80f);
    } else if (r.zone == fk::ZoneType::Crypt) {
        floorTex = fk::TEX_CRYPT_STONE;
        wallTex  = fk::TEX_CRYPT_STONE;
        floorTint = glm::vec3(0.75f, 0.82f, 0.80f);
    } else if (r.zone == fk::ZoneType::Sanctuary) {
        floorTex = fk::TEX_MARBLE;
        wallTex  = fk::TEX_PLASTER;
        floorTint = glm::vec3(0.88f, 0.94f, 1.0f);
    } else if (r.zone == fk::ZoneType::TowerLab) {
        floorTex = fk::TEX_MARBLE;
        wallTex  = fk::TEX_GOTHIC_BRICK;
        floorTint = glm::vec3(0.76f, 0.78f, 0.86f);
    }

    // 1. Floor grid (checker flagstone path down center of graveyard!)
    for (int z = 0; z < fk::ROOM_D; ++z) {
        for (int x = 0; x < fk::ROOM_W; ++x) {
            float wx = fk::ROOM_MIN_X + (x + 0.5f) * fk::TILE_SIZE;
            float wz = fk::ROOM_MIN_Z + (z + 0.5f) * fk::TILE_SIZE;
            float tileTex = floorTex;
            glm::vec3 tint = floorTint;
            if (r.zone == fk::ZoneType::Graveyard && (std::abs(wx) < 1.6f || std::abs(wz) < 1.5f)) {
                tileTex = fk::TEX_FLAGSTONE;
                tint = glm::vec3(0.82f, 0.86f, 0.95f);
            }
            opaqueDraws.push_back({ fk::MESH_FLOOR_TILE,
                makePC(makeTransform({wx, 0.0f, wz}), glm::vec4(tint, 1.0f), glm::vec4(0,0,0,tileTex), 0.95f, 1.0f, 1.0f, 0.0f, 1.0f, 0.12f),
                false });
        }
    }

    // 2. Walls (North & West FULL tall walls; South & East LOW cutaway curbs!)
    auto addWallRun = [&](fk::Direction d) {
        const auto& door = r.doors[static_cast<int>(d)];
        bool isNear = (d == fk::Direction::South || d == fk::Direction::East);
        bool horiz  = (d == fk::Direction::North || d == fk::Direction::South);
        int len = horiz ? fk::ROOM_W : fk::ROOM_D;
        float wallYaw = horiz ? 0.0f : glm::half_pi<float>();
        fk::MeshId segMesh = isNear ? fk::MESH_WALL_CUTAWAY : fk::MESH_WALL_FULL;
        float cutFlag = isNear ? fk::MAT_FLAG_CUTAWAY : 0.0f;

        for (int i = 0; i < len; ++i) {
            float coord = (horiz ? fk::ROOM_MIN_X : fk::ROOM_MIN_Z) + (i + 0.5f) * fk::TILE_SIZE;
            bool inDoor = (door.state != fk::DoorState::Solid) && (std::abs(coord) < fk::DOOR_HALF_W + 0.15f);
            if (inDoor) continue;

            glm::vec3 p = horiz
                ? glm::vec3(coord, 0.0f, (d == fk::Direction::North) ? fk::ROOM_MIN_Z : fk::ROOM_MAX_Z)
                : glm::vec3((d == fk::Direction::West) ? fk::ROOM_MIN_X : fk::ROOM_MAX_X, 0.0f, coord);

            opaqueDraws.push_back({ segMesh,
                makePC(makeTransform(p, wallYaw), glm::vec4(wallTint, 1.0f), glm::vec4(0,0,0,wallTex), 1.0f, 1.0f, 1.0f, cutFlag, 1.0f, 0.18f),
                !isNear });
        }

        // Door frame & door state
        if (door.state != fk::DoorState::Solid) {
            glm::vec3 dp = fk::WorldData::doorPosition(d);
            if (!isNear) {
                opaqueDraws.push_back({ fk::MESH_WALL_ARCH,
                    makePC(makeTransform(dp, wallYaw), glm::vec4(0.92f, 0.90f, 0.96f, 1.0f), glm::vec4(0,0,0,fk::TEX_GOTHIC_BRICK), 0.95f, 1.0f, 1.0f, 0.0f, 1.0f, 0.25f),
                    true });
            }
            if (door.state == fk::DoorState::Locked) {
                glm::vec3 lc = fk::keyColorRGB(door.lockColor);
                float doorScaleY = isNear ? 0.36f : 1.0f;
                opaqueDraws.push_back({ fk::MESH_DOOR,
                    makePC(makeTransform(dp, wallYaw, {1.0f, doorScaleY, 1.0f}),
                        glm::vec4(lc * 0.85f, 1.0f), glm::vec4(lc * 0.38f, fk::TEX_WOOD_PLANKS), 0.65f, 0.45f, 1.0f, 0.0f, 1.0f, 0.55f),
                    !isNear });
            } else if (door.state == fk::DoorState::Cracked) {
                float crScaleY = isNear ? 0.35f : 1.0f;
                opaqueDraws.push_back({ fk::MESH_WALL_CRACKED,
                    makePC(makeTransform(dp, wallYaw, {1.0f, crScaleY, 1.0f}),
                        glm::vec4(0.76f, 0.72f, 0.68f, 1.0f), glm::vec4(0.18f, 0.14f, 0.08f, fk::TEX_CRYPT_STONE), 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.25f),
                    !isNear });
            } else if (door.state == fk::DoorState::Open) {
                // Subtle glowing threshold rune on open doorways
                alphaDraws.push_back({ fk::MESH_PUDDLE,
                    makePC(makeTransform(dp + glm::vec3(0, 0.025f, 0), 0.0f, {1.9f, 1.0f, 1.2f}),
                        glm::vec4(0.45f, 0.72f, 1.0f, 0.32f), glm::vec4(0.45f, 0.72f, 1.0f, fk::TEX_EMISSIVE_GLASS),
                        0.2f, 0.0f, 1.0f, fk::MAT_FLAG_UNLIT),
                    false });
            }
        }
    };

    for (int d = 0; d < 4; ++d) addWallRun(static_cast<fk::Direction>(d));

    // 3. Props
    for (const auto& pr : r.props) {
        glm::mat4 m = makeTransform(pr.pos, pr.yaw, pr.scale);
        switch (pr.type) {
            case fk::PropType::Gravestone:
                opaqueDraws.push_back({ fk::MESH_GRAVESTONE, makePC(m, {0.72f,0.74f,0.78f,1}, {0,0,0,fk::TEX_GOTHIC_BRICK}, 0.95f, 0.0f) });
                break;
            case fk::PropType::GraveMound: {
                glm::vec3 col = pr.dug ? glm::vec3(0.24f,0.18f,0.14f) : (pr.isMarkedGrave ? glm::vec3(0.55f,0.44f,0.32f) : glm::vec3(0.35f,0.32f,0.28f));
                glm::vec3 em  = (pr.isMarkedGrave && !pr.dug) ? glm::vec3(0.32f, 0.24f, 0.08f) * (0.65f + 0.35f * std::sin(game.totalTime * 3.5f)) : glm::vec3(0.0f);
                float sy = pr.dug ? 0.35f : 1.0f;
                opaqueDraws.push_back({ fk::MESH_GRAVE_MOUND, makePC(makeTransform(pr.pos, pr.yaw, {1, sy, 1}), glm::vec4(col, 1), glm::vec4(em, fk::TEX_GRAVEYARD_DIRT), 1.0f, 0.0f), false });
                break;
            }
            case fk::PropType::DeadTree:
                opaqueDraws.push_back({ fk::MESH_DEAD_TREE, makePC(m, {0.42f,0.38f,0.34f,1}, {0,0,0,fk::TEX_WOOD_PLANKS}, 1.0f, 0.0f, 1.0f, 0.0f, 1.0f, 0.35f) });
                break;
            case fk::PropType::Pillar:
                opaqueDraws.push_back({ fk::MESH_PILLAR, makePC(m, {0.80f,0.80f,0.86f,1}, {0,0,0,fk::TEX_GOTHIC_BRICK}, 0.9f, 0.0f) });
                break;
            case fk::PropType::Buttress:
                opaqueDraws.push_back({ fk::MESH_BUTTRESS, makePC(m, {0.72f,0.74f,0.82f,1}, {0,0,0,fk::TEX_GOTHIC_BRICK}, 0.9f, 0.0f) });
                break;
            case fk::PropType::Candelabra:
                opaqueDraws.push_back({ fk::MESH_CANDELABRA, makePC(m, {0.72f,0.68f,0.60f,1}, {0.85f,0.52f,0.18f,fk::TEX_BRASS}, 0.45f, 0.85f) });
                break;
            case fk::PropType::Torch:
                opaqueDraws.push_back({ fk::MESH_TORCH, makePC(m, {0.65f,0.55f,0.45f,1}, {1.0f,0.56f,0.15f,fk::TEX_WROUGHT_IRON}, 0.65f, 0.5f), false });
                break;
            case fk::PropType::Crate:
                opaqueDraws.push_back({ fk::MESH_CRATE, makePC(m, {0.85f,0.72f,0.58f,1}, {0,0,0,fk::TEX_WOOD_PLANKS}, 0.9f, 0.0f) });
                break;
            case fk::PropType::TeslaCoil: {
                float arcGlow = 0.55f + 0.45f * std::sin(game.totalTime * 14.0f + pr.pos.x);
                opaqueDraws.push_back({ fk::MESH_TESLA_COIL, makePC(m, {0.88f,0.78f,0.58f,1}, glm::vec4(glm::vec3(0.42f,0.32f,1.0f) * arcGlow, fk::TEX_BRASS), 0.35f, 0.92f, 1.0f, 0.0f, 1.0f, 0.65f) });
                break;
            }
            case fk::PropType::OperatingSlab:
                opaqueDraws.push_back({ fk::MESH_OPERATING_SLAB, makePC(m, {0.85f,0.88f,0.92f,1}, {0,0,0,fk::TEX_MARBLE}, 0.4f, 0.15f) });
                break;
            case fk::PropType::SanctuaryArch: {
                float pulse = 0.72f + 0.28f * std::sin(game.totalTime * 2.4f);
                opaqueDraws.push_back({ fk::MESH_SANCTUARY_ARCH, makePC(m, {0.86f,0.94f,1.0f,1}, glm::vec4(glm::vec3(0.28f,0.78f,0.95f) * pulse, fk::TEX_EMISSIVE_GLASS), 0.35f, 0.2f, 1.0f, 0.0f, 1.0f, 0.75f) });
                break;
            }
            case fk::PropType::PrisonCell:
                opaqueDraws.push_back({ fk::MESH_CELL_BARS, makePC(m, {0.58f,0.62f,0.68f,1}, {0,0,0,fk::TEX_WROUGHT_IRON}, 0.55f, 0.92f) });
                break;
            case fk::PropType::SwitchConsole: {
                bool ready = (logic.organCount(game) == 5 && game.hasFuse);
                glm::vec3 em = ready ? glm::vec3(0.35f, 1.0f, 0.45f) * (0.7f + 0.3f * std::sin(game.totalTime * 6.0f)) : glm::vec3(0.45f, 0.12f, 0.08f);
                opaqueDraws.push_back({ fk::MESH_SWITCH_CONSOLE, makePC(m, {0.85f,0.75f,0.52f,1}, glm::vec4(em, fk::TEX_BRASS), 0.4f, 0.88f) });
                break;
            }
            case fk::PropType::Puddle:
                alphaDraws.push_back({ fk::MESH_PUDDLE, makePC(m, {0.4f,0.5f,0.75f,0.82f}, {0,0,0,fk::TEX_EMISSIVE_GLASS}, 0.08f, 0.0f, 1.0f, fk::MAT_FLAG_PUDDLE), false });
                break;
            case fk::PropType::Moonbeam:
                alphaDraws.push_back({ fk::MESH_MOONBEAM, makePC(m, {0.45f,0.56f,0.96f,0.16f}, {0,0,0,fk::TEX_EMISSIVE_GLASS}, 1.0f, 0.0f, 1.0f, fk::MAT_FLAG_MOONBEAM), false });
                break;
            case fk::PropType::IronGate:
                opaqueDraws.push_back({ fk::MESH_IRON_GATE, makePC(m, {0.55f,0.58f,0.64f,1}, {0,0,0,fk::TEX_WROUGHT_IRON}, 0.5f, 0.92f) });
                break;
        }
    }

    // 4. Frankie on the Operating Slab in Tower Lab
    if (r.hasFrankieSlab) {
        float twitch = (game.phase == fk::GamePhase::Victory) ? std::sin(game.victoryTimer * 9.0f) * 0.18f : 0.0f;
        float riseY = (game.phase == fk::GamePhase::Victory) ? std::min(0.6f, game.victoryTimer * 0.12f) : 0.0f;
        glm::mat4 fm = makeTransform(r.slabPos + glm::vec3(0.0f, 1.06f + riseY, 0.0f), twitch * 0.2f);
        glm::vec3 aliveEm = (game.phase == fk::GamePhase::Victory) ? glm::vec3(0.42f, 0.95f, 0.58f) * 0.65f : glm::vec3(0.0f);
        opaqueDraws.push_back({ fk::MESH_FRANKIE_BODY, makePC(fm, {0.42f,0.56f,0.40f,1}, glm::vec4(aliveEm, fk::TEX_FABRIC), 0.85f, 0.0f) });
        opaqueDraws.push_back({ fk::MESH_FRANKIE_HEAD, makePC(fm, {0.56f,0.70f,0.50f,1}, glm::vec4(aliveEm * 1.2f, fk::TEX_BONE_FLESH), 0.6f, 0.15f) });
    }

    // 5. Prisoner
    if (r.prisoner.present && !r.prisoner.freed) {
        float sway = std::sin(game.totalTime * 2.2f) * 0.04f;
        glm::mat4 pm = makeTransform(r.prisoner.pos + glm::vec3(0, sway, 0), 0.0f);
        opaqueDraws.push_back({ fk::MESH_PRISONER, makePC(pm, {0.72f,0.68f,0.60f,1}, {0.15f,0.12f,0.08f,fk::TEX_FABRIC}, 0.9f, 0.0f) });
    }

    // 6. Pickups (spinning organs in glass jars, keys, tools, fuse, elixir)
    for (const auto& pk : r.pickups) {
        if (pk.collected) continue;
        float bob = 0.28f + 0.10f * std::sin(game.totalTime * 3.0f + pk.pos.x);
        float spin = game.totalTime * 1.8f;
        glm::mat4 pm = makeTransform(pk.pos + glm::vec3(0, bob, 0), spin, glm::vec3(1.15f));

        if (fk::isOrganItem(pk.item)) {
            fk::OrganType ot = fk::itemToOrgan(pk.item);
            fk::MeshId orgMesh = static_cast<fk::MeshId>(fk::MESH_ORGAN_HEART + static_cast<int>(ot));
            glm::vec3 orgCol(0.88f, 0.22f, 0.26f);
            if (ot == fk::OrganType::Brain)   orgCol = {0.92f, 0.72f, 0.78f};
            if (ot == fk::OrganType::Lungs)   orgCol = {0.94f, 0.48f, 0.56f};
            if (ot == fk::OrganType::Kidneys) orgCol = {0.72f, 0.34f, 0.22f};
            if (ot == fk::OrganType::Liver)   orgCol = {0.58f, 0.18f, 0.28f};

            opaqueDraws.push_back({ orgMesh, makePC(pm, glm::vec4(orgCol, 1), glm::vec4(orgCol * 0.75f, fk::TEX_BONE_FLESH), 0.35f, 0.0f, 1.0f, 0.0f, 1.0f, 0.65f) });
            alphaDraws.push_back({ fk::MESH_ORGAN_JAR, makePC(pm, {0.65f,0.92f,0.98f,0.34f}, {0.20f,0.55f,0.68f,fk::TEX_EMISSIVE_GLASS}, 0.12f, 0.1f, 1.0f, 0.0f, 1.0f, 0.75f), false });
        } else if (fk::itemToKeyColor(pk.item) != fk::KeyColor::None) {
            glm::vec3 kc = fk::keyColorRGB(fk::itemToKeyColor(pk.item));
            opaqueDraws.push_back({ fk::MESH_KEY, makePC(pm, glm::vec4(kc, 1), glm::vec4(kc * 0.75f, fk::TEX_BRASS), 0.25f, 0.92f, 1.0f, 0.0f, 1.0f, 0.8f) });
        } else if (pk.item == fk::ItemType::Spade) {
            opaqueDraws.push_back({ fk::MESH_SPADE, makePC(pm, {0.82f,0.78f,0.70f,1}, {0.18f,0.16f,0.12f,fk::TEX_WROUGHT_IRON}, 0.5f, 0.7f) });
        } else if (pk.item == fk::ItemType::Pickaxe) {
            opaqueDraws.push_back({ fk::MESH_PICKAXE, makePC(pm, {0.80f,0.82f,0.88f,1}, {0.18f,0.18f,0.22f,fk::TEX_WROUGHT_IRON}, 0.45f, 0.85f) });
        } else if (pk.item == fk::ItemType::Lamp) {
            opaqueDraws.push_back({ fk::MESH_LAMP, makePC(pm, {0.95f,0.78f,0.42f,1}, {1.0f,0.72f,0.28f,fk::TEX_BRASS}, 0.35f, 0.85f) });
        } else if (pk.item == fk::ItemType::Elixir) {
            opaqueDraws.push_back({ fk::MESH_ELIXIR, makePC(pm, {0.28f,0.95f,0.82f,1}, {0.22f,0.88f,0.76f,fk::TEX_EMISSIVE_GLASS}, 0.15f, 0.1f) });
        } else if (pk.item == fk::ItemType::Fuse) {
            opaqueDraws.push_back({ fk::MESH_FUSE, makePC(pm, {0.95f,0.82f,0.32f,1}, {0.58f,0.42f,1.0f,fk::TEX_BRASS}, 0.25f, 0.9f) });
        }
    }

    // 7. Enemies
    for (const auto& e : game.enemies) {
        float bob = (e.type == fk::EnemyType::Ghost) ? 0.0f : std::abs(std::sin(e.animPhase)) * 0.08f;
        glm::mat4 em = makeTransform(e.pos + glm::vec3(0, bob, 0), e.yaw);
        if (e.type == fk::EnemyType::Ghost) {
            alphaDraws.push_back({ fk::MESH_GHOST,
                makePC(em, {0.42f,0.96f,0.82f,0.80f}, {0.32f,0.98f,0.82f,fk::TEX_FABRIC}, 0.5f, 0.0f, 1.0f, fk::MAT_FLAG_GHOST, 1.0f, 0.9f, 0.07f),
                false });
        } else if (e.type == fk::EnemyType::Skeleton) {
            opaqueDraws.push_back({ fk::MESH_SKELETON,
                makePC(em, {0.92f,0.88f,0.78f,1.0f}, {0.08f,0.06f,0.04f,fk::TEX_BONE_FLESH}, 0.65f, 0.0f, 1.0f, 0.0f, 1.0f, 0.55f) });
        } else {
            opaqueDraws.push_back({ fk::MESH_GHOUL,
                makePC(em, {0.48f,0.62f,0.46f,1.0f}, {0.16f,0.08f,0.04f,fk::TEX_FABRIC}, 0.85f, 0.0f, 1.0f, 0.0f, 1.0f, 0.45f) });
        }
    }

    // 8. Articulated Bride of Frankenstein (Player)
    {
        float walkBob = game.playerMoving ? std::abs(std::sin(game.playerWalkPhase)) * 0.085f : std::sin(game.totalTime * 2.5f) * 0.025f;
        float sway = game.playerMoving ? std::sin(game.playerWalkPhase) * 0.05f : 0.0f;
        glm::mat4 bm = makeTransform(game.playerPos + glm::vec3(0, walkBob, 0), game.playerYaw);
        glm::mat4 bmHair = glm::rotate(bm, sway, glm::vec3(0, 0, 1));

        // Blink gently during invulnerability frames
        glm::vec3 invTint = (game.invulnTimer > 0.0f && (static_cast<int>(game.totalTime * 16.0f) & 1))
            ? glm::vec3(1.0f, 0.42f, 0.42f) : glm::vec3(1.0f);

        opaqueDraws.push_back({ fk::MESH_BRIDE_DRESS,  makePC(bm, glm::vec4(glm::vec3(0.88f,0.88f,0.92f) * invTint, 1), glm::vec4(0.06f,0.06f,0.10f,fk::TEX_FABRIC), 0.82f, 0.0f, 1.0f, 0.0f, 1.0f, 0.65f) });
        opaqueDraws.push_back({ fk::MESH_BRIDE_TORSO,  makePC(bm, glm::vec4(glm::vec3(0.92f,0.86f,0.82f) * invTint, 1), glm::vec4(0,0,0,fk::TEX_BONE_FLESH), 0.65f, 0.0f, 1.0f, 0.0f, 1.0f, 0.55f) });
        opaqueDraws.push_back({ fk::MESH_BRIDE_HEAD,   makePC(bm, glm::vec4(glm::vec3(0.96f,0.90f,0.86f) * invTint, 1), glm::vec4(0,0,0,fk::TEX_BONE_FLESH), 0.55f, 0.0f, 1.0f, 0.0f, 1.0f, 0.60f) });
        opaqueDraws.push_back({ fk::MESH_BRIDE_HAIR,   makePC(bmHair, glm::vec4(glm::vec3(0.10f,0.09f,0.12f) * invTint, 1), glm::vec4(0,0,0,fk::TEX_FABRIC), 0.65f, 0.1f, 1.0f, 0.0f, 1.0f, 0.55f) });
        opaqueDraws.push_back({ fk::MESH_BRIDE_STREAK, makePC(bmHair, glm::vec4(glm::vec3(1.0f,0.99f,0.96f), 1), glm::vec4(0.28f,0.32f,0.45f,fk::TEX_FABRIC), 0.45f, 0.0f, 1.0f, 0.0f, 1.0f, 0.8f) });

        // Floating Storm Lamp beside Bride once acquired
        if (game.hasLamp) {
            glm::mat4 lm = makeTransform(game.playerPos + glm::vec3(std::cos(game.playerYaw) * 0.46f, 0.95f + walkBob, -std::sin(game.playerYaw) * 0.46f), game.playerYaw, glm::vec3(0.55f));
            opaqueDraws.push_back({ fk::MESH_LAMP, makePC(lm, {1.0f,0.82f,0.42f,1}, {1.6f,1.05f,0.42f,fk::TEX_BRASS}, 0.25f, 0.85f) });
        }
    }
}

void FrankensteinApp::recordCommandBuffer(VkCommandBuffer cmd, uint32_t frameIdx) {
    VK_CHECK_RESULT(vkResetCommandBuffer(cmd, 0));
    VkCommandBufferBeginInfo bi = vks::initializers::commandBufferBeginInfo();
    VK_CHECK_RESULT(vkBeginCommandBuffer(cmd, &bi));

    const fk::RoomData& r = logic.activeRoom(game);

    // ------------------------------------------------------------------------
    // PASS 1: Moonlight Shadow Map (D32_SFLOAT)
    // ------------------------------------------------------------------------
    {
        VkClearValue shClear{};
        shClear.depthStencil = { 1.0f, 0 };
        VkRenderPassBeginInfo rpbi = vks::initializers::renderPassBeginInfo();
        rpbi.renderPass = shadowRenderPass;
        rpbi.framebuffer = shadowFB;
        rpbi.renderArea = { {0, 0}, {fk::SHADOW_MAP_SIZE, fk::SHADOW_MAP_SIZE} };
        rpbi.clearValueCount = 1;
        rpbi.pClearValues = &shClear;

        vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
        VkViewport vp = vks::initializers::viewport(float(fk::SHADOW_MAP_SIZE), float(fk::SHADOW_MAP_SIZE), 0.0f, 1.0f);
        VkRect2D sc = vks::initializers::rect2D(fk::SHADOW_MAP_SIZE, fk::SHADOW_MAP_SIZE, 0, 0);
        vkCmdSetViewport(cmd, 0, 1, &vp);
        vkCmdSetScissor(cmd, 0, 1, &sc);
        vkCmdSetDepthBias(cmd, 1.4f, 0.0f, 1.8f);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, shadowPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pbrPipeLayout, 0, 1, &sceneDescSets[frameIdx], 0, nullptr);

        VkDeviceSize zero = 0;
        for (const auto& dc : opaqueDraws) {
            if (!dc.castsShadow) continue;
            const auto& m = meshes[dc.mesh];
            if (m.indexCount == 0) continue;
            vkCmdPushConstants(cmd, pbrPipeLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(fk::ObjectPushConstants), &dc.pc);
            vkCmdBindVertexBuffers(cmd, 0, 1, &m.vertexBuffer.buffer, &zero);
            vkCmdBindIndexBuffer(cmd, m.indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, m.indexCount, 1, 0, 0, 0);
        }
        vkCmdEndRenderPass(cmd);
    }

    // ------------------------------------------------------------------------
    // PASS 2: HDR Scene (Sky + PBR Opaque + PBR Alpha + Particles + Lightning)
    // ------------------------------------------------------------------------
    {
        std::array<VkClearValue, 2> clears{};
        clears[0].color = { {0.01f, 0.012f, 0.025f, 1.0f} };
        clears[1].depthStencil = { 1.0f, 0 };

        VkRenderPassBeginInfo rpbi = vks::initializers::renderPassBeginInfo();
        rpbi.renderPass = hdrRenderPass;
        rpbi.framebuffer = hdrFB;
        rpbi.renderArea = { {0, 0}, {hdrColorRT.width, hdrColorRT.height} };
        rpbi.clearValueCount = static_cast<uint32_t>(clears.size());
        rpbi.pClearValues = clears.data();

        vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
        VkViewport vp = vks::initializers::viewport(float(hdrColorRT.width), float(hdrColorRT.height), 0.0f, 1.0f);
        VkRect2D sc = vks::initializers::rect2D(hdrColorRT.width, hdrColorRT.height, 0, 0);
        vkCmdSetViewport(cmd, 0, 1, &vp);
        vkCmdSetScissor(cmd, 0, 1, &sc);

        // 2a. Stormy Moonlit Sky
        fk::SkyPushConstants skyPC{};
        skyPC.params0 = glm::vec4(game.totalTime, game.lightningFlash, r.outdoor ? 1.0f : 0.0f, game.phase == fk::GamePhase::Victory ? 1.0f : 0.0f);
        skyPC.params1 = glm::vec4(1.0f, 1.0f, 1.0f, r.outdoor ? 1.0f : 0.0f);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, skyPipeline);
        vkCmdPushConstants(cmd, skyPipeLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(skyPC), &skyPC);
        vkCmdDraw(cmd, 3, 1, 0, 0);

        // 2b. PBR Opaque
        VkDeviceSize zero = 0;
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pbrPipeLayout, 0, 1, &sceneDescSets[frameIdx], 0, nullptr);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pbrOpaquePipeline);
        for (const auto& dc : opaqueDraws) {
            const auto& m = meshes[dc.mesh];
            if (m.indexCount == 0) continue;
            vkCmdPushConstants(cmd, pbrPipeLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(fk::ObjectPushConstants), &dc.pc);
            vkCmdBindVertexBuffers(cmd, 0, 1, &m.vertexBuffer.buffer, &zero);
            vkCmdBindIndexBuffer(cmd, m.indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, m.indexCount, 1, 0, 0, 0);
        }

        // 2c. PBR Translucent (ghosts, puddles, moonbeams, organ glass jars)
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pbrAlphaPipeline);
        for (const auto& dc : alphaDraws) {
            const auto& m = meshes[dc.mesh];
            if (m.indexCount == 0) continue;
            vkCmdPushConstants(cmd, pbrPipeLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(fk::ObjectPushConstants), &dc.pc);
            vkCmdBindVertexBuffers(cmd, 0, 1, &m.vertexBuffer.buffer, &zero);
            vkCmdBindIndexBuffer(cmd, m.indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, m.indexCount, 1, 0, 0, 0);
        }

        // 2d. GPU-instanced Particles
        if (!game.particleGPUVerts.empty()) {
            uint32_t pCount = static_cast<uint32_t>(std::min<size_t>(game.particleGPUVerts.size(), fk::MAX_PARTICLES));
            memcpy(particleBuffers[frameIdx].mapped, game.particleGPUVerts.data(), pCount * sizeof(fk::ParticleVertex));

            fk::BillboardsPushConstants bbPC{ currentUBO.viewProj };
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, particlePipeline);
            vkCmdPushConstants(cmd, billboardPipeLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(bbPC), &bbPC);
            vkCmdBindVertexBuffers(cmd, 0, 1, &particleBuffers[frameIdx].buffer, &zero);
            vkCmdDraw(cmd, 6, pCount, 0, 0);
        }

        // 2e. Additive Lightning Arcs
        if (!game.lightningVerts.empty()) {
            uint32_t lCount = static_cast<uint32_t>(std::min<size_t>(game.lightningVerts.size(), fk::MAX_LIGHTNING_VERTS));
            memcpy(lightningBuffers[frameIdx].mapped, game.lightningVerts.data(), lCount * sizeof(fk::LightningVertex));

            fk::BillboardsPushConstants bbPC{ currentUBO.viewProj };
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, lightningPipeline);
            vkCmdPushConstants(cmd, billboardPipeLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(bbPC), &bbPC);
            vkCmdBindVertexBuffers(cmd, 0, 1, &lightningBuffers[frameIdx].buffer, &zero);
            vkCmdDraw(cmd, lCount, 1, 0, 0);
        }

        vkCmdEndRenderPass(cmd);
    }

    // ------------------------------------------------------------------------
    // PASS 3: Bloom Bright + Separable Gaussian Blur (Half-Res)
    // ------------------------------------------------------------------------
    {
        VkViewport bvp = vks::initializers::viewport(float(bloomWidth), float(bloomHeight), 0.0f, 1.0f);
        VkRect2D bsc = vks::initializers::rect2D(bloomWidth, bloomHeight, 0, 0);

        VkRenderPassBeginInfo rpbi = vks::initializers::renderPassBeginInfo();
        rpbi.renderPass = bloomRenderPass;
        rpbi.renderArea = { {0, 0}, {bloomWidth, bloomHeight} };

        // 3a. Bright Extract
        rpbi.framebuffer = bloomBrightFB;
        vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdSetViewport(cmd, 0, 1, &bvp);
        vkCmdSetScissor(cmd, 0, 1, &bsc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bloomBrightPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bloomBrightPipeLayout, 0, 1, &bloomBrightDescSet, 0, nullptr);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRenderPass(cmd);

        // 3b. Horizontal Blur
        rpbi.framebuffer = bloomBlurAFB;
        vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdSetViewport(cmd, 0, 1, &bvp);
        vkCmdSetScissor(cmd, 0, 1, &bsc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bloomBlurPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bloomBlurPipeLayout, 0, 1, &bloomBlurADescSet, 0, nullptr);
        fk::BlurPushConstants hBlur{ {1.0f / float(bloomWidth), 0.0f}, 1.35f, 0.0f };
        vkCmdPushConstants(cmd, bloomBlurPipeLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(hBlur), &hBlur);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRenderPass(cmd);

        // 3c. Vertical Blur
        rpbi.framebuffer = bloomBlurBFB;
        vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdSetViewport(cmd, 0, 1, &bvp);
        vkCmdSetScissor(cmd, 0, 1, &bsc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bloomBlurPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bloomBlurPipeLayout, 0, 1, &bloomBlurBDescSet, 0, nullptr);
        fk::BlurPushConstants vBlur{ {0.0f, 1.0f / float(bloomHeight)}, 1.35f, 0.0f };
        vkCmdPushConstants(cmd, bloomBlurPipeLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(vBlur), &vBlur);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRenderPass(cmd);
    }

    // ------------------------------------------------------------------------
    // PASS 4: Swapchain Composite (ACES Tone Map + Heartbeat + ImGui HUD)
    // ------------------------------------------------------------------------
    {
        std::array<VkClearValue, 2> clears{};
        clears[0].color = { {0.0f, 0.0f, 0.0f, 1.0f} };
        clears[1].depthStencil = { 1.0f, 0 };

        VkRenderPassBeginInfo rpbi = vks::initializers::renderPassBeginInfo();
        rpbi.renderPass = renderPass;
        rpbi.framebuffer = frameBuffers[currentImageIndex];
        rpbi.renderArea = { {0, 0}, {width, height} };
        rpbi.clearValueCount = static_cast<uint32_t>(clears.size());
        rpbi.pClearValues = clears.data();

        vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
        VkViewport vp = vks::initializers::viewport(float(width), float(height), 0.0f, 1.0f);
        VkRect2D sc = vks::initializers::rect2D(width, height, 0, 0);
        vkCmdSetViewport(cmd, 0, 1, &vp);
        vkCmdSetScissor(cmd, 0, 1, &sc);

        float bpmNorm = glm::clamp((game.bpm - fk::BPM_BASE) / (fk::BPM_FATAL - fk::BPM_BASE), 0.0f, 1.0f);
        bool isSRGB = (swapChain.colorFormat == VK_FORMAT_B8G8R8A8_SRGB ||
                       swapChain.colorFormat == VK_FORMAT_R8G8B8A8_SRGB ||
                       swapChain.colorFormat == VK_FORMAT_A8B8G8R8_SRGB_PACK32);
        float exposure = isSRGB ? 1.22f : -1.22f; // negative signals manual sRGB encode in post.frag
        fk::PostPushConstants postPC{};
        postPC.params0 = glm::vec4(bpmNorm, game.heartbeatPulse, game.lightningFlash, game.totalTime);
        postPC.params1 = glm::vec4(exposure, 0.52f, 0.42f, game.gameOverFade);

        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, postPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, postPipeLayout, 0, 1, &postDescSet, 0, nullptr);
        vkCmdPushConstants(cmd, postPipeLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(postPC), &postPC);
        vkCmdDraw(cmd, 3, 1, 0, 0);

        if (uiInitialized) {
            ui.draw(cmd, frameIdx);
        }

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

    // ------------------------------------------------------------------------
    // TITLE OVERLAY
    // ------------------------------------------------------------------------
    if (game.phase == fk::GamePhase::Title) {
        ImGui::SetNextWindowPos(ImVec2(W * 0.5f, H * 0.42f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(540, 0));
        ImGui::Begin("##Title", nullptr, (ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse) | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::SetWindowFontScale(1.75f);
        const char* t1 = "BRIDE OF FRANKENSTEIN";
        float tw = ImGui::CalcTextSize(t1).x;
        ImGui::SetCursorPosX((540.0f - tw) * 0.5f);
        ImGui::TextColored(ImVec4(0.86f, 0.80f, 1.0f, 1.0f), "%s", t1);
        ImGui::SetWindowFontScale(1.0f);
        ImGui::Spacing();
        const char* sub = "Castle Frankenstein  •  1987 Isometric Reimagining";
        float sw = ImGui::CalcTextSize(sub).x;
        ImGui::SetCursorPosX((540.0f - sw) * 0.5f);
        ImGui::TextColored(ImVec4(0.65f, 0.72f, 0.90f, 0.95f), "%s", sub);
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::TextWrapped("Explore 36 gothic rooms. Unearth the 5 Organs and the Tesla Fuse to awaken Frankie in the Upper Tower Laboratory. Stand inside the 3 Sanctuary Cloisters to calm your racing heart.");
        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.75f, 0.82f, 0.96f, 0.9f), "WASD/Arrows: Move   |   E/Space: Interact   |   Tab: Cycle Item   |   Esc: Pause");
        ImGui::Spacing();
        ImGui::SetCursorPosX((540.0f - 220.0f) * 0.5f);
        if (ImGui::Button("PLAY  [ENTER / SPACE]", ImVec2(220, 40))) {
            pendingInput.startPressed = true;
        }
        ImGui::End();
    } else {
        // --------------------------------------------------------------------
        // TOP-LEFT: Live ECG Waveform & BPM Readout
        // --------------------------------------------------------------------
        ImGui::SetNextWindowPos(ImVec2(14, 14), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(240, 88));
        ImGui::Begin("##ECG", nullptr, (ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse) | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        float bpmNorm = glm::clamp((game.bpm - fk::BPM_BASE) / (fk::BPM_FATAL - fk::BPM_BASE), 0.0f, 1.0f);
        ImVec4 ecgCol = bpmNorm < 0.4f ? ImVec4(0.28f, 0.96f, 0.62f, 1.0f)
                      : (bpmNorm < 0.72f ? ImVec4(1.0f, 0.76f, 0.22f, 1.0f)
                                         : ImVec4(1.0f, 0.22f, 0.28f, 1.0f));
        ImGui::TextColored(ecgCol, "PULSE: %.0f BPM", game.bpm);
        if (game.inSanctuary) {
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(0.42f, 0.95f, 1.0f, 1.0f), "  [CALMING]");
        } else if (r.dark && !game.hasLamp) {
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.28f, 1.0f), "  [DARK!]");
        }
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        float gw = 216.0f, gh = 46.0f;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(p0, ImVec2(p0.x + gw, p0.y + gh), IM_COL32(8, 12, 16, 220), 4.0f);
        dl->AddLine(ImVec2(p0.x, p0.y + gh * 0.62f), ImVec2(p0.x + gw, p0.y + gh * 0.62f), IM_COL32(40, 60, 60, 120));
        const size_t N = game.ecgHistory.size();
        for (size_t i = 1; i < N; ++i) {
            float v0 = game.ecgHistory[(game.ecgWriteIdx + i - 1) % N];
            float v1 = game.ecgHistory[(game.ecgWriteIdx + i) % N];
            float x0 = p0.x + (float(i - 1) / float(N - 1)) * gw;
            float x1 = p0.x + (float(i) / float(N - 1)) * gw;
            float y0 = p0.y + gh * 0.62f - v0 * (gh * 0.50f);
            float y1 = p0.y + gh * 0.62f - v1 * (gh * 0.50f);
            dl->AddLine(ImVec2(x0, y0), ImVec2(x1, y1), ImGui::ColorConvertFloat4ToU32(ecgCol), 2.0f);
        }
        ImGui::End();

        // --------------------------------------------------------------------
        // TOP-CENTER: 5 Organs Status
        // --------------------------------------------------------------------
        ImGui::SetNextWindowPos(ImVec2(W * 0.5f, 14), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
        ImGui::SetNextWindowSize(ImVec2(360, 50));
        ImGui::Begin("##Organs", nullptr, (ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse) | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        for (int i = 0; i < static_cast<int>(fk::OrganType::Count); ++i) {
            bool got = game.organsCollected[i];
            if (i > 0) ImGui::SameLine(0.0f, 14.0f);
            ImVec4 col = got ? ImVec4(0.35f, 0.96f, 0.68f, 1.0f) : ImVec4(0.42f, 0.42f, 0.50f, 0.75f);
            ImGui::TextColored(col, "%s %s", got ? "[*]" : "[ ]", fk::organName(static_cast<fk::OrganType>(i)));
        }
        ImGui::End();

        // --------------------------------------------------------------------
        // TOP-RIGHT: Compact 6x6 Discovered Rooms Minimap
        // --------------------------------------------------------------------
        ImGui::SetNextWindowPos(ImVec2(W - 14, 14), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
        ImGui::SetNextWindowSize(ImVec2(156, 152));
        ImGui::Begin("##Map", nullptr, (ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse) | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored(ImVec4(0.75f, 0.78f, 0.92f, 0.95f), "CASTLE MAP");
        ImVec2 mp = ImGui::GetCursorScreenPos();
        ImDrawList* mdl = ImGui::GetWindowDrawList();
        const float cell = 20.0f, gap = 2.0f;
        for (int gy = 0; gy < fk::GRID_H; ++gy) {
            for (int gx = 0; gx < fk::GRID_W; ++gx) {
                int id = fk::WorldData::roomId(gx, gy);
                bool vis = game.visited[id];
                const auto& rm = game.world.getRoom(id);
                ImVec2 a(mp.x + gx * (cell + gap), mp.y + gy * (cell + gap));
                ImVec2 b(a.x + cell, a.y + cell);
                ImU32 c = IM_COL32(18, 20, 28, 160);
                if (vis) {
                    if (rm.zone == fk::ZoneType::Graveyard) c = IM_COL32(42, 62, 54, 230);
                    else if (rm.zone == fk::ZoneType::Castle) c = IM_COL32(82, 64, 52, 230);
                    else if (rm.zone == fk::ZoneType::Crypt) c = IM_COL32(36, 48, 66, 230);
                    else if (rm.zone == fk::ZoneType::Sanctuary) c = IM_COL32(38, 128, 152, 240);
                    else c = IM_COL32(98, 56, 148, 240);
                } else if (rm.hasFrankieSlab) {
                    c = IM_COL32(72, 34, 96, 120);
                }
                mdl->AddRectFilled(a, b, c, 2.0f);
                if (id == game.currentRoom) {
                    mdl->AddRect(a, b, IM_COL32(255, 240, 140, 255), 2.0f, 0, 2.0f);
                    mdl->AddCircleFilled(ImVec2(a.x + cell * 0.5f, a.y + cell * 0.5f), 3.5f, IM_COL32(255, 255, 255, 255));
                }
            }
        }
        ImGui::End();

        // --------------------------------------------------------------------
        // BOTTOM-LEFT: Room Title & Tool Status
        // --------------------------------------------------------------------
        ImGui::SetNextWindowPos(ImVec2(14, H - 14), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
        ImGui::SetNextWindowSize(ImVec2(290, 74));
        ImGui::Begin("##Room", nullptr, (ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse) | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored(ImVec4(0.92f, 0.86f, 1.0f, 1.0f), "%s", r.name.c_str());
        ImGui::TextColored(ImVec4(0.62f, 0.68f, 0.84f, 0.9f), "%s", fk::zoneName(r.zone));
        ImGui::TextColored(game.hasSpade   ? ImVec4(0.95f,0.85f,0.45f,1) : ImVec4(0.35f,0.35f,0.42f,0.6f), "Spade"); ImGui::SameLine(0, 10);
        ImGui::TextColored(game.hasPickaxe ? ImVec4(0.85f,0.90f,1.0f,1)  : ImVec4(0.35f,0.35f,0.42f,0.6f), "Pick");  ImGui::SameLine(0, 10);
        ImGui::TextColored(game.hasLamp    ? ImVec4(1.0f,0.78f,0.35f,1)  : ImVec4(0.35f,0.35f,0.42f,0.6f), "Lamp");  ImGui::SameLine(0, 10);
        ImGui::TextColored(game.hasFuse    ? ImVec4(0.75f,0.55f,1.0f,1)  : ImVec4(0.35f,0.35f,0.42f,0.6f), "Fuse");
        ImGui::End();

        // --------------------------------------------------------------------
        // BOTTOM-RIGHT: Inventory Bar
        // --------------------------------------------------------------------
        ImGui::SetNextWindowPos(ImVec2(W - 14, H - 14), ImGuiCond_Always, ImVec2(1.0f, 1.0f));
        ImGui::SetNextWindowSize(ImVec2(320, 74));
        ImGui::Begin("##Inv", nullptr, (ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse) | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored(ImVec4(0.75f, 0.78f, 0.92f, 0.9f), "INVENTORY  [TAB]:");
        if (game.inventory.empty()) {
            ImGui::TextDisabled("(empty)");
        } else {
            for (size_t i = 0; i < game.inventory.size(); ++i) {
                if (i > 0 && i % 4 != 0) ImGui::SameLine(0, 6);
                fk::ItemType it = game.inventory[i];
                bool sel = (static_cast<int>(i) == game.selectedSlot);
                fk::KeyColor kc = fk::itemToKeyColor(it);
                ImVec4 col = (kc != fk::KeyColor::None)
                    ? ImVec4(fk::keyColorRGB(kc).r, fk::keyColorRGB(kc).g, fk::keyColorRGB(kc).b, 1.0f)
                    : ImVec4(0.88f, 0.90f, 0.98f, 1.0f);
                ImGui::TextColored(col, "%s%s%s", sel ? ">" : "", fk::itemName(it), sel ? "<" : "");
            }
        }
        ImGui::End();

        // --------------------------------------------------------------------
        // BOTTOM-CENTER: Contextual Action Prompt & Toast
        // --------------------------------------------------------------------
        if (!game.actionPrompt.empty()) {
            ImGui::SetNextWindowPos(ImVec2(W * 0.5f, H - 64), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
            ImGui::Begin("##Prompt", nullptr, (ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse) | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
            ImGui::TextColored(ImVec4(1.0f, 0.92f, 0.58f, 1.0f), "%s", game.actionPrompt.c_str());
            ImGui::End();
        }
        if (game.toastTimer > 0.0f && !game.toastText.empty()) {
            ImGui::SetNextWindowPos(ImVec2(W * 0.5f, H - 104), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
            ImGui::Begin("##Toast", nullptr, (ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse) | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
            ImGui::TextColored(ImVec4(0.88f, 0.92f, 1.0f, 1.0f), "%s", game.toastText.c_str());
            ImGui::End();
        }
    }

    // ------------------------------------------------------------------------
    // PAUSE / VICTORY / GAME OVER MODALS
    // ------------------------------------------------------------------------
    if (game.phase == fk::GamePhase::Paused) {
        ImGui::SetNextWindowPos(ImVec2(W * 0.5f, H * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(320, 0));
        ImGui::Begin("##Paused", nullptr, (ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse) | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored(ImVec4(0.88f, 0.84f, 1.0f, 1.0f), "PAUSED");
        ImGui::Separator();
        if (ImGui::Button("Resume  [ESC]", ImVec2(-1, 34))) pendingInput.pausePressed = true;
        if (ImGui::Button("Restart  [R]", ImVec2(-1, 34))) pendingInput.restartPressed = true;
        ImGui::End();
    } else if (game.phase == fk::GamePhase::Victory) {
        ImGui::SetNextWindowPos(ImVec2(W * 0.5f, H * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(460, 0));
        ImGui::Begin("##Victory", nullptr, (ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse) | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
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
        ImGui::Begin("##GameOver", nullptr, (ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse) | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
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

    // Advance game simulation
    fk::InputState in{};
    gatherInput(in);
    logic.update(game, in, std::max(frameTimer, 1.0f / 240.0f));

    // Synchronize frame slot (do NOT reset fence until after acquire succeeds!)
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
