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
    fk::QualityLevel quality = fk::QualityLevel::Ultra;
    float fpsSmooth = 60.0f;

    // Smoothed Bride visual rig state (eliminates jerky snapping!)
    glm::vec3 rigHandPos{0.28f, 0.84f, 0.24f};
    float rigItemPitch = 0.95f;
    float rigItemRoll = -0.18f;
    float rigBodyPitch = 0.0f;
    float rigBodyTwist = 0.0f;
    float rigBodyY = 0.0f;
    float rigDressScaleY = 1.0f;

    std::array<fk::GPUMesh, fk::MESH_COUNT> meshes{};
    fk::TextureArrayGPU albedoArray{};
    fk::TextureArrayGPU normalArray{};
    fk::TextureArrayGPU ormArray{};
    fk::RenderTarget dummyBlackTex{};
    VkSampler pbrSampler = VK_NULL_HANDLE;
    VkSampler shadowSampler = VK_NULL_HANDLE;
    VkSampler linearClampSampler = VK_NULL_HANDLE;

    std::array<vks::Buffer, maxConcurrentFrames> frameUBOs{};
    std::array<vks::Buffer, maxConcurrentFrames> reflectUBOs{};
    std::array<std::array<vks::Buffer, 6>, maxConcurrentFrames> pointFaceUBOs{};
    std::array<vks::Buffer, maxConcurrentFrames> fireBuffers{};
    std::array<vks::Buffer, maxConcurrentFrames> particleBuffers{};
    std::array<vks::Buffer, maxConcurrentFrames> lightningBuffers{};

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

    std::vector<fk::DrawCallItem> opaqueDraws;
    std::vector<fk::DrawCallItem> alphaDraws;
    std::vector<fk::FireInstance> fireInstances;
    std::vector<fk::VolumetricItem> volItems;
    fk::FrameUBO currentUBO{};
    fk::FrameUBO reflectUBO{};

    void autoDetectQuality();
    void cycleQuality();
    void createSamplers();
    void createDummyTexture();
    void uploadProceduralTextures();
    void uploadProceduralMeshes();
    void createDynamicBuffers();
    void createRenderPasses();
    void createStaticTargets();
    void createOffscreenTargets();
    void destroyOffscreenTargets();
    void clearOffscreenDefaults();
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
    void buildSceneDraws(float dt);
    void updateFrameUBO(uint32_t frameIdx);
    void recordCommandBuffer(VkCommandBuffer cmd, uint32_t frameIdx);
    void updateGameHUD();
};
