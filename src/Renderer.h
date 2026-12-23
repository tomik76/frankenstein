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

struct DrawCallItem {
    MeshId mesh = MESH_UNIT_CUBE;
    ObjectPushConstants pc{};
    bool castsShadow = true;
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
    // Vulkan 1.3 feature chain
    VkPhysicalDeviceVulkan13Features enabledVk13Features{};

    // Game state & logic
    fk::GameState game;
    fk::GameLogic logic;
    fk::InputState pendingInput;
    bool uiInitialized = false;

    // GPU Meshes & Procedural PBR Texture Arrays
    std::array<fk::GPUMesh, fk::MESH_COUNT> meshes{};
    fk::TextureArrayGPU albedoArray{};
    fk::TextureArrayGPU normalArray{};
    fk::TextureArrayGPU ormArray{};
    VkSampler pbrSampler = VK_NULL_HANDLE;
    VkSampler shadowSampler = VK_NULL_HANDLE;
    VkSampler linearClampSampler = VK_NULL_HANDLE;

    // Per-frame dynamic buffers
    std::array<vks::Buffer, maxConcurrentFrames> frameUBOs{};
    std::array<vks::Buffer, maxConcurrentFrames> particleBuffers{};
    std::array<vks::Buffer, maxConcurrentFrames> lightningBuffers{};

    // Render targets & render passes
    fk::RenderTarget shadowRT{};
    VkRenderPass shadowRenderPass = VK_NULL_HANDLE;
    VkFramebuffer shadowFB = VK_NULL_HANDLE;

    fk::RenderTarget hdrColorRT{};
    fk::RenderTarget hdrDepthRT{};
    VkRenderPass hdrRenderPass = VK_NULL_HANDLE;
    VkFramebuffer hdrFB = VK_NULL_HANDLE;

    fk::RenderTarget bloomBrightRT{};
    fk::RenderTarget bloomBlurART{};
    fk::RenderTarget bloomBlurBRT{};
    VkRenderPass bloomRenderPass = VK_NULL_HANDLE;
    VkFramebuffer bloomBrightFB = VK_NULL_HANDLE;
    VkFramebuffer bloomBlurAFB = VK_NULL_HANDLE;
    VkFramebuffer bloomBlurBFB = VK_NULL_HANDLE;
    uint32_t bloomWidth = 1;
    uint32_t bloomHeight = 1;

    // Descriptor layouts, pool, and sets
    VkDescriptorPool gameDescPool = VK_NULL_HANDLE;
    VkDescriptorSetLayout sceneSetLayout = VK_NULL_HANDLE;
    std::array<VkDescriptorSet, maxConcurrentFrames> sceneDescSets{};

    VkDescriptorSetLayout tex1SetLayout = VK_NULL_HANDLE;
    VkDescriptorSet bloomBrightDescSet = VK_NULL_HANDLE;
    VkDescriptorSet bloomBlurADescSet = VK_NULL_HANDLE;
    VkDescriptorSet bloomBlurBDescSet = VK_NULL_HANDLE;

    VkDescriptorSetLayout postSetLayout = VK_NULL_HANDLE;
    VkDescriptorSet postDescSet = VK_NULL_HANDLE;

    // Pipeline layouts & pipelines
    VkPipelineLayout pbrPipeLayout = VK_NULL_HANDLE;
    VkPipeline shadowPipeline = VK_NULL_HANDLE;
    VkPipeline pbrOpaquePipeline = VK_NULL_HANDLE;
    VkPipeline pbrAlphaPipeline = VK_NULL_HANDLE;

    VkPipelineLayout skyPipeLayout = VK_NULL_HANDLE;
    VkPipeline skyPipeline = VK_NULL_HANDLE;

    VkPipelineLayout billboardPipeLayout = VK_NULL_HANDLE;
    VkPipeline particlePipeline = VK_NULL_HANDLE;
    VkPipeline lightningPipeline = VK_NULL_HANDLE;

    VkPipelineLayout bloomBrightPipeLayout = VK_NULL_HANDLE;
    VkPipeline bloomBrightPipeline = VK_NULL_HANDLE;

    VkPipelineLayout bloomBlurPipeLayout = VK_NULL_HANDLE;
    VkPipeline bloomBlurPipeline = VK_NULL_HANDLE;

    VkPipelineLayout postPipeLayout = VK_NULL_HANDLE;
    VkPipeline postPipeline = VK_NULL_HANDLE;

    // Draw lists rebuilt each frame
    std::vector<fk::DrawCallItem> opaqueDraws;
    std::vector<fk::DrawCallItem> alphaDraws;
    fk::FrameUBO currentUBO{};

    // Initialization helpers
    void createSamplers();
    void uploadProceduralTextures();
    void uploadProceduralMeshes();
    void createDynamicBuffers();
    void createShadowTarget();
    void createOffscreenTargets();
    void destroyOffscreenTargets();
    void createRenderPasses();
    void createFramebuffers();
    void createDescriptors();
    void updateOffscreenDescriptors();
    void createPipelines();
    void initGameUI();

    // Low-level helpers
    void createImage2D(fk::RenderTarget& rt, uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags usage, VkImageAspectFlags aspect);
    void destroyRenderTarget(fk::RenderTarget& rt);
    void createTextureArray(fk::TextureArrayGPU& tex, const void* data, VkDeviceSize dataSize, uint32_t w, uint32_t h, uint32_t layers, VkFormat fmt);
    void destroyTextureArray(fk::TextureArrayGPU& tex);
    void transitionImage2(VkCommandBuffer cmd, VkImage img, VkImageAspectFlags aspect,
                          VkImageLayout oldLayout, VkImageLayout newLayout,
                          VkPipelineStageFlags2 srcStage, VkAccessFlags2 srcAccess,
                          VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess,
                          uint32_t layerCount = 1);
    VkPipelineShaderStageCreateInfo loadGameShader(const std::string& filename, VkShaderStageFlagBits stage);

    // Per-frame logic & rendering
    void gatherInput(fk::InputState& in);
    void buildSceneDraws();
    void updateFrameUBO(uint32_t frameIdx);
    void recordCommandBuffer(VkCommandBuffer cmd, uint32_t frameIdx);
    void updateGameHUD();
};
