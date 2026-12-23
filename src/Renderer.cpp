Oto oba **kompletne, gotowe do podmiany pliki** (już ze wszystkimi poprawkami: `#pragma once`, `orthoRH`/`perspectiveRH`, `flags`, `glm::vec3`, `pipelineLayoutCreateInfo(0u)`, bez `ImGuiWindowFlags_NoDecoration` i na czystym **Vulkan 1.0** pod GTX 760M).

---

### 1. `src/Renderer.h`
```cpp
#pragma once

#include "vulkanexamplebase.h"
#include "GameTypes.h"
#include "ProceduralTextures.h"
#include "ProceduralMeshes.h"
#include "GameLogic.h"

#include <array>
#include <vector>
#include <string>

namespace fk {

struct GPUMesh {
    vks::Buffer vertexBuffer{};
    vks::Buffer indexBuffer{};
    uint32_t indexCount = 0;
};

struct RenderTarget {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_UNDEFINED;
    uint32_t width = 0;
    uint32_t height = 0;
};

struct TextureArrayGPU {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView view = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_UNDEFINED;
};

struct CubemapTarget {
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    VkImageView cubeView = VK_NULL_HANDLE;
    std::array<VkImageView, 6> faceViews{};
    std::array<VkFramebuffer, 6> faceFBs{};
    uint32_t size = 0;
};

struct PointFaceUBO {
    glm::mat4 faceViewProj;
    glm::vec4 lightPosRadius;
};

struct DrawCallItem {
    MeshId mesh = MESH_UNIT_CUBE;
    ObjectPushConstants pc{};
    bool castsShadow = true;
    bool inReflection = true;
};

struct VolumetricItem {
    VolumetricPushConstants pc{};
};

} // namespace fk

class FrankensteinApp : public VulkanExampleBase {
public:
    FrankensteinApp();
    ~FrankensteinApp() override;

    void getEnabledFeatures() override;
    void prepare() override;
    void render() override;
    void windowResized() override;
    void keyPressed(uint32_t keyCode) override;

private:
    fk::GameState game;
    fk::GameLogic logic;
    fk::InputState pendingInput;
    bool uiInitialized = false;

    std::array<fk::GPUMesh, fk::MESH_COUNT> meshes{};
    fk::TextureArrayGPU albedoArray{};
    fk::TextureArrayGPU normalArray{};
    fk::TextureArrayGPU ormArray{};
    fk::RenderTarget dummyBlackTex{};
    VkSampler pbrSampler = VK_NULL_HANDLE;
    VkSampler shadowSampler = VK_NULL_HANDLE;
    VkSampler linearClampSampler = VK_NULL_HANDLE;

    // Per-frame dynamic buffers
    std::array<vks::Buffer, maxConcurrentFrames> frameUBOs{};
    std::array<vks::Buffer, maxConcurrentFrames> reflectUBOs{};
    std::array<std::array<vks::Buffer, 6>, maxConcurrentFrames> pointFaceUBOs{};
    std::array<vks::Buffer, maxConcurrentFrames> fireBuffers{};
    std::array<vks::Buffer, maxConcurrentFrames> particleBuffers{};
    std::array<vks::Buffer, maxConcurrentFrames> lightningBuffers{};

    // Render targets & render passes
    fk::RenderTarget shadowRT{};
    VkRenderPass shadowRenderPass = VK_NULL_HANDLE;
    VkFramebuffer shadowFB = VK_NULL_HANDLE;

    fk::CubemapTarget pointShadowRT{};
    VkRenderPass pointShadowRenderPass = VK_NULL_HANDLE;

    fk::RenderTarget prepassDepthRT{};
    fk::RenderTarget prepassNormalRT{};
    VkRenderPass prepassRenderPass = VK_NULL_HANDLE;
    VkFramebuffer prepassFB = VK_NULL_HANDLE;

    fk::RenderTarget ssaoRT{};
    fk::RenderTarget ssaoBlurART{};
    fk::RenderTarget ssaoBlurBRT{};
    VkRenderPass ssaoRenderPass = VK_NULL_HANDLE;
    VkFramebuffer ssaoFB = VK_NULL_HANDLE;
    VkFramebuffer ssaoBlurAFB = VK_NULL_HANDLE;
    VkFramebuffer ssaoBlurBFB = VK_NULL_HANDLE;
    uint32_t ssaoWidth = 1;
    uint32_t ssaoHeight = 1;

    fk::RenderTarget reflectColorRT{};
    fk::RenderTarget reflectDepthRT{};
    VkRenderPass reflectRenderPass = VK_NULL_HANDLE;
    VkFramebuffer reflectFB = VK_NULL_HANDLE;
    uint32_t reflectWidth = 1;
    uint32_t reflectHeight = 1;

    fk::RenderTarget hdrColorRT{};
    fk::RenderTarget hdrDepthRT{};
    VkRenderPass hdrRenderPass = VK_NULL_HANDLE;
    VkFramebuffer hdrFB = VK_NULL_HANDLE;

    std::array<fk::RenderTarget, fk::BLOOM_MIP_COUNT> bloomMips{};
    std::array<VkFramebuffer, fk::BLOOM_MIP_COUNT> bloomFBs{};
    VkRenderPass bloomDownRenderPass = VK_NULL_HANDLE;
    VkRenderPass bloomUpRenderPass = VK_NULL_HANDLE;

    // Descriptor pool, layouts & sets
    VkDescriptorPool gameDescPool = VK_NULL_HANDLE;

    VkDescriptorSetLayout sceneSetLayout = VK_NULL_HANDLE;
    std::array<VkDescriptorSet, maxConcurrentFrames> sceneDescSets{};
    std::array<VkDescriptorSet, maxConcurrentFrames> reflectDescSets{};

    VkDescriptorSetLayout pointFaceSetLayout = VK_NULL_HANDLE;
    std::array<std::array<VkDescriptorSet, 6>, maxConcurrentFrames> pointFaceDescSets{};

    VkDescriptorSetLayout ssaoSetLayout = VK_NULL_HANDLE;
    std::array<VkDescriptorSet, maxConcurrentFrames> ssaoDescSets{};

    VkDescriptorSetLayout ssaoBlurSetLayout = VK_NULL_HANDLE;
    VkDescriptorSet ssaoBlurADescSet = VK_NULL_HANDLE;
    VkDescriptorSet ssaoBlurBDescSet = VK_NULL_HANDLE;

    VkDescriptorSetLayout volSetLayout = VK_NULL_HANDLE;
    std::array<VkDescriptorSet, maxConcurrentFrames> volDescSets{};

    VkDescriptorSetLayout tex1SetLayout = VK_NULL_HANDLE;
    VkDescriptorSet bloomSrcHDRSet = VK_NULL_HANDLE;
    std::array<VkDescriptorSet, fk::BLOOM_MIP_COUNT> bloomMipSets{};

    VkDescriptorSetLayout postSetLayout = VK_NULL_HANDLE;
    VkDescriptorSet postDescSet = VK_NULL_HANDLE;

    // Pipeline layouts & pipelines
    VkPipelineLayout pbrPipeLayout = VK_NULL_HANDLE;
    VkPipeline shadowPipeline = VK_NULL_HANDLE;
    VkPipeline prepassPipeline = VK_NULL_HANDLE;
    VkPipeline pbrOpaquePipeline = VK_NULL_HANDLE;
    VkPipeline pbrAlphaPipeline = VK_NULL_HANDLE;
    VkPipeline reflectOpaquePipeline = VK_NULL_HANDLE;
    VkPipeline reflectAlphaPipeline = VK_NULL_HANDLE;

    VkPipelineLayout pointShadowPipeLayout = VK_NULL_HANDLE;
    VkPipeline pointShadowPipeline = VK_NULL_HANDLE;

    VkPipelineLayout ssaoPipeLayout = VK_NULL_HANDLE;
    VkPipeline ssaoPipeline = VK_NULL_HANDLE;

    VkPipelineLayout ssaoBlurPipeLayout = VK_NULL_HANDLE;
    VkPipeline ssaoBlurPipeline = VK_NULL_HANDLE;

    VkPipelineLayout skyPipeLayout = VK_NULL_HANDLE;
    VkPipeline skyPipeline = VK_NULL_HANDLE;
    VkPipeline reflectSkyPipeline = VK_NULL_HANDLE;

    VkPipelineLayout volPipeLayout = VK_NULL_HANDLE;
    VkPipeline volPipeline = VK_NULL_HANDLE;

    VkPipeline firePipeline = VK_NULL_HANDLE;
    VkPipeline reflectFirePipeline = VK_NULL_HANDLE;

    VkPipelineLayout billboardPipeLayout = VK_NULL_HANDLE;
    VkPipeline particlePipeline = VK_NULL_HANDLE;
    VkPipeline lightningPipeline = VK_NULL_HANDLE;
    VkPipeline reflectLightningPipeline = VK_NULL_HANDLE;

    VkPipelineLayout bloomPipeLayout = VK_NULL_HANDLE;
    VkPipeline bloomDownPipeline = VK_NULL_HANDLE;
    VkPipeline bloomUpPipeline = VK_NULL_HANDLE;

    VkPipelineLayout postPipeLayout = VK_NULL_HANDLE;
    VkPipeline postPipeline = VK_NULL_HANDLE;

    // Per-frame draw lists
    std::vector<fk::DrawCallItem> opaqueDraws;
    std::vector<fk::DrawCallItem> alphaDraws;
    std::vector<fk::FireInstance> fireInstances;
    std::vector<fk::VolumetricItem> volItems;
    fk::FrameUBO currentUBO{};
    fk::FrameUBO reflectUBO{};

    // Setup helpers
    void createSamplers();
    void createDummyTexture();
    void uploadProceduralTextures();
    void uploadProceduralMeshes();
    void createDynamicBuffers();
    void createRenderPasses();
    void createStaticTargets();
    void createOffscreenTargets();
    void destroyOffscreenTargets();
    void createFramebuffers();
    void createDescriptors();
    void updateOffscreenDescriptors();
    void createPipelines();
    void initGameUI();

    void createImage2D(fk::RenderTarget& rt, uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags usage, VkImageAspectFlags aspect);
    void destroyRenderTarget(fk::RenderTarget& rt);
    void createTextureArray(fk::TextureArrayGPU& tex, const void* data, VkDeviceSize dataSize, uint32_t w, uint32_t h, uint32_t layers, VkFormat fmt);
    void destroyTextureArray(fk::TextureArrayGPU& tex);
    void transitionImage(VkCommandBuffer cmd, VkImage img, VkImageAspectFlags aspect,
                         VkImageLayout oldLayout, VkImageLayout newLayout,
                         VkPipelineStageFlags srcStage, VkAccessFlags srcAccess,
                         VkPipelineStageFlags dstStage, VkAccessFlags dstAccess,
                         uint32_t layerCount = 1);
    VkPipelineShaderStageCreateInfo loadGameShader(const std::string& filename, VkShaderStageFlagBits stage);

    void gatherInput(fk::InputState& in);
    void buildSceneDraws();
    void updateFrameUBO(uint32_t frameIdx);
    void recordCommandBuffer(VkCommandBuffer cmd, uint32_t frameIdx);
    void updateGameHUD();
};
```

---

### 2. `src/Renderer.cpp`
```cpp
#include "Renderer.h"

#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>
#include <cstddef>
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

    for (uint32_t f = 0; f < 6; ++f) {
        if (pointShadowRT.faceFBs[f] != VK_NULL_HANDLE) vkDestroyFramebuffer(device, pointShadowRT.faceFBs[f], nullptr);
        if (pointShadowRT.faceViews[f] != VK_NULL_HANDLE) vkDestroyImageView(device, pointShadowRT.faceViews[f], nullptr);
    }
    if (pointShadowRT.cubeView != VK_NULL_HANDLE) vkDestroyImageView(device, pointShadowRT.cubeView, nullptr);
    if (pointShadowRT.image != VK_NULL_HANDLE) vkDestroyImage(device, pointShadowRT.image, nullptr);
    if (pointShadowRT.memory != VK_NULL_HANDLE) vkFreeMemory(device, pointShadowRT.memory, nullptr);

    destroyRenderTarget(dummyBlackTex);

    auto destroyRP = [&](VkRenderPass& rp) {
        if (rp != VK_NULL_HANDLE) { vkDestroyRenderPass(device, rp, nullptr); rp = VK_NULL_HANDLE; }
    };
    destroyRP(shadowRenderPass);
    destroyRP(pointShadowRenderPass);
    destroyRP(prepassRenderPass);
    destroyRP(ssaoRenderPass);
    destroyRP(reflectRenderPass);
    destroyRP(hdrRenderPass);
    destroyRP(bloomDownRenderPass);
    destroyRP(bloomUpRenderPass);

    auto destroyPipe = [&](VkPipeline& p) {
        if (p != VK_NULL_HANDLE) { vkDestroyPipeline(device, p, nullptr); p = VK_NULL_HANDLE; }
    };
    auto destroyLayout = [&](VkPipelineLayout& l) {
        if (l != VK_NULL_HANDLE) { vkDestroyPipelineLayout(device, l, nullptr); l = VK_NULL_HANDLE; }
    };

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
    auto destroyDSL = [&](VkDescriptorSetLayout& l) {
        if (l != VK_NULL_HANDLE) { vkDestroyDescriptorSetLayout(device, l, nullptr); l = VK_NULL_HANDLE; }
    };
    destroyDSL(sceneSetLayout);
    destroyDSL(pointFaceSetLayout);
    destroyDSL(ssaoSetLayout);
    destroyDSL(ssaoBlurSetLayout);
    destroyDSL(volSetLayout);
    destroyDSL(tex1SetLayout);
    destroyDSL(postSetLayout);

    for (auto& m : meshes) {
        m.vertexBuffer.destroy();
        m.indexBuffer.destroy();
    }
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

void FrankensteinApp::createDummyTexture() {
    createImage2D(dummyBlackTex, 1, 1, VK_FORMAT_R16G16B16A16_SFLOAT,
        VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);

    VkCommandBuffer cmd = vulkanDevice->createCommandBuffer(VK_COMMAND_BUFFER_LEVEL_PRIMARY, true);
    transitionImage(cmd, dummyBlackTex.image, VK_IMAGE_ASPECT_COLOR_BIT,
        VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0,
        VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT);
    VkClearColorValue zero{};
    VkImageSubresourceRange range{ VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
    vkCmdClearColorImage(cmd, dummyBlackTex.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &zero, 1, &range);
    transitionImage(cmd, dummyBlackTex.image, VK_IMAGE_ASPECT_COLOR_BIT,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT);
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
    transitionImage(cmd, tex.image, VK_IMAGE_ASPECT_COLOR_BIT,
        VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
        VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0,
        VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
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

    transitionImage(cmd, tex.image, VK_IMAGE_ASPECT_COLOR_BIT,
        VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
        VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT,
        VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT,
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
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            &frameUBOs[i], sizeof(fk::FrameUBO)));
        VK_CHECK_RESULT(frameUBOs[i].map());

        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            &reflectUBOs[i], sizeof(fk::FrameUBO)));
        VK_CHECK_RESULT(reflectUBOs[i].map());

        for (uint32_t f = 0; f < 6; ++f) {
            VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
                &pointFaceUBOs[i][f], sizeof(fk::PointFaceUBO)));
            VK_CHECK_RESULT(pointFaceUBOs[i][f].map());
        }

        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            &fireBuffers[i], sizeof(fk::FireInstance) * fk::MAX_FIRE_FLAMES));
        VK_CHECK_RESULT(fireBuffers[i].map());

        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            &particleBuffers[i], sizeof(fk::ParticleVertex) * fk::MAX_PARTICLES));
        VK_CHECK_RESULT(particleBuffers[i].map());

        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
            &lightningBuffers[i], sizeof(fk::LightningVertex) * fk::MAX_LIGHTNING_VERTS));
        VK_CHECK_RESULT(lightningBuffers[i].map());
    }
}

void FrankensteinApp::createRenderPasses() {
    auto makeDepthOnlyRP = [&](VkRenderPass& outRP) {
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
        deps[0] = { VK_SUBPASS_EXTERNAL, 0, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, 0 };
        deps[1] = { 0, VK_SUBPASS_EXTERNAL, VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, 0 };

        VkRenderPassCreateInfo rpci{};
        rpci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpci.attachmentCount = 1;
        rpci.pAttachments = &att;
        rpci.subpassCount = 1;
        rpci.pSubpasses = &sub;
        rpci.dependencyCount = static_cast<uint32_t>(deps.size());
        rpci.pDependencies = deps.data();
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
        sub.colorAttachmentCount = 1;
        sub.pColorAttachments = &cRef;
        sub.pDepthStencilAttachment = &dRef;

        std::array<VkSubpassDependency, 2> deps{};
        deps[0] = { VK_SUBPASS_EXTERNAL, 0, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, 0 };
        deps[1] = { 0, VK_SUBPASS_EXTERNAL, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_LATE_FRAGMENT_TESTS_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, 0 };

        VkRenderPassCreateInfo rpci{};
        rpci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpci.attachmentCount = static_cast<uint32_t>(atts.size());
        rpci.pAttachments = atts.data();
        rpci.subpassCount = 1;
        rpci.pSubpasses = &sub;
        rpci.dependencyCount = static_cast<uint32_t>(deps.size());
        rpci.pDependencies = deps.data();
        VK_CHECK_RESULT(vkCreateRenderPass(device, &rpci, nullptr, &prepassRenderPass));
    }

    auto makeColorOnlyRP = [&](VkRenderPass& outRP, VkFormat fmt, VkAttachmentLoadOp loadOp, VkImageLayout initLayout) {
        VkAttachmentDescription att{ 0, fmt, VK_SAMPLE_COUNT_1_BIT, loadOp, VK_ATTACHMENT_STORE_OP_STORE, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, initLayout, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkAttachmentReference cRef{ 0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
        VkSubpassDescription sub{};
        sub.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        sub.colorAttachmentCount = 1;
        sub.pColorAttachments = &cRef;

        std::array<VkSubpassDependency, 2> deps{};
        deps[0] = { VK_SUBPASS_EXTERNAL, 0, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | (loadOp == VK_ATTACHMENT_LOAD_OP_LOAD ? VK_ACCESS_COLOR_ATTACHMENT_READ_BIT : 0u), 0 };
        deps[1] = { 0, VK_SUBPASS_EXTERNAL, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, 0 };

        VkRenderPassCreateInfo rpci{};
        rpci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpci.attachmentCount = 1;
        rpci.pAttachments = &att;
        rpci.subpassCount = 1;
        rpci.pSubpasses = &sub;
        rpci.dependencyCount = static_cast<uint32_t>(deps.size());
        rpci.pDependencies = deps.data();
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
        sub.colorAttachmentCount = 1;
        sub.pColorAttachments = &cRef;
        sub.pDepthStencilAttachment = &dRef;

        std::array<VkSubpassDependency, 2> deps{};
        deps[0] = { VK_SUBPASS_EXTERNAL, 0, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT | VK_PIPELINE_STAGE_EARLY_FRAGMENT_TESTS_BIT, VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT | VK_ACCESS_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT, 0 };
        deps[1] = { 0, VK_SUBPASS_EXTERNAL, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, 0 };

        VkRenderPassCreateInfo rpci{};
        rpci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpci.attachmentCount = static_cast<uint32_t>(atts.size());
        rpci.pAttachments = atts.data();
        rpci.subpassCount = 1;
        rpci.pSubpasses = &sub;
        rpci.dependencyCount = static_cast<uint32_t>(deps.size());
        rpci.pDependencies = deps.data();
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
    fbci.attachmentCount = 1;
    fbci.pAttachments = &shadowRT.view;
    fbci.width = fk::SHADOW_MAP_SIZE;
    fbci.height = fk::SHADOW_MAP_SIZE;
    fbci.layers = 1;
    VK_CHECK_RESULT(vkCreateFramebuffer(device, &fbci, nullptr, &shadowFB));

    pointShadowRT.size = fk::POINT_SHADOW_SIZE;
    VkImageCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ci.flags = VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
    ci.imageType = VK_IMAGE_TYPE_2D;
    ci.format = VK_FORMAT_D32_SFLOAT;
    ci.extent = { pointShadowRT.size, pointShadowRT.size, 1 };
    ci.mipLevels = 1;
    ci.arrayLayers = 6;
    ci.samples = VK_SAMPLE_COUNT_1_BIT;
    ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    ci.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
    ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VK_CHECK_RESULT(vkCreateImage(device, &ci, nullptr, &pointShadowRT.image));

    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements(device, pointShadowRT.image, &req);
    VkMemoryAllocateInfo mai{};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = req.size;
    mai.memoryTypeIndex = vulkanDevice->getMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VK_CHECK_RESULT(vkAllocateMemory(device, &mai, nullptr, &pointShadowRT.memory));
    VK_CHECK_RESULT(vkBindImageMemory(device, pointShadowRT.image, pointShadowRT.memory, 0));

    VkImageViewCreateInfo cvi{};
    cvi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    cvi.image = pointShadowRT.image;
    cvi.viewType = VK_IMAGE_VIEW_TYPE_CUBE;
    cvi.format = VK_FORMAT_D32_SFLOAT;
    cvi.subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 6 };
    VK_CHECK_RESULT(vkCreateImageView(device, &cvi, nullptr, &pointShadowRT.cubeView));

    for (uint32_t f = 0; f < 6; ++f) {
        VkImageViewCreateInfo fvi{};
        fvi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        fvi.image = pointShadowRT.image;
        fvi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        fvi.format = VK_FORMAT_D32_SFLOAT;
        fvi.subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, f, 1 };
        VK_CHECK_RESULT(vkCreateImageView(device, &fvi, nullptr, &pointShadowRT.faceViews[f]));

        VkFramebufferCreateInfo ffb = vks::initializers::framebufferCreateInfo();
        ffb.renderPass = pointShadowRenderPass;
        ffb.attachmentCount = 1;
        ffb.pAttachments = &pointShadowRT.faceViews[f];
        ffb.width = pointShadowRT.size;
        ffb.height = pointShadowRT.size;
        ffb.layers = 1;
        VK_CHECK_RESULT(vkCreateFramebuffer(device, &ffb, nullptr, &pointShadowRT.faceFBs[f]));
    }
}

void FrankensteinApp::createOffscreenTargets() {
    uint32_t w = std::max(1u, width);
    uint32_t h = std::max(1u, height);
    ssaoWidth = std::max(1u, w / 2);
    ssaoHeight = std::max(1u, h / 2);
    reflectWidth = std::max(1u, w / 2);
    reflectHeight = std::max(1u, h / 2);

    createImage2D(prepassNormalRT, w, h, VK_FORMAT_R16G16B16A16_SFLOAT,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    createImage2D(prepassDepthRT, w, h, VK_FORMAT_D32_SFLOAT,
        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);

    createImage2D(ssaoRT, ssaoWidth, ssaoHeight, VK_FORMAT_R8_UNORM,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    createImage2D(ssaoBlurART, ssaoWidth, ssaoHeight, VK_FORMAT_R8_UNORM,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    createImage2D(ssaoBlurBRT, ssaoWidth, ssaoHeight, VK_FORMAT_R8_UNORM,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);

    createImage2D(reflectColorRT, reflectWidth, reflectHeight, VK_FORMAT_R16G16B16A16_SFLOAT,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    createImage2D(reflectDepthRT, reflectWidth, reflectHeight, VK_FORMAT_D32_SFLOAT,
        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);

    createImage2D(hdrColorRT, w, h, VK_FORMAT_R16G16B16A16_SFLOAT,
        VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
    createImage2D(hdrDepthRT, w, h, VK_FORMAT_D32_SFLOAT,
        VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);

    uint32_t mw = std::max(1u, w / 2);
    uint32_t mh = std::max(1u, h / 2);
    for (uint32_t m = 0; m < fk::BLOOM_MIP_COUNT; ++m) {
        createImage2D(bloomMips[m], mw, mh, VK_FORMAT_R16G16B16A16_SFLOAT,
            VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_COLOR_BIT);
        mw = std::max(1u, mw / 2);
        mh = std::max(1u, mh / 2);
    }

    createFramebuffers();
}

void FrankensteinApp::createFramebuffers() {
    {
        std::array<VkImageView, 2> atts = { prepassNormalRT.view, prepassDepthRT.view };
        VkFramebufferCreateInfo fb = vks::initializers::framebufferCreateInfo();
        fb.renderPass = prepassRenderPass;
        fb.attachmentCount = 2;
        fb.pAttachments = atts.data();
        fb.width = prepassNormalRT.width;
        fb.height = prepassNormalRT.height;
        fb.layers = 1;
        VK_CHECK_RESULT(vkCreateFramebuffer(device, &fb, nullptr, &prepassFB));
    }
    auto makeSingleFB = [&](VkRenderPass rp, VkImageView v, uint32_t w, uint32_t h, VkFramebuffer& outFB) {
        VkFramebufferCreateInfo fb = vks::initializers::framebufferCreateInfo();
        fb.renderPass = rp;
        fb.attachmentCount = 1;
        fb.pAttachments = &v;
        fb.width = w;
        fb.height = h;
        fb.layers = 1;
        VK_CHECK_RESULT(vkCreateFramebuffer(device, &fb, nullptr, &outFB));
    };
    makeSingleFB(ssaoRenderPass, ssaoRT.view, ssaoWidth, ssaoHeight, ssaoFB);
    makeSingleFB(ssaoRenderPass, ssaoBlurART.view, ssaoWidth, ssaoHeight, ssaoBlurAFB);
    makeSingleFB(ssaoRenderPass, ssaoBlurBRT.view, ssaoWidth, ssaoHeight, ssaoBlurBFB);

    {
        std::array<VkImageView, 2> atts = { reflectColorRT.view, reflectDepthRT.view };
        VkFramebufferCreateInfo fb = vks::initializers::framebufferCreateInfo();
        fb.renderPass = reflectRenderPass;
        fb.attachmentCount = 2;
        fb.pAttachments = atts.data();
        fb.width = reflectWidth;
        fb.height = reflectHeight;
        fb.layers = 1;
        VK_CHECK_RESULT(vkCreateFramebuffer(device, &fb, nullptr, &reflectFB));
    }
    {
        std::array<VkImageView, 2> atts = { hdrColorRT.view, hdrDepthRT.view };
        VkFramebufferCreateInfo fb = vks::initializers::framebufferCreateInfo();
        fb.renderPass = hdrRenderPass;
        fb.attachmentCount = 2;
        fb.pAttachments = atts.data();
        fb.width = hdrColorRT.width;
        fb.height = hdrColorRT.height;
        fb.layers = 1;
        VK_CHECK_RESULT(vkCreateFramebuffer(device, &fb, nullptr, &hdrFB));
    }
    for (uint32_t m = 0; m < fk::BLOOM_MIP_COUNT; ++m) {
        makeSingleFB(bloomDownRenderPass, bloomMips[m].view, bloomMips[m].width, bloomMips[m].height, bloomFBs[m]);
    }
}

void FrankensteinApp::destroyOffscreenTargets() {
    auto destroyFB = [&](VkFramebuffer& fb) {
        if (fb != VK_NULL_HANDLE) { vkDestroyFramebuffer(device, fb, nullptr); fb = VK_NULL_HANDLE; }
    };
    destroyFB(prepassFB);
    destroyFB(ssaoFB);
    destroyFB(ssaoBlurAFB);
    destroyFB(ssaoBlurBFB);
    destroyFB(reflectFB);
    destroyFB(hdrFB);
    for (uint32_t m = 0; m < fk::BLOOM_MIP_COUNT; ++m) destroyFB(bloomFBs[m]);

    destroyRenderTarget(prepassNormalRT);
    destroyRenderTarget(prepassDepthRT);
    destroyRenderTarget(ssaoRT);
    destroyRenderTarget(ssaoBlurART);
    destroyRenderTarget(ssaoBlurBRT);
    destroyRenderTarget(reflectColorRT);
    destroyRenderTarget(reflectDepthRT);
    destroyRenderTarget(hdrColorRT);
    destroyRenderTarget(hdrDepthRT);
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
    for (uint32_t m = 0; m < fk::BLOOM_MIP_COUNT; ++m) {
        VK_CHECK_RESULT(vkAllocateDescriptorSets(device, &t1Ai, &bloomMipSets[m]));
    }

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

    VkPipelineColorBlendAttachmentState pureAddAtt{};
    pureAddAtt.blendEnable = VK_TRUE;
    pureAddAtt.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
    pureAddAtt.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
    pureAddAtt.colorBlendOp = VK_BLEND_OP_ADD;
    pureAddAtt.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    pureAddAtt.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    pureAddAtt.alphaBlendOp = VK_BLEND_OP_ADD;
    pureAddAtt.colorWriteMask = 0xF;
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

    // VK_CULL_MODE_NONE fixes inverted cylinder/torus winding & planar reflection flip!
    auto rastNone = vks::initializers::pipelineRasterizationStateCreateInfo(VK_POLYGON_MODE_FILL, VK_CULL_MODE_NONE, VK_FRONT_FACE_CLOCKWISE);

    // 1. PBR + Shadow + Prepass Pipeline Layout
    {
        auto pc = vks::initializers::pushConstantRange(VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, sizeof(fk::ObjectPushConstants), 0);
        auto lci = vks::initializers::pipelineLayoutCreateInfo(&sceneSetLayout, 1);
        lci.pushConstantRangeCount = 1;
        lci.pPushConstantRanges = &pc;
        VK_CHECK_RESULT(vkCreatePipelineLayout(device, &lci, nullptr, &pbrPipeLayout));
    }

    // Directional Shadow Pipeline
    {
        std::array<VkPipelineShaderStageCreateInfo, 2> st = {
            loadGameShader("shadow.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadGameShader("shadow.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT),
        };
        auto rast = rastNone;
        rast.depthBiasEnable = VK_TRUE;
        auto ds = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_TRUE, VK_COMPARE_OP_LESS_OR_EQUAL);
        auto emptyCB = vks::initializers::pipelineColorBlendStateCreateInfo(0, nullptr);
        std::vector<VkDynamicState> shDyn = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR, VK_DYNAMIC_STATE_DEPTH_BIAS };
        auto shDynState = vks::initializers::pipelineDynamicStateCreateInfo(shDyn);

        auto pci = vks::initializers::pipelineCreateInfo(pbrPipeLayout, shadowRenderPass);
        pci.stageCount = 2; pci.pStages = st.data();
        pci.pVertexInputState = &meshVI; pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rast;
        pci.pMultisampleState = &msState; pci.pDepthStencilState = &ds;
        pci.pColorBlendState = &emptyCB; pci.pDynamicState = &shDynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &shadowPipeline));
    }

    // Point-Light Cubemap Shadow Pipeline
    {
        auto pc = vks::initializers::pushConstantRange(VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, sizeof(fk::ObjectPushConstants), 0);
        auto lci = vks::initializers::pipelineLayoutCreateInfo(&pointFaceSetLayout, 1);
        lci.pushConstantRangeCount = 1;
        lci.pPushConstantRanges = &pc;
        VK_CHECK_RESULT(vkCreatePipelineLayout(device, &lci, nullptr, &pointShadowPipeLayout));

        std::array<VkPipelineShaderStageCreateInfo, 2> st = {
            loadGameShader("point_shadow.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadGameShader("point_shadow.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT),
        };
        auto ds = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_TRUE, VK_COMPARE_OP_LESS_OR_EQUAL);
        auto emptyCB = vks::initializers::pipelineColorBlendStateCreateInfo(0, nullptr);

        auto pci = vks::initializers::pipelineCreateInfo(pointShadowPipeLayout, pointShadowRenderPass);
        pci.stageCount = 2; pci.pStages = st.data();
        pci.pVertexInputState = &meshVI; pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rastNone;
        pci.pMultisampleState = &msState; pci.pDepthStencilState = &ds;
        pci.pColorBlendState = &emptyCB; pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &pointShadowPipeline));
    }

    // Prepass Pipeline
    {
        std::array<VkPipelineShaderStageCreateInfo, 2> st = {
            loadGameShader("prepass.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadGameShader("prepass.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT),
        };
        auto ds = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_TRUE, VK_COMPARE_OP_LESS_OR_EQUAL);
        auto pci = vks::initializers::pipelineCreateInfo(pbrPipeLayout, prepassRenderPass);
        pci.stageCount = 2; pci.pStages = st.data();
        pci.pVertexInputState = &meshVI; pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rastNone;
        pci.pMultisampleState = &msState; pci.pDepthStencilState = &ds;
        pci.pColorBlendState = &noBlend; pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &prepassPipeline));
    }

    // SSAO + Bilateral Blur Pipelines
    {
        auto lci = vks::initializers::pipelineLayoutCreateInfo(&ssaoSetLayout, 1);
        VK_CHECK_RESULT(vkCreatePipelineLayout(device, &lci, nullptr, &ssaoPipeLayout));
        std::array<VkPipelineShaderStageCreateInfo, 2> st = {
            loadGameShader("bloom_bright.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadGameShader("ssao.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT),
        };
        auto ds = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_FALSE, VK_FALSE, VK_COMPARE_OP_ALWAYS);
        auto pci = vks::initializers::pipelineCreateInfo(ssaoPipeLayout, ssaoRenderPass);
        pci.stageCount = 2; pci.pStages = st.data();
        pci.pVertexInputState = &emptyVI; pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rastNone;
        pci.pMultisampleState = &msState; pci.pDepthStencilState = &ds;
        pci.pColorBlendState = &noBlend; pci.pDynamicState = &dynState;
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
        pci.stageCount = 2; pci.pStages = st.data();
        pci.pVertexInputState = &emptyVI; pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rastNone;
        pci.pMultisampleState = &msState; pci.pDepthStencilState = &ds;
        pci.pColorBlendState = &noBlend; pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &ssaoBlurPipeline));
    }

    // PBR Opaque/Alpha Pipelines (Main HDR & Planar Reflection)
    {
        std::array<VkPipelineShaderStageCreateInfo, 2> st = {
            loadGameShader("pbr.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadGameShader("pbr.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT),
        };
        auto dsOpaque = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_TRUE, VK_COMPARE_OP_LESS_OR_EQUAL);
        auto dsAlpha  = vks::initializers::pipelineDepthStencilStateCreateInfo(VK_TRUE, VK_FALSE, VK_COMPARE_OP_LESS_OR_EQUAL);

        auto pci = vks::initializers::pipelineCreateInfo(pbrPipeLayout, hdrRenderPass);
        pci.stageCount = 2; pci.pStages = st.data();
        pci.pVertexInputState = &meshVI; pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rastNone;
        pci.pMultisampleState = &msState; pci.pDepthStencilState = &dsOpaque;
        pci.pColorBlendState = &noBlend; pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &pbrOpaquePipeline));

        pci.pDepthStencilState = &dsAlpha;
        pci.pColorBlendState = &alphaBlend;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &pbrAlphaPipeline));

        pci.renderPass = reflectRenderPass;
        pci.pDepthStencilState = &dsOpaque;
        pci.pColorBlendState = &noBlend;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &reflectOpaquePipeline));

        pci.pDepthStencilState = &dsAlpha;
        pci.pColorBlendState = &alphaBlend;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &reflectAlphaPipeline));
    }

    // Sky Pipelines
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
        pci.stageCount = 2; pci.pStages = st.data();
        pci.pVertexInputState = &emptyVI; pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rastNone;
        pci.pMultisampleState = &msState; pci.pDepthStencilState = &ds;
        pci.pColorBlendState = &noBlend; pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &skyPipeline));

        pci.renderPass = reflectRenderPass;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &reflectSkyPipeline));
    }

    // Volumetric Light Shafts & Ground Mist Pipeline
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
        pci.stageCount = 2; pci.pStages = st.data();
        pci.pVertexInputState = &emptyVI; pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rastNone;
        pci.pMultisampleState = &msState; pci.pDepthStencilState = &ds;
        pci.pColorBlendState = &addBlend; pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &volPipeline));
    }

    // Volumetric Fire Pipelines (reuses sceneSetLayout binding 0 UBO)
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
        pci.stageCount = 2; pci.pStages = st.data();
        pci.pVertexInputState = &vi; pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rastNone;
        pci.pMultisampleState = &msState; pci.pDepthStencilState = &ds;
        pci.pColorBlendState = &addBlend; pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &firePipeline));

        pci.renderPass = reflectRenderPass;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &reflectFirePipeline));
    }

    // Particle & Lightning Pipelines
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
        pci.stageCount = 2; pci.pStages = st.data();
        pci.pVertexInputState = &vi; pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rastNone;
        pci.pMultisampleState = &msState; pci.pDepthStencilState = &ds;
        pci.pColorBlendState = &alphaBlend; pci.pDynamicState = &dynState;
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
        pci.stageCount = 2; pci.pStages = st.data();
        pci.pVertexInputState = &vi; pci.pInputAssemblyState = &lineIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rastNone;
        pci.pMultisampleState = &msState; pci.pDepthStencilState = &ds;
        pci.pColorBlendState = &addBlend; pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &lightningPipeline));

        pci.renderPass = reflectRenderPass;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &reflectLightningPipeline));
    }

    // 5-Mip Dual-Kawase Bloom Down/Up Pipelines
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
        pci.stageCount = 2; pci.pStages = stDown.data();
        pci.pVertexInputState = &emptyVI; pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rastNone;
        pci.pMultisampleState = &msState; pci.pDepthStencilState = &ds;
        pci.pColorBlendState = &noBlend; pci.pDynamicState = &dynState;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &bloomDownPipeline));

        std::array<VkPipelineShaderStageCreateInfo, 2> stUp = {
            loadGameShader("bloom_bright.vert.spv", VK_SHADER_STAGE_VERTEX_BIT),
            loadGameShader("bloom_up.frag.spv", VK_SHADER_STAGE_FRAGMENT_BIT),
        };
        pci.pStages = stUp.data();
        pci.renderPass = bloomUpRenderPass;
        pci.pColorBlendState = &pureAddBlend;
        VK_CHECK_RESULT(vkCreateGraphicsPipelines(device, pipelineCache, 1, &pci, nullptr, &bloomUpPipeline));
    }

    // Final Post Composite Pipeline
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
        pci.stageCount = 2; pci.pStages = st.data();
        pci.pVertexInputState = &emptyVI; pci.pInputAssemblyState = &triIA;
        pci.pViewportState = &vpState; pci.pRasterizationState = &rastNone;
        pci.pMultisampleState = &msState; pci.pDepthStencilState = &ds;
        pci.pColorBlendState = &noBlend; pci.pDynamicState = &dynState;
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

    // Moody gothic aged-brass ImGui theme
    ImGuiStyle& st = ImGui::GetStyle();
    st.WindowRounding = 5.0f;
    st.FrameRounding = 4.0f;
    st.WindowBorderSize = 1.0f;
    st.Colors[ImGuiCol_WindowBg]      = ImVec4(0.035f, 0.032f, 0.055f, 0.86f);
    st.Colors[ImGuiCol_Border]        = ImVec4(0.62f, 0.50f, 0.28f, 0.65f);
    st.Colors[ImGuiCol_Text]          = ImVec4(0.95f, 0.92f, 0.86f, 1.0f);
    st.Colors[ImGuiCol_Button]        = ImVec4(0.24f, 0.16f, 0.30f, 0.90f);
    st.Colors[ImGuiCol_ButtonHovered] = ImVec4(0.45f, 0.30f, 0.55f, 0.95f);
    st.Colors[ImGuiCol_ButtonActive]  = ImVec4(0.60f, 0.40f, 0.72f, 1.0f);
}

void FrankensteinApp::prepare() {
    VulkanExampleBase::prepare();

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

    glm::vec3 target(0.0f, 0.85f, -0.25f);
    glm::vec3 camPos = target + glm::vec3(16.0f, 14.5f, 16.0f);
    float halfH = 7.45f;
    float halfW = halfH * aspect;

    glm::mat4 view = glm::lookAt(camPos, target, glm::vec3(0.0f, 1.0f, 0.0f));
    glm::mat4 proj = glm::orthoRH(-halfW, halfW, -halfH, halfH, 1.0f, 65.0f);
    proj[1][1] *= -1.0f;

    glm::vec3 refCamPos(camPos.x, -camPos.y, camPos.z);
    glm::vec3 refTarget(target.x, -target.y, target.z);
    glm::mat4 refView = glm::lookAt(refCamPos, refTarget, glm::vec3(0.0f, 1.0f, 0.0f));
    glm::mat4 refViewProj = proj * refView;

    // Moon shines from open South-East side across room onto floor & North/West brick walls
    glm::vec3 moonDir = glm::normalize(glm::vec3(0.56f, 0.74f, 0.36f));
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

    float moonInt = r.outdoor ? 1.85f : (r.zone == fk::ZoneType::Crypt ? 0.14f : 0.42f);
    currentUBO.moonDirIntensity = glm::vec4(moonDir, moonInt);
    currentUBO.moonColorFlash = glm::vec4(0.56f, 0.68f, 1.0f, game.lightningFlash);

    glm::vec3 ambient = r.outdoor ? glm::vec3(0.028f, 0.036f, 0.072f)
        : (r.zone == fk::ZoneType::Crypt ? glm::vec3(0.012f, 0.016f, 0.022f)
        : (r.zone == fk::ZoneType::Sanctuary ? glm::vec3(0.048f, 0.078f, 0.115f)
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
            pushLight(e.pos + glm::vec3(0.0f, 1.0f, 0.0f), glm::vec3(0.24f, 0.95f, 0.78f), 3.4f, 6.0f);
        }
    }

    // Select primary shadow-casting point light (player lamp or strongest brazier/torch)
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

    currentUBO.counts = glm::ivec4(
        lCount,
        r.outdoor ? 1 : 0,
        game.inSanctuary ? 1 : 0,
        game.phase == fk::GamePhase::Victory ? 1 : 0
    );

    memcpy(frameUBOs[frameIdx].mapped, &currentUBO, sizeof(fk::FrameUBO));

    reflectUBO = currentUBO;
    reflectUBO.view = refView;
    reflectUBO.viewProj = refViewProj;
    reflectUBO.camPosTime = glm::vec4(refCamPos, game.totalTime);
    memcpy(reflectUBOs[frameIdx].mapped, &reflectUBO, sizeof(fk::FrameUBO));

    if (psRad > 0.1f) {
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
    glm::vec3 floorTint(0.88f);
    glm::vec3 wallTint(0.92f);
    if (r.zone == fk::ZoneType::Graveyard) {
        floorTex = fk::TEX_GRAVEYARD_DIRT;
        wallTex  = fk::TEX_GOTHIC_BRICK;
        floorTint = glm::vec3(0.85f, 0.90f, 0.82f);
    } else if (r.zone == fk::ZoneType::Crypt) {
        floorTex = fk::TEX_CRYPT_STONE;
        wallTex  = fk::TEX_CRYPT_STONE;
        floorTint = glm::vec3(0.75f, 0.84f, 0.82f);
    } else if (r.zone == fk::ZoneType::Sanctuary) {
        floorTex = fk::TEX_MARBLE;
        wallTex  = fk::TEX_PLASTER;
        floorTint = glm::vec3(0.90f, 0.95f, 1.0f);
    } else if (r.zone == fk::ZoneType::TowerLab) {
        floorTex = fk::TEX_MARBLE;
        wallTex  = fk::TEX_GOTHIC_BRICK;
        floorTint = glm::vec3(0.82f, 0.84f, 0.92f);
    }

    // 0. Deep shadowed Diorama Foundation Skirt underneath slab
    opaqueDraws.push_back({ fk::MESH_DIORAMA_SKIRT,
        makePC(glm::mat4(1.0f), {0.38f,0.36f,0.42f,1}, {0,0,0,fk::TEX_GOTHIC_BRICK}, 0.95f, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV, 0.0f, 0.1f),
        false, false });

    // 1. Floor grid (clean world-space box-projected UVs with POM!)
    for (int z = 0; z < fk::ROOM_D; ++z) {
        for (int x = 0; x < fk::ROOM_W; ++x) {
            float wx = fk::ROOM_MIN_X + (x + 0.5f) * fk::TILE_SIZE;
            float wz = fk::ROOM_MIN_Z + (z + 0.5f) * fk::TILE_SIZE;
            float tileTex = floorTex;
            glm::vec3 tint = floorTint;
            if (r.zone == fk::ZoneType::Graveyard && (std::abs(wx) < 1.6f || std::abs(wz) < 1.5f)) {
                tileTex = fk::TEX_FLAGSTONE;
                tint = glm::vec3(0.86f, 0.90f, 0.98f);
            }
            opaqueDraws.push_back({ fk::MESH_FLOOR_TILE,
                makePC(makeTransform({wx, 0.0f, wz}), glm::vec4(tint, 1.0f), glm::vec4(0,0,0,tileTex), 0.95f, 1.0f, 1.0f, fk::MAT_FLAG_WORLD_UV, 0.03f, 0.12f),
                false, false });
        }
    }

    // 2. Corner gothic buttress pillars
    for (float sx : { fk::ROOM_MIN_X, fk::ROOM_MAX_X }) {
        for (float sz : { fk::ROOM_MIN_Z, fk::ROOM_MAX_Z }) {
            bool isFarCorner = (sz < 0.0f && sx < 0.0f) || (sz < 0.0f && sx > 0.0f) || (sx < 0.0f && sz > 0.0f);
            float sy = isFarCorner ? 1.0f : 0.24f;
            opaqueDraws.push_back({ fk::MESH_BUTTRESS,
                makePC(makeTransform({sx, 0.0f, sz}, 0.0f, {0.82f, sy, 0.82f}), glm::vec4(wallTint * 0.92f, 1.0f), glm::vec4(0,0,0,wallTex), 0.95f, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV, 0.0f, 0.22f),
                isFarCorner, isFarCorner });
        }
    }

    // 3. Walls (North & West FULL tall walls + iron fence spikes outdoors; South & East LOW cutaway curbs)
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
            bool inDoor = (door.state != fk::DoorState::Solid) && (std::abs(coord) < fk::DOOR_HALF_W + 0.15f);
            if (inDoor) continue;

            glm::vec3 p = horiz
                ? glm::vec3(coord, 0.0f, (d == fk::Direction::North) ? fk::ROOM_MIN_Z : fk::ROOM_MAX_Z)
                : glm::vec3((d == fk::Direction::West) ? fk::ROOM_MIN_X : fk::ROOM_MAX_X, 0.0f, coord);

            opaqueDraws.push_back({ segMesh,
                makePC(makeTransform(p, wallYaw), glm::vec4(wallTint, 1.0f), glm::vec4(0,0,0,wallTex), 1.0f, 1.0f, 1.0f, flags, 0.03f, 0.18f),
                !isNear, !isNear });

            // Wrought-iron cemetery fence spikes atop tall outdoor walls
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
                        glm::vec4(lc * 0.85f, 1.0f), glm::vec4(lc * 0.32f, fk::TEX_WOOD_PLANKS), 0.60f, 0.45f, 1.0f, 0.0f, 0.0f, 0.55f),
                    !isNear, !isNear });
            } else if (door.state == fk::DoorState::Cracked) {
                float crScaleY = isNear ? 0.35f : 1.0f;
                opaqueDraws.push_back({ fk::MESH_WALL_CRACKED,
                    makePC(makeTransform(dp, wallYaw, {1.0f, crScaleY, 1.0f}),
                        glm::vec4(0.76f, 0.72f, 0.68f, 1.0f), glm::vec4(0.14f, 0.10f, 0.05f, fk::TEX_CRYPT_STONE), 1.0f, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV, 0.02f, 0.25f),
                    !isNear, !isNear });
            } else if (door.state == fk::DoorState::Open) {
                opaqueDraws.push_back({ fk::MESH_THRESHOLD_STEP,
                    makePC(makeTransform(dp, wallYaw), glm::vec4(0.86f, 0.86f, 0.92f, 1.0f), glm::vec4(0.06f, 0.08f, 0.14f, fk::TEX_FLAGSTONE), 0.72f, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV, 0.0f, 0.28f),
                    false, true });
            }
        }
    };

    for (int d = 0; d < 4; ++d) addWallRun(static_cast<fk::Direction>(d));

    // Swirling low-lying volumetric FBM ground mist sheets
    if (r.zone == fk::ZoneType::Graveyard || r.zone == fk::ZoneType::Crypt || r.zone == fk::ZoneType::Sanctuary || r.zone == fk::ZoneType::TowerLab) {
        glm::vec3 mCol = (r.zone == fk::ZoneType::Sanctuary) ? glm::vec3(0.28f, 0.56f, 0.72f)
                       : (r.zone == fk::ZoneType::Crypt ? glm::vec3(0.16f, 0.28f, 0.26f)
                       : (r.zone == fk::ZoneType::TowerLab ? glm::vec3(0.28f, 0.24f, 0.52f)
                       : glm::vec3(0.18f, 0.24f, 0.38f)));
        volItems.push_back({ { glm::vec4(-1.8f, 0.22f,  1.2f, 5.2f), glm::vec4(mCol, 1.0f) } });
        volItems.push_back({ { glm::vec4( 2.2f, 0.34f, -1.6f, 4.8f), glm::vec4(mCol, 1.0f) } });
    }

    // 4. All 23 PropTypes
    for (const auto& pr : r.props) {
        glm::mat4 m = makeTransform(pr.pos, pr.yaw, pr.scale);
        switch (pr.type) {
            case fk::PropType::Gravestone:
                opaqueDraws.push_back({ fk::MESH_GRAVESTONE, makePC(m, {0.72f,0.74f,0.78f,1}, {0,0,0,fk::TEX_GOTHIC_BRICK}, 0.92f, 0.0f) });
                break;
            case fk::PropType::GraveMound: {
                glm::vec3 col = pr.dug ? glm::vec3(0.22f,0.16f,0.12f) : (pr.isMarkedGrave ? glm::vec3(0.55f,0.44f,0.32f) : glm::vec3(0.35f,0.32f,0.28f));
                glm::vec3 em  = (pr.isMarkedGrave && !pr.dug) ? glm::vec3(0.28f, 0.20f, 0.06f) * (0.65f + 0.35f * std::sin(game.totalTime * 3.5f)) : glm::vec3(0.0f);
                float sy = pr.dug ? 0.35f : 1.0f;
                opaqueDraws.push_back({ fk::MESH_GRAVE_MOUND, makePC(makeTransform(pr.pos, pr.yaw, {1, sy, 1}), glm::vec4(col, 1), glm::vec4(em, fk::TEX_GRAVEYARD_DIRT), 1.0f, 0.0f), false, true });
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
                opaqueDraws.push_back({ fk::MESH_BRAZIER, makePC(m, {0.60f,0.56f,0.54f,1}, {0.32f,0.08f,0.01f,fk::TEX_WROUGHT_IRON}, 0.44f, 0.90f) });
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
                opaqueDraws.push_back({ fk::MESH_SANCTUARY_ARCH, makePC(m, {0.88f,0.96f,1.0f,1}, glm::vec4(glm::vec3(0.32f,0.95f,1.15f) * pulse, fk::TEX_EMISSIVE_GLASS), 0.28f, 0.2f, 1.0f, 0.0f, 0.0f, 0.75f) });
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
                volItems.push_back({ { glm::vec4(pr.pos, pr.scale.x * 1.15f), glm::vec4(0.54f, 0.68f, 1.0f, 0.0f) } });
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
                opaqueDraws.push_back({ fk::MESH_SKULL_PILE, makePC(m, {0.90f,0.86f,0.76f,1}, {0,0,0,fk::TEX_BONE_FLESH}, 0.62f, 0.0f, 1.0f, fk::MAT_FLAG_SSS) });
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

    // 5. Frankie on the Operating Slab in Tower Lab
    if (r.hasFrankieSlab) {
        float twitch = (game.phase == fk::GamePhase::Victory) ? std::sin(game.victoryTimer * 9.0f) * 0.18f : 0.0f;
        float riseY = (game.phase == fk::GamePhase::Victory) ? std::min(0.6f, game.victoryTimer * 0.12f) : 0.0f;
        glm::mat4 fm = makeTransform(r.slabPos + glm::vec3(0.0f, 1.06f + riseY, 0.0f), twitch * 0.2f);
        glm::vec3 aliveEm = (game.phase == fk::GamePhase::Victory) ? glm::vec3(0.48f, 1.35f, 0.72f) * 0.85f : glm::vec3(0.0f);
        opaqueDraws.push_back({ fk::MESH_FRANKIE_BODY, makePC(fm, {0.42f,0.56f,0.40f,1}, glm::vec4(aliveEm, fk::TEX_FABRIC), 0.85f, 0.0f, 1.0f, fk::MAT_FLAG_VELVET) });
        opaqueDraws.push_back({ fk::MESH_FRANKIE_HEAD, makePC(fm, {0.56f,0.70f,0.50f,1}, glm::vec4(aliveEm * 1.2f, fk::TEX_BONE_FLESH), 0.55f, 0.15f, 1.0f, fk::MAT_FLAG_SSS) });
    }

    // 6. Prisoner
    if (r.prisoner.present && !r.prisoner.freed) {
        float sway = std::sin(game.totalTime * 2.2f) * 0.04f;
        glm::mat4 pm = makeTransform(r.prisoner.pos + glm::vec3(0, sway, 0), 0.0f);
        opaqueDraws.push_back({ fk::MESH_PRISONER, makePC(pm, {0.72f,0.68f,0.60f,1}, {0.10f,0.08f,0.05f,fk::TEX_FABRIC}, 0.9f, 0.0f, 1.0f, fk::MAT_FLAG_VELVET) });
    }

    // 7. Pickups (spinning organs with SSS in glass jars, keys, tools, fuse, elixir)
    for (const auto& pk : r.pickups) {
        if (pk.collected) continue;
        float bob = 0.28f + 0.10f * std::sin(game.totalTime * 3.0f + pk.pos.x);
        float spin = game.totalTime * 1.8f;
        glm::mat4 pm = makeTransform(pk.pos + glm::vec3(0, bob, 0), spin, glm::vec3(1.15f));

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
            opaqueDraws.push_back({ fk::MESH_SPADE, makePC(pm, {0.84f,0.80f,0.72f,1}, {0.22f,0.18f,0.12f,fk::TEX_WROUGHT_IRON}, 0.45f, 0.75f) });
        } else if (pk.item == fk::ItemType::Pickaxe) {
            opaqueDraws.push_back({ fk::MESH_PICKAXE, makePC(pm, {0.82f,0.84f,0.90f,1}, {0.20f,0.20f,0.26f,fk::TEX_WROUGHT_IRON}, 0.40f, 0.88f) });
        } else if (pk.item == fk::ItemType::Lamp) {
            opaqueDraws.push_back({ fk::MESH_LAMP, makePC(pm, {0.95f,0.78f,0.42f,1}, {1.6f,1.05f,0.35f,fk::TEX_BRASS}, 0.28f, 0.88f) });
            addFlame(pk.pos + glm::vec3(0.0f, bob + 0.18f, 0.0f), 0.20f, 0.34f, 4.2f, 1.45f);
        } else if (pk.item == fk::ItemType::Elixir) {
            opaqueDraws.push_back({ fk::MESH_ELIXIR, makePC(pm, {0.28f,0.96f,0.84f,1}, {0.35f,1.35f,1.15f,fk::TEX_EMISSIVE_GLASS}, 0.12f, 0.1f) });
        } else if (pk.item == fk::ItemType::Fuse) {
            opaqueDraws.push_back({ fk::MESH_FUSE, makePC(pm, {0.96f,0.84f,0.34f,1}, {0.85f,0.58f,1.65f,fk::TEX_BRASS}, 0.22f, 0.92f) });
        }
    }

    // 8. Enemies
    for (const auto& e : game.enemies) {
        float bob = (e.type == fk::EnemyType::Ghost) ? 0.0f : std::abs(std::sin(e.animPhase)) * 0.08f;
        glm::mat4 em = makeTransform(e.pos + glm::vec3(0, bob, 0), e.yaw);
        if (e.type == fk::EnemyType::Ghost) {
            alphaDraws.push_back({ fk::MESH_GHOST,
                makePC(em, {0.42f,0.96f,0.82f,0.80f}, {0.42f,1.45f,1.15f,fk::TEX_FABRIC}, 0.5f, 0.0f, 1.0f, fk::MAT_FLAG_GHOST, 0.0f, 0.9f, 0.07f),
                false, true });
        } else if (e.type == fk::EnemyType::Skeleton) {
            opaqueDraws.push_back({ fk::MESH_SKELETON,
                makePC(em, {0.92f,0.88f,0.78f,1.0f}, {0.06f,0.05f,0.03f,fk::TEX_BONE_FLESH}, 0.62f, 0.0f, 1.0f, fk::MAT_FLAG_SSS, 0.0f, 0.55f) });
        } else {
            opaqueDraws.push_back({ fk::MESH_GHOUL,
                makePC(em, {0.46f,0.60f,0.44f,1.0f}, {0.14f,0.06f,0.03f,fk::TEX_FABRIC}, 0.85f, 0.0f, 1.0f, fk::MAT_FLAG_VELVET, 0.0f, 0.45f) });
        }
    }

    // 9. Articulated Bride of Frankenstein (Player)
    {
        float walkBob = game.playerMoving ? std::abs(std::sin(game.playerWalkPhase)) * 0.085f : std::sin(game.totalTime * 2.5f) * 0.025f;
        float sway = game.playerMoving ? std::sin(game.playerWalkPhase) * 0.05f : 0.0f;
        glm::mat4 bm = makeTransform(game.playerPos + glm::vec3(0, walkBob, 0), game.playerYaw);
        glm::mat4 bmHair = glm::rotate(bm, sway, glm::vec3(0, 0, 1));

        glm::vec3 invTint = (game.invulnTimer > 0.0f && (static_cast<int>(game.totalTime * 16.0f) & 1))
            ? glm::vec3(1.0f, 0.42f, 0.42f) : glm::vec3(1.0f);

        opaqueDraws.push_back({ fk::MESH_BRIDE_DRESS,  makePC(bm, glm::vec4(glm::vec3(0.88f,0.88f,0.92f) * invTint, 1), glm::vec4(0.03f,0.03f,0.06f,fk::TEX_FABRIC), 0.86f, 0.0f, 1.0f, fk::MAT_FLAG_VELVET, 0.0f, 0.65f) });
        opaqueDraws.push_back({ fk::MESH_BRIDE_TORSO,  makePC(bm, glm::vec4(glm::vec3(0.94f,0.86f,0.82f) * invTint, 1), glm::vec4(0,0,0,fk::TEX_BONE_FLESH), 0.52f, 0.0f, 1.0f, fk::MAT_FLAG_SSS, 0.0f, 0.55f) });
        opaqueDraws.push_back({ fk::MESH_BRIDE_HEAD,   makePC(bm, glm::vec4(glm::vec3(0.98f,0.90f,0.86f) * invTint, 1), glm::vec4(0,0,0,fk::TEX_BONE_FLESH), 0.45f, 0.0f, 1.0f, fk::MAT_FLAG_SSS, 0.0f, 0.60f) });
        opaqueDraws.push_back({ fk::MESH_BRIDE_HAIR,   makePC(bmHair, glm::vec4(glm::vec3(0.09f,0.08f,0.11f) * invTint, 1), glm::vec4(0,0,0,fk::TEX_FABRIC), 0.60f, 0.12f, 1.0f, 0.0f, 0.0f, 0.55f) });
        opaqueDraws.push_back({ fk::MESH_BRIDE_STREAK, makePC(bmHair, glm::vec4(glm::vec3(1.0f,0.99f,0.96f), 1), glm::vec4(0.24f,0.28f,0.40f,fk::TEX_FABRIC), 0.42f, 0.0f, 1.0f, 0.0f, 0.0f, 0.8f) });

        if (game.hasLamp) {
            glm::vec3 lampPos = game.playerPos + glm::vec3(std::cos(game.playerYaw) * 0.46f, 0.95f + walkBob, -std::sin(game.playerYaw) * 0.46f);
            glm::mat4 lm = makeTransform(lampPos, game.playerYaw, glm::vec3(0.55f));
            opaqueDraws.push_back({ fk::MESH_LAMP, makePC(lm, {1.0f,0.82f,0.42f,1}, {0.4f,0.25f,0.06f,fk::TEX_BRASS}, 0.25f, 0.88f) });
            addFlame(lampPos + glm::vec3(0.0f, 0.08f, 0.0f), 0.16f, 0.30f, 8.8f, 1.75f);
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

    uint32_t pCount = static_cast<uint32_t>(std::min<size_t>(game.particleGPUVerts.size(), fk::MAX_PARTICLES));
    if (pCount > 0) memcpy(particleBuffers[frameIdx].mapped, game.particleGPUVerts.data(), pCount * sizeof(fk::ParticleVertex));

    uint32_t lCount = static_cast<uint32_t>(std::min<size_t>(game.lightningVerts.size(), fk::MAX_LIGHTNING_VERTS));
    if (lCount > 0) memcpy(lightningBuffers[frameIdx].mapped, game.lightningVerts.data(), lCount * sizeof(fk::LightningVertex));

    // PASS 1: 2048x2048 Directional Moonlight Shadow Map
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
        vkCmdSetDepthBias(cmd, 1.25f, 0.0f, 1.75f);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, shadowPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pbrPipeLayout, 0, 1, &sceneDescSets[frameIdx], 0, nullptr);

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

    // PASS 2: 512x512x6 Omnidirectional Point-Light Cubemap Shadow
    {
        VkClearValue shClear{};
        shClear.depthStencil = { 1.0f, 0 };
        VkViewport vp = vks::initializers::viewport(float(fk::POINT_SHADOW_SIZE), float(fk::POINT_SHADOW_SIZE), 0.0f, 1.0f);
        VkRect2D sc = vks::initializers::rect2D(fk::POINT_SHADOW_SIZE, fk::POINT_SHADOW_SIZE, 0, 0);
        bool hasPointLight = (currentUBO.pointShadowPosRad.w > 0.1f);

        for (uint32_t f = 0; f < 6; ++f) {
            VkRenderPassBeginInfo rpbi = vks::initializers::renderPassBeginInfo();
            rpbi.renderPass = pointShadowRenderPass;
            rpbi.framebuffer = pointShadowRT.faceFBs[f];
            rpbi.renderArea = { {0, 0}, {fk::POINT_SHADOW_SIZE, fk::POINT_SHADOW_SIZE} };
            rpbi.clearValueCount = 1;
            rpbi.pClearValues = &shClear;

            vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
            if (hasPointLight) {
                vkCmdSetViewport(cmd, 0, 1, &vp);
                vkCmdSetScissor(cmd, 0, 1, &sc);
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pointShadowPipeline);
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pointShadowPipeLayout, 0, 1, &pointFaceDescSets[frameIdx][f], 0, nullptr);

                for (const auto& dc : opaqueDraws) {
                    if (!dc.castsShadow) continue;
                    const auto& m = meshes[dc.mesh];
                    if (m.indexCount == 0) continue;
                    vkCmdPushConstants(cmd, pointShadowPipeLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(fk::ObjectPushConstants), &dc.pc);
                    vkCmdBindVertexBuffers(cmd, 0, 1, &m.vertexBuffer.buffer, &zero);
                    vkCmdBindIndexBuffer(cmd, m.indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);
                    vkCmdDrawIndexed(cmd, m.indexCount, 1, 0, 0, 0);
                }
            }
            vkCmdEndRenderPass(cmd);
        }
    }

    // PASS 3: Depth + View-Normal Prepass
    {
        std::array<VkClearValue, 2> clears{};
        clears[0].color = { {0.0f, 0.0f, 1.0f, 1.0f} };
        clears[1].depthStencil = { 1.0f, 0 };
        VkRenderPassBeginInfo rpbi = vks::initializers::renderPassBeginInfo();
        rpbi.renderPass = prepassRenderPass;
        rpbi.framebuffer = prepassFB;
        rpbi.renderArea = { {0, 0}, {prepassNormalRT.width, prepassNormalRT.height} };
        rpbi.clearValueCount = 2;
        rpbi.pClearValues = clears.data();

        vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
        VkViewport vp = vks::initializers::viewport(float(prepassNormalRT.width), float(prepassNormalRT.height), 0.0f, 1.0f);
        VkRect2D sc = vks::initializers::rect2D(prepassNormalRT.width, prepassNormalRT.height, 0, 0);
        vkCmdSetViewport(cmd, 0, 1, &vp);
        vkCmdSetScissor(cmd, 0, 1, &sc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, prepassPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pbrPipeLayout, 0, 1, &sceneDescSets[frameIdx], 0, nullptr);

        for (const auto& dc : opaqueDraws) {
            const auto& m = meshes[dc.mesh];
            if (m.indexCount == 0) continue;
            vkCmdPushConstants(cmd, pbrPipeLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(fk::ObjectPushConstants), &dc.pc);
            vkCmdBindVertexBuffers(cmd, 0, 1, &m.vertexBuffer.buffer, &zero);
            vkCmdBindIndexBuffer(cmd, m.indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, m.indexCount, 1, 0, 0, 0);
        }
        vkCmdEndRenderPass(cmd);
    }

    // PASS 4: Half-Res Hemisphere SSAO + Bilateral H/V Blur
    {
        VkViewport vp = vks::initializers::viewport(float(ssaoWidth), float(ssaoHeight), 0.0f, 1.0f);
        VkRect2D sc = vks::initializers::rect2D(ssaoWidth, ssaoHeight, 0, 0);
        VkRenderPassBeginInfo rpbi = vks::initializers::renderPassBeginInfo();
        rpbi.renderPass = ssaoRenderPass;
        rpbi.renderArea = { {0, 0}, {ssaoWidth, ssaoHeight} };

        rpbi.framebuffer = ssaoFB;
        vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdSetViewport(cmd, 0, 1, &vp);
        vkCmdSetScissor(cmd, 0, 1, &sc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ssaoPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ssaoPipeLayout, 0, 1, &ssaoDescSets[frameIdx], 0, nullptr);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRenderPass(cmd);

        rpbi.framebuffer = ssaoBlurAFB;
        vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdSetViewport(cmd, 0, 1, &vp);
        vkCmdSetScissor(cmd, 0, 1, &sc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ssaoBlurPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ssaoBlurPipeLayout, 0, 1, &ssaoBlurADescSet, 0, nullptr);
        fk::BlurPushConstants hBlur{ {1.0f / float(ssaoWidth), 0.0f}, 1.0f, 0.0f };
        vkCmdPushConstants(cmd, ssaoBlurPipeLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(hBlur), &hBlur);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRenderPass(cmd);

        rpbi.framebuffer = ssaoBlurBFB;
        vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
        vkCmdSetViewport(cmd, 0, 1, &vp);
        vkCmdSetScissor(cmd, 0, 1, &sc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ssaoBlurPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, ssaoBlurPipeLayout, 0, 1, &ssaoBlurBDescSet, 0, nullptr);
        fk::BlurPushConstants vBlur{ {0.0f, 1.0f / float(ssaoHeight)}, 1.0f, 0.0f };
        vkCmdPushConstants(cmd, ssaoBlurPipeLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(vBlur), &vBlur);
        vkCmdDraw(cmd, 3, 1, 0, 0);
        vkCmdEndRenderPass(cmd);
    }

    // PASS 5: Half-Res Planar Mirror Reflection (across y = 0)
    {
        std::array<VkClearValue, 2> clears{};
        clears[0].color = { {0.008f, 0.010f, 0.022f, 1.0f} };
        clears[1].depthStencil = { 1.0f, 0 };
        VkRenderPassBeginInfo rpbi = vks::initializers::renderPassBeginInfo();
        rpbi.renderPass = reflectRenderPass;
        rpbi.framebuffer = reflectFB;
        rpbi.renderArea = { {0, 0}, {reflectWidth, reflectHeight} };
        rpbi.clearValueCount = 2;
        rpbi.pClearValues = clears.data();

        vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
        VkViewport vp = vks::initializers::viewport(float(reflectWidth), float(reflectHeight), 0.0f, 1.0f);
        VkRect2D sc = vks::initializers::rect2D(reflectWidth, reflectHeight, 0, 0);
        vkCmdSetViewport(cmd, 0, 1, &vp);
        vkCmdSetScissor(cmd, 0, 1, &sc);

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
            const auto& m = meshes[dc.mesh];
            if (m.indexCount == 0) continue;
            fk::ObjectPushConstants rpc = withFlag(dc.pc, fk::MAT_FLAG_CLIP_Y0);
            vkCmdPushConstants(cmd, pbrPipeLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(fk::ObjectPushConstants), &rpc);
            vkCmdBindVertexBuffers(cmd, 0, 1, &m.vertexBuffer.buffer, &zero);
            vkCmdBindIndexBuffer(cmd, m.indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, m.indexCount, 1, 0, 0, 0);
        }

        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, reflectAlphaPipeline);
        for (const auto& dc : alphaDraws) {
            if (!dc.inReflection) continue;
            const auto& m = meshes[dc.mesh];
            if (m.indexCount == 0) continue;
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
        clears[0].color = { {0.005f, 0.006f, 0.015f, 1.0f} };
        clears[1].depthStencil = { 1.0f, 0 };

        VkRenderPassBeginInfo rpbi = vks::initializers::renderPassBeginInfo();
        rpbi.renderPass = hdrRenderPass;
        rpbi.framebuffer = hdrFB;
        rpbi.renderArea = { {0, 0}, {hdrColorRT.width, hdrColorRT.height} };
        rpbi.clearValueCount = 2;
        rpbi.pClearValues = clears.data();

        vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
        VkViewport vp = vks::initializers::viewport(float(hdrColorRT.width), float(hdrColorRT.height), 0.0f, 1.0f);
        VkRect2D sc = vks::initializers::rect2D(hdrColorRT.width, hdrColorRT.height, 0, 0);
        vkCmdSetViewport(cmd, 0, 1, &vp);
        vkCmdSetScissor(cmd, 0, 1, &sc);

        fk::SkyPushConstants skyPC{};
        skyPC.params0 = glm::vec4(game.totalTime, game.lightningFlash, r.outdoor ? 1.0f : 0.0f, game.phase == fk::GamePhase::Victory ? 1.0f : 0.0f);
        skyPC.params1 = glm::vec4(1.0f, 0.0f, float(hdrColorRT.width) / float(hdrColorRT.height), r.outdoor ? 1.0f : 0.0f);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, skyPipeline);
        vkCmdPushConstants(cmd, skyPipeLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(skyPC), &skyPC);
        vkCmdDraw(cmd, 3, 1, 0, 0);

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

        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pbrAlphaPipeline);
        for (const auto& dc : alphaDraws) {
            const auto& m = meshes[dc.mesh];
            if (m.indexCount == 0) continue;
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

    // PASS 7: 5-Mip Dual-Kawase / Tent-Filter HDR Bloom Pyramid
    {
        for (uint32_t m = 0; m < fk::BLOOM_MIP_COUNT; ++m) {
            const auto& dst = bloomMips[m];
            VkViewport vp = vks::initializers::viewport(float(dst.width), float(dst.height), 0.0f, 1.0f);
            VkRect2D sc = vks::initializers::rect2D(dst.width, dst.height, 0, 0);

            VkRenderPassBeginInfo rpbi = vks::initializers::renderPassBeginInfo();
            rpbi.renderPass = bloomDownRenderPass;
            rpbi.framebuffer = bloomFBs[m];
            rpbi.renderArea = { {0, 0}, {dst.width, dst.height} };
            vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
            vkCmdSetViewport(cmd, 0, 1, &vp);
            vkCmdSetScissor(cmd, 0, 1, &sc);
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

        for (int m = static_cast<int>(fk::BLOOM_MIP_COUNT) - 2; m >= 0; --m) {
            const auto& dst = bloomMips[m];
            const auto& src = bloomMips[m + 1];
            transitionImage(cmd, dst.image, VK_IMAGE_ASPECT_COLOR_BIT,
                VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
                VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT,
                VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT, VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT);

            VkViewport vp = vks::initializers::viewport(float(dst.width), float(dst.height), 0.0f, 1.0f);
            VkRect2D sc = vks::initializers::rect2D(dst.width, dst.height, 0, 0);
            VkRenderPassBeginInfo rpbi = vks::initializers::renderPassBeginInfo();
            rpbi.renderPass = bloomUpRenderPass;
            rpbi.framebuffer = bloomFBs[m];
            rpbi.renderArea = { {0, 0}, {dst.width, dst.height} };
            vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
            vkCmdSetViewport(cmd, 0, 1, &vp);
            vkCmdSetScissor(cmd, 0, 1, &sc);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bloomUpPipeline);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, bloomPipeLayout, 0, 1, &bloomMipSets[m + 1], 0, nullptr);
            fk::BloomPushConstants bpc{ {1.0f / float(src.width), 1.0f / float(src.height)}, 1.25f, 0.0f };
            vkCmdPushConstants(cmd, bloomPipeLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(bpc), &bpc);
            vkCmdDraw(cmd, 3, 1, 0, 0);
            vkCmdEndRenderPass(cmd);
        }
    }

    // PASS 8: Swapchain Composite (ACES Filmic + Heartbeat + ImGui HUD)
    {
        std::array<VkClearValue, 2> clears{};
        clears[0].color = { {0.0f, 0.0f, 0.0f, 1.0f} };
        clears[1].depthStencil = { 1.0f, 0 };

        VkRenderPassBeginInfo rpbi = vks::initializers::renderPassBeginInfo();
        rpbi.renderPass = renderPass;
        rpbi.framebuffer = frameBuffers[currentImageIndex];
        rpbi.renderArea = { {0, 0}, {width, height} };
        rpbi.clearValueCount = 2;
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
        float exposure = isSRGB ? 1.25f : -1.25f;
        fk::PostPushConstants postPC{};
        postPC.params0 = glm::vec4(bpmNorm, game.heartbeatPulse, game.lightningFlash, game.totalTime);
        postPC.params1 = glm::vec4(exposure, 0.44f, 0.46f, game.gameOverFade);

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
    const ImGuiWindowFlags noDecor = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse;

    if (game.phase == fk::GamePhase::Title) {
        ImGui::SetNextWindowPos(ImVec2(W * 0.5f, H * 0.42f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
        ImGui::SetNextWindowSize(ImVec2(540, 0));
        ImGui::Begin("##Title", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::SetWindowFontScale(1.75f);
        const char* t1 = "BRIDE OF FRANKENSTEIN";
        float tw = ImGui::CalcTextSize(t1).x;
        ImGui::SetCursorPosX((540.0f - tw) * 0.5f);
        ImGui::TextColored(ImVec4(0.95f, 0.88f, 0.68f, 1.0f), "%s", t1);
        ImGui::SetWindowFontScale(1.0f);
        ImGui::Spacing();
        const char* sub = "Castle Frankenstein  •  1987 Isometric Reimagining";
        float sw = ImGui::CalcTextSize(sub).x;
        ImGui::SetCursorPosX((540.0f - sw) * 0.5f);
        ImGui::TextColored(ImVec4(0.75f, 0.78f, 0.92f, 0.95f), "%s", sub);
        ImGui::Separator();
        ImGui::Spacing();
        ImGui::TextWrapped("Explore 36 gothic rooms. Unearth the 5 Organs and the Tesla Fuse to awaken Frankie in the Upper Tower Laboratory. Stand inside the 3 Sanctuary Cloisters to calm your racing heart.");
        ImGui::Spacing();
        ImGui::TextColored(ImVec4(0.84f, 0.86f, 0.96f, 0.95f), "WASD/Arrows: Move   |   E/Space: Interact   |   Tab: Cycle Item   |   Esc: Pause");
        ImGui::Spacing();
        ImGui::SetCursorPosX((540.0f - 220.0f) * 0.5f);
        if (ImGui::Button("PLAY  [ENTER / SPACE]", ImVec2(220, 40))) {
            pendingInput.startPressed = true;
        }
        ImGui::End();
    } else {
        // TOP-LEFT: Live ECG Waveform & BPM Readout
        ImGui::SetNextWindowPos(ImVec2(14, 14), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(244, 88));
        ImGui::Begin("##ECG", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        float bpmNorm = glm::clamp((game.bpm - fk::BPM_BASE) / (fk::BPM_FATAL - fk::BPM_BASE), 0.0f, 1.0f);
        ImVec4 ecgCol = bpmNorm < 0.4f ? ImVec4(0.28f, 0.96f, 0.62f, 1.0f)
                      : (bpmNorm < 0.72f ? ImVec4(1.0f, 0.76f, 0.22f, 1.0f)
                                         : ImVec4(1.0f, 0.22f, 0.28f, 1.0f));
        ImGui::TextColored(ecgCol, "PULSE: %.0f BPM", game.bpm);
        if (game.inSanctuary) {
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(0.45f, 0.96f, 1.0f, 1.0f), "  [CALMING]");
        } else if (r.dark && !game.hasLamp) {
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(1.0f, 0.45f, 0.28f, 1.0f), "  [DARK!]");
        }
        ImVec2 p0 = ImGui::GetCursorScreenPos();
        float gw = 220.0f, gh = 46.0f;
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->AddRectFilled(p0, ImVec2(p0.x + gw, p0.y + gh), IM_COL32(6, 10, 14, 235), 4.0f);
        dl->AddLine(ImVec2(p0.x, p0.y + gh * 0.62f), ImVec2(p0.x + gw, p0.y + gh * 0.62f), IM_COL32(48, 72, 68, 120));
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

        // TOP-CENTER: High-contrast Bone-White/Gold Organ Status Bar
        ImGui::SetNextWindowPos(ImVec2(W * 0.5f, 14), ImGuiCond_Always, ImVec2(0.5f, 0.0f));
        ImGui::SetNextWindowSize(ImVec2(410, 46));
        ImGui::Begin("##Organs", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::SetCursorPosY(13.0f);
        for (int i = 0; i < static_cast<int>(fk::OrganType::Count); ++i) {
            bool got = game.organsCollected[i];
            if (i > 0) ImGui::SameLine(0.0f, 16.0f);
            ImVec4 col = got ? ImVec4(0.45f, 1.0f, 0.72f, 1.0f) : ImVec4(0.92f, 0.87f, 0.74f, 0.92f);
            ImGui::TextColored(col, "%s %s", got ? "[+]" : "[ ]", fk::organName(static_cast<fk::OrganType>(i)));
        }
        ImGui::End();

        // TOP-RIGHT: Compact 6x6 Discovered Rooms Minimap
        ImGui::SetNextWindowPos(ImVec2(W - 14, 14), ImGuiCond_Always, ImVec2(1.0f, 0.0f));
        ImGui::SetNextWindowSize(ImVec2(156, 152));
        ImGui::Begin("##Map", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored(ImVec4(0.92f, 0.84f, 0.62f, 1.0f), "CASTLE MAP");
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
                ImU32 c = IM_COL32(18, 20, 28, 175);
                if (vis) {
                    if (rm.zone == fk::ZoneType::Graveyard) c = IM_COL32(42, 68, 54, 235);
                    else if (rm.zone == fk::ZoneType::Castle) c = IM_COL32(94, 72, 54, 235);
                    else if (rm.zone == fk::ZoneType::Crypt) c = IM_COL32(36, 54, 74, 235);
                    else if (rm.zone == fk::ZoneType::Sanctuary) c = IM_COL32(40, 140, 164, 245);
                    else c = IM_COL32(110, 62, 162, 245);
                } else if (rm.hasFrankieSlab) {
                    c = IM_COL32(82, 38, 108, 130);
                }
                mdl->AddRectFilled(a, b, c, 2.0f);
                if (id == game.currentRoom) {
                    mdl->AddRect(a, b, IM_COL32(255, 224, 128, 255), 2.0f, 0, 2.0f);
                    mdl->AddCircleFilled(ImVec2(a.x + cell * 0.5f, a.y + cell * 0.5f), 3.5f, IM_COL32(255, 255, 255, 255));
                }
            }
        }
        ImGui::End();

        // BOTTOM-LEFT: Room Title & Tool Status
        ImGui::SetNextWindowPos(ImVec2(14, H - 14), ImGuiCond_Always, ImVec2(0.0f, 1.0f));
        ImGui::SetNextWindowSize(ImVec2(294, 74));
        ImGui::Begin("##Room", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored(ImVec4(0.96f, 0.90f, 0.72f, 1.0f), "%s", r.name.c_str());
        ImGui::TextColored(ImVec4(0.72f, 0.76f, 0.90f, 0.95f), "%s", fk::zoneName(r.zone));
        ImGui::TextColored(game.hasSpade   ? ImVec4(1.0f,0.88f,0.45f,1)  : ImVec4(0.45f,0.44f,0.50f,0.75f), "Spade"); ImGui::SameLine(0, 12);
        ImGui::TextColored(game.hasPickaxe ? ImVec4(0.88f,0.92f,1.0f,1)  : ImVec4(0.45f,0.44f,0.50f,0.75f), "Pick");  ImGui::SameLine(0, 12);
        ImGui::TextColored(game.hasLamp    ? ImVec4(1.0f,0.78f,0.32f,1)  : ImVec4(0.45f,0.44f,0.50f,0.75f), "Lamp");  ImGui::SameLine(0, 12);
        ImGui::TextColored(game.hasFuse    ? ImVec4(0.82f,0.62f,1.0f,1)  : ImVec4(0.45f,0.44f,0.50f,0.75f), "Fuse");
        ImGui::End();

        // BOTTOM-RIGHT: Inventory Bar
        ImGui::SetNextWindowPos(ImVec2(W - 14, H - 14), ImGuiCond_Always, ImVec2(1.0f, 1.0f));
        ImGui::SetNextWindowSize(ImVec2(324, 74));
        ImGui::Begin("##Inv", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored(ImVec4(0.92f, 0.84f, 0.62f, 1.0f), "INVENTORY  [TAB]:");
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
                    : ImVec4(0.92f, 0.90f, 0.96f, 1.0f);
                ImGui::TextColored(col, "%s%s%s", sel ? ">" : "", fk::itemName(it), sel ? "<" : "");
            }
        }
        ImGui::End();

        if (!game.actionPrompt.empty()) {
            ImGui::SetNextWindowPos(ImVec2(W * 0.5f, H - 64), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
            ImGui::Begin("##Prompt", nullptr, noDecor | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
            ImGui::TextColored(ImVec4(1.0f, 0.90f, 0.52f, 1.0f), "%s", game.actionPrompt.c_str());
            ImGui::End();
        }
        if (game.toastTimer > 0.0f && !game.toastText.empty()) {
            ImGui::SetNextWindowPos(ImVec2(W * 0.5f, H - 104), ImGuiCond_Always, ImVec2(0.5f, 1.0f));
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

    fk::InputState in{};
    gatherInput(in);
    logic.update(game, in, std::max(frameTimer, 1.0f / 240.0f));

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
