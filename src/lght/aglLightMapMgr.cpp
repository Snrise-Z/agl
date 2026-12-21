#include "lght/aglLightMapMgr.h"

#include <cstddef>

#include <hostio/seadHostIOCurve.h>
#include <math/seadMathCalcCommon.h>
#include <math/seadVector.h>
#include <prim/seadEndian.h>
#include <prim/seadSafeString.h>

#include "common/aglEndian.h"
#include "detail/aglRootNode.h"
#include "utility/aglTextureDataInitializerRAW.h"

// The parameter curve of the light map manager is only instantiated by the parameter library, so
// that its out-of-line functions are emitted once.
namespace agl::utl {
extern template class ParameterCurve<1u>;
}

namespace sead {
// This sead revision only declares ListImpl::moveAfter, so provide it here to keep it inlinable.
inline void ListImpl::moveAfter(ListNode* basis, ListNode* n) {
    n->erase_();
    basis->insertBack_(n);
}
}  // namespace sead

namespace agl::lght {

namespace {

/// Evaluates the hostio curve \a curve at \a t. The specialization is called non-virtually so the
/// curve function table lookup is inlined.
inline f32 evaluateCurve(sead::hostio::Curve<f32>& curve, f32 t) {
    return curve.sead::hostio::Curve<f32>::interpolateToF32(t);
}

}  // namespace

LightMapMgr::CreateArg::CreateArg()
    : mNumViews(1), mLightMapSizeSphere(0x30), mLightMapCube(0x20), mLightMapTotalNum(0),
      mMaxLightMapObjNum(1) {}

LightMapMgr::CreateArg::~CreateArg() = default;

LightMapMgr::LightMapMgr() : agl::utl::IParameterIO("agllmap", 2) {
    detail::RootNode::setNodeMeta(this, "Icon=LIGHT");
    mLightMapList.initOffset(static_cast<s32>(offsetof(LightMap, mListNode)));
}

LightMapMgr::~LightMapMgr() {
    mLightMapMemAddr.deleteGPUMemBlock();
    mLightMaps.freeBuffer();
    mActiveLightMaps.freeBuffer();
}

// NON_MATCHING: the inlined flag scan is laid out with a combined test and an extra boolean
// conversion, the light map scans keep their counters in different widths and advance the pointer
// and the counter in the opposite order, the copy map index is compared in the opposite order and
// the active light map loop indexes the pointer array instead of advancing a pointer. The same
// calls, conditions and values are used.
void LightMapMgr::update() {
    constructMemory();

    mCurrentBufferIndex = static_cast<u8>(1 - mCurrentBufferIndex);
    mActiveLightMaps.clear();

    const s32 light_map_num = mLightMaps.size();
    if (light_map_num != 0) {
        LightMap* light_map = mLightMaps.getBufferPtr();
        for (s32 i = 0; i != light_map_num; ++i, ++light_map) {
            light_map->update_();
            if (mFlags & cFlagMarkLightMaps)
                light_map->mFlags |= LightMap::cFlagActive;

            if (light_map->mCopyMapIndex != -1)
                continue;

            if ((light_map->mFlags & LightMap::cFlagActive) != 0 &&
                mActiveLightMaps.size() < mActiveLightMaps.capacity()) {
                mActiveLightMaps.pushBack(light_map);
            }
        }

        light_map = mLightMaps.getBufferPtr();
        const s32 count = mLightMaps.size();
        for (s32 i = 0; i != count; ++i, ++light_map) {
            const s8 copy_map_index = light_map->mCopyMapIndex;
            if (copy_map_index == -1)
                continue;

            if ((light_map->mFlags & LightMap::cFlagActive) == 0) {
                const LightMap* copy_map = mLightMaps.getBufferPtr();
                if (static_cast<u32>(copy_map_index) < static_cast<u32>(mLightMaps.size()))
                    copy_map = mLightMaps.unsafeGet(copy_map_index);
                if ((copy_map->mFlags & LightMap::cFlagActive) == 0)
                    continue;
            }

            if (mActiveLightMaps.size() < mActiveLightMaps.capacity())
                mActiveLightMaps.pushBack(light_map);
        }
    }

    const s32 active_num = mActiveLightMaps.size();
    if (active_num != 0) {
        for (s32 i = 0; i != active_num; ++i)
            mActiveLightMaps.unsafeAt(i)->setCurrentBuffer(mCurrentBufferIndex);
    }

    if (mFlags & cFlagListConstructed)
        mFlags &= ~cFlagListConstructed;
}

// NON_MATCHING: the flag scan advances the element pointer and decrements its counter in the
// opposite order, and the two rebuild branches are combined into one test with an extra boolean
// conversion; the same flag tests, calls and stores are performed.
void LightMapMgr::constructMemory() {
    u16 flags = mFlags;
    const bool update_lut = (flags & cFlagUpdateLUT) != 0;
    bool construct_list = (flags & cFlagConstructList) != 0;
    bool construct_memory = false;

    const s32 light_map_num = mLightMaps.size();
    if (light_map_num != 0) {
        const LightMap* light_map = mLightMaps.getBufferPtr();
        for (s32 i = 0; i != light_map_num; ++i, ++light_map) {
            if (light_map->mFlags & LightMap::cFlagConstructList) {
                construct_list = true;
                construct_memory = false;
                break;
            }
            if (light_map->mFlags & LightMap::cFlagConstructMemory) {
                construct_memory = true;
                break;
            }
        }
    }

    if (update_lut) {
        updateLUT_();
        flags = mFlags & ~cFlagUpdateLUT;
        mFlags = flags;
    }

    if (construct_list)
        constructList_();
    if (construct_list || construct_memory) {
        constructMemory_();
        flags = mFlags;
    }

    mFlags = flags & ~cFlagConstructList;
}

// NON_MATCHING: the compiler also moves the slice 2 path into its own loop and keeps the LUT write
// offset as an element index instead of a byte offset; the same intensity values are computed and
// the same bytes are written for every entry.
void LightMapMgr::updateLUT_() {
    constexpr s32 cWidth = 0x80;

    auto writeEntry = [this](s32 slice, s32 i, f32 value) {
        if (value < 0.0f)
            value = 0.0f;
        else if (value > 1.0f)
            value = 1.0f;

        const u8 intensity = static_cast<u8>(value * 255.0f);

        if (mLUTTexture.mTextureData.getTextureFormat() ==
            TextureFormat::cTextureFormat_R8_G8_B8_A8_uNorm) {
            u32* dst = reinterpret_cast<u32*>(mLUTTexture.mMemAddr.getAlignmentAddress() +
                                              static_cast<u32>(slice * cWidth * 4 + i * 4));
            *dst = sead::Endian::swapU32((static_cast<u32>(intensity) << 24) |
                                         (static_cast<u32>(intensity) << 16) |
                                         (static_cast<u32>(intensity) << 8) | intensity);
        } else {
            const u32 offset = static_cast<u32>(slice * cWidth + i);
            mLUTTexture.mMemAddr.getAlignmentAddress()[offset] = intensity;
        }
    };

    for (s32 slice = 0; slice < cLUTNum; ++slice) {
        if (slice == 0) {
            for (s32 i = 0; i < cWidth; ++i) {
                const f32 t = static_cast<f32>(i) / 127.0f;
                writeEntry(slice, i, t * 2.0f - 1.0f);
            }
        } else {
            for (s32 i = 0; i < cWidth; ++i) {
                const f32 t = static_cast<f32>(i) / 127.0f;
                f32 value;
                switch (slice) {
                case 2:
                    value = t;
                    break;
                case 1:
                    value = t * t;
                    break;
                default:
                    value = evaluateCurve(mLUTs[slice].mIntensity.getCurve(0), t);
                    break;
                }
                writeEntry(slice, i, value);
            }
        }
    }

    TextureDataInitializerRAW::initialize(
        &mLUTTexture.mTextureData, mLUTTexture.mMemAddr.getVoidAddr(), mLUTTexture.mSize,
        mLUTTexture.mTextureData.getTextureFormat(), cWidth, cLUTNum, nullptr);
    mLUTTexture.mTextureSampler.applyTextureData(mLUTTexture.mTextureData);
}

// NON_MATCHING: the cube size is kept in a different temporary rather than being spilled across
// the sphere loop, the vector stores and the normalisation loads are scheduled in a different
// order, and the sphere and cube normal components are evaluated in a different order; the same
// normals are generated and the same textures are created.
void LightMapMgr::createNormalMap_(s32 sphere_size, s32 cube_size) {
    const f32 scale = mNormalMapScale;

    u64* sphere_dst = reinterpret_cast<u64*>(mSphereNormalMap.mMemAddr.getAlignmentAddress());
    if (sphere_size > 0) {
        const f32 scale_factor = scale / static_cast<f32>(sphere_size) + 1.0f;
        const f32 step = 2.0f / (static_cast<f32>(sphere_size) - 1.0f);

        for (s32 y = 0; y != sphere_size; ++y) {
            const f32 ny = scale_factor * (step * static_cast<f32>(y) - 1.0f);
            for (s32 x = 0; x != sphere_size; ++x) {
                const f32 nx = scale_factor * (step * static_cast<f32>(x) - 1.0f);
                const f32 remainder = 1.0f - (nx * nx + ny * ny);

                sead::Vector4f normal(nx, -ny, remainder, 0.0f);
                normal.z = remainder >= 0.0f ? sead::Mathf::sqrt(remainder) : 0.0f;
                normal.normalize();

                if (mFlags & cFlagPackedNormalMap) {
                    normal.x = normal.x * 0.5f + 0.5f;
                    normal.y = normal.y * 0.5f + 0.5f;
                    normal.z = normal.z * 0.5f + 0.5f;
                }

                sphere_dst[x] = Endian::toTextureFloat16(normal);
            }
            sphere_dst += sphere_size;
        }
    }

    TextureDataInitializerRAW::initialize(
        &mSphereNormalMap.mTextureData, mSphereNormalMap.mMemAddr.getVoidAddr(),
        mSphereNormalMap.mSize, TextureFormat::cTextureFormat_R16_G16_B16_A16_float, sphere_size,
        sphere_size, nullptr);
    mSphereNormalMap.mTextureData.setDebugLabel("lightmap_sphere_normal");
    mSphereNormalMap.mTextureSampler.applyTextureData(mSphereNormalMap.mTextureData);
    mSphereNormalMap.mTextureSampler.mSamplerObject.mMagFilter = 0;
    mSphereNormalMap.mTextureSampler.mSamplerObject.mMinFilter = 0;
    mSphereNormalMap.mTextureSampler.mSamplerObject.mMipFilter = 0;
    mSphereNormalMap.mTextureSampler.setDirtyFlag(4);

    u64* cube_dst = reinterpret_cast<u64*>(mCubeNormalMap.mMemAddr.getAlignmentAddress());
    const s32 half = cube_size / 2;
    if (cube_size > 0) {
        const f32 half_f = static_cast<f32>(half);

        for (s32 y = 0; y != cube_size; ++y) {
            const f32 ny = static_cast<f32>(half - y) - 0.5f;
            for (s32 x = 0; x != cube_size; ++x) {
                const f32 nx = static_cast<f32>(half - x) - 0.5f;

                sead::Vector4f normal(half_f, ny, nx, 0.0f);
                normal.normalize();

                if (mFlags & cFlagPackedNormalMap) {
                    normal.x = normal.x * 0.5f + 0.5f;
                    normal.y = normal.y * 0.5f + 0.5f;
                    normal.z = normal.z * 0.5f + 0.5f;
                }

                cube_dst[x] = Endian::toTextureFloat16(normal);
            }
            cube_dst += cube_size;
        }
    }

    TextureDataInitializerRAW::initialize(
        &mCubeNormalMap.mTextureData, mCubeNormalMap.mMemAddr.getVoidAddr(), mCubeNormalMap.mSize,
        TextureFormat::cTextureFormat_R16_G16_B16_A16_float, cube_size, cube_size, nullptr);
    mCubeNormalMap.mTextureData.setDebugLabel("lightmap_cube_normal");
    mCubeNormalMap.mTextureSampler.applyTextureData(mCubeNormalMap.mTextureData);
    mCubeNormalMap.mTextureSampler.mSamplerObject.mMagFilter = 0;
    mCubeNormalMap.mTextureSampler.mSamplerObject.mMinFilter = 0;
    mCubeNormalMap.mTextureSampler.mSamplerObject.mMipFilter = 0;
    mCubeNormalMap.mTextureSampler.setDirtyFlag(4);
}

s32 LightMapMgr::searchIndex(const sead::SafeString& name) const {
    const s32 light_map_num = mLightMaps.size();
    if (light_map_num == 0)
        return -1;

    const LightMap* light_map = mLightMaps.getBufferPtr();
    for (s32 i = 0; i != light_map_num; ++i) {
        if (name == light_map[i].getName())
            return i;
    }
    return -1;
}

// NON_MATCHING: the same calls, conditions and stored values. The original sorts the light map
// list on the raw list nodes the sead it builds against exposes, while the insertion sort here
// goes through the public OffsetList accessors, which convert between a list node and its light
// map through the list offset and keep the list count balanced. The original also ends with two
// traversals of the light map list that have no side effects whatsoever, the check whether a
// parent light map was found is one instruction shorter and the name comparison loads its length
// limit at a different point.
void LightMapMgr::constructList_() {
    // The index of the light map that is named name, or -1 when there is no such light map.
    const auto findLightMap = [this](const sead::SafeString& name) -> s8 {
        const LightMap* const light_maps = mLightMaps.getBufferPtr();
        const s32 light_map_num = mLightMaps.size();
        for (s32 i = 0; i != light_map_num; i++) {
            if (name == light_maps[i].getName())
                return static_cast<s8>(i);
        }
        return -1;
    };

    for (LightMap& light_map : mLightMaps) {
        light_map.mSubLightMaps.clear();

        // The light map named parent_map is the light map this light map is a sub light map of.
        const s8 parent_map_index = findLightMap(light_map.mParamParentMap.ref());
        light_map.mParentMapIndex = parent_map_index;
        if (parent_map_index >= 0)
            light_map.mParent = &mLightMaps[parent_map_index];
        else
            light_map.mParent = nullptr;

        // The light map named copy_map lends its light map texture to this light map.
        light_map.mCopyMapIndex = findLightMap(light_map.mParamCopyMap.ref());
        light_map.mSubLightMapIndex = 0;
    }

    // Order the light map list by priority so that the light maps that are drawn first come
    // first.
    if (mLightMapList.size() > 1) {
        for (LightMap* light_map = mLightMapList.nth(1); light_map != nullptr;) {
            LightMap* next = mLightMapList.next(light_map);
            LightMap* prev = mLightMapList.prev(light_map);

            if (LightMap::compare(prev, light_map) > 0) {
                while (true) {
                    prev = mLightMapList.prev(prev);
                    if (prev == nullptr || LightMap::compare(prev, light_map) <= 0)
                        break;
                }
                if (prev != nullptr) {
                    mLightMapList.moveAfter(prev, light_map);
                } else {
                    mLightMapList.erase(light_map);
                    mLightMapList.pushFront(light_map);
                }
            }

            light_map = next;
        }
    }

    // Every light map that has no parent gets a block of priorities of its own, so that the
    // priorities its sub light maps take fit between it and the next parent.
    s32 index = 0;
    for (LightMap& light_map : mLightMapList) {
        if (light_map.mParent == nullptr)
            light_map.mParamPriority.ref() = index++ * 0x200;
    }

    // The sub light maps of a light map are drawn right after it, so they take the priority of
    // their parent and are indexed in the sub light map list of the parent.
    index = 0;
    for (LightMap& light_map : mLightMapList) {
        if (light_map.mParent == nullptr)
            continue;

        light_map.mParamPriority.ref() = light_map.mParent->mParamPriority.ref() + index * 2;
        light_map.mParent->mSubLightMapIndex = 0;
        light_map.mParent->mSubLightMaps.pushBack(&light_map);
        light_map.mSubLightMapIndex = static_cast<s8>(
            (mFlags & cFlagOwnTexture) != 0 ? 0 : light_map.mParent->mSubLightMaps.size());
        ++index;
    }

    mFlags |= cFlagListConstructed;
}

void LightMapMgr::constructMemory_() {
    const u64 mem_size = mLightMapMemAddr.getMemoryBlock()->getMemoryBufferSize();
    u64 offset = 0;

    for (LightMap& light_map : mLightMaps) {
        light_map.initializeTexture_(
            sead::Mathu::max(static_cast<u32>(mSphereNormalMap.mTextureData.getWidth()), 1u),
            sead::Mathu::max(static_cast<u32>(mCubeNormalMap.mTextureData.getWidth()), 1u));

        if (light_map.mParent == nullptr) {
            const GPUMemAddrBase addr(mLightMapMemAddr, static_cast<int>(offset));
            offset += light_map.constructMemory_(addr.getVoidAddr(), mem_size - offset);
        }
    }

    for (LightMap& light_map : mLightMaps) {
        if (light_map.mParent != nullptr) {
            const GPUMemAddrBase addr(mLightMapMemAddr, static_cast<int>(offset));
            offset += light_map.constructMemory_(addr.getVoidAddr(), mem_size - offset);
        }
    }
}

void LightMapMgr::updateGPU() const {
    for (LightMap& light_map : mActiveLightMaps)
        light_map.updateGPU_();
}

void LightMapMgr::updateViewGPU(s32 view_index, bool force, const sead::Matrix34f& view_mtx) const {
    if (mActiveLightMaps.isEmpty())
        return;

    if (force) {
        for (LightMap& light_map : mActiveLightMaps)
            light_map.updateViewGPU_(view_index, view_mtx);
        return;
    }

    for (LightMap& light_map : mActiveLightMaps) {
        // Mapping type 2 is the cube map, whose light maps are not updated for a view.
        if (light_map.mParamMappingType.ref() != 2)
            light_map.updateViewGPU_(view_index, view_mtx);
    }
}

void LightMapMgr::draw(DrawContext* draw_context, s32 view_index, bool force) const {
    // The first two mapping types sample the sphere normal map, the cube mapping type the cube
    // normal map.
    LightMap::DrawArg arg;
    arg.mNormalMapSamplers[2] = &mCubeNormalMap.mTextureSampler;
    arg.mNormalMapSamplers[0] = &mSphereNormalMap.mTextureSampler;
    arg.mNormalMapSamplers[1] = &mSphereNormalMap.mTextureSampler;
    arg.mLUTTextureSampler = &mLUTTexture.mTextureSampler;
    arg.mGraphicsContexts = mGraphicsContexts;

    if (mActiveLightMaps.isEmpty())
        return;

    if (force) {
        for (LightMap& light_map : mActiveLightMaps)
            light_map.draw_(draw_context, view_index, arg);
        return;
    }

    for (LightMap& light_map : mActiveLightMaps) {
        // Mapping type 2 is the cube map, whose light maps are not drawn for a view.
        if (light_map.mParamMappingType.ref() != 2)
            light_map.draw_(draw_context, view_index, arg);
    }
}

void LightMapMgr::postRead_() {
    mFlags |= cFlagUpdateLUT | cFlagConstructList;

    for (LightMap& light_map : mLightMaps)
        light_map.bindLUT_();

    constructList_();
}

}  // namespace agl::lght
