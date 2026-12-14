#include "utility/aglResParameter.h"
#include <basis/seadRawPrint.h>
#include <container/seadTreeMap.h>
#include <math/seadVector.h>
#include <prim/seadPtrUtil.h>
#include "utility/aglParameter.h"

namespace agl::utl {

size_t ResParameter::getDataSize() const {
    switch (ParameterType(ptr()->getType())) {
    case ParameterType::Bool:
    case ParameterType::F32:
    case ParameterType::Int:
    case ParameterType::U32:
        return 4;
    case ParameterType::Vec2:
        return sizeof(sead::Vector2f);
    case ParameterType::Vec3:
        return sizeof(sead::Vector3f);
    case ParameterType::Vec4:
    case ParameterType::Color:
    case ParameterType::Quat:
        return sizeof(sead::Vector4f);
    case ParameterType::String32:
    case ParameterType::String64:
    case ParameterType::String256:
    case ParameterType::StringRef:
        return sead::SafeString(getData<char>()).calcLength() + 1;
    case ParameterType::Curve1:
        return 1 * 0x80;
    case ParameterType::Curve2:
        return 2 * 0x80;
    case ParameterType::Curve3:
        return 3 * 0x80;
    case ParameterType::Curve4:
        return 4 * 0x80;
    case ParameterType::BufferInt:
    case ParameterType::BufferF32:
    case ParameterType::BufferU32:
        return 4 * getBufferSize();
    case ParameterType::BufferBinary:
        return getBufferSize();
    default:
        SEAD_ASSERT_MSG(false, "illigal type:%d", ptr()->getType());
        return 0;
    }
}

s32 ResParameterObj::searchIndex(u32 param_hash) const {
    for (s32 i = 0; i < getNum(); ++i) {
        if (getResParameter(i).getParameterNameHash() == param_hash)
            return i;
    }
    return -1;
}

s32 ResParameterList::searchListIndex(u32 list_hash) const {
    for (s32 i = 0; i < getResParameterListNum(); ++i) {
        if (getResParameterList(i).getParameterListNameHash() == list_hash)
            return i;
    }
    return -1;
}

s32 ResParameterList::searchObjIndex(u32 obj_hash) const {
    for (s32 i = 0; i < getResParameterObjNum(); ++i) {
        if (getResParameterObj(i).getParameterObjNameHash() == obj_hash)
            return i;
    }
    return -1;
}

// NON_MATCHING: the original leaves a string-length check from a discarded debug print in the
// compiled output; the compiler elides it here, so an empty-string guard keeps it alive (only
// register allocation and that guard branch differ).
void ResParameterList::dump(s32 depth, const sead::TreeMap<u32, const char*>* name_table) const {
    sead::FixedSafeString<32> name;

    if (name_table) {
        auto* node = name_table->find(getParameterListNameHash());
        if (node)
            name = node->value();
        else
            name.format("0x%08x", getParameterListNameHash());
    } else {
        name.format("0x%08x", getParameterListNameHash());
    }

    for (auto it = listBegin(); it != listEnd(); ++it)
        it.getList().dump(depth + 1, name_table);

    for (s32 i = 0; i < getResParameterObjNum(); i++) {
        ResParameterObj obj = getResParameterObj(i);

        if (name_table) {
            auto* node = name_table->find(obj.getParameterObjNameHash());
            if (node)
                name = node->value();
            else
                name.format("0x%08x", obj.getParameterObjNameHash());
        } else {
            name.format("0x%08x", obj.getParameterObjNameHash());
        }

        for (s32 j = 0; j < obj.getNum(); j++) {
            ResParameter param = obj.getResParameter(j);

            if (name_table) {
                auto* node = name_table->find(param.getParameterNameHash());
                if (node)
                    name = node->value();
                else
                    name.format("0x%08x", param.getParameterNameHash());
            } else {
                name.format("0x%08x", param.getParameterNameHash());
            }

            // The original converts each buffer parameter to the matching runtime parameter
            // object and inspects string values; only the unused resource remains here.
            switch (ParameterType(param.ptr()->getType())) {
            case ParameterType::BufferInt: {
                ParameterBuffer<s32> buffer;
                switch (ParameterType(param.ptr()->getType())) {
                case ParameterType::String32:
                case ParameterType::String64:
                case ParameterType::String256:
                case ParameterType::StringRef:
                    if (sead::SafeString(param.getData<char>()).calcLength() == 0)
                        continue;
                    break;
                default:
                    break;
                }
                break;
            }
            case ParameterType::BufferF32: {
                ParameterBuffer<f32> buffer;
                switch (ParameterType(param.ptr()->getType())) {
                case ParameterType::String32:
                case ParameterType::String64:
                case ParameterType::String256:
                case ParameterType::StringRef:
                    if (sead::SafeString(param.getData<char>()).calcLength() == 0)
                        continue;
                    break;
                default:
                    break;
                }
                break;
            }
            case ParameterType::BufferU32: {
                ParameterBuffer<u32> buffer;
                switch (ParameterType(param.ptr()->getType())) {
                case ParameterType::String32:
                case ParameterType::String64:
                case ParameterType::String256:
                case ParameterType::StringRef:
                    if (sead::SafeString(param.getData<char>()).calcLength() == 0)
                        continue;
                    break;
                default:
                    break;
                }
                break;
            }
            case ParameterType::BufferBinary: {
                ParameterBuffer<u8> buffer;
                switch (ParameterType(param.ptr()->getType())) {
                case ParameterType::String32:
                case ParameterType::String64:
                case ParameterType::String256:
                case ParameterType::StringRef:
                    if (sead::SafeString(param.getData<char>()).calcLength() == 0)
                        continue;
                    break;
                default:
                    break;
                }
                break;
            }
            default:
                break;
            }
        }
    }
}

// NON_MATCHING: partial implementation (unused conversion code is unimplemented)
ResParameterArchive::ResParameterArchive(const void* p_data) {
    mpData = static_cast<ResParameterArchiveData*>(const_cast<void*>(p_data));
    if (!p_data)
        return;

    SEAD_ASSERT(sead::PtrUtil::isAlignedN(p_data, 4));
    if (mpData->flags.isOff(ResParameterArchiveFlag::LittleEndian))
        ModifyEndianU32(false, const_cast<ResParameterArchiveData*>(mpData),
                        sizeof(ResParameterArchiveData));

    verify();

    if (mpData->flags.isOn(ResParameterArchiveFlag::LittleEndian) &&
        mpData->flags.isOn(ResParameterArchiveFlag::Utf8)) {
        // Nothing else to do.
        return;
    }

    // FIXME: implement endianness and string encoding conversion (requires PrivateResource)
    SEAD_ASSERT_MSG(false, "endianness and string conversion is unimplemented");
}

}  // namespace agl::utl
