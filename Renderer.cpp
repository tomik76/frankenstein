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
constexpr uint32_t FK_KEY_TAB   = VK_TAB;
constexpr uint32_t FK_KEY_F1    = VK_F1;
constexpr uint32_t FK_KEY_F2    = VK_F2;
constexpr uint32_t FK_KEY_V     = 0x56;
constexpr uint32_t FK_KEY_SPACE = VK_SPACE;
constexpr uint32_t FK_KEY_M     = 0x4D;
#elif defined(VK_USE_PLATFORM_WAYLAND_KHR)
constexpr uint32_t FK_KEY_TAB   = KEY_TAB;
constexpr uint32_t FK_KEY_F1    = KEY_F1;
constexpr uint32_t FK_KEY_F2    = KEY_F2;
constexpr uint32_t FK_KEY_V     = KEY_V;
constexpr uint32_t FK_KEY_SPACE = KEY_SPACE;
constexpr uint32_t FK_KEY_M     = KEY_M;
#else
constexpr uint32_t FK_KEY_TAB   = 0x17;
constexpr uint32_t FK_KEY_F1    = 0x43;
constexpr uint32_t FK_KEY_F2    = 0x44;
constexpr uint32_t FK_KEY_V     = 0x37;
constexpr uint32_t FK_KEY_SPACE = 0x41;
constexpr uint32_t FK_KEY_M     = 0x3A;
#endif

namespace {

// --- Stan modulu zamku z Blendera (zero zmian w Renderer.h!) ---
struct CastleGPUBatch {
    fk::CastleBatchHeader header{};
    fk::GPUMesh gpu{};
};
struct CastleDrawItem {
    size_t batchIdx = 0;
    fk::ObjectPushConstants pc{};
    bool castsShadow = true;
    bool inReflection = true;
};

std::vector<CastleGPUBatch> gCastleBatches;
std::vector<CastleDrawItem> gCastleOpaqueDraws;
std::vector<CastleDrawItem> gCastleAlphaDraws;
bool gCastleLoaded = false;
bool gShowRoofs = false;      // domyslnie schowane, zeby od razu widziec wnetrza (przycisk ROOFS w HUD)
float gCastleZoom = 1.0f;     // zoom 0.5x .. 4.5x (przyciski ZOOM - / + w HUD)

const std::vector<fk::LightDef>& getCastleLights() {
    static const std::vector<fk::LightDef> lights = {
        // Pochodnie / koksowniki i swiatla wnetrz (Blender v4 -> C: (bx, bz, -by))
        { {-28.5f,  2.5f,  34.5f}, {1.00f, 0.56f, 0.16f}, 7.0f, 16.0f, 2.5f },
        { {-19.5f,  2.5f,  38.0f}, {1.00f, 0.56f, 0.16f}, 7.0f, 16.0f, 2.2f },
        { {-10.0f,  2.5f,  24.5f}, {1.00f, 0.56f, 0.16f}, 6.5f, 15.0f, 2.0f },
        { {  9.5f,  2.5f,  18.5f}, {1.00f, 0.56f, 0.16f}, 6.5f, 15.0f, 2.4f },
        { { 25.5f,  2.5f,  18.5f}, {1.00f, 0.56f, 0.16f}, 6.5f, 15.0f, 2.4f },
        { { 17.5f,  4.2f,  12.5f}, {0.36f, 0.78f, 0.96f}, 5.5f, 16.0f, 1.2f }, // fontanna
        { {-18.5f,  4.2f,   8.0f}, {1.00f, 0.62f, 0.24f}, 7.0f, 18.0f, 1.8f }, // Wielka Sala
        { {-30.5f, 11.8f,  18.0f}, {1.00f, 0.60f, 0.22f}, 6.0f, 14.0f, 2.0f }, // Most A
        { {-14.0f,  6.2f, -32.6f}, {0.52f, 0.62f, 1.00f}, 9.0f, 20.0f, 4.0f }, // Lab F1
        { {-14.0f, 14.8f, -33.5f}, {0.48f, 0.72f, 1.00f}, 8.5f, 20.0f, 3.8f }, // Lab Poddasze F3
        { { 15.5f,  4.2f, -13.5f}, {0.72f, 0.52f, 1.00f}, 6.5f, 16.0f, 2.0f }, // Wieza Piorunow
        { { 21.6f,  7.8f, -13.5f}, {1.00f, 0.58f, 0.20f}, 6.0f, 14.0f, 2.0f }, // Most C
        { { 36.0f,  3.5f,   4.0f}, {1.00f, 0.66f, 0.28f}, 6.0f, 16.0f, 1.6f }, // East Wing
        { { 38.0f,  4.5f, -34.0f}, {0.45f, 0.68f, 0.96f}, 5.0f, 20.0f, 0.8f }, // Cmentarz
    };
    return lights;
}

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

void drawWorldMapRegion(
    ImDrawList* dl, const fk::GameState& game,
    ImVec2 center, ImVec2 size, float worldScale, glm::vec2 focusWorld, bool showLabels)
{
    dl->PushClipRect(ImVec2(center.x - size.x * 0.5f, center.y - size.y * 0.5f),
                     ImVec2(center.x + size.x * 0.5f, center.y + size.y * 0.5f), true);
    auto toMap = [&](float wx, float wz) -> ImVec2 {
        return ImVec2(center.x + (wx - focusWorld.x) * worldScale, center.y + (wz - focusWorld.y) * worldScale);
    };
    if (!gCastleLoaded) {
        for (const auto& fl : game.world.floors) if (fl.isMoat) dl->AddRectFilled(toMap(fl.minX, fl.minZ), toMap(fl.maxX, fl.maxZ), IM_COL32(22,46,78,220));
        for (const auto& br : game.world.bridges) dl->AddRectFilled(toMap(br.minX, br.minZ), toMap(br.maxX, br.maxZ), IM_COL32(138,124,96,235));
        for (const auto& wz : game.world.zones) {
            ImU32 col = IM_COL32(34, 40, 48, 160);
            if (wz.visited || showLabels) {
                if (wz.zone == fk::ZoneType::Graveyard) col = IM_COL32(42,74,54,wz.visited?225:135);
                else if (wz.zone == fk::ZoneType::Castle) col = IM_COL32(94,72,54,wz.visited?225:135);
                else if (wz.zone == fk::ZoneType::Crypt) col = IM_COL32(36,56,82,wz.visited?225:135);
                else if (wz.zone == fk::ZoneType::Sanctuary) col = IM_COL32(38,148,172,wz.visited?240:150);
                else col = IM_COL32(118,64,172,wz.visited?240:165);
            }
            if (wz.shape == fk::RoomShape::CircularTower) {
                ImVec2 c = toMap(wz.center.x, wz.center.y);
                dl->AddCircleFilled(c, wz.radius * worldScale, col, 20);
                dl->AddCircle(c, wz.radius * worldScale, IM_COL32(215,198,152,200), 20, 1.5f);
            } else {
                ImVec2 a = toMap(wz.minX, wz.minZ), b = toMap(wz.maxX, wz.maxZ);
                dl->AddRectFilled(a, b, col, 2.0f); dl->AddRect(a, b, IM_COL32(180,165,130,120), 2.0f, 0, 1.0f);
            }
        }
        for (const auto& w : game.world.walls) {
            float hx = w.isHorizontal ? w.length * 0.5f : 0.25f, hz = w.isHorizontal ? 0.25f : w.length * 0.5f;
            ImVec2 a = toMap(w.pos.x - hx, w.pos.z - hz), b = toMap(w.pos.x + hx, w.pos.z + hz);
            dl->AddLine(w.isHorizontal ? ImVec2(a.x, 0.5f*(a.y+b.y)) : ImVec2(0.5f*(a.x+b.x), a.y),
                        w.isHorizontal ? ImVec2(b.x, 0.5f*(a.y+b.y)) : ImVec2(0.5f*(a.x+b.x), b.y),
                        w.isIronFence ? IM_COL32(140,158,185,200) : IM_COL32(228,214,178,220), std::max(1.5f, worldScale*0.35f));
        }
        for (const auto& d : game.world.doors) if (d.state != fk::DoorState::Open) {
            glm::vec3 rgb = (d.state == fk::DoorState::Cracked) ? glm::vec3(0.95f,0.52f,0.22f) : fk::keyColorRGB(d.lockColor);
            dl->AddCircleFilled(toMap(d.pos.x, d.pos.z), std::max(3.0f, worldScale*0.65f), ImGui::ColorConvertFloat4ToU32(ImVec4(rgb.r,rgb.g,rgb.b,1.0f)));
        }
        if (showLabels) for (const auto& wz : game.world.zones) {
            ImVec2 p = toMap(wz.center.x, wz.center.y), ts = ImGui::CalcTextSize(wz.name.c_str());
            dl->AddText({p.x-ts.x*0.5f+1,p.y-ts.y*0.5f+1}, IM_COL32(0,0,0,220), wz.name.c_str());
            dl->AddText({p.x-ts.x*0.5f,p.y-ts.y*0.5f}, wz.id==game.currentZoneIdx ? IM_COL32(255,228,110,255) : IM_COL32(236,228,205,230), wz.name.c_str());
        }
    } else {
        // Szybki schemat nowego zamku z Blendera (bx, -by -> wx, wz)
        struct BBox { const char* lbl; float x0, x1, z0, z1; ImU32 col; };
        const BBox boxes[] = {
            { "Cmentarz",      19,  76, -65, -19, IM_COL32(42, 74, 54, 210) },
            { "Lab (Keep)",   -31,   3, -49, -18, IM_COL32(118, 64, 172, 225) },
            { "Wieza",          9,  22, -20,  -7, IM_COL32(128, 86, 178, 225) },
            { "West Wing",    -54, -26, -14,  14, IM_COL32(42, 62, 92, 220) },
            { "Wielka Sala",  -26, -11,  -7,  22, IM_COL32(112, 78, 56, 225) },
            { "Banqueting",   -11,   6,  -7,  17, IM_COL32(94, 72, 54, 220) },
            { "East Wing",     26,  48, -17,  15, IM_COL32(106, 76, 52, 220) },
            { "Dziedziniec",    4,  34,  -2,  26, IM_COL32(62, 68, 72, 200) },
            { "South Wing",     9,  42,  20,  34, IM_COL32(88, 68, 52, 220) },
            { "Forecastle",   -40,   4,  21,  47, IM_COL32(50, 70, 56, 205) },
            { "Most A",       -33, -25,  16,  20, IM_COL32(160, 140, 100, 235) },
            { "Most B",         3,  12, -26, -16, IM_COL32(160, 140, 100, 235) },
            { "Most C",        21,  26, -16, -11, IM_COL32(160, 140, 100, 235) },
        };
        for (const auto& b : boxes) {
            ImVec2 a = toMap(b.x0, b.z0), c = toMap(b.x1, b.z1);
            dl->AddRectFilled(a, c, b.col, 2.0f);
            dl->AddRect(a, c, IM_COL32(215, 196, 150, 200), 2.0f, 0, 1.2f);
            if (showLabels) {
                ImVec2 m((a.x+c.x)*0.5f, (a.y+c.y)*0.5f), ts = ImGui::CalcTextSize(b.lbl);
                dl->AddText({m.x-ts.x*0.5f+1,m.y-ts.y*0.5f+1}, IM_COL32(0,0,0,220), b.lbl);
                dl->AddText({m.x-ts.x*0.5f,m.y-ts.y*0.5f}, IM_COL32(244,234,208,240), b.lbl);
            }
        }
    }

    ImVec2 labP = toMap(game.world.slabPos.x, game.world.slabPos.z);
    dl->AddCircle(labP, 5.5f + 2.0f * std::sin(game.totalTime * 4.0f), IM_COL32(140, 255, 190, 210), 14, 1.8f);
    if (game.hasMoveTarget) dl->AddCircle(toMap(game.moveTarget.x, game.moveTarget.z), 4.5f, IM_COL32(255, 220, 110, 210), 10, 1.4f);
    ImVec2 pp = toMap(game.playerPos.x, game.playerPos.z);
    dl->AddCircleFilled(pp, 4.2f, IM_COL32(255, 240, 165, 255));
    dl->AddLine(pp, ImVec2(pp.x + std::sin(game.playerYaw)*9.0f, pp.y + std::cos(game.playerYaw)*9.0f), IM_COL32(255,255,255,255), 2.2f);
    dl->PopClipRect();
}

} // namespace

FrankensteinApp::FrankensteinApp() : VulkanExampleBase() {
    title = "Bride of Frankenstein — Open Castle World";
    name = "frankenstein";
    apiVersion = VK_API_VERSION_1_0;
    settings.overlay = false;
    settings.vsync = true;
    width = 1280;
    height = 720;
    logic.init(game);
    camFollowPos = game.playerPos + glm::vec3(0.0f, 0.85f + game.playerBaseY, 0.0f);
}

FrankensteinApp::~FrankensteinApp() {
    audio.shutdown();
    if (device != VK_NULL_HANDLE) vkDeviceWaitIdle(device);
    if (uiInitialized) { ui.freeResources(); uiInitialized = false; }

    for (auto& cb : gCastleBatches) { cb.gpu.vertexBuffer.destroy(); cb.gpu.indexBuffer.destroy(); }
    gCastleBatches.clear(); gCastleOpaqueDraws.clear(); gCastleAlphaDraws.clear(); gCastleLoaded = false;

    destroyOffscreenTargets(); destroyRenderTarget(shadowRT);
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
    if (deviceProperties.deviceType == VK_PHYSICAL_DEVICE_TYPE_INTEGRATED_GPU || deviceProperties.deviceType == VK_PHYSICAL_DEVICE_TYPE_CPU ||
        gpu.find("kabini") != std::string::npos || gpu.find("hd 8") != std::string::npos || gpu.find("hd 7") != std::string::npos ||
        gpu.find("hd 6") != std::string::npos || gpu.find("hd 4") != std::string::npos || gpu.find("llvmpipe") != std::string::npos ||
        gpu.find("swiftshader") != std::string::npos) quality = fk::QualityLevel::Fast;
    else if (gpu.find("760m") != std::string::npos || gpu.find("750") != std::string::npos || gpu.find("660") != std::string::npos ||
             gpu.find("650") != std::string::npos || gpu.find("gtx 7") != std::string::npos || gpu.find("gtx 6") != std::string::npos ||
             gpu.find("gt ") != std::string::npos) quality = fk::QualityLevel::Balanced;
    else quality = fk::QualityLevel::Ultra;
}

void FrankensteinApp::cycleQuality() {
    quality = static_cast<fk::QualityLevel>((static_cast<int>(quality) + 1) % 3);
    pointShadowStaticReady = false; pointShadowFaceCursor = 0;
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
    VkImageMemoryBarrier b{}; b.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
    b.srcAccessMask = srcAccess; b.dstAccessMask = dstAccess; b.oldLayout = oldLayout; b.newLayout = newLayout;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED; b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img; b.subresourceRange = { aspect, 0, 1, 0, layerCount };
    vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &b);
}

void FrankensteinApp::createImage2D(fk::RenderTarget& rt, uint32_t w, uint32_t h, VkFormat fmt, VkImageUsageFlags usage, VkImageAspectFlags aspect) {
    rt.width = std::max(1u, w); rt.height = std::max(1u, h); rt.format = fmt;
    VkImageCreateInfo ci{}; ci.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ci.imageType = VK_IMAGE_TYPE_2D; ci.format = fmt; ci.extent = { rt.width, rt.height, 1 };
    ci.mipLevels = 1; ci.arrayLayers = 1; ci.samples = VK_SAMPLE_COUNT_1_BIT; ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    ci.usage = usage; ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE; ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VK_CHECK_RESULT(vkCreateImage(device, &ci, nullptr, &rt.image));
    VkMemoryRequirements req{}; vkGetImageMemoryRequirements(device, rt.image, &req);
    VkMemoryAllocateInfo mai{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, req.size, vulkanDevice->getMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) };
    VK_CHECK_RESULT(vkAllocateMemory(device, &mai, nullptr, &rt.memory));
    VK_CHECK_RESULT(vkBindImageMemory(device, rt.image, rt.memory, 0));
    VkImageViewCreateInfo vi{}; vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = rt.image; vi.viewType = VK_IMAGE_VIEW_TYPE_2D; vi.format = fmt; vi.subresourceRange = { aspect, 0, 1, 0, 1 };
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
    tex.format = fmt; vks::Buffer staging;
    VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &staging, dataSize, const_cast<void*>(data)));
    VkImageCreateInfo ci{}; ci.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO; ci.imageType = VK_IMAGE_TYPE_2D; ci.format = fmt;
    ci.extent = { w, h, 1 }; ci.mipLevels = 1; ci.arrayLayers = layers; ci.samples = VK_SAMPLE_COUNT_1_BIT;
    ci.tiling = VK_IMAGE_TILING_OPTIMAL; ci.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE; ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VK_CHECK_RESULT(vkCreateImage(device, &ci, nullptr, &tex.image));
    VkMemoryRequirements req{}; vkGetImageMemoryRequirements(device, tex.image, &req);
    VkMemoryAllocateInfo mai{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, req.size, vulkanDevice->getMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) };
    VK_CHECK_RESULT(vkAllocateMemory(device, &mai, nullptr, &tex.memory));
    VK_CHECK_RESULT(vkBindImageMemory(device, tex.image, tex.memory, 0));
    VkCommandBuffer cmd = vulkanDevice->createCommandBuffer(VK_COMMAND_BUFFER_LEVEL_PRIMARY, true);
    transitionImage(cmd, tex.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, layers);
    std::vector<VkBufferImageCopy> regions(layers); VkDeviceSize layerBytes = static_cast<VkDeviceSize>(w) * h * 4;
    for (uint32_t i = 0; i < layers; ++i) { regions[i] = {}; regions[i].bufferOffset = layerBytes * i; regions[i].imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, i, 1 }; regions[i].imageExtent = { w, h, 1 }; }
    vkCmdCopyBufferToImage(cmd, staging.buffer, tex.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, static_cast<uint32_t>(regions.size()), regions.data());
    transitionImage(cmd, tex.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT, layers);
    vulkanDevice->flushCommandBuffer(cmd, queue, true); staging.destroy();
    VkImageViewCreateInfo vi{}; vi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    vi.image = tex.image; vi.viewType = VK_IMAGE_VIEW_TYPE_2D_ARRAY; vi.format = fmt; vi.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, layers };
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
    auto uploadOne = [&](const fk::MeshData& md, fk::GPUMesh& out) {
        if (md.vertices.empty() || md.indices.empty()) return;
        VkDeviceSize vSize = md.vertices.size() * sizeof(fk::Vertex), iSize = md.indices.size() * sizeof(uint32_t);
        vks::Buffer vStage, iStage;
        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &vStage, vSize, const_cast<fk::Vertex*>(md.vertices.data())));
        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_TRANSFER_SRC_BIT, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, &iStage, iSize, const_cast<uint32_t*>(md.indices.data())));
        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &out.vertexBuffer, vSize));
        VK_CHECK_RESULT(vulkanDevice->createBuffer(VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT, &out.indexBuffer, iSize));
        vulkanDevice->copyBuffer(&vStage, &out.vertexBuffer, queue);
        vulkanDevice->copyBuffer(&iStage, &out.indexBuffer, queue);
        vStage.destroy(); iStage.destroy();
        out.indexCount = static_cast<uint32_t>(md.indices.size());
    };

    fk::ProceduralMeshSet set = fk::generateProceduralMeshes();
    for (uint32_t i = 0; i < fk::MESH_COUNT; ++i) uploadOne(set.meshes[i], meshes[i]);

    // Upload zamku wyeksportowanego z Blendera (castle_visual.fkmesh)
    const char* visPaths[] = {
        "castle_visual.fkmesh",
        "assets/castle_visual.fkmesh",
        "data/castle_visual.fkmesh",
        "../castle_visual.fkmesh",
        "../assets/castle_visual.fkmesh",
        "../../castle_visual.fkmesh",
    };
    std::vector<fk::CastleBatch> rawBatches;
    for (const char* p : visPaths) {
        if (fk::loadCastleFKMesh(p, rawBatches, true) && !rawBatches.empty()) {
            gCastleBatches.reserve(rawBatches.size());
            size_t totalTris = 0;
            for (const auto& rb : rawBatches) {
                CastleGPUBatch gb{}; gb.header = rb.header;
                uploadOne(rb.mesh, gb.gpu);
                totalTris += rb.mesh.indices.size() / 3;
                gCastleBatches.push_back(std::move(gb));
            }
            gCastleLoaded = true;
            std::printf("[FKMC] Uploaded visual '%s': %zu batches, %zu tris\n", p, gCastleBatches.size(), totalTris);
            return;
        }
    }
    std::printf("[FKMC] castle_visual.fkmesh not found — rendering procedural WorldData castle.\n");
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
    VkFormatProperties fp{}; vkGetPhysicalDeviceFormatProperties(physicalDevice, VK_FORMAT_D16_UNORM, &fp);
    const VkFormatFeatureFlags need = VK_FORMAT_FEATURE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_BIT | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
    shadowDepthFormat = ((fp.optimalTilingFeatures & need) == need) ? VK_FORMAT_D16_UNORM : VK_FORMAT_D32_SFLOAT;

    auto makeDepthOnlyRP = [&](VkRenderPass& outRP) {
        VkAttachmentDescription att{ 0, shadowDepthFormat, VK_SAMPLE_COUNT_1_BIT, VK_ATTACHMENT_LOAD_OP_CLEAR, VK_ATTACHMENT_STORE_OP_STORE, VK_ATTACHMENT_LOAD_OP_DONT_CARE, VK_ATTACHMENT_STORE_OP_DONT_CARE, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL };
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
    createImage2D(shadowRT, fk::SHADOW_MAP_SIZE, fk::SHADOW_MAP_SIZE, shadowDepthFormat, VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_IMAGE_ASPECT_DEPTH_BIT);
    VkFramebufferCreateInfo fbci = vks::initializers::framebufferCreateInfo();
    fbci.renderPass = shadowRenderPass; fbci.attachmentCount = 1; fbci.pAttachments = &shadowRT.view;
    fbci.width = fk::SHADOW_MAP_SIZE; fbci.height = fk::SHADOW_MAP_SIZE; fbci.layers = 1;
    VK_CHECK_RESULT(vkCreateFramebuffer(device, &fbci, nullptr, &shadowFB));

    pointShadowRT.size = fk::POINT_SHADOW_SIZE;
    VkImageCreateInfo ci{}; ci.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO; ci.flags = VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
    ci.imageType = VK_IMAGE_TYPE_2D; ci.format = shadowDepthFormat; ci.extent = { pointShadowRT.size, pointShadowRT.size, 1 };
    ci.mipLevels = 1; ci.arrayLayers = 6; ci.samples = VK_SAMPLE_COUNT_1_BIT; ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    ci.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    ci.sharingMode = VK_SHARING_MODE_EXCLUSIVE; ci.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    VK_CHECK_RESULT(vkCreateImage(device, &ci, nullptr, &pointShadowRT.image));
    VkMemoryRequirements req{}; vkGetImageMemoryRequirements(device, pointShadowRT.image, &req);
    VkMemoryAllocateInfo mai{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, nullptr, req.size, vulkanDevice->getMemoryType(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT) };
    VK_CHECK_RESULT(vkAllocateMemory(device, &mai, nullptr, &pointShadowRT.memory));
    VK_CHECK_RESULT(vkBindImageMemory(device, pointShadowRT.image, pointShadowRT.memory, 0));

    VkCommandBuffer cmd = vulkanDevice->createCommandBuffer(VK_COMMAND_BUFFER_LEVEL_PRIMARY, true);
    transitionImage(cmd, pointShadowRT.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, 0, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, 6);
    VkClearDepthStencilValue dClear{ 1.0f, 0 }; VkImageSubresourceRange dRange{ VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 6 };
    vkCmdClearDepthStencilImage(cmd, pointShadowRT.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &dClear, 1, &dRange);
    transitionImage(cmd, pointShadowRT.image, VK_IMAGE_ASPECT_DEPTH_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT, VK_ACCESS_SHADER_READ_BIT, 6);
    vulkanDevice->flushCommandBuffer(cmd, queue, true);

    VkImageViewCreateInfo cvi{}; cvi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    cvi.image = pointShadowRT.image; cvi.viewType = VK_IMAGE_VIEW_TYPE_CUBE; cvi.format = shadowDepthFormat; cvi.subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, 6 };
    VK_CHECK_RESULT(vkCreateImageView(device, &cvi, nullptr, &pointShadowRT.cubeView));
    for (uint32_t f = 0; f < 6; ++f) {
        VkImageViewCreateInfo fvi{}; fvi.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        fvi.image = pointShadowRT.image; fvi.viewType = VK_IMAGE_VIEW_TYPE_2D; fvi.format = shadowDepthFormat; fvi.subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, f, 1 };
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
    VkClearDepthStencilValue dv{ 1.0f, 0 }; vkCmdClearDepthStencilImage(cmd, prepassDepthRT.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &dv, 1, &dRange);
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
        vks::initializers::vertexInputAttributeDescription(0, 2, VK_FORMAT_R32G32B32_SFLOAT, offsetof(fk::Vertex, uv)),
        vks::initializers::vertexInputAttributeDescription(0, 3, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(fk::Vertex, tangent)),
    };
    auto meshVI = vks::initializers::pipelineVertexInputStateCreateInfo(meshBind, meshAttr);
    auto emptyVI = vks::initializers::pipelineVertexInputStateCreateInfo();
    auto rastNone = vks::initializers::pipelineRasterizationStateCreateInfo(VK_POLYGON_MODE_FILL, VK_CULL_MODE_NONE, VK_FRONT_FACE_CLOCKWISE);

    {
        auto pc = vks::initializers::pushConstantRange(VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, sizeof(fk::ObjectPushConstants), 0);
        auto lci = vks::initializers::pipelineLayoutCreateInfo(&sceneSetLayout, 1); lci.pushConstantRangeCount = 1; lci.pPushConstantRanges = &pc;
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
        auto lci = vks::initializers::pipelineLayoutCreateInfo(&pointFaceSetLayout, 1); lci.pushConstantRangeCount = 1; lci.pPushConstantRanges = &pc;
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
        auto lci = vks::initializers::pipelineLayoutCreateInfo(&ssaoBlurSetLayout, 1); lci.pushConstantRangeCount = 1; lci.pPushConstantRanges = &pc;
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
        auto lci = vks::initializers::pipelineLayoutCreateInfo(0u); lci.pushConstantRangeCount = 1; lci.pPushConstantRanges = &pc;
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
        auto lci = vks::initializers::pipelineLayoutCreateInfo(&volSetLayout, 1); lci.pushConstantRangeCount = 1; lci.pPushConstantRanges = &pc;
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
        auto lci = vks::initializers::pipelineLayoutCreateInfo(0u); lci.pushConstantRangeCount = 1; lci.pPushConstantRanges = &pc;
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
        auto lci = vks::initializers::pipelineLayoutCreateInfo(&tex1SetLayout, 1); lci.pushConstantRangeCount = 1; lci.pPushConstantRanges = &pc;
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
        auto lci = vks::initializers::pipelineLayoutCreateInfo(&postSetLayout, 1); lci.pushConstantRangeCount = 1; lci.pPushConstantRanges = &pc;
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
    audio.init();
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
    if (keyCode == FK_KEY_SPACE || keyCode == FK_KEY_V) { pendingInput.jumpPressed = true; pendingInput.startPressed = true; }
    if (keyCode == FK_KEY_TAB || keyCode == KEY_Q) pendingInput.cyclePressed = true;
    if (keyCode == KEY_ENTER) pendingInput.startPressed = true;
    if (keyCode == KEY_ESCAPE || keyCode == KEY_P) pendingInput.pausePressed = true;
    if (keyCode == KEY_R) pendingInput.restartPressed = true;
    if (keyCode == FK_KEY_F1) cycleQuality();
    if (keyCode == FK_KEY_F2) pendingInput.debugWarpPressed = true;
    if (keyCode == FK_KEY_M) pendingInput.mapTogglePressed = true;
}

void FrankensteinApp::gatherInput(fk::InputState& in) {
    in = pendingInput; pendingInput = {};
    in.up = isKeyDown(KEY_W) || isKeyDown(KEY_UP); in.down = isKeyDown(KEY_S) || isKeyDown(KEY_DOWN);
    in.left = isKeyDown(KEY_A) || isKeyDown(KEY_LEFT); in.right = isKeyDown(KEY_D) || isKeyDown(KEY_RIGHT);
    if (uiInitialized && hasValidViewProj && mouseState.buttons.left &&
        !ImGui::GetIO().WantCaptureMouse && game.phase == fk::GamePhase::Playing && !game.showAutomap) {
        float wF = static_cast<float>(std::max(1u, width)), hF = static_cast<float>(std::max(1u, height));
        float ndcX = (mouseState.position.x / wF) * 2.0f - 1.0f;
        float ndcY = (mouseState.position.y / hF) * 2.0f - 1.0f;
        glm::mat4 invVP = glm::inverse(currentUBO.viewProj);
        glm::vec4 p0 = invVP * glm::vec4(ndcX, ndcY, 0.0f, 1.0f); p0 /= p0.w;
        glm::vec4 p1 = invVP * glm::vec4(ndcX, ndcY, 1.0f, 1.0f); p1 /= p1.w;
        glm::vec3 dir = glm::vec3(p1 - p0);
        if (std::abs(dir.y) > 1e-4f) {
            float t = (game.playerBaseY - p0.y) / dir.y;
            in.clickWorldPos = glm::vec3(p0) + dir * t;
            in.clickMoveActive = true;
        }
    }
}

void FrankensteinApp::updateFrameUBO(uint32_t frameIdx, float dt) {
    float wF = static_cast<float>(std::max(1u, width)), hF = static_cast<float>(std::max(1u, height));
    float aspect = wF / hF;

    glm::vec3 shake(0.0f);
    if (game.cameraShakeTimer > 0.0f) {
        float fade = std::min(1.0f, game.cameraShakeTimer * 6.0f);
        shake.x = std::sin(game.totalTime * 68.0f) * game.cameraShakeAmp * fade;
        shake.z = std::cos(game.totalTime * 79.0f) * game.cameraShakeAmp * fade;
    }

    glm::vec3 desiredFollow = game.playerPos + glm::vec3(0.0f, 0.85f + game.playerBaseY * (gCastleLoaded ? 1.0f : 0.85f), -0.20f);
    if (game.phase == fk::GamePhase::Victory)
        desiredFollow = glm::mix(desiredFollow, game.world.slabPos + glm::vec3(0.0f, 1.35f, 0.0f), glm::clamp(game.victoryTimer * 0.7f, 0.0f, 1.0f));
    camFollowPos = glm::mix(camFollowPos, desiredFollow, 1.0f - std::exp(-10.0f * std::max(dt, 0.001f)));

    glm::vec3 target = camFollowPos + glm::vec3(shake.x, 0.0f, shake.z);
    glm::vec3 camPos = target + (gCastleLoaded ? glm::vec3(28.0f, 25.0f, 28.0f) : glm::vec3(16.0f, 14.5f, 16.0f));
    float halfH = (gCastleLoaded ? 12.0f * gCastleZoom : 8.40f) * game.cameraZoomMul;
    float halfW = halfH * aspect;

    glm::mat4 view = glm::lookAt(camPos, target, glm::vec3(0.0f, 1.0f, 0.0f));
    glm::mat4 proj = glm::orthoRH(-halfW, halfW, -halfH, halfH, 0.5f, gCastleLoaded ? 180.0f : 75.0f); proj[1][1] *= -1.0f;
    float mirrorY = gCastleLoaded ? -2.05f : ((game.playerBaseY > 1.2f) ? 2.0f : 0.0f);
    glm::mat4 refView = glm::lookAt(
        glm::vec3(camPos.x, 2.0f * mirrorY - camPos.y, camPos.z),
        glm::vec3(target.x, 2.0f * mirrorY - target.y, target.z),
        glm::vec3(0.0f, 1.0f, 0.0f));
    glm::mat4 refViewProj = proj * refView;

    glm::vec3 moonDir = glm::normalize(glm::vec3(0.76f, 0.46f, 0.44f));
    glm::vec3 snapCenter(camFollowPos.x, gCastleLoaded ? camFollowPos.y : 0.0f, camFollowPos.z);
    float shadowOrthoHalf = gCastleLoaded ? 38.0f : 16.0f;
    float texelUnits = (shadowOrthoHalf * 2.0f) / float(fk::SHADOW_MAP_SIZE);
    glm::vec3 lRight = glm::normalize(glm::cross(glm::vec3(0,1,0), moonDir));
    glm::vec3 lUp    = glm::cross(moonDir, lRight);
    glm::vec3 lTarget = lRight * (std::floor(glm::dot(snapCenter, lRight) / texelUnits) * texelUnits)
                      + lUp    * (std::floor(glm::dot(snapCenter, lUp)    / texelUnits) * texelUnits);
    float lDist = gCastleLoaded ? 62.0f : 26.0f;
    glm::mat4 lView = glm::lookAt(lTarget + moonDir * lDist, lTarget, glm::vec3(0.0f, 1.0f, 0.0f));
    glm::mat4 lProj = glm::orthoRH(-shadowOrthoHalf, shadowOrthoHalf, -shadowOrthoHalf, shadowOrthoHalf, 1.0f, gCastleLoaded ? 150.0f : 56.0f);
    lProj[1][1] *= -1.0f;

    currentUBO = {};
    currentUBO.view = view; currentUBO.proj = proj; currentUBO.invProj = glm::inverse(proj);
    currentUBO.viewProj = proj * view; currentUBO.lightViewProj = lProj * lView; currentUBO.reflectViewProj = refViewProj;
    currentUBO.camPosTime = glm::vec4(camPos, game.totalTime);
    currentUBO.screenParams = glm::vec4(wF, hF, 1.0f / wF, 1.0f / hF);
    hasValidViewProj = true;

    bool outdoor = game.currentOutdoor;
    float moonInt = gCastleLoaded ? 2.65f : (outdoor ? 2.65f : (game.currentZoneType == fk::ZoneType::Crypt ? 0.14f : 0.48f));
    currentUBO.moonDirIntensity = glm::vec4(moonDir, moonInt);
    currentUBO.moonColorFlash = glm::vec4(0.56f, 0.68f, 1.0f, game.lightningFlash);

    glm::vec3 ambient = gCastleLoaded ? glm::vec3(0.070f, 0.076f, 0.115f)
        : (outdoor ? glm::vec3(0.028f, 0.036f, 0.072f)
        : (game.currentZoneType == fk::ZoneType::Crypt ? glm::vec3(0.012f, 0.016f, 0.022f)
        : (game.currentZoneType == fk::ZoneType::Sanctuary ? glm::vec3(0.028f, 0.044f, 0.068f)
        : (game.currentZoneType == fk::ZoneType::TowerLab ? glm::vec3(0.038f, 0.034f, 0.076f)
        : glm::vec3(0.036f, 0.028f, 0.032f)))));
    float fogDens = gCastleLoaded ? 0.0045f : (outdoor ? 0.014f : (game.currentZoneType == fk::ZoneType::Crypt ? 0.024f : 0.011f));
    currentUBO.ambientFogDensity = glm::vec4(ambient, fogDens);
    float darkness = (!gCastleLoaded && game.currentDark && !game.hasLamp) ? 0.92f : 0.0f;
    glm::vec3 fogCol = outdoor ? glm::vec3(0.014f, 0.020f, 0.044f)
        : (game.currentZoneType == fk::ZoneType::Crypt ? glm::vec3(0.008f, 0.012f, 0.016f) : glm::vec3(0.012f, 0.011f, 0.020f));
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
    float bpmNorm = glm::clamp((game.bpm - fk::BPM_BASE) / (fk::BPM_FATAL - fk::BPM_BASE), 0.0f, 1.0f);
    if (game.hasLamp) {
        float flk = 1.0f + (0.07f + 0.09f * bpmNorm) * std::sin(game.totalTime * (11.0f + 9.0f * bpmNorm))
                  + 0.04f * std::sin(game.totalTime * 23.0f) + 0.06f * game.heartbeatPulse * bpmNorm;
        pushLight(game.lampWorldPos, glm::vec3(1.0f, 0.68f, 0.28f), (gCastleLoaded ? 9.5f : 7.8f) * flk, gCastleLoaded ? 16.5f : 11.5f);
    } else if (game.currentDark) pushLight(game.playerPos + glm::vec3(0, 1.2f + py, 0), {0.55f, 0.62f, 0.90f}, 1.6f, 4.4f);
    else pushLight(game.playerPos + glm::vec3(0, 1.2f + py, 0), {0.75f, 0.80f, 1.0f}, 0.75f, 4.8f);

    const auto& lightPool = gCastleLoaded ? getCastleLights() : game.world.lights;
    float lightCullSq = gCastleLoaded ? (65.0f * 65.0f) : (26.0f * 26.0f);
    struct CandLight { float d2; const fk::LightDef* l; };
    std::vector<CandLight> cands; cands.reserve(lightPool.size());
    for (const auto& l : lightPool) {
        float dx = l.pos.x - camFollowPos.x, dz = l.pos.z - camFollowPos.z;
        float d2 = dx * dx + dz * dz;
        if (d2 < lightCullSq) cands.push_back({ d2, &l });
    }
    std::sort(cands.begin(), cands.end(), [](const CandLight& a, const CandLight& b) { return a.d2 < b.d2; });
    for (const auto& c : cands) {
        if (lCount >= static_cast<int>(fk::MAX_GPU_LIGHTS) - 2) break;
        const fk::LightDef& l = *c.l;
        float flk = 1.0f;
        if (l.flicker > 0.01f) flk += 0.16f * std::sin(game.totalTime * (5.5f + l.flicker * 2.5f) + l.pos.x) + 0.09f * std::sin(game.totalTime * 17.0f + l.pos.z * 2.1f);
        float vb = (game.phase == fk::GamePhase::Victory && glm::distance(glm::vec2(l.pos.x, l.pos.z), glm::vec2(game.world.slabPos.x, game.world.slabPos.z)) < 14.0f) ? 2.15f : 1.0f;
        pushLight(l.pos, l.color, l.intensity * flk * vb * 1.65f, l.radius * 1.15f);
    }
    for (const auto& e : game.enemies) {
        if (e.type == fk::EnemyType::Ghost) {
            float dx = e.pos.x - camFollowPos.x, dz = e.pos.z - camFollowPos.z;
            if (dx * dx + dz * dz < 22.0f * 22.0f) pushLight(e.pos + glm::vec3(0, 1.0f, 0), {0.24f, 0.92f, 0.76f}, 2.8f, 5.5f);
        }
    }

    glm::vec3 psPos(0.0f); float psRad = 0.0f;
    if (game.hasLamp && lCount > 0) { psPos = glm::vec3(currentUBO.lights[0].posRadius); psRad = currentUBO.lights[0].posRadius.w; }
    else if (!cands.empty()) { psPos = cands[0].l->pos; psRad = cands[0].l->radius * 1.15f; }
    currentUBO.pointShadowPosRad = glm::vec4(psPos, psRad);

    int packedW = (game.phase == fk::GamePhase::Victory ? 1 : 0) | (static_cast<int>(quality) << 1) | (hasWaterVisible ? 8 : 0);
    currentUBO.counts = glm::ivec4(lCount, outdoor ? 1 : 0, game.inSanctuary ? 1 : 0, packedW);
    memcpy(frameUBOs[frameIdx].mapped, &currentUBO, sizeof(fk::FrameUBO));

    reflectUBO = currentUBO; reflectUBO.view = refView; reflectUBO.viewProj = refViewProj;
    reflectUBO.camPosTime = glm::vec4(camPos.x, 2.0f * mirrorY - camPos.y, camPos.z, game.totalTime);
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
    gCastleOpaqueDraws.clear(); gCastleAlphaDraws.clear();
    hasWaterVisible = false;

    auto addFlame = [&](glm::vec3 pos, float w, float h, float seed, float inten) {
        if (fireInstances.size() < fk::MAX_FIRE_FLAMES) fireInstances.push_back({ pos, w, h, seed, inten, 1.0f });
    };

    if (gCastleLoaded) {
        for (size_t i = 0; i < gCastleBatches.size(); ++i) {
            const auto& h = gCastleBatches[i].header;
            if (h.isRoof != 0 && !gShowRoofs) continue;
            glm::vec4 baseCol(h.tint[0], h.tint[1], h.tint[2], h.tint[3]);
            if (h.isWater != 0) {
                hasWaterVisible = true;
                baseCol.a = 0.85f;
                // Bez MAT_FLAG_PUDDLE (zeby maska kolowa nie wycinala dziur w fosie!)
                fk::ObjectPushConstants pc = makePC(glm::mat4(1.0f), baseCol, glm::vec4(0,0,0,static_cast<float>(h.texLayer)), h.rough, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV, 0.0f, 0.35f);
                gCastleAlphaDraws.push_back({ i, pc, false, false });
            } else {
                glm::vec3 emRGB = (h.emissive > 0.01f) ? (glm::vec3(h.tint[0], h.tint[1], h.tint[2]) * h.emissive) : glm::vec3(0.0f);
                float flags = (h.emissive > 0.01f) ? 0.0f : fk::MAT_FLAG_WORLD_UV;
                fk::ObjectPushConstants pc = makePC(glm::mat4(1.0f), baseCol, glm::vec4(emRGB, static_cast<float>(h.texLayer)), h.rough, h.metal, 1.0f, flags, 0.02f, 0.22f);
                bool casts = (h.emissive <= 0.01f);
                gCastleOpaqueDraws.push_back({ i, pc, casts, casts });
            }
        }
        // Plomienie koksownikow w nowym zamku
        for (const auto& l : getCastleLights()) {
            if (l.color.r > 0.9f && l.color.g < 0.7f) addFlame(l.pos - glm::vec3(0, 0.35f, 0), 0.65f, 1.05f, l.pos.x + l.pos.z, 1.85f);
        }
    } else {
        // --- Oryginalny proceduralny zamek WorldData.cpp (fallback) ---
        const float cullR = 29.0f;
        auto inRangePt = [&](float x, float z, float extra = 0.0f) {
            float dx = x - camFollowPos.x, dz = z - camFollowPos.z, r = cullR + extra;
            return (dx * dx + dz * dz) <= r * r;
        };
        auto inRangeBox = [&](float minX, float maxX, float minZ, float maxZ, float pad = 4.0f) {
            float cx = glm::clamp(camFollowPos.x, minX, maxX), cz = glm::clamp(camFollowPos.z, minZ, maxZ);
            float dx = cx - camFollowPos.x, dz = cz - camFollowPos.z, r = cullR + pad;
            return (dx * dx + dz * dz) <= r * r;
        };
        for (const auto& fl : game.world.floors) {
            if (!inRangeBox(fl.minX, fl.maxX, fl.minZ, fl.maxZ)) continue;
            float w = fl.maxX - fl.minX, d = fl.maxZ - fl.minZ, cx = 0.5f * (fl.minX + fl.maxX), cz = 0.5f * (fl.minZ + fl.maxZ);
            if (fl.isWater) {
                hasWaterVisible = true;
                alphaDraws.push_back({ fk::MESH_DITCH_WATER, makePC(makeTransform({cx, fl.y - 0.075f, cz}, 0.0f, {w / 1.73f, 1.0f, d / 0.81f}), {0.42f,0.56f,0.78f,0.88f}, {0,0,0,fk::TEX_EMISSIVE_GLASS}, 0.04f, 0.0f, 1.0f, fk::MAT_FLAG_PUDDLE), false, false });
            } else if (fl.isAbyss) {
                opaqueDraws.push_back({ fk::MESH_ABYSS_GAP, makePC(makeTransform({cx, fl.y, cz}, 0.0f, {w, 1.0f, d}), {0.02f,0.02f,0.04f,1}, {0,0,0,fk::TEX_CRYPT_STONE}, 1.0f, 0.0f, 1.0f, fk::MAT_FLAG_UNLIT), false, false });
            } else {
                opaqueDraws.push_back({ fk::MESH_FLOOR_TILE, makePC(makeTransform({cx, fl.y, cz}, 0.0f, {w, 1.0f, d}), glm::vec4(fl.tint, 1.0f), glm::vec4(0,0,0, static_cast<float>(fl.texLayer)), fl.rough, fl.metal, 1.0f, fk::MAT_FLAG_WORLD_UV, 0.025f, 0.12f), false, false });
            }
        }
        if (inRangePt(game.world.towerCenter.x, game.world.towerCenter.z, 7.0f)) {
            glm::mat4 twM = makeTransform(game.world.towerCenter);
            opaqueDraws.push_back({ fk::MESH_TOWER_WALL, makePC(twM, {0.82f,0.80f,0.86f,1}, {0,0,0,fk::TEX_GOTHIC_BRICK}, 0.94f, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV, 0.02f, 0.24f), true, true });
            opaqueDraws.push_back({ fk::MESH_SPIRAL_STAIRCASE, makePC(twM, {0.76f,0.78f,0.82f,1}, {0,0,0,fk::TEX_FLAGSTONE}, 0.90f, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV, 0.02f, 0.22f), true, true });
        }
        float blendRate = 1.0f - std::exp(-12.0f * std::max(dt, 0.001f));
        auto shouldCutWall = [&](const fk::WallSegment& ws) -> bool {
            if (ws.baseY + ws.height < game.playerBaseY + 0.5f) return false;
            const float px = game.playerPos.x, pz = game.playerPos.z, margin = 2.1f;
            if (ws.isHorizontal) { float dz = ws.pos.z - pz; if (dz <= 0.15f || dz > 5.8f) return false; float rayX = px + dz; return (rayX >= ws.pos.x - ws.length*0.5f - margin && rayX <= ws.pos.x + ws.length*0.5f + margin); }
            else { float dx = ws.pos.x - px; if (dx <= 0.15f || dx > 5.8f) return false; float rayZ = pz + dx; return (rayZ >= ws.pos.z - ws.length*0.5f - margin && rayZ <= ws.pos.z + ws.length*0.5f + margin); }
        };
        auto shouldCutDoor = [&](const fk::WorldDoor& wd) -> bool {
            if (wd.pos.y + 3.5f < game.playerBaseY + 0.5f) return false;
            const float px = game.playerPos.x, pz = game.playerPos.z;
            if (wd.isHorizontal) { float dz = wd.pos.z - pz; return dz > 0.15f && dz <= 5.8f && std::abs((px + dz) - wd.pos.x) < 3.0f; }
            else { float dx = wd.pos.x - px; return dx > 0.15f && dx <= 5.8f && std::abs((pz + dx) - wd.pos.z) < 3.0f; }
        };
        for (auto& ws : game.world.walls) {
            if (!inRangePt(ws.pos.x, ws.pos.z, ws.length * 0.5f + 2.0f)) continue;
            float tgt = ws.alwaysCutaway ? 1.0f : (ws.neverCutaway ? 0.0f : (shouldCutWall(ws) ? 1.0f : 0.0f));
            ws.cutFactor = glm::mix(ws.cutFactor, tgt, blendRate);
            if (ws.isIronFence) { opaqueDraws.push_back({ fk::MESH_FENCE_SPIKES, makePC(makeTransform(ws.pos, ws.yaw, {ws.length, 1.35f, 1.35f}), {0.55f,0.58f,0.64f,1}, {0,0,0,fk::TEX_WROUGHT_IRON}, 0.42f, 0.92f), true, true }); continue; }
            bool useCut = (ws.cutFactor >= 0.5f);
            float flags = static_cast<float>(static_cast<int>(fk::MAT_FLAG_WORLD_UV) | (useCut ? static_cast<int>(fk::MAT_FLAG_CUTAWAY) : 0));
            float sy = useCut ? 1.0f : ((ws.height / fk::WALL_HEIGHT) * glm::mix(1.0f, 0.25f, ws.cutFactor * 2.0f));
            opaqueDraws.push_back({ useCut ? fk::MESH_WALL_CUTAWAY : fk::MESH_WALL_FULL, makePC(makeTransform(ws.pos, ws.yaw, {ws.length, sy, 1.0f}), glm::vec4(ws.tint, 1.0f), glm::vec4(0,0,0, static_cast<float>(ws.texLayer)), 1.0f, 1.0f, 1.0f, flags, 0.03f, 0.18f), !useCut, !useCut });
        }
        for (auto& wd : game.world.doors) {
            if (!inRangePt(wd.pos.x, wd.pos.z, 3.0f)) continue;
            float tgt = wd.alwaysCutaway ? 1.0f : (wd.neverCutaway ? 0.0f : (shouldCutDoor(wd) ? 1.0f : 0.0f));
            wd.cutFactor = glm::mix(wd.cutFactor, tgt, blendRate); bool isCut = (wd.cutFactor >= 0.5f);
            if (!isCut) opaqueDraws.push_back({ fk::MESH_WALL_ARCH, makePC(makeTransform(wd.pos, wd.yaw), {0.95f,0.92f,0.98f,1}, {0,0,0,fk::TEX_GOTHIC_BRICK}, 0.95f, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV, 0.025f, 0.25f), true, true });
            if (wd.state == fk::DoorState::Locked) { glm::vec3 lc = fk::keyColorRGB(wd.lockColor); opaqueDraws.push_back({ fk::MESH_DOOR, makePC(makeTransform(wd.pos, wd.yaw, {1.0f, glm::mix(1.0f, 0.34f, wd.cutFactor), 1.0f}), glm::vec4(lc*0.62f,1), glm::vec4(lc*0.14f, fk::TEX_WOOD_PLANKS), 0.72f, 0.25f), !isCut, !isCut }); }
            else if (wd.state == fk::DoorState::Cracked) opaqueDraws.push_back({ fk::MESH_WALL_CRACKED, makePC(makeTransform(wd.pos, wd.yaw, {1.0f, glm::mix(1.0f, 0.34f, wd.cutFactor), 1.0f}), {0.76f,0.72f,0.68f,1}, {0.16f,0.11f,0.05f,fk::TEX_CRYPT_STONE}, 1.0f, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV), !isCut, !isCut });
            else opaqueDraws.push_back({ fk::MESH_THRESHOLD_STEP, makePC(makeTransform(wd.pos, wd.yaw), {0.86f,0.86f,0.92f,1}, {0.06f,0.08f,0.14f,fk::TEX_FLAGSTONE}, 0.72f, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV), false, true });
        }
        for (const auto& pr : game.world.props) {
            if (!inRangePt(pr.pos.x, pr.pos.z, 3.5f)) continue;
            glm::mat4 m = makeTransform(pr.pos, pr.yaw, pr.scale);
            if (pr.type == fk::PropType::Gravestone) opaqueDraws.push_back({ fk::MESH_GRAVESTONE, makePC(m, {0.72f,0.74f,0.78f,1}, {0,0,0,fk::TEX_GOTHIC_BRICK}, 0.92f) });
            else if (pr.type == fk::PropType::Pillar) opaqueDraws.push_back({ fk::MESH_PILLAR, makePC(m, {0.82f,0.82f,0.88f,1}, {0,0,0,fk::TEX_GOTHIC_BRICK}, 0.92f) });
            else if (pr.type == fk::PropType::Brazier) { opaqueDraws.push_back({ fk::MESH_BRAZIER, makePC(m, {0.38f,0.36f,0.36f,1}, {0,0,0,fk::TEX_WROUGHT_IRON}, 0.38f, 0.92f) }); addFlame(pr.pos + glm::vec3(0, 1.05f*pr.scale.y, 0), 0.72f, 1.18f, pr.pos.x, 1.95f); }
            else if (pr.type == fk::PropType::Watchtower) opaqueDraws.push_back({ fk::MESH_WATCHTOWER, makePC(m, {0.82f,0.80f,0.84f,1}, {0,0,0,fk::TEX_GOTHIC_BRICK}, 0.94f, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV) });
            else if (pr.type == fk::PropType::Fountain) opaqueDraws.push_back({ fk::MESH_FOUNTAIN, makePC(m, {0.80f,0.82f,0.86f,1}, {0,0,0,fk::TEX_FLAGSTONE}, 0.85f, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV) });
            else if (pr.type == fk::PropType::MoatBridge) opaqueDraws.push_back({ fk::MESH_MOAT_BRIDGE, makePC(m, {0.82f,0.80f,0.78f,1}, {0,0,0,fk::TEX_GOTHIC_BRICK}, 0.92f, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV) });
            else if (pr.type == fk::PropType::Mausoleum) opaqueDraws.push_back({ fk::MESH_MAUSOLEUM, makePC(m, {0.76f,0.78f,0.82f,1}, {0,0,0,fk::TEX_GOTHIC_BRICK}, 0.94f, 0.0f, 1.0f, fk::MAT_FLAG_WORLD_UV) });
            else if (pr.type == fk::PropType::OperatingSlab) opaqueDraws.push_back({ fk::MESH_OPERATING_SLAB, makePC(m, {0.85f,0.88f,0.92f,1}, {0,0,0,fk::TEX_MARBLE}, 0.32f, 0.15f) });
            else if (pr.type == fk::PropType::TeslaCoil) opaqueDraws.push_back({ fk::MESH_TESLA_COIL, makePC(m, {0.90f,0.78f,0.56f,1}, {0.55f,0.42f,1.4f,fk::TEX_BRASS}, 0.28f, 0.94f) });
        }
        for (const auto& pk : game.world.pickups) {
            if (pk.collected || !inRangePt(pk.pos.x, pk.pos.z, 2.0f)) continue;
            glm::mat4 pm = makeTransform(pk.pos + glm::vec3(0, 0.4f + 0.1f*std::sin(game.totalTime*3.0f), 0), game.totalTime*1.8f, {1.22f,1.22f,1.22f});
            if (pk.item == fk::ItemType::Lamp) { opaqueDraws.push_back({ fk::MESH_LAMP, makePC(pm, {0.95f,0.78f,0.42f,1}, {1.4f,0.92f,0.32f,fk::TEX_BRASS}, 0.28f, 0.88f) }); addFlame(pk.pos + glm::vec3(0, 0.46f, 0), 0.20f, 0.34f, 4.2f, 1.45f); }
            else if (fk::itemToKeyColor(pk.item) != fk::KeyColor::None) { glm::vec3 kc = fk::keyColorRGB(fk::itemToKeyColor(pk.item)); opaqueDraws.push_back({ fk::MESH_KEY, makePC(pm, glm::vec4(kc,1), glm::vec4(kc*0.85f, fk::TEX_BRASS), 0.28f, 0.90f) }); }
        }
    }

    // Proceduralna postac Panny Mlodej (aktywna w obu trybach!)
    {
        const float PI = glm::pi<float>();
        float p = (game.playerAnimDuration > 0.01f && game.playerAnimTimer > 0.0f) ? glm::clamp(1.0f - (game.playerAnimTimer / game.playerAnimDuration), 0.0f, 1.0f) : 0.0f;
        float ww = game.walkWeight;
        float bpmNorm = glm::clamp((game.bpm - fk::BPM_BASE) / (fk::BPM_FATAL - fk::BPM_BASE), 0.0f, 1.0f);
        float idleMask = 1.0f - 0.55f * ww;
        float walkBob = 0.5f * (1.0f - std::cos(2.0f * game.playerWalkPhase)) * 0.058f * ww;
        float breath = std::sin(game.breathPhase) * (0.014f + 0.014f * bpmNorm) * idleMask;
        float tgtBodyY = walkBob + breath, tgtBodyPitch = game.moveLean + 0.075f * bpmNorm;
        float tgtBodyTwist = std::sin(game.playerWalkPhase) * 0.11f * ww;
        float tgtBodyRoll = std::cos(game.playerWalkPhase) * 0.042f * ww + game.turnRate * 0.055f;
        float tgtHeadYaw = -tgtBodyTwist * 0.55f + game.turnRate * 0.18f;
        float tgtHeadPitch = std::sin(game.breathPhase - 0.6f) * (0.025f + 0.030f * bpmNorm) * idleMask;
        float breeze = game.currentOutdoor ? (0.032f * std::sin(game.totalTime * 3.1f + game.playerPos.x * 0.7f)) : (0.009f * std::sin(game.totalTime * 1.9f));
        float tgtDressLag = game.moveLean * 1.15f + ww * 0.085f + breeze;
        float tgtHairLag = -game.moveLean * 0.65f - ww * 0.055f + breeze * 1.4f;
        float tgtDressSY = 1.0f, tgtPitch = 1.00f, tgtRoll = -0.14f, blendRate2 = 18.0f;
        glm::vec3 tgtHandPos(0.28f, 0.84f, 0.24f);
        if (!game.playerGrounded) { tgtDressSY = 1.0f + std::min(0.18f, game.playerJumpY * 0.14f); tgtBodyPitch += 0.08f; tgtHandPos = {0.30f, 0.96f, 0.22f}; tgtPitch = 0.55f; }
        else if (game.landSquashTimer > 0.0f) { float sq = game.landSquashTimer / 0.18f; tgtDressSY = 1.0f - 0.18f * sq; tgtBodyY -= 0.12f * sq; tgtBodyPitch += 0.14f * sq; }
        if (game.playerAnim == fk::PlayerAnim::Swing) { float u = std::sin(p * PI); tgtBodyPitch += 0.24f * u; tgtHandPos += glm::vec3(-0.04f * u, -0.12f * u, 0.25f * u); tgtPitch = 1.45f; }
        else if (ww > 0.01f) { tgtHandPos.z += std::sin(game.playerWalkPhase) * 0.085f * ww; tgtHandPos.y += 0.5f * (1.0f + std::cos(2.0f * game.playerWalkPhase)) * 0.025f * ww; }

        float dtSafe = std::max(dt, 0.001f);
        float blend = glm::clamp(1.0f - std::exp(-blendRate2 * dtSafe), 0.08f, 0.85f);
        float softBlend = glm::clamp(1.0f - std::exp(-12.0f * dtSafe), 0.06f, 0.65f);
        rigHandPos = glm::mix(rigHandPos, tgtHandPos, blend); rigItemPitch = glm::mix(rigItemPitch, tgtPitch, blend); rigItemRoll = glm::mix(rigItemRoll, tgtRoll, blend);
        rigBodyPitch = glm::mix(rigBodyPitch, tgtBodyPitch, blend); rigBodyTwist = glm::mix(rigBodyTwist, tgtBodyTwist, blend); rigBodyRoll = glm::mix(rigBodyRoll, tgtBodyRoll, softBlend);
        rigBodyY = glm::mix(rigBodyY, tgtBodyY, softBlend); rigDressScaleY = glm::mix(rigDressScaleY, tgtDressSY, softBlend);
        rigHeadYaw = glm::mix(rigHeadYaw, tgtHeadYaw, softBlend); rigHeadPitch = glm::mix(rigHeadPitch, tgtHeadPitch, softBlend);
        rigDressLag = glm::mix(rigDressLag, tgtDressLag, softBlend); rigHairLag = glm::mix(rigHairLag, tgtHairLag, softBlend);

        glm::mat4 baseM = makeTransform(game.playerPos + glm::vec3(0.0f, rigBodyY + game.playerBaseY + game.playerJumpY, 0.0f), game.playerYaw);
        float waistY = 0.96f * rigDressScaleY;
        glm::mat4 dressM = glm::scale(glm::translate(glm::rotate(glm::rotate(glm::translate(baseM, {0,waistY,0}), rigDressLag, {1,0,0}), -rigBodyRoll*0.55f, {0,0,1}), {0,-waistY,0}), {1.0f+(1.0f-rigDressScaleY)*0.4f, rigDressScaleY, 1.0f+(1.0f-rigDressScaleY)*0.4f});
        glm::mat4 upperM = glm::translate(glm::rotate(glm::rotate(glm::rotate(glm::translate(baseM, {0,0.98f,0}), rigBodyTwist, {0,1,0}), rigBodyPitch, {1,0,0}), rigBodyRoll, {0,0,1}), {0,-0.98f,0});
        glm::mat4 headM  = glm::translate(glm::rotate(glm::rotate(glm::translate(upperM, {0,1.32f,0}), rigHeadYaw, {0,1,0}), rigHeadPitch, {1,0,0}), {0,-1.32f,0});
        glm::mat4 hairM  = glm::translate(glm::rotate(glm::rotate(glm::translate(headM, {0,1.56f,0}), rigHairLag, {1,0,0}), -rigBodyRoll*0.7f, {0,0,1}), {0,-1.56f,0});

        fk::ObjectPushConstants dressPC  = makePC(dressM, {0.88f,0.86f,0.92f,1}, {0.03f,0.03f,0.06f,fk::TEX_FABRIC}, 0.82f, 0, 1, fk::MAT_FLAG_VELVET, 0, 0.65f, 0.025f);
        fk::ObjectPushConstants hairPC   = makePC(hairM,  {0.07f,0.06f,0.09f,1}, {0,0,0,fk::TEX_FABRIC}, 0.50f, 0.16f, 1, 0, 0, 0.55f, 0.012f);
        fk::ObjectPushConstants streakPC = makePC(hairM,  {1,0.99f,0.96f,1}, {0.24f,0.28f,0.40f,fk::TEX_FABRIC}, 0.40f, 0, 1, 0, 0, 0.80f, 0.012f);
        dressPC.extra.z = ww; hairPC.extra.z = -1.0f - ww; streakPC.extra.z = -1.0f - ww;
        opaqueDraws.push_back({ fk::MESH_BRIDE_DRESS, dressPC });
        opaqueDraws.push_back({ fk::MESH_BRIDE_TORSO, makePC(upperM, {0.97f,0.89f,0.84f,1}, {0,0,0,fk::TEX_BONE_FLESH}, 0.48f, 0, 1, fk::MAT_FLAG_SSS, 0, 0.50f) });
        opaqueDraws.push_back({ fk::MESH_BRIDE_HEAD,  makePC(headM,  {0.98f,0.90f,0.85f,1}, {0,0,0,fk::TEX_BONE_FLESH}, 0.44f, 0, 1, fk::MAT_FLAG_SSS, 0, 0.55f) });
        opaqueDraws.push_back({ fk::MESH_BRIDE_HAIR, hairPC });
        opaqueDraws.push_back({ fk::MESH_BRIDE_STREAK, streakPC });

        if (game.hasLamp) {
            float lBlend = 1.0f - std::exp(-12.0f * dtSafe);
            rigLampPitch = glm::mix(rigLampPitch, game.moveLean*1.6f + std::sin(game.playerWalkPhase)*0.22f*ww, lBlend);
            rigLampRoll  = glm::mix(rigLampRoll, -game.turnRate*0.38f, lBlend);
            glm::mat4 lampM = glm::scale(glm::translate(glm::rotate(glm::rotate(glm::translate(upperM, {-0.29f,0.88f,0.23f}), rigLampPitch, {1,0,0}), rigLampRoll, {0,0,1}), {0,-0.30f,0}), {0.55f,0.55f,0.55f});
            glm::vec3 lw = glm::vec3(lampM * glm::vec4(0.0f, 0.24f, 0.0f, 1.0f));
            game.lampWorldPos = lw + glm::vec3(0.0f, 0.26f, 0.0f);
            opaqueDraws.push_back({ fk::MESH_LAMP, makePC(lampM, {1,0.82f,0.42f,1}, {0.42f,0.26f,0.06f,fk::TEX_BRASS}, 0.25f, 0.88f) });
            addFlame(lw, 0.16f, 0.30f, 8.8f, 1.75f);
        } else {
            game.lampWorldPos = game.playerPos + glm::vec3(0.0f, 1.2f + game.playerBaseY + game.playerJumpY, 0.0f);
        }
    }
}

void FrankensteinApp::recordCommandBuffer(VkCommandBuffer cmd, uint32_t frameIdx) {
    VK_CHECK_RESULT(vkResetCommandBuffer(cmd, 0));
    VkCommandBufferBeginInfo bi = vks::initializers::commandBufferBeginInfo();
    VK_CHECK_RESULT(vkBeginCommandBuffer(cmd, &bi));
    VkDeviceSize zero = 0;

    auto drawMeshList = [&](const std::vector<fk::DrawCallItem>& list, VkPipelineLayout layout, bool shadowOnly, bool reflOnly, bool clipY0) {
        int lastMesh = -1;
        for (const auto& dc : list) {
            if ((shadowOnly && !dc.castsShadow) || (reflOnly && !dc.inReflection) || meshes[dc.mesh].indexCount == 0) continue;
            fk::ObjectPushConstants pc = clipY0 ? withFlag(dc.pc, fk::MAT_FLAG_CLIP_Y0) : dc.pc;
            vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
            if (static_cast<int>(dc.mesh) != lastMesh) {
                vkCmdBindVertexBuffers(cmd, 0, 1, &meshes[dc.mesh].vertexBuffer.buffer, &zero);
                vkCmdBindIndexBuffer(cmd, meshes[dc.mesh].indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);
                lastMesh = static_cast<int>(dc.mesh);
            }
            vkCmdDrawIndexed(cmd, meshes[dc.mesh].indexCount, 1, 0, 0, 0);
        }
    };

    auto drawCastleList = [&](const std::vector<CastleDrawItem>& list, VkPipelineLayout layout, bool shadowOnly, bool reflOnly, bool clipY0) {
        for (const auto& dc : list) {
            if ((shadowOnly && !dc.castsShadow) || (reflOnly && !dc.inReflection)) continue;
            const auto& gpu = gCastleBatches[dc.batchIdx].gpu;
            if (gpu.indexCount == 0) continue;
            fk::ObjectPushConstants pc = clipY0 ? withFlag(dc.pc, fk::MAT_FLAG_CLIP_Y0) : dc.pc;
            vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(pc), &pc);
            vkCmdBindVertexBuffers(cmd, 0, 1, &gpu.vertexBuffer.buffer, &zero);
            vkCmdBindIndexBuffer(cmd, gpu.indexBuffer.buffer, 0, VK_INDEX_TYPE_UINT32);
            vkCmdDrawIndexed(cmd, gpu.indexCount, 1, 0, 0, 0);
        }
    };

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
        drawCastleList(gCastleOpaqueDraws, pbrPipeLayout, true, false, false);
        drawMeshList(opaqueDraws, pbrPipeLayout, true, false, false);
        vkCmdEndRenderPass(cmd);
    }

    // PASS 2: Point Shadow (ULTRA)
    if (quality == fk::QualityLevel::Ultra) {
        glm::vec3 psPos = glm::vec3(currentUBO.pointShadowPosRad);
        if (glm::distance(psPos, lastPointShadowPos) > 1.5f || game.hasLamp != lastPointShadowHasLamp) {
            pointShadowStaticReady = false; pointShadowFaceCursor = 0; lastPointShadowPos = psPos; lastPointShadowHasLamp = game.hasLamp;
        }
        VkClearValue sc{}; sc.depthStencil = { 1.0f, 0 };
        VkViewport vp = vks::initializers::viewport(float(fk::POINT_SHADOW_SIZE), float(fk::POINT_SHADOW_SIZE), 0, 1);
        VkRect2D rc = vks::initializers::rect2D(fk::POINT_SHADOW_SIZE, fk::POINT_SHADOW_SIZE, 0, 0);
        bool hasPL = (currentUBO.pointShadowPosRad.w > 0.1f);
        uint32_t faces = !pointShadowStaticReady ? 6u : (game.hasLamp ? 3u : 2u);
        for (uint32_t k = 0; k < faces; ++k) {
            uint32_t f = (pointShadowFaceCursor + k) % 6u;
            VkRenderPassBeginInfo rpbi = vks::initializers::renderPassBeginInfo();
            rpbi.renderPass = pointShadowRenderPass; rpbi.framebuffer = pointShadowRT.faceFBs[f]; rpbi.renderArea = { {0,0}, {fk::POINT_SHADOW_SIZE, fk::POINT_SHADOW_SIZE} }; rpbi.clearValueCount = 1; rpbi.pClearValues = &sc;
            vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
            if (hasPL) {
                vkCmdSetViewport(cmd, 0, 1, &vp); vkCmdSetScissor(cmd, 0, 1, &rc);
                vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pointShadowPipeline);
                vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pointShadowPipeLayout, 0, 1, &pointFaceDescSets[frameIdx][f], 0, nullptr);
                drawCastleList(gCastleOpaqueDraws, pointShadowPipeLayout, true, false, false);
                drawMeshList(opaqueDraws, pointShadowPipeLayout, true, false, false);
            }
            vkCmdEndRenderPass(cmd);
        }
        pointShadowFaceCursor = (pointShadowFaceCursor + faces) % 6u; pointShadowStaticReady = true;
    }

    // PASS 3, 4 & 5: Prepass, SSAO & Reflection
    if (quality < fk::QualityLevel::Fast) {
        std::array<VkClearValue, 2> cl{}; cl[0].color = { {0,0,1,1} }; cl[1].depthStencil = { 1, 0 };
        VkRenderPassBeginInfo rpbi = vks::initializers::renderPassBeginInfo();
        rpbi.renderPass = prepassRenderPass; rpbi.framebuffer = prepassFB; rpbi.renderArea = { {0,0}, {prepassNormalRT.width, prepassNormalRT.height} }; rpbi.clearValueCount = 2; rpbi.pClearValues = cl.data();
        vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
        VkViewport vp = vks::initializers::viewport(float(prepassNormalRT.width), float(prepassNormalRT.height), 0, 1); VkRect2D rc = vks::initializers::rect2D(prepassNormalRT.width, prepassNormalRT.height, 0, 0);
        vkCmdSetViewport(cmd, 0, 1, &vp); vkCmdSetScissor(cmd, 0, 1, &rc);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, prepassPipeline);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pbrPipeLayout, 0, 1, &sceneDescSets[frameIdx], 0, nullptr);
        drawCastleList(gCastleOpaqueDraws, pbrPipeLayout, false, false, false);
        drawMeshList(opaqueDraws, pbrPipeLayout, false, false, false);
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

        if (hasWaterVisible) {
            std::array<VkClearValue, 2> rc2{}; rc2[0].color = { {0.008f,0.01f,0.022f,1} }; rc2[1].depthStencil = { 1, 0 };
            rpbi.renderPass = reflectRenderPass; rpbi.framebuffer = reflectFB; rpbi.renderArea = { {0,0}, {reflectWidth, reflectHeight} }; rpbi.pClearValues = rc2.data();
            vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
            VkViewport rvp = vks::initializers::viewport(float(reflectWidth), float(reflectHeight), 0, 1); VkRect2D rsc = vks::initializers::rect2D(reflectWidth, reflectHeight, 0, 0);
            vkCmdSetViewport(cmd, 0, 1, &rvp); vkCmdSetScissor(cmd, 0, 1, &rsc);
            fk::SkyPushConstants rSky{ glm::vec4(game.totalTime, game.lightningFlash, game.currentOutdoor?1.0f:0.0f, 0), glm::vec4(1, 1, float(reflectWidth)/float(reflectHeight), game.currentOutdoor?1.0f:0.0f) };
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, reflectSkyPipeline); vkCmdPushConstants(cmd, skyPipeLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(rSky), &rSky); vkCmdDraw(cmd,3,1,0,0);
            vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pbrPipeLayout, 0, 1, &reflectDescSets[frameIdx], 0, nullptr);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, reflectOpaquePipeline);
            drawCastleList(gCastleOpaqueDraws, pbrPipeLayout, false, true, true);
            drawMeshList(opaqueDraws, pbrPipeLayout, false, true, true);
            vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, reflectAlphaPipeline);
            drawCastleList(gCastleAlphaDraws, pbrPipeLayout, false, true, true);
            drawMeshList(alphaDraws, pbrPipeLayout, false, true, true);
            if (fCount > 0) { vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, reflectFirePipeline); vkCmdBindVertexBuffers(cmd,0,1,&fireBuffers[frameIdx].buffer,&zero); vkCmdDraw(cmd,6,fCount,0,0); }
            if (lCount > 0) { fk::BillboardsPushConstants bbPC{ reflectUBO.viewProj }; vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, reflectLightningPipeline); vkCmdPushConstants(cmd, billboardPipeLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(bbPC), &bbPC); vkCmdBindVertexBuffers(cmd,0,1,&lightningBuffers[frameIdx].buffer,&zero); vkCmdDraw(cmd,lCount,1,0,0); }
            vkCmdEndRenderPass(cmd);
        }
    }

    // PASS 6: Main HDR Scene
    {
        std::array<VkClearValue, 2> cl{}; cl[0].color = { {0.005f,0.006f,0.015f,1} }; cl[1].depthStencil = { 1, 0 };
        VkRenderPassBeginInfo rpbi = vks::initializers::renderPassBeginInfo();
        rpbi.renderPass = hdrRenderPass; rpbi.framebuffer = hdrFB; rpbi.renderArea = { {0,0}, {hdrColorRT.width, hdrColorRT.height} }; rpbi.clearValueCount = 2; rpbi.pClearValues = cl.data();
        vkCmdBeginRenderPass(cmd, &rpbi, VK_SUBPASS_CONTENTS_INLINE);
        VkViewport vp = vks::initializers::viewport(float(hdrColorRT.width), float(hdrColorRT.height), 0, 1); VkRect2D rc = vks::initializers::rect2D(hdrColorRT.width, hdrColorRT.height, 0, 0);
        vkCmdSetViewport(cmd, 0, 1, &vp); vkCmdSetScissor(cmd, 0, 1, &rc);
        fk::SkyPushConstants skyPC{ glm::vec4(game.totalTime, game.lightningFlash, game.currentOutdoor?1.0f:0.0f, 0), glm::vec4(1, 0, float(hdrColorRT.width)/float(hdrColorRT.height), game.currentOutdoor?1.0f:0.0f) };
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, skyPipeline); vkCmdPushConstants(cmd, skyPipeLayout, VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(skyPC), &skyPC); vkCmdDraw(cmd,3,1,0,0);
        vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pbrPipeLayout, 0, 1, &sceneDescSets[frameIdx], 0, nullptr);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pbrOpaquePipeline);
        drawCastleList(gCastleOpaqueDraws, pbrPipeLayout, false, false, false);
        drawMeshList(opaqueDraws, pbrPipeLayout, false, false, false);
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pbrAlphaPipeline);
        drawCastleList(gCastleAlphaDraws, pbrPipeLayout, false, false, false);
        drawMeshList(alphaDraws, pbrPipeLayout, false, false, false);
        if (fCount > 0) { vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, firePipeline); vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pbrPipeLayout, 0, 1, &sceneDescSets[frameIdx], 0, nullptr); vkCmdBindVertexBuffers(cmd,0,1,&fireBuffers[frameIdx].buffer,&zero); vkCmdDraw(cmd,6,fCount,0,0); }
        if (pCount > 0) { fk::BillboardsPushConstants bbPC{ currentUBO.viewProj }; vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, particlePipeline); vkCmdPushConstants(cmd, billboardPipeLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(bbPC), &bbPC); vkCmdBindVertexBuffers(cmd,0,1,&particleBuffers[frameIdx].buffer,&zero); vkCmdDraw(cmd,6,pCount,0,0); }
        if (lCount > 0) { fk::BillboardsPushConstants bbPC{ currentUBO.viewProj }; vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, lightningPipeline); vkCmdPushConstants(cmd, billboardPipeLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(bbPC), &bbPC); vkCmdBindVertexBuffers(cmd,0,1,&lightningBuffers[frameIdx].buffer,&zero); vkCmdDraw(cmd,lCount,1,0,0); }
        vkCmdEndRenderPass(cmd);
    }

    // PASS 7 & 8: Bloom + Composite + ImGui
    {
        uint32_t mipCount = (quality == fk::QualityLevel::Ultra) ? fk::BLOOM_MIP_COUNT : (quality == fk::QualityLevel::Balanced ? 4u : 3u);
        for (uint32_t m = 0; m < mipCount; ++m) {
            const auto& dst = bloomMips[m];
            VkViewport vp = vks::initializers::viewport(float(dst.width), float(dst.height), 0, 1); VkRect2D rc = vks::initializers::rect2D(dst.width, dst.height, 0, 0);
            VkRenderPassBeginInfo rpbi = vks::initializers::renderPassBeginInfo(); rpbi.renderPass = bloomDownRenderPass; rpbi.framebuffer = bloomFBs[m]; rpbi.renderArea = { {0,0}, {dst.width, dst.height} };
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

    const float W = float(width), H = float(height);
    const ImGuiWindowFlags noDecor = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoCollapse;

    if (game.phase == fk::GamePhase::Title) {
        ImGui::SetNextWindowPos({W*0.5f, H*0.42f}, ImGuiCond_Always, {0.5f,0.5f}); ImGui::SetNextWindowSize({600,0});
        ImGui::Begin("##Title", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::SetWindowFontScale(1.75f); const char* t1 = "BRIDE OF FRANKENSTEIN";
        ImGui::SetCursorPosX((600.0f - ImGui::CalcTextSize(t1).x) * 0.5f); ImGui::TextColored({0.95f,0.88f,0.68f,1}, "%s", t1); ImGui::SetWindowFontScale(1.0f);
        ImGui::Separator(); ImGui::Spacing();
        ImGui::TextWrapped(gCastleLoaded ? "Loaded Blender Castle (.fkmesh)! Walk across multi-story halls, spiral towers & skybridges." : "Castle Frankenstein | Seamless Open World");
        ImGui::Spacing(); ImGui::TextColored({0.86f,0.88f,0.98f,0.95f}, "WASD / Click: Move | SPACE: Jump | M: Map | F1: GFX | F2: Warp");
        ImGui::Spacing(); ImGui::SetCursorPosX((600.0f - 220.0f) * 0.5f);
        if (ImGui::Button("PLAY  [ENTER / SPACE]", {220, 40})) pendingInput.startPressed = true;
        ImGui::End();
    } else if (!(game.phase == fk::GamePhase::Victory && game.victoryTimer < 7.0f)) {
        ImGui::SetNextWindowPos({14,14}, ImGuiCond_Always); ImGui::SetNextWindowSize({246, gCastleLoaded ? 168.0f : 112.0f});
        ImGui::Begin("##ECG", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        float bpmNorm = glm::clamp((game.bpm - fk::BPM_BASE) / (fk::BPM_FATAL - fk::BPM_BASE), 0.0f, 1.0f);
        ImVec4 ecgCol = bpmNorm < 0.4f ? ImVec4(0.28f,0.96f,0.62f,1) : (bpmNorm < 0.72f ? ImVec4(1,0.76f,0.22f,1) : ImVec4(1,0.22f,0.28f,1));
        ImGui::TextColored(ecgCol, "PULSE: %.0f BPM", game.bpm);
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
        if (gCastleLoaded) {
            if (ImGui::Button(gShowRoofs ? "DACHY: WLACZONE" : "DACHY: UKRYTE (WN.)" , {gw, 22})) gShowRoofs = !gShowRoofs;
            if (ImGui::Button("ZOOM -", {107, 22})) gCastleZoom = std::min(4.5f, gCastleZoom + 0.35f);
            ImGui::SameLine();
            if (ImGui::Button("ZOOM +", {107, 22})) gCastleZoom = std::max(0.55f, gCastleZoom - 0.35f);
        }
        ImGui::End();

        ImGui::SetNextWindowPos({W*0.5f,14}, ImGuiCond_Always, {0.5f,0}); ImGui::SetNextWindowSize({560.0f, 0.0f}, ImGuiCond_Always);
        ImGui::Begin("##Organs", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::SetCursorPosX(68.0f);
        for (int i = 0; i < static_cast<int>(fk::OrganType::Count); ++i) {
            bool got = game.organsCollected[i]; if (i > 0) ImGui::SameLine(0, 20);
            ImGui::TextColored(got ? ImVec4(0.45f,1,0.72f,1) : ImVec4(0.92f,0.87f,0.74f,0.92f), "%s %s", got ? "[+]" : "[ ]", fk::organName(static_cast<fk::OrganType>(i)));
        }
        ImGui::Separator(); ImGui::TextColored({1.0f,0.88f,0.50f,0.98f}, "%s", game.objectiveText.c_str());
        ImGui::End();

        ImGui::SetNextWindowPos({W-14,14}, ImGuiCond_Always, {1,0}); ImGui::SetNextWindowSize({176,174});
        ImGui::Begin("##Map", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored({0.92f,0.84f,0.62f,1}, "CASTLE MAP [M]");
        ImVec2 mp = ImGui::GetCursorScreenPos(); ImVec2 mSz(158.0f, 134.0f); ImDrawList* mdl = ImGui::GetWindowDrawList();
        mdl->AddRectFilled(mp, {mp.x+mSz.x, mp.y+mSz.y}, IM_COL32(10,12,18,225), 4.0f);
        drawWorldMapRegion(mdl, game, {mp.x+mSz.x*0.5f, mp.y+mSz.y*0.5f}, mSz, gCastleLoaded ? 1.15f : 2.2f, {game.playerPos.x, game.playerPos.z}, false);
        mdl->AddRect(mp, {mp.x+mSz.x, mp.y+mSz.y}, IM_COL32(180,152,92,200), 4.0f, 0, 1.4f);
        ImGui::End();

        if (game.showAutomap && game.phase == fk::GamePhase::Playing) {
            float mw = std::min(W - 80.0f, 920.0f), mh = std::min(H - 120.0f, 620.0f);
            ImGui::SetNextWindowPos({W*0.5f, H*0.5f}, ImGuiCond_Always, {0.5f,0.5f}); ImGui::SetNextWindowSize({mw, mh});
            ImGui::PushStyleColor(ImGuiCol_WindowBg, {0.06f,0.055f,0.075f,0.94f});
            ImGui::Begin("##FullMap", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
            ImGui::TextColored({0.96f,0.88f,0.64f,1}, "PLAN ZAMCZYSKA FRANKENSTEINA  |  [M] Close");
            ImVec2 fp0 = ImGui::GetCursorScreenPos(), fSz(mw - 24.0f, mh - 46.0f); ImDrawList* fdl = ImGui::GetWindowDrawList();
            fdl->AddRectFilled(fp0, {fp0.x+fSz.x, fp0.y+fSz.y}, IM_COL32(12,14,20,240), 6.0f);
            float fitScale = gCastleLoaded ? std::min(fSz.x / 160.0f, fSz.y / 128.0f) : std::min(fSz.x / 116.0f, fSz.y / 88.0f);
            drawWorldMapRegion(fdl, game, {fp0.x+fSz.x*0.5f, fp0.y+fSz.y*0.5f}, fSz, fitScale, {2.0f, -5.0f}, true);
            fdl->AddRect(fp0, {fp0.x+fSz.x, fp0.y+fSz.y}, IM_COL32(210,178,108,220), 6.0f, 0, 2.0f);
            ImGui::End(); ImGui::PopStyleColor();
        }

        ImGui::SetNextWindowPos({14,H-14}, ImGuiCond_Always, {0,1}); ImGui::SetNextWindowSize({332,88});
        ImGui::Begin("##Room", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored({0.96f,0.90f,0.72f,1}, "%s", game.currentZoneName.c_str());
        ImGui::TextColored({0.72f,0.76f,0.90f,0.95f}, "Y: %.1fm  |  %s  [F2: Warp]", game.playerBaseY, fk::zoneName(game.currentZoneType));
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

        fk::ItemType activeItem = logic.activeHeldItem(game);
        ImGui::SetNextWindowPos({W-14,H-14}, ImGuiCond_Always, {1,1}); ImGui::SetNextWindowSize({356,154});
        ImGui::Begin("##Inv", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::TextColored({0.95f,0.86f,0.56f,1}, "IN HAND [TAB]: %s", activeItem == fk::ItemType::None ? "Empty" : fk::itemName(activeItem));
        ImVec2 ip = ImGui::GetCursorScreenPos(); ImDrawList* idl = ImGui::GetWindowDrawList();
        const float slotSz = 46.0f, slotGap = 8.0f, rowStep = 61.0f;
        for (int i = 0; i < 12; ++i) {
            int col = i % 6, row = i / 6;
            ImVec2 a(ip.x + col*(slotSz+slotGap), ip.y + 4.0f + row*rowStep), b(a.x+slotSz, a.y+slotSz);
            bool hasS = (i < static_cast<int>(game.inventory.size())), sel = hasS && (i == game.selectedSlot);
            idl->AddRectFilled(a, b, sel ? IM_COL32(58,46,26,245) : IM_COL32(14,16,24,215), 4.0f);
            idl->AddRect(a, b, sel ? IM_COL32(255,214,92,255) : IM_COL32(115,102,74,170), 4.0f, 0, sel ? 2.6f : 1.0f);
            if (hasS) { fk::ItemType it = game.inventory[i]; drawItemIcon(idl, it, {a.x+slotSz*0.5f, a.y+slotSz*0.44f}, 34.0f); const char* sn = fk::itemShortName(it); ImVec2 ts = ImGui::CalcTextSize(sn); idl->AddText({a.x+(slotSz-ts.x)*0.5f, b.y}, sel?IM_COL32(255,238,160,255):IM_COL32(205,200,188,220), sn); }
        }
        ImGui::End();

        if (game.roomBannerTimer > 0.0f) {
            float a = std::min(1.0f, game.roomBannerTimer * 0.85f);
            ImGui::SetNextWindowPos({W*0.5f,108}, ImGuiCond_Always, {0.5f,0});
            ImGui::Begin("##Banner", nullptr, noDecor | ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
            ImGui::SetWindowFontScale(1.30f); ImGui::TextColored({0.98f,0.92f,0.72f,a}, "%s", game.currentZoneName.c_str()); ImGui::SetWindowFontScale(1.0f);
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
        ImGui::SetNextWindowPos({W*0.5f,H*0.5f}, ImGuiCond_Always, {0.5f,0.5f}); ImGui::SetNextWindowSize({460,0});
        ImGui::Begin("##Victory", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::SetWindowFontScale(1.6f); ImGui::TextColored({0.48f,1,0.72f,1}, "IT'S ALIVE!  IT'S ALIVE!"); ImGui::SetWindowFontScale(1.0f); ImGui::Separator();
        if (ImGui::Button("PLAY AGAIN  [R]", {-1,38})) pendingInput.restartPressed = true;
        ImGui::End();
    } else if (game.phase == fk::GamePhase::GameOver) {
        ImGui::SetNextWindowPos({W*0.5f,H*0.5f}, ImGuiCond_Always, {0.5f,0.5f}); ImGui::SetNextWindowSize({420,0});
        ImGui::Begin("##GameOver", nullptr, noDecor | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings);
        ImGui::SetWindowFontScale(1.6f); ImGui::TextColored({1,0.25f,0.30f,1}, "CARDIAC ARREST"); ImGui::SetWindowFontScale(1.0f); ImGui::Separator();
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

    buildSceneDraws(dt);
    updateFrameUBO(currentBuffer, dt);
    updateGameHUD();
    recordCommandBuffer(drawCmdBuffers[currentBuffer], currentBuffer);
    submitFrame(false);

    fk::AudioFrameInput audioIn{ game.bpm, game.coilHumLevel, game.ghostThreatLevel, false };
    audio.submitFrame(audioIn, game.audioEvents, game.audioEventCount);
    game.audioEventCount = 0;
    game.ghostThreatLevel = 0.0f;
}
