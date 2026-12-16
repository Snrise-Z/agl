#include "utility/aglParameter.h"
#include <codec/seadHashCRC32.h>
#include <gfx/seadColor.h>
#include <math/seadQuatCalcCommon.h>
#include <math/seadVector.h>
#include <prim/seadFormatPrint.h>
#include <prim/seadMemUtil.h>
#include <prim/seadStringUtil.h>
#include "Game/seadXmlElement.h"
#include "Game/seadXmlUtil.h"
#include "utility/aglParameterObj.h"
#include "utility/aglParameterStringMgr.h"

namespace agl::utl {

static constexpr const char* sParameterTypeNames[] = {
    "bool",       "f32",       "int",    "vec2",   "vec3",       "vec4",          "color",
    "string32",   "string64",  "curve1", "curve2", "curve3",     "curve4",        "buffer_int",
    "buffer_f32", "string256", "quat",   "u32",    "buffer_u32", "buffer_binary", "stringRef",
};

u32 ParameterBase::calcHash(const sead::SafeString& key) {
    return sead::HashCRC32::calcStringHash(key);
}

ParameterBase::ParameterBase() {
    initializeListNode("default", "parameter", "", nullptr);
}

ParameterBase::ParameterBase(const sead::SafeString& name, const sead::SafeString& label,
                             IParameterObj* param_obj) {
    initializeListNode(name, label, "", param_obj);
}

ParameterBase::ParameterBase(const sead::SafeString& name, const sead::SafeString& label,
                             const sead::SafeString& meta, IParameterObj* param_obj) {
    initializeListNode(name, label, meta, param_obj);
}

void ParameterBase::initializeListNode(const sead::SafeString& name, const sead::SafeString& label,
                                       const sead::SafeString& meta, IParameterObj* param_obj) {
    mNext = nullptr;

#ifdef SEAD_DEBUG
    if (ParameterStringMgr::instance()) {
        mName = ParameterStringMgr::instance()->appendString(name);
        mLabel = ParameterStringMgr::instance()->appendString(label);
        mMeta = ParameterStringMgr::instance()->appendString(meta);
    } else {
        mName = nullptr;
        mLabel = nullptr;
        mMeta = nullptr;
    }
#endif

    mNameHash = calcHash(name);

    if (param_obj)
        param_obj->pushBackListNode(this);
}

sead::SafeString ParameterBase::getParameterName() const {
#ifdef SEAD_DEBUG
    return mName;
#else
    return sead::SafeString::cEmptyString;
#endif
}

sead::SafeString ParameterBase::getLabel() const {
#ifdef SEAD_DEBUG
    return mLabel;
#else
    return sead::SafeString::cEmptyString;
#endif
}

sead::SafeString ParameterBase::getMeta() const {
#ifdef SEAD_DEBUG
    return mMeta;
#else
    return sead::SafeString::cEmptyString;
#endif
}

// NON_MATCHING: the compiler lowers the type switch to a bit-mask membership test instead of a
// jump table (the register allocation follows from that); the dispatch and the calls are otherwise
// identical.
void ParameterBase::genMessageParameter(sead::hostio::Context* context,
                                        const sead::SafeString& label) {
    const char* const empty = getParameterName().cstr();
    switch (getParameterType()) {
    case ParameterType::Bool:
    case ParameterType::F32:
    case ParameterType::Int:
    case ParameterType::Vec2:
    case ParameterType::Vec3:
    case ParameterType::Vec4:
    case ParameterType::Color:
    case ParameterType::String32:
    case ParameterType::String64:
    case ParameterType::String256:
    case ParameterType::Quat:
    case ParameterType::U32:
        typePtr();
        break;
    case ParameterType::StringRef: {
        sead::FormatFixedSafeString<1024> str("%s(変更不可) [%s]", empty,
                                              static_cast<sead::SafeString*>(typePtr())->cstr());
        break;
    }
    default:
        break;
    }
}

template <typename T>
ParameterBase* Parameter<T>::clone(sead::Heap* heap, IParameterObj* obj) const {
    return new (heap) Parameter<T>(mValue, getName(), getLabel(), getMeta(), obj);
}

const char* ParameterBase::getTagName() {
    return "param";
}

const char* ParameterBase::getAttributeNameString() {
    return "name";
}

const char* ParameterBase::getAttributeTypeString() {
    return "type";
}

const char* ParameterBase::getAttributeValueString() {
    return "value";
}

const char* ParameterBase::getParameterTypeName(ParameterType type) {
    return sParameterTypeNames[u32(type)];
}

// NON_MATCHING: Clang emits a switch...
bool ParameterBase::isSafeType(ParameterType type) const {
    if (getParameterType() == type)
        return true;

    constexpr std::pair<ParameterType, ParameterType> pairs[] = {
        {ParameterType::String64, ParameterType::String32},
        {ParameterType::String32, ParameterType::String64},
        {ParameterType::String256, ParameterType::String32},
        {ParameterType::String256, ParameterType::String64},
        {ParameterType::String32, ParameterType::String256},
        {ParameterType::String64, ParameterType::String256},
    };

    for (const auto pair : pairs) {
        if (type == pair.first && getParameterType() == pair.second)
            return true;
    }

    if (getParameterType() == ParameterType::StringRef &&
        (type == ParameterType::String32 || type == ParameterType::String64 ||
         type == ParameterType::String256)) {
        return true;
    }

    return false;
}

bool ParameterBase::verifyType(ParameterType type) const {
    if (isSafeType(type))
        return true;

    sead::BufferingPrintFormatter ss;
    ss << "!!! AGL ERROR !!! Instance ParameterType = %s Resource ParameterType = %s\n"
       << sParameterTypeNames[u32(getParameterType())] << sParameterTypeNames[u32(type)]
       << sead::flush;
    return false;
}

bool ParameterBase::copy(const ParameterBase& other) {
    if (getParameterType() != other.getParameterType() || mNameHash != other.mNameHash)
        return false;

    copyUnsafe(other);
    return true;
}

void ParameterBase::copyUnsafe(const ParameterBase& other) {
    if (other.getParameterType() == ParameterType::StringRef) {
        auto* source = static_cast<const sead::SafeString*>(other.typePtr());
        auto* dest = static_cast<sead::SafeString*>(typePtr());
        *dest = *source;
        return;
    }

    auto* dest = ptrT<u8>();
    auto* src = other.ptrT<u8>();
    const s32 n = size();
    for (s32 i = 0; i < n; ++i)
        *dest++ = *src++;
}

template <>
void ParameterBase::copyLerp_<f32>(const ParameterBase& param1, const ParameterBase& param2,
                                   f32 t) {
    *ptrT<f32>() = sead::lerp(*param1.ptrT<f32>(), *param2.ptrT<f32>(), t);
}

template <>
void ParameterBase::copyLerp_<sead::Quatf>(const ParameterBase& param1, const ParameterBase& param2,
                                           f32 t) {
    sead::QuatCalcCommon<f32>::slerpTo(*ptrT<sead::Quatf>(), *param1.ptrT<sead::Quatf>(),
                                       *param2.ptrT<sead::Quatf>(), t);
}

template <typename T>
static void lerpVec_(T& v_dest, const T& v1, const T& v2, f32 t) {
    for (size_t i = 0; i < v_dest.e.size(); ++i)
        v_dest.e[i] = sead::lerp(v1.e[i], v2.e[i], t);
}

template <typename T>
static void copyLerpVec_(ParameterBase& dest, const ParameterBase& param1,
                         const ParameterBase& param2, f32 t) {
    lerpVec_(*dest.ptrT<T>(), *param1.ptrT<T>(), *param2.ptrT<T>(), t);
}

bool ParameterBase::copyLerp(const ParameterBase& param1, const ParameterBase& param2, f32 t) {
    if (getParameterType() != param1.getParameterType() || mNameHash != param1.mNameHash)
        return false;

    if (getParameterType() != param2.getParameterType() || mNameHash != param2.mNameHash)
        return false;

    switch (getParameterType()) {
    case ParameterType::Bool:
    case ParameterType::Int:
    case ParameterType::String32:
    case ParameterType::String64:
    case ParameterType::String256:
    case ParameterType::U32:
        copyUnsafe(param1);
        return true;
    case ParameterType::F32:
        copyLerp_<f32>(param1, param2, t);
        return true;
    case ParameterType::Vec2:
        copyLerpVec_<sead::Vector2f>(*this, param1, param2, t);
        return true;
    case ParameterType::Vec3:
        copyLerpVec_<sead::Vector3f>(*this, param1, param2, t);
        return true;
    case ParameterType::Vec4:
        copyLerpVec_<sead::Vector4f>(*this, param1, param2, t);
        return true;
    case ParameterType::Color: {
        auto& color = *ptrT<sead::Color4f>();
        color.setLerp(*param1.ptrT<sead::Color4f>(), *param2.ptrT<sead::Color4f>(), t);
        return true;
    }
    case ParameterType::Curve1:
    case ParameterType::Curve2:
    case ParameterType::Curve3:
    case ParameterType::Curve4:
    case ParameterType::BufferInt:
    case ParameterType::BufferF32:
    case ParameterType::BufferU32:
    case ParameterType::BufferBinary:
    case ParameterType::StringRef:
    case ParameterType::Special:
        return true;
    case ParameterType::Quat:
        copyLerp_<sead::Quatf>(param1, param2, t);
        return true;
    default:
        SEAD_ASSERT_MSG(false, "%d", int(getParameterType()));
        return true;
    }
}

static void applyResourceSimple_(ParameterBase& param, const ResParameter& res) {
    void* dest = param.ptr();
    const void* src = res.getData<void>();

    const size_t data_size = param.size();
    const size_t res_data_size = res.getDataSize();
    const auto copy_size = data_size < res_data_size ? data_size : res_data_size;

    sead::MemUtil::copy(dest, src, copy_size);
}

void ParameterBase::applyResource(ResParameter res) {
#ifdef SEAD_DEBUG
    if (!verifyType(ParameterType(res.ptr()->getType())))
        return;
#endif

    if (getParameterType() == ParameterType::Bool) {
        const bool value = *res.getData<u32>() != 0;
        *ptrT<bool>() = value;
    } else if (isBinaryInternalBuffer()) {
        if (getParameterType() == ParameterType::StringRef)
            *static_cast<sead::SafeString*>(typePtr()) = res.getData<char>();
        else
            applyResourceSimple_(*this, res);
    }

    postApplyResource_(res.getData<void>(), res.getDataSize());
}

void ParameterBase::applyResource(ResParameter res, f32 t) {
#ifdef SEAD_DEBUG
    if (!verifyType(ParameterType(res.ptr()->getType())))
        return;
#endif

    switch (getParameterType()) {
    case ParameterType::Bool:
        *ptrT<bool>() = *res.getData<u32>() != 0;
        break;
    case ParameterType::F32: {
        f32 x;
        sead::MemUtil::copy(&x, res.getData<void>(), size());
        *ptrT<f32>() += x * t;
        break;
    }
    case ParameterType::Int:
    case ParameterType::String32:
    case ParameterType::String64:
    case ParameterType::String256:
    case ParameterType::U32:
        applyResourceSimple_(*this, res);
        break;
    case ParameterType::Vec2: {
        sead::Vector2f vec;
        sead::MemUtil::copy(&vec, res.getData<void>(), size());
        *ptrT<sead::Vector2f>() += vec * t;
        break;
    }
    case ParameterType::Vec3: {
        sead::Vector3f vec;
        sead::MemUtil::copy(&vec, res.getData<void>(), size());
        *ptrT<sead::Vector3f>() += vec * t;
        break;
    }
    case ParameterType::Vec4: {
        sead::Vector4f vec;
        sead::MemUtil::copy(&vec, res.getData<void>(), size());
        *ptrT<sead::Vector4f>() += vec * t;
        break;
    }
    case ParameterType::Color: {
        sead::Color4f color;
        sead::MemUtil::copy(&color, res.getData<void>(), size());
        *ptrT<sead::Color4f>() += color * sead::Color4f{t, t, t, t};
        break;
    }
    case ParameterType::Curve1:
    case ParameterType::Curve2:
    case ParameterType::Curve3:
    case ParameterType::Curve4:
    case ParameterType::Special:
        break;
    case ParameterType::BufferInt:
    case ParameterType::BufferF32:
    case ParameterType::BufferU32:
    case ParameterType::BufferBinary:
        if (isBinaryInternalBuffer())
            applyResourceSimple_(*this, res);
        break;
    case ParameterType::Quat: {
        sead::Quatf quat;
        sead::MemUtil::copy(&quat, res.getData<void>(), size());
        auto* target = ptrT<sead::Quatf>();
        sead::QuatCalcCommon<f32>::slerpTo(*target, *target, quat, t);
        break;
    }
    case ParameterType::StringRef:
        *static_cast<sead::SafeString*>(typePtr()) = res.getData<char>();
        break;
    default:
        SEAD_ASSERT_MSG(false, "%d", int(getParameterType()));
        break;
    }

    postApplyResource_(res.getData<void>(), res.getDataSize());
}

bool ParameterBase::isInterpolatable() const {
    const auto type = getParameterType();
    return type == ParameterType::F32 || type == ParameterType::Vec2 ||
           type == ParameterType::Vec3 || type == ParameterType::Vec4 ||
           type == ParameterType::Color || type == ParameterType::Quat;
}

size_t ParameterBase::binarize(void* binary) const {
    SEAD_ASSERT(binary != nullptr);

    size_t binary_size;
    if (getParameterType() != ParameterType::Bool) {
        binary_size = calcBinarizeSize();
        sead::MemUtil::copy(binary, ptr(), binary_size);
    } else {
        binary_size = sizeof(u32);
        *static_cast<u32*>(binary) = *ptrT<bool>();
    }
    return binary_size;
}

bool ParameterBase::makeZero() {
    switch (getParameterType()) {
    case ParameterType::F32:
        *ptrT<f32>() = 0;
        return true;
    case ParameterType::Vec2:
        *ptrT<sead::Vector2f>() = {0, 0};
        return true;
    case ParameterType::Vec3:
        *ptrT<sead::Vector3f>() = {0, 0, 0};
        return true;
    case ParameterType::Vec4:
        *ptrT<sead::Vector4f>() = {0, 0, 0, 0};
        return true;
    case ParameterType::Color:
        *ptrT<sead::Color4f>() = {0, 0, 0, 0};
        return true;
    case ParameterType::Quat: {
        auto* quat = ptrT<sead::Quatf>();
        quat->z = 0;
        quat->w = 1;
        quat->x = quat->y = 0;
        return true;
    }
    case ParameterType::Bool:
    case ParameterType::Int:
    case ParameterType::String32:
    case ParameterType::String64:
    case ParameterType::Curve1:
    case ParameterType::Curve2:
    case ParameterType::Curve3:
    case ParameterType::Curve4:
    case ParameterType::BufferInt:
    case ParameterType::BufferF32:
    case ParameterType::String256:
    case ParameterType::U32:
    case ParameterType::BufferU32:
    case ParameterType::BufferBinary:
    case ParameterType::StringRef:
    case ParameterType::Special:
        return false;
    }
    return false;
}

// NON_MATCHING: the same calls are made in the same order; the compiler only differs in register
// allocation, stack frame layout and in addressing the parameter type name table directly instead
// of through the global offset table.
template <u32 N>
void ParameterCurve<N>::writeToXML(sead::XmlElement* element, sead::Heap* heap) const {
    sead::XmlElement* param =
        sead::XmlUtil::createBackChildAndSetupElement(element, getTagName(), "", heap);
    param->expandAttributeList(2, heap);
    param->addAttribute(getAttributeNameString(), getParameterName(), heap);
    param->addAttribute(getAttributeTypeString(), getParameterTypeName(getParameterType()), heap);

    const u32 type = u32(getParameterType());
    if (type - u32(ParameterType::Curve1) > u32(ParameterType::Curve4) - u32(ParameterType::Curve1))
        return;

    const u32 numCurves = u32(getParameterType()) - u32(ParameterType::Curve1) + 1;
    const u32 bufferSize = (numCurves * 2 + size() / sizeof(f32)) * 16;
    char* buffer = new (heap) char[bufferSize];

    u32 offset = 0;
    for (u32 i = 0; i < numCurves; ++i) {
        {
            sead::BufferedSafeString str(buffer + offset, bufferSize - offset);
            offset += str.format("\n");
        }
        {
            sead::BufferedSafeString str(buffer + offset, bufferSize - offset);
            offset += str.format("%d %d\n", mCurves[i].mInfo.numUse, mCurves[i].mInfo.curveType);
        }
        for (u32 j = 0; j < mCurves[i].mInfo.numUse; j += 3) {
            sead::BufferedSafeString str(buffer + offset, bufferSize - offset);
            offset += str.format("%f %f %f\n", mCurveData[i].f[j], mCurveData[i].f[j + 1],
                                 mCurveData[i].f[j + 2]);
        }
    }

    param->setContentString(buffer, heap);
    delete[] buffer;
}

template void ParameterCurve<1>::writeToXML(sead::XmlElement* element, sead::Heap* heap) const;

// NON_MATCHING: only register allocation, stack frame layout and addressing of the parameter type
// name table differ; sead::XmlElement::getContentString() is also called out of line because the
// sead model only declares it, whereas the original inlines its body.
template <u32 N>
s32 ParameterCurve<N>::readFromXML(const sead::XmlElement& element, bool x) {
    const sead::XmlElement* param = element.getChild();
    while (param) {
        if (param->findAttributeValue(getAttributeNameString()) == getParameterName() &&
            param->findAttributeValue(getAttributeTypeString()) ==
                getParameterTypeName(getParameterType()))
            break;
        param = param->getNext();
    }

    if (!param)
        return 2;

    const ParameterType type = getParameterType();
    if (type < ParameterType::Curve1 || type > ParameterType::Curve4)
        return 0;

    sead::FixedSafeString<256> str;
    const sead::SafeString content = param->getContentString();
    auto it = content.tokenBegin(" \r\n\t");
    const auto end = content.tokenEnd(" \r\n\t");

    f32 curve_f[cUnitCurveParamNum];
    for (u32 i = 0; i < N; ++i) {
        if (it == end)
            return 1;
        do {
            it.getAndForward(&str);
        } while (str.isEmpty() && it != end);

        u32 numUse = sead::StringUtil::parseU32(str, sead::StringUtil::CardinalNumber::BaseAuto);
        if (numUse > cUnitCurveParamNum)
            numUse = cUnitCurveParamNum;

        if (it == end)
            return 1;
        do {
            it.getAndForward(&str);
        } while (str.isEmpty() && it != end);

        const u32 curveType =
            sead::StringUtil::parseU32(str, sead::StringUtil::CardinalNumber::BaseAuto);

        for (u32 j = 0; j < numUse; ++j) {
            if (it == end)
                return 1;
            do {
                it.getAndForward(&str);
            } while (str.isEmpty() && it != end);
            curve_f[j] = sead::StringUtil::parseF32(str);
        }

        mCurves[i].mInfo.curveType = u8(curveType);
        mCurves[i].mInfo.numUse = u8(numUse);
        mCurveData[i].numUse = numUse;
        mCurveData[i].curveType = curveType;
        if (numUse != 0)
            sead::MemUtil::copy(mCurveData[i].f, curve_f, numUse * sizeof(f32));
    }

    return 1;
}

template s32 ParameterCurve<1>::readFromXML(const sead::XmlElement& element, bool x);

ParameterBase* ParameterBase::createByTypeName(const sead::SafeString& name,
                                               const sead::SafeString& bufferSize) {
    if (name.isEqual(getParameterTypeName(ParameterType::Bool))) {
        return new Parameter<bool>;
    }
    if (name.isEqual(getParameterTypeName(ParameterType::F32))) {
        return new Parameter<f32>;
    }
    if (name.isEqual(getParameterTypeName(ParameterType::Int))) {
        return new Parameter<s32>;
    }
    if (name.isEqual(getParameterTypeName(ParameterType::U32))) {
        return new Parameter<u32>;
    }
    if (name.isEqual(getParameterTypeName(ParameterType::Vec2))) {
        return new Parameter<sead::Vector2f>;
    }
    if (name.isEqual(getParameterTypeName(ParameterType::Vec3))) {
        return new Parameter<sead::Vector3f>;
    }
    if (name.isEqual(getParameterTypeName(ParameterType::Vec4))) {
        return new Parameter<sead::Vector4f>;
    }
    if (name.isEqual(getParameterTypeName(ParameterType::Color))) {
        return new Parameter<sead::Color4f>;
    }
    if (name.isEqual(getParameterTypeName(ParameterType::Quat))) {
        return new Parameter<sead::Quatf>;
    }
    if (name.isEqual(getParameterTypeName(ParameterType::String32))) {
        return new Parameter<sead::FixedSafeString<32>>;
    }
    if (name.isEqual(getParameterTypeName(ParameterType::String64))) {
        return new Parameter<sead::FixedSafeString<64>>;
    }
    if (name.isEqual(getParameterTypeName(ParameterType::String256))) {
        return new Parameter<sead::FixedSafeString<256>>;
    }
    if (name.isEqual(getParameterTypeName(ParameterType::StringRef))) {
        return new Parameter<sead::SafeString>;
    }
    if (name.isEqual(getParameterTypeName(ParameterType::Curve1))) {
        return new ParameterCurve<1>;
    }
    if (name.isEqual(getParameterTypeName(ParameterType::Curve2))) {
        return new ParameterCurve<2>;
    }
    if (name.isEqual(getParameterTypeName(ParameterType::Curve3))) {
        return new ParameterCurve<3>;
    }
    if (name.isEqual(getParameterTypeName(ParameterType::Curve4))) {
        return new ParameterCurve<4>;
    }
    if (name.isEqual(getParameterTypeName(ParameterType::BufferInt))) {
        ParameterBuffer<s32>* buffer = new ParameterBuffer<s32>;
        u32 size =
            sead::StringUtil::parseS32(bufferSize, sead::StringUtil::CardinalNumber::BaseAuto);
        buffer->allocateBuffer(nullptr, size);
        return buffer;
    }
    if (name.isEqual(getParameterTypeName(ParameterType::BufferF32))) {
        ParameterBuffer<f32>* buffer = new ParameterBuffer<f32>;
        u32 size =
            sead::StringUtil::parseS32(bufferSize, sead::StringUtil::CardinalNumber::BaseAuto);
        buffer->allocateBuffer(nullptr, size);
        return buffer;
    }
    if (name.isEqual(getParameterTypeName(ParameterType::BufferU32))) {
        ParameterBuffer<u32>* buffer = new ParameterBuffer<u32>;
        u32 size =
            sead::StringUtil::parseS32(bufferSize, sead::StringUtil::CardinalNumber::BaseAuto);
        buffer->allocateBuffer(nullptr, size);
        return buffer;
    }
    if (name.isEqual(getParameterTypeName(ParameterType::BufferBinary))) {
        ParameterBuffer<u8>* buffer = new ParameterBuffer<u8>;
        u32 size =
            sead::StringUtil::parseS32(bufferSize, sead::StringUtil::CardinalNumber::BaseAuto);
        buffer->allocateBuffer(nullptr, (u32)sead::Mathf::ceil(size * 0.25f) * 4);
        return buffer;
    }
    return nullptr;
}

}  // namespace agl::utl
