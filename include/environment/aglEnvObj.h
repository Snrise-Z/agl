#pragma once

#include <gsys/gsysINamedObj.h>
#include <basis/seadNew.h>
#include <basis/seadTypes.h>
#include <gfx/seadColor.h>
#include <math/seadMatrix.h>
#include <math/seadVector.h>
#include <prim/seadRuntimeTypeInfo.h>
#include <prim/seadSafeString.h>
#include "KingSystem/Utils/Types.h"
#include "utility/aglINamedObjIndex.h"
#include "utility/aglParameter.h"
#include "utility/aglParameterObj.h"

namespace sead {
class Heap;
}

namespace agl {
class DrawContext;
}

namespace agl::env {

class EnvObjMgr;

// Number of EnvObj types registered through EnvObj::registClass.
extern s32 sTypeNum;

struct TypeInfo {
    s16 id;
};

class EnvObj : public agl::utl::IParameterObj, public agl::utl::INamedObj {
public:
    SEAD_RTTI_BASE(EnvObj)

    /// The matrices of one view that the environment objects are updated for, built by
    /// EnvObjMgr::updateView.
    struct ViewData {
        sead::Matrix34f mViewMtx;     // 0x00
        sead::Matrix34f mInvViewMtx;  // 0x30
        sead::Matrix44f mProjMtx;     // 0x60
    };
    KSYS_CHECK_SIZE_NX150(ViewData, 0xa0);

    // Resolves the names of the env objects of one type through the named object manager the index
    // is bound to.
    class Index : public agl::utl::INamedObjIndex {
    public:
        ~Index() override;

        const sead::SafeString& getNamedObjName(s32 obj_index) const override;
        s32 getNamedObjNum() const override;

        /// Selects the named object group the index resolves its names in, i.e. the id of the
        /// TypeInfo of the env object type.
        void setGroupIndex(s32 group_index) { mGroupIndex = group_index; }
        s32 getGroupIndex() const { return mGroupIndex; }

    private:
        // 0x78: the named object group of the env object type, i.e. the id of its TypeInfo. The
        // index is reset to the first group until it is synced with a name.
        s32 mGroupIndex = 0;
    };

    // Allocates and constructs one EnvObj-derived object. EnvObj::registClass takes this as the
    // factory used to create the registered type's instances.
    template <typename T>
    class TypeToID {
    public:
        static EnvObj* createInstance(sead::Heap* heap) { return new (heap) T(); }
    };

    EnvObj();
    ~EnvObj() override;

    virtual void initialize(s32 index, sead::Heap* heap);
    virtual void update();
    virtual void updateView(const ViewData& view, s32 index);
    virtual void drawDebug(agl::DrawContext* context, const sead::Matrix34f& mtx,
                           const sead::Matrix44f& mtx2, s32 index) const;
    virtual void callbackLoadData();
    virtual const sead::SafeString& getEnvObjName() const;
    virtual const sead::SafeString& getGroupName() const override;
    virtual const sead::SafeString& getObjName() const override;
    virtual bool isHostIOEnabled() const override;
    virtual s32 getObjType() const override;
    virtual void copyFromImpl_(const EnvObj& other);

    void initialize_(s32 type, s32 index, EnvObjMgr* mgr, sead::Heap* heap);
    void clear_();
    void update_();

    bool isEnable() const { return mEnable.ref(); }
    void setEnable(bool enable);

    bool isEditable() const { return mFlags & 1; }
    void setEditable(bool editable);

    void setGroupNameCopy(const sead::SafeString& name);
    void setEnvObjNameCopy(const sead::SafeString& name);

    void drawDirectionalLight(agl::DrawContext* context, s32 index, const sead::Vector3f& direction,
                              const sead::Color4f& diffuse, const sead::Color4f& specular,
                              const sead::Color4f& ambient) const;
    void drawPointLight(agl::DrawContext* context, s32 index, const sead::Vector3f& position,
                        f32 radius, const sead::Color4f& diffuse,
                        const sead::Color4f& specular) const;
    void drawFog(agl::DrawContext* context, s32 index, f32 near, f32 far,
                 const sead::Vector3f& position, const sead::Color4f& color) const;

protected:
    void postRead_() override;

    EnvObjMgr* mpMgr;                                         // 0x38
    agl::utl::Parameter<bool> mEnable;                        // 0x40
    agl::utl::Parameter<sead::FixedSafeString<32>> mObjName;  // 0x60
    s16 mType;                                                // 0xb0
    u8 mFlags;                                                // 0xb2
    agl::utl::Parameter<sead::FixedSafeString<32>> mGroup;    // 0xb8
    s16 mGroupIndex;                                          // 0x108
};

}  // namespace agl::env
