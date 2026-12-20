#include "environment/aglEnvObjMgr.h"

#include <gsys/gsysINamedObj.h>
#include <heap/seadHeap.h>

#include "Game/seadXmlDocument.h"
#include "Game/seadXmlElement.h"
#include "Game/seadXmlUtil.h"
#include "detail/aglPrivateResource.h"
#include "environment/aglEnvObj.h"
#include "utility/aglParameter.h"

namespace agl::env {

void EnvObjMgr::update() {
    if ((mActiveListDirty & 1) != 0) {
        mActiveObjects.clear();
        for (EnvObj*& object : mObjects) {
            if (!object->isEnable())
                continue;
            object->update_();
            mActiveObjects.pushBack(object);
        }
        mActiveListDirty &= ~1u;
    } else {
        for (EnvObj& object : mActiveObjects)
            object.update_();
    }
    agl::utl::INamedObjMgr::updateList();
}

// NON_MATCHING: the compiler prepares the 1.0 constant of the depth conversion earlier and
// allocates the registers of the depth arithmetic differently; every operation, the order it is
// carried out in and every memory access are the same.
void EnvObjMgr::updateView(const sead::Matrix34f& viewMtx, const sead::Matrix44f& projMtx,
                           s32 viewIndex) {
    ViewInfo& info = mViewInfos[viewIndex];
    info.mViewData.mViewMtx = viewMtx;
    sead::Matrix34CalcCommon<f32>::inverse(info.mViewData.mInvViewMtx, viewMtx);
    info.mViewData.mProjMtx = projMtx;
    info.mDrawLightNum = 0;

    // The projection matrix maps the view depth onto the depth range, so its third row holds the
    // plane distances in the form -(far + near) / (far - near) and -2 * far * near / (far - near).
    const f32 zz = projMtx.m[2][2];
    const f32 zw = projMtx.m[2][3];
    const f32 t = (1.0f - zz) / (zz + 1.0f);
    const f32 far = zw * 0.5f * (t + 1.0f);
    const f32 near = -far / t;
    info.mFar = far;
    info.mNear = near;

    // The objects are updated with their own copy of the view matrices; the rest of the view
    // info belongs to the manager.
    EnvObj::ViewData view;
    view.mViewMtx = viewMtx;
    view.mInvViewMtx = info.mViewData.mInvViewMtx;
    view.mProjMtx = projMtx;
    for (EnvObj& object : mActiveObjects)
        object.updateView(view, viewIndex);
}

bool EnvObjMgr::save(const sead::SafeString& path, u32) const {
    return saveParamsToXml(path, 1, -1);
}

void EnvObjMgr::applyResParameterArchive(agl::utl::ResParameterArchive arc) {
    applyResource_(arc, arc, 1.0f, -1);
}

const sead::SafeString& EnvObjMgr::getSaveFilePath() const {
    return mFilePath;
}

s32 EnvObjMgr::getNamedObjNum(s32 group_index) const {
    return mTypeRanges[group_index].count;
}

void EnvObjMgr::listenPropertyEventFromGroup(GroupEventType event_type, Group* group) {
    switch (event_type) {
    case cGroupEventType_Save:
        saveParamsToXml(sead::SafeString::cEmptyString, 1, group->mIndex);
        break;
    case cGroupEventType_SaveToFile:
        saveParamsToXml(mFilePath, 1, group->mIndex);
        break;
    case cGroupEventType_Load:
        load(sead::SafeString::cEmptyString, false);
        break;
    case cGroupEventType_Clear:
        clear(group->mIndex);
        break;
    }
}

// NON_MATCHING: the compiler dispatches getGroupName through the class vtable rather than through
// the named-object subobject's vtable and arranges the clamped object loop in a different (but
// equivalent) form; the objects visited, the order they are visited in and every call are
// identical.
bool EnvObjMgr::saveParamsToXml(const sead::SafeString& path, u32 flags, s32 group_index) const {
    sead::Heap* heap = detail::PrivateResource::instance()->getDebugHeap();
    sead::XmlDocument* document = sead::XmlDocument::create(nullptr, heap, false, 0x4000);
    sead::XmlElement* root = document->getRootElement();
    writeHeader_(root, heap);

    sead::XmlElement* data = sead::XmlUtil::createBackChildAndSetupElement(root, "data", "", heap);
    sead::XmlElement* data_element = createAttribute(data, heap);

    for (s32 type = 0; type < sTypeNum; type++) {
        const TypeRange& range = mTypeRanges[type];
        if (range.count == 0)
            continue;

        sead::XmlElement* type_element = mTypeLists[type].createAttribute(data_element, heap);

        u32 begin = range.begin;
        const u32 size = mObjects.size();
        if (size < begin)
            begin = size;
        u32 end = range.begin + range.count;
        if (size < end)
            end = size;
        if (begin == end)
            continue;

        const EnvObj* const* objs = mObjects.getBufferPtr();
        for (u32 i = begin; i != end; i++) {
            const EnvObj* obj = objs[i];
            if (group_index != -1 && obj->getGroupName() != mGroups[group_index].mName)
                continue;
            if ((flags & 1) != 0 && !obj->isEditable())
                continue;
            if ((flags & 2) != 0 && !obj->isEnable())
                continue;
            obj->writeToXML(type_element, heap);
        }
    }

    const bool result = save_(path, document);
    delete document;
    return result;
}

// NON_MATCHING: the compiler keeps the archive/list/object walk state (the loop indices, the
// current object and the default-group fallback cursor) in different stack slots and registers
// and selects different instructions for the clamped range test; the lists, objects and
// parameters visited, the fallback selection and every call are identical.
void EnvObjMgr::applyResource_(agl::utl::ResParameterArchive arc_a,
                               agl::utl::ResParameterArchive arc_b, f32 t, s32 group_index) {
    mCriticalSection.lock();

    if (t <= 0.0f)
        arc_b = arc_a;
    else if (t >= 1.0f)
        arc_a = arc_b;

    static const u32 sNameHash = agl::utl::ParameterBase::calcHash("name");
    static const u32 sGroupHash = agl::utl::ParameterBase::calcHash("group");

    const agl::utl::ResParameterList root_a = arc_a.getRootList();
    for (s32 list_index = 0; list_index < root_a.getResParameterListNum(); list_index++) {
        const agl::utl::ResParameterList list_a = root_a.getResParameterList(list_index);

        // The type lists of the manager double as the parameter lists of the archive's types, so
        // the archive list is matched against the children of the parameter IO by name.
        s32 type_index = -1;
        s32 child_index = 0;
        for (agl::utl::IParameterList* child = mpChildListHead; child != nullptr;
             child = child->getNext(), ++child_index) {
            if (child->getNameHash() == list_a.getParameterListNameHash()) {
                type_index = child_index;
                break;
            }
        }
        if (type_index == -1)
            continue;

        // Cursor of the last object that was picked as the default-group fallback; it persists
        // across the archive objects of this type list.
        s32 found_index = -1;
        for (s32 obj_index = 0; obj_index < list_a.getResParameterObjNum(); obj_index++) {
            const agl::utl::ResParameterObj obj_a = list_a.getResParameterObj(obj_index);

            const s32 group_param_index = obj_a.searchIndex(sGroupHash);
            if (group_param_index == -1)
                continue;
            const agl::utl::ResParameter group_param = obj_a.getResParameter(group_param_index);
            const s32 name_param_index = obj_a.searchIndex(sNameHash);
            if (name_param_index == -1)
                continue;
            const agl::utl::ResParameter name_param = obj_a.getResParameter(name_param_index);

            if (group_index != -1) {
                const sead::SafeString group_name(
                    reinterpret_cast<const char*>(group_param.getData<u8>()));
                if (group_name != mGroups[group_index].mName)
                    continue;
            }

            const sead::SafeString name(reinterpret_cast<const char*>(name_param.getData<u8>()));

            const TypeRange& range = mTypeRanges[type_index];
            u32 begin = range.begin;
            const u32 size = mObjects.size();
            if (size < begin)
                begin = size;
            u32 end = range.begin + range.count;
            if (size < end)
                end = size;
            if (begin == end)
                continue;

            EnvObj** objs = mObjects.getBufferPtr();
            // The object is identified by its group and name; an unnamed archive entry falls back
            // to the object in the default group.
            EnvObj* found = nullptr;
            for (u32 i = begin; i != end; i++) {
                EnvObj* obj = objs[i];
                if (!obj->isEditable())
                    continue;
                if (found == nullptr) {
                    if (found_index < static_cast<s32>(i) &&
                        obj->getGroupName() == agl::utl::INamedObj::getDefaultGroupName()) {
                        found = obj;
                        found_index = i;
                    }
                }
                if (obj->getObjName() == name) {
                    found = obj;
                    break;
                }
            }
            if (found == nullptr)
                continue;

            if (arc_a.ptr() == arc_b.ptr()) {
                found->applyResParameterObj(obj_a);
            } else {
                // Interpolate with the object of the same name in the other archive; if the
                // archive has no such type list at all, apply the first archive directly.
                const agl::utl::ResParameterList root_b = arc_b.getRootList();
                agl::utl::ResParameterObj obj_b;
                bool list_found = false;
                bool obj_found = false;
                for (s32 list_index = 0; list_index < root_b.getResParameterListNum();
                     list_index++) {
                    const agl::utl::ResParameterList list_b =
                        root_b.getResParameterList(list_index);
                    if (list_b.getParameterListNameHash() != list_a.getParameterListNameHash())
                        continue;
                    list_found = true;
                    for (s32 obj_index = 0; obj_index < list_b.getResParameterObjNum();
                         obj_index++) {
                        const agl::utl::ResParameterObj candidate =
                            list_b.getResParameterObj(obj_index);
                        const s32 index = candidate.searchIndex(sNameHash);
                        const sead::SafeString name_b(reinterpret_cast<const char*>(
                            candidate.getResParameter(index).getData<u8>()));
                        if (name_b == name) {
                            obj_b = candidate;
                            obj_found = true;
                            break;
                        }
                    }
                    break;
                }
                if (obj_found)
                    found->applyResParameterObj(obj_a, obj_b, t, nullptr);
                else if (!list_found)
                    found->applyResParameterObj(obj_a);
            }
        }
    }

    mActiveListDirty |= 1;
    INamedObjMgr::mFlags |= cFlagNeedsUpdate;

    mCriticalSection.unlock();
}

}  // namespace agl::env
