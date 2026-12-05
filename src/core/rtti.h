#pragma once

#include <cstdint>
#include <string>
#include <unordered_map>

class BinaryArchive;
class Serializable;

struct RuntimeClass {
    const char* class_name;
    uint16_t schema;
    Serializable* (*create_fn)();
    const RuntimeClass* base_class;

    Serializable* CreateObject() const {
        return this->create_fn ? this->create_fn() : nullptr;
    }

    bool IsDerivedFrom(const RuntimeClass* base) const {
        const RuntimeClass* cur = this;
        while (cur != nullptr) {
            if (cur == base) {
                return true;
            }
            cur = cur->base_class;
        }
        return false;
    }

    static std::unordered_map<std::string, const RuntimeClass*>& Registry() {
        static std::unordered_map<std::string, const RuntimeClass*> reg;
        return reg;
    }

    static void Register(const RuntimeClass* cls) {
        if (cls != nullptr && cls->class_name != nullptr) {
            Registry()[cls->class_name] = cls;
        }
    }

    static const RuntimeClass* FindByName(const char* name) {
        auto& reg = Registry();
        auto it = reg.find(name);
        return (it != reg.end()) ? it->second : nullptr;
    }
};

struct RuntimeClassRegistrar {
    explicit RuntimeClassRegistrar(const RuntimeClass* cls) {
        RuntimeClass::Register(cls);
    }
};

class Serializable {
public:
    virtual ~Serializable() = default;

    virtual const RuntimeClass* GetRuntimeClass() const {
        return &classSerializable;
    }

    virtual void Serialize(BinaryArchive& ar) {
        (void)ar;
    }

    inline static const RuntimeClass classSerializable = {
        "Serializable", 0xFFFF, nullptr, nullptr
    };
};

#define SERIAL_CLASS(class_name) (&class_name::class##class_name)

#define DECLARE_SERIALIZABLE(class_name) \
public: \
    static const RuntimeClass class##class_name; \
    static Serializable* CreateObject(); \
    const RuntimeClass* GetRuntimeClass() const override; \
    friend BinaryArchive& operator>>(BinaryArchive& ar, class_name*& pOb)

#define IMPLEMENT_SERIALIZABLE(class_name, base_class_name, schema_num) \
    Serializable* class_name::CreateObject() { return new class_name(); } \
    const RuntimeClass class_name::class##class_name = { \
        #class_name, static_cast<uint16_t>(schema_num), &class_name::CreateObject, &base_class_name::class##base_class_name \
    }; \
    static const RuntimeClassRegistrar _reg_##class_name(&class_name::class##class_name); \
    const RuntimeClass* class_name::GetRuntimeClass() const { return &class_name::class##class_name; } \
    BinaryArchive& operator>>(BinaryArchive& ar, class_name*& pOb) { \
        pOb = static_cast<class_name*>(ar.ReadObject(&class_name::class##class_name)); \
        return ar; \
    }
