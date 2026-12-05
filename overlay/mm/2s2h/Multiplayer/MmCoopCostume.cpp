#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "2s2h/Multiplayer/MmCoop.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <filesystem>
#include <nlohmann/json.hpp>
#include <memory>
#include <string>
#include <unordered_map>
#include <utility>
#include <vector>

extern "C" {
#include "PR/gbi.h"
}

namespace {

constexpr int kLimbs = 21;

struct Costume {
    std::vector<uint8_t> file;
    std::vector<std::unique_ptr<uint8_t[]>> blobs;
    std::vector<std::unique_ptr<Gfx[]>> lists;
    std::unordered_map<uint32_t, Gfx*> displayLists;
    std::unordered_map<uint32_t, uint8_t*> swapped;
    Gfx* limbs[kLimbs];
    int16_t joint[kLimbs][3];
    Gfx* heroShield = nullptr;
    Gfx* mirrorShield = nullptr;
    bool ready = false;
};

struct CostumeEntry {
    std::string id;
    std::string name;
    std::filesystem::path path;
    std::unique_ptr<Costume> model;
};

auto& CostumeCatalog() {
    static auto entries = [] {
        std::vector<CostumeEntry> result;
        result.push_back({"link", "Link", {}, nullptr});
        const char* configured = std::getenv("MM_COSTUME_CATALOG");
        std::filesystem::path manifest = configured ? configured : "costumes/catalog.json";
        auto folder = manifest.parent_path();
        result.push_back({"spongebob", "SpongeBob", folder / "spongebob.zobj", nullptr});
        result.push_back({"ruto", "Princess Ruto", folder / "ruto.zobj", nullptr});
        std::ifstream input(manifest);
        if (!input) {
            return result;
        }
        const auto catalog = nlohmann::json::parse(input, nullptr, false);
        if (!catalog.is_array()) {
            return result;
        }
        for (const auto& record : catalog) {
            if (result.size() == 255 || !record.is_object() || !record.contains("id") || !record["id"].is_string()
                || !record.contains("name") || !record["name"].is_string()) {
                break;
            }
            const auto id = record["id"].get<std::string>();
            if (id.empty() || id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") != std::string::npos ||
                std::any_of(result.begin(), result.end(), [&id](const auto& entry) { return entry.id == id; })) {
                continue;
            }
            result.push_back({id, record["name"].get<std::string>(), folder / (id + ".zobj"), nullptr});
        }
        return result;
    }();
    return entries;
}

uint32_t ReadBe32(const std::vector<uint8_t>& file, uint32_t offset) {
    return (uint32_t)file[offset] << 24 | (uint32_t)file[offset + 1] << 16 | (uint32_t)file[offset + 2] << 8 |
           file[offset + 3];
}

int16_t ReadBe16(const std::vector<uint8_t>& file, uint32_t offset) {
    return (int16_t)(((uint16_t)file[offset] << 8) | file[offset + 1]);
}

uint8_t* Keep(Costume& costume, std::unique_ptr<uint8_t[]> block) {
    uint8_t* pointer = block.get();
    costume.blobs.push_back(std::move(block));
    return pointer;
}

uint8_t* SwapVerts(Costume& costume, uint32_t offset, int count) {
    auto found = costume.swapped.find(offset);
    if (found != costume.swapped.end()) {
        return found->second;
    }
    int bytes = count * 16;
    if (offset + (uint32_t)bytes > costume.file.size()) {
        return nullptr;
    }
    auto block = std::make_unique<uint8_t[]>(bytes);
    std::memcpy(block.get(), costume.file.data() + offset, bytes);
    for (int vertex = 0; vertex < count; vertex++) {
        uint8_t* vert = block.get() + vertex * 16;
        for (int i = 0; i < 12; i += 2) {
            std::swap(vert[i], vert[i + 1]);
        }
    }
    uint8_t* pointer = Keep(costume, std::move(block));
    costume.swapped[offset] = pointer;
    return pointer;
}

uint8_t* SwapMatrix(Costume& costume, uint32_t offset) {
    auto found = costume.swapped.find(offset);
    if (found != costume.swapped.end()) {
        return found->second;
    }
    if (offset + 64 > costume.file.size()) {
        return nullptr;
    }
    auto block = std::make_unique<uint8_t[]>(64);
    std::memcpy(block.get(), costume.file.data() + offset, 64);
    for (int i = 0; i < 64; i += 4) {
        std::swap(block[i], block[i + 3]);
        std::swap(block[i + 1], block[i + 2]);
    }
    uint8_t* pointer = Keep(costume, std::move(block));
    costume.swapped[offset] = pointer;
    return pointer;
}

uintptr_t ImagePointer(Costume& costume, uint32_t w1) {
    uint32_t offset = w1 & 0x00FFFFFF;
    if ((w1 >> 24) != 0x06 || offset >= costume.file.size()) {
        return w1 | 1u;
    }
    /* The renderer already reads these bytes as big-endian. Swapping them turns SpongeBob's
     * yellow palette blue and white. A direct pointer also keeps each costume on its own file. */
    return (uintptr_t)(costume.file.data() + offset);
}

Gfx* ConvertDisplayList(Costume& costume, uint32_t offset);

Gfx* ConvertDisplayList(Costume& costume, uint32_t offset) {
    if (offset == 0 || offset + 8 > costume.file.size()) {
        return nullptr;
    }
    auto existing = costume.displayLists.find(offset);
    if (existing != costume.displayLists.end()) {
        return existing->second;
    }

    std::vector<std::pair<uint32_t, uint32_t>> commands;
    for (uint32_t at = offset; commands.size() < 4096 && at + 8 <= costume.file.size(); at += 8) {
        uint32_t w0 = ReadBe32(costume.file, at);
        uint32_t w1 = ReadBe32(costume.file, at + 4);
        commands.emplace_back(w0, w1);
        if (((w0 >> 24) & 0xFF) == G_ENDDL) {
            break;
        }
        /* A branch does not return, so the following bytes belong to the next list. */
        if (((w0 >> 24) & 0xFF) == G_DL && (w0 & 0x00FF0000) == 0x00010000) {
            break;
        }
    }
    if (commands.empty()) {
        return nullptr;
    }

    auto buffer = std::make_unique<Gfx[]>(commands.size());
    Gfx* base = buffer.get();
    costume.displayLists[offset] = base;

    for (size_t i = 0; i < commands.size(); i++) {
        uint32_t w0 = commands[i].first;
        uint32_t w1 = commands[i].second;
        uint8_t opcode = w0 >> 24;
        uintptr_t out1 = w1;

        if (opcode == G_DL || opcode == 0x04) {
            if ((w1 >> 24) == 0x06) {
                Gfx* nested = ConvertDisplayList(costume, w1 & 0x00FFFFFF);
                if (nested != nullptr) {
                    out1 = (uintptr_t)nested;
                } else {
                    out1 = w1 | 1u;
                }
            } else if ((w1 >> 24) < 0x10) {
                /* Segment 0x0D holds the skeleton matrices for this frame. */
                out1 = w1 | 1u;
            }
        } else if (opcode == G_VTX) {
            int count = (w0 >> 12) & 0xFF;
            uint32_t vertexOffset = w1 & 0x00FFFFFF;
            if ((w1 >> 24) == 0x06 && count > 0 && count <= 64) {
                uint8_t* vertices = SwapVerts(costume, vertexOffset, count);
                if (vertices != nullptr) {
                    out1 = (uintptr_t)vertices;
                } else {
                    out1 = w1 | 1u;
                }
            } else if ((w1 >> 24) < 0x10) {
                out1 = w1 | 1u;
            }
        } else if (opcode == G_MTX) {
            if ((w1 >> 24) == 0x06) {
                uint8_t* matrix = SwapMatrix(costume, w1 & 0x00FFFFFF);
                if (matrix != nullptr) {
                    out1 = (uintptr_t)matrix;
                } else {
                    out1 = w1 | 1u;
                }
            } else if ((w1 >> 24) < 0x10) {
                out1 = w1 | 1u;
            }
        } else if (opcode == G_MOVEMEM) {
            if ((w1 >> 24) < 0x10) {
                out1 = w1 | 1u;
            }
        } else if (opcode == G_SETTIMG) {
            out1 = ImagePointer(costume, w1);
        }

        base[i].words.w0 = w0;
        base[i].words.w1 = out1;
    }

    costume.lists.push_back(std::move(buffer));
    return base;
}

bool FindSkeleton(const std::vector<uint8_t>& file, uint32_t* tableOffset) {
    for (uint32_t offset = 0; offset + 12 < file.size(); offset += 4) {
        uint32_t pointer = ReadBe32(file, offset);
        if (file[offset + 4] != kLimbs || file[offset + 5] != 0 || file[offset + 6] != 0 || file[offset + 7] != 0) {
            continue;
        }
        uint8_t displayListCount = file[offset + 8];
        if (displayListCount < 1 || displayListCount > 30 || (pointer >> 24) != 0x06) {
            continue;
        }
        uint32_t table = pointer & 0x00FFFFFF;
        if (table + kLimbs * 4 > file.size()) {
            continue;
        }
        bool valid = true;
        for (int limb = 0; limb < kLimbs; ++limb) {
            uint32_t address = ReadBe32(file, table + limb * 4);
            uint32_t start = address & 0xFFFFFF;
            if ((address >> 24) != 6 || start + 16 > file.size()) {
                valid = false;
                break;
            }
        }
        if (valid) {
            *tableOffset = table;
            return true;
        }
    }
    return false;
}

bool ReadFile(const char* path, std::vector<uint8_t>* out) {
    std::ifstream input(path, std::ios::binary);
    if (!input) {
        return false;
    }
    input.seekg(0, std::ios::end);
    std::streamoff size = input.tellg();
    if (size < 32 || size > 16 * 1024 * 1024) {
        return false;
    }
    input.seekg(0);
    out->resize((size_t)size);
    input.read(reinterpret_cast<char*>(out->data()), size);
    return input.gcount() == size;
}

void LoadOne(Costume& costume, const char* path) {
    if (!ReadFile(path, &costume.file)) {
        return;
    }
    uint32_t table = 0;
    if (!FindSkeleton(costume.file, &table)) {
        costume.file.clear();
        return;
    }
    for (int limb = 0; limb < kLimbs; limb++) {
        uint32_t limbPointer = ReadBe32(costume.file, table + limb * 4);
        uint32_t limbOffset = limbPointer & 0x00FFFFFF;
        costume.limbs[limb] = nullptr;
        if ((limbPointer >> 24) != 0x06 || limbOffset + 16 > costume.file.size()) {
            continue;
        }
        costume.joint[limb][0] = ReadBe16(costume.file, limbOffset);
        costume.joint[limb][1] = ReadBe16(costume.file, limbOffset + 2);
        costume.joint[limb][2] = ReadBe16(costume.file, limbOffset + 4);
        uint32_t displayList = ReadBe32(costume.file, limbOffset + 8);
        if (displayList == 0) {
            continue;
        }
        costume.limbs[limb] = ConvertDisplayList(costume, displayList & 0x00FFFFFF);
    }
    /* Hero and mirror shields sit on the back through these two matrix lists. */
    if (costume.file.size() > 0x5258) {
        costume.heroShield = ConvertDisplayList(costume, 0x5228);
        costume.mirrorShield = ConvertDisplayList(costume, 0x5258);
    }
    costume.ready = true;
}

Costume* CostumeForModel(int index) {
    auto& catalog = CostumeCatalog();
    if (index <= 0 || static_cast<size_t>(index) >= catalog.size()) {
        return nullptr;
    }
    auto& entry = catalog[index];
    if (!entry.model) {
        entry.model = std::make_unique<Costume>();
        LoadOne(*entry.model, entry.path.c_str());
        std::fprintf(stderr, "MM_COSTUME_%s: %s\n", entry.model->ready ? "LOADED" : "UNAVAILABLE", entry.id.c_str());
    }
    return entry.model->ready ? entry.model.get() : nullptr;
}

Costume* CostumeForSlot(int slot) {
    if (slot < 0 || slot >= MM_COOP_SLOTS) {
        return nullptr;
    }
    const int wireId = slot == MmCoop_LocalSlot() ? MmCoop_ProfileModel() : gMmCoopPoses[slot].model;
    return CostumeForModel(wireId - 1);
}
} // namespace

extern "C" int MmCoop_ModelCount(void) {
    return static_cast<int>(CostumeCatalog().size());
}

extern "C" const char* MmCoop_ModelName(int index) {
    return CostumeCatalog().at(index).name.c_str();
}

extern "C" const char* MmCoop_ModelId(int index) {
    return CostumeCatalog().at(index).id.c_str();
}

extern "C" int MmCoop_ModelIndex(const char* id) {
    if (id) {
        const auto& catalog = CostumeCatalog();
        const auto found = std::find_if(catalog.begin(), catalog.end(),
                                        [id](const auto& entry) { return entry.id == id; });
        if (found != catalog.end()) {
            return static_cast<int>(found - catalog.begin());
        }
    }
    return 0;
}

extern "C" uint8_t MmCoop_ProfileModel(void) {
    return static_cast<uint8_t>(MmCoop_ModelIndex(std::getenv("MM_PROFILE_MODEL")) + 1);
}

extern "C" int MmCoop_HumanCostumeLimb(int slot, int limbIndex, void** dList) {
    auto* costume = CostumeForSlot(slot);
    if (!costume || limbIndex < 1 || limbIndex > kLimbs) {
        return 0;
    }
    *dList = costume->limbs[limbIndex - 1];
    return 1;
}

extern "C" int MmCoop_HumanCostumeJoint(int slot, int limbIndex, float* x, float* y, float* z) {
    auto* costume = CostumeForSlot(slot);
    if (!costume || limbIndex < 2 || limbIndex > kLimbs) {
        return 0;
    }
    const int16_t* joint = costume->joint[limbIndex - 1];
    *x = joint[0];
    *y = joint[1];
    *z = joint[2];
    return 1;
}

extern "C" void* MmCoop_HumanCostumeEyes(int slot, int index) {
    auto* costume = CostumeForSlot(slot);
    if (!costume || index < 0 || index >= 8) {
        return nullptr;
    }
    uint32_t offset = static_cast<uint32_t>(index) * 0x800;
    return offset + 0x800 <= costume->file.size() ? costume->file.data() + offset : nullptr;
}

extern "C" void* MmCoop_HumanCostumeMouth(int slot, int index) {
    auto* costume = CostumeForSlot(slot);
    if (!costume || index < 0 || index >= 4) {
        return nullptr;
    }
    uint32_t offset = 0x4000 + static_cast<uint32_t>(index) * 0x400;
    return offset + 0x400 <= costume->file.size() ? costume->file.data() + offset : nullptr;
}

extern "C" void* MmCoop_HumanCostumeShield(int slot, int shield) {
    auto* costume = CostumeForSlot(slot);
    if (!costume) {
        return nullptr;
    }
    return shield == 1 ? costume->heroShield : shield == 2 ? costume->mirrorShield : nullptr;
}

extern "C" void* MmCoop_HumanCostumeSegment(int slot) {
    auto* costume = CostumeForSlot(slot);
    return costume ? costume->file.data() : nullptr;
}

extern "C" {
#include "global.h"
#include "objects/object_link_child/object_link_child.h"
#include "objects/gameplay_keep/gameplay_keep.h"
SkeletonHeader* ResourceMgr_LoadSkeletonByName(const char* path, SkelAnime* skelAnime);
AnimationHeaderCommon* ResourceMgr_LoadAnimByName(const char* path);
}

extern "C" Mtx* ResourceMgr_LoadMtxByName(char* path);

namespace {
struct EquipmentEntry {
    std::string id;
    std::string name;
    std::vector<uint32_t> offsets;
    Costume model;
    std::vector<Gfx> hand;
    std::vector<Gfx> back;
    bool loaded = false;
};

constexpr const char* equipmentVariables[] = { "MM_PROFILE_SWORD", "MM_PROFILE_SHIELD" };

auto EquipmentFolder() {
    const char* configured = std::getenv("MM_COSTUME_CATALOG");
    return std::filesystem::path(configured ? configured : "costumes/catalog.json").parent_path();
}

auto& EquipmentCatalog(int kind) {
    static auto catalog = [] {
        std::array<std::vector<EquipmentEntry>, MM_EQUIPMENT_TYPES> result;
        for (auto& group : result) {
            group.push_back({ "default", "Default" });
        }
        std::ifstream input(EquipmentFolder() / "equipment.json");
        if (!input) {
            return result;
        }
        const auto records = nlohmann::json::parse(input, nullptr, false);
        if (!records.is_array()) {
            return result;
        }
        for (const auto& record : records) {
            auto category = record.value("kind", std::string{});
            if (category != "sword" && category != "shield") {
                continue;
            }
            auto id = record.value("id", std::string{});
            if (id.empty() || id.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789-") != std::string::npos) {
                continue;
            }
            auto& group = result[category == "sword" ? MM_EQUIPMENT_SWORD : MM_EQUIPMENT_SHIELD];
            group.push_back({ id, record.at("name").get<std::string>(),
                              record.at("offsets").get<std::vector<uint32_t>>() });
        }
        return result;
    }();
    return catalog[kind];
}

EquipmentEntry* LoadEquipment(int kind, int index) {
    auto& catalog = EquipmentCatalog(kind);
    if (index <= 0 || static_cast<size_t>(index) >= catalog.size()) {
        return nullptr;
    }
    auto& item = catalog[index];
    if (!item.loaded) {
        item.loaded = true;
        const auto path = EquipmentFolder() / ("equipment-" + item.id + ".zobj");
        if (!ReadFile(path.c_str(), &item.model.file)) {
            return nullptr;
        }
        std::vector<Gfx*> parts;
        for (uint32_t offset : item.offsets) {
            Gfx* part = ConvertDisplayList(item.model, offset);
            if (!part) {
                return nullptr;
            }
            parts.push_back(part);
        }
        if (parts.empty()) {
            return nullptr;
        }

        item.hand.resize(parts.size() + 2);
        Gfx* gfx = item.hand.data();
        gSPDisplayList(gfx++, (Gfx*)(kind == MM_EQUIPMENT_SWORD ? gLinkHumanLeftHandClosedDL : gLinkHumanRightHandClosedDL));
        for (auto* part : parts) {
            gSPDisplayList(gfx++, part);
        }
        gSPEndDisplayList(gfx);

        if (kind == MM_EQUIPMENT_SHIELD) {
            // Use the stock shield's back mount to move the held mesh to the sheath limb.
            Mtx* mount = ResourceMgr_LoadMtxByName((char*)gLinkHumanHerosShieldMtx);
            if (mount) {
                item.back.resize(parts.size() + 3);
                gfx = item.back.data();
                gSPMatrix(gfx++, mount, G_MTX_MODELVIEW | G_MTX_MUL | G_MTX_PUSH);
                for (auto* part : parts) {
                    gSPDisplayList(gfx++, part);
                }
                gSPPopMatrix(gfx++, G_MTX_MODELVIEW);
                gSPEndDisplayList(gfx);
            }
        }
        std::fprintf(stderr, "MM_EQUIPMENT_LOADED: %s\n", item.id.c_str());
    }
    return item.hand.empty() ? nullptr : &item;
}

int SlotEquipment(int slot, int kind) {
    if (slot < 0 || slot >= MM_COOP_SLOTS) {
        return 0;
    }
    if (slot == MmCoop_LocalSlot()) {
        return MmCoop_ProfileEquipment(kind);
    }
    return kind == MM_EQUIPMENT_SWORD ? gMmCoopPoses[slot].swordSkin : gMmCoopPoses[slot].shieldSkin;
}
}

extern "C" int MmCoop_EquipmentCount(int kind) {
    return static_cast<int>(EquipmentCatalog(kind).size());
}

extern "C" const char* MmCoop_EquipmentName(int kind, int index) {
    return EquipmentCatalog(kind).at(index).name.c_str();
}

extern "C" const char* MmCoop_EquipmentId(int kind, int index) {
    return EquipmentCatalog(kind).at(index).id.c_str();
}

extern "C" int MmCoop_EquipmentIndex(int kind, const char* id) {
    if (id) {
        const auto& catalog = EquipmentCatalog(kind);
        auto found = std::find_if(catalog.begin(), catalog.end(), [id](const auto& item) { return item.id == id; });
        if (found != catalog.end()) {
            return static_cast<int>(found - catalog.begin());
        }
    }
    return 0;
}

extern "C" uint8_t MmCoop_ProfileEquipment(int kind) {
    return static_cast<uint8_t>(MmCoop_EquipmentIndex(kind, std::getenv(equipmentVariables[kind])));
}

extern "C" void* MmCoop_EquipmentHand(int slot, int kind) {
    auto* item = LoadEquipment(kind, SlotEquipment(slot, kind));
    return item ? item->hand.data() : nullptr;
}

extern "C" void* MmCoop_EquipmentShieldBack(int slot) {
    auto* item = LoadEquipment(MM_EQUIPMENT_SHIELD, SlotEquipment(slot, MM_EQUIPMENT_SHIELD));
    return item && !item->back.empty() ? item->back.data() : nullptr;
}

namespace {
void DrawPreviewLimb(Gfx*& gfx, void** skeleton, const Vec3s* pose, const Costume* costume,
                     int index, Mtx** matrices, Gfx* sword, Gfx* shield) {
    const auto* limb = static_cast<const LodLimb*>(Lib_SegmentedToVirtual(skeleton[index]));
    const Vec3s& joint = index == 0 ? pose[0] : limb->jointPos;
    Vec3f position{static_cast<float>(joint.x), static_cast<float>(joint.y), static_cast<float>(joint.z)};
    if (costume && index > 0) {
        position = {static_cast<float>(costume->joint[index][0]), static_cast<float>(costume->joint[index][1]),
                    static_cast<float>(costume->joint[index][2])};
    }
    Gfx* mesh = costume ? costume->limbs[index] : limb->dLists[0];
    if (!costume) {
        if (index + 1 == PLAYER_LIMB_LEFT_HAND) {
            mesh = (Gfx*)gLinkHumanLeftHandOpenDL;
        } else if (index + 1 == PLAYER_LIMB_RIGHT_HAND) {
            mesh = (Gfx*)gLinkHumanRightHandOpenDL;
        }
    }

    if (index + 1 == PLAYER_LIMB_LEFT_HAND && sword) {
        mesh = sword;
    } else if (index + 1 == PLAYER_LIMB_RIGHT_HAND && shield) {
        mesh = shield;
    }

    Matrix_Push();
    Vec3s rotation = pose[index + 1];
    Matrix_TranslateRotateZYX(&position, &rotation);
    if (mesh || limb->dLists[0]) {
        Matrix_ToMtx(*matrices);
        if (mesh) {
            gSPMatrix(gfx++, *matrices, G_MTX_NOPUSH | G_MTX_LOAD | G_MTX_MODELVIEW);
            gSPDisplayList(gfx++, mesh);
        }
        ++*matrices;
    }
    if (limb->child != LIMB_DONE) {
        DrawPreviewLimb(gfx, skeleton, pose, costume, limb->child, matrices, sword, shield);
    }
    Matrix_Pop();
    if (limb->sibling != LIMB_DONE) {
        DrawPreviewLimb(gfx, skeleton, pose, costume, limb->sibling, matrices, sword, shield);
    }
}
}

extern "C" void ProfileDrawModel(GraphicsContext* gfxCtx, int model, int frames, int sword, int shield) {
    auto* human = reinterpret_cast<FlexSkeletonHeader*>(ResourceMgr_LoadSkeletonByName(gLinkHumanSkel, nullptr));
    auto* idle = (PlayerAnimationHeader*)ResourceMgr_LoadAnimByName(gPlayerAnim_link_normal_wait_free);
    if (!human || !idle || !idle->segmentVoid || idle->common.frameCount <= 0) {
        return;
    }

    const Costume* costume = CostumeForModel(model);
    Vec3s pose[PLAYER_LIMB_MAX]{};
    const size_t stride = sizeof(pose) + sizeof(s16);
    const size_t frame = (frames / 3) % idle->common.frameCount;
    std::memcpy(pose, static_cast<const uint8_t*>(idle->segmentVoid) + frame * stride, sizeof(pose));
    auto* matrices = static_cast<Mtx*>(GRAPH_ALLOC(gfxCtx, sizeof(Mtx) * PLAYER_LIMB_MAX));
    auto* lights = static_cast<Lights1*>(GRAPH_ALLOC(gfxCtx, sizeof(Lights1)));
    *lights = gdSPDefLights1(95, 95, 110, 255, 244, 224, 35, 70, 85);

    Gfx_SetupDL25_Opa(gfxCtx);
    OPEN_DISPS(gfxCtx);
    gSPSetLights1(POLY_OPA_DISP++, (*lights));
    gDPSetEnvColor(POLY_OPA_DISP++, 30, 105, 30, 255);
    gSPSegment(POLY_OPA_DISP++, 0x08, costume ? (void*)costume->file.data() : (void*)gLinkHumanEyesOpenTex);
    gSPSegment(POLY_OPA_DISP++, 0x09, costume ? (void*)(costume->file.data() + 0x4000) : (void*)gLinkHumanMouthClosedTex);
    gSPSegment(POLY_OPA_DISP++, 0x0D, matrices);
    if (costume) {
        gSPSegment(POLY_OPA_DISP++, 0x06, costume->file.data());
    }
    Matrix_Push();
    const float previewScale = sword > 0 ? 0.012f : 0.019f;
    Matrix_Translate(239.0f, sword > 0 ? 69.0f : 56.0f, 0.0f, MTXMODE_NEW);
    Matrix_Scale(previewScale, previewScale, previewScale, MTXMODE_APPLY);
    Matrix_RotateYS((s16)(frames * 170), MTXMODE_APPLY);
    auto* swordItem = LoadEquipment(MM_EQUIPMENT_SWORD, sword);
    auto* shieldItem = LoadEquipment(MM_EQUIPMENT_SHIELD, shield);
    DrawPreviewLimb(POLY_OPA_DISP, human->sh.segment, pose, costume, 0, &matrices,
                    swordItem ? swordItem->hand.data() : nullptr, shieldItem ? shieldItem->hand.data() : nullptr);
    Matrix_Pop();
    CLOSE_DISPS(gfxCtx);
}
