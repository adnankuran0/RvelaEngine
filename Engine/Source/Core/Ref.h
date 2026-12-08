#pragma once
#include <memory>

namespace rv { 

template<typename T>
class Ref {
public:
    Ref() = default;
    Ref(std::nullptr_t) : ptr(nullptr) {}
    Ref(std::shared_ptr<T> ptr) : ptr(std::move(ptr)) {}

    template<typename U>
    Ref(const Ref<U>& other) : ptr(other.GetShared()) {}

    template<typename U, typename = std::enable_if_t<std::is_base_of_v<U, T>>>
    explicit Ref(const Ref<U>& other)
        : ptr(std::dynamic_pointer_cast<T>(other.GetShared())) {
    }

    Ref(const Ref& other) = default;
    Ref& operator=(const Ref& other) = default;
    Ref(Ref&& other) noexcept = default;
    Ref& operator=(Ref&& other) noexcept = default;

    T* operator->() const noexcept { return ptr.get(); }
    T& operator*() const noexcept { return *ptr; }
    T* Get() const noexcept { return ptr.get(); }
    T* get() const noexcept { return ptr.get(); }
    void Reset() noexcept {
        ptr.reset();
    }
    std::shared_ptr<T> GetShared() const noexcept { return ptr; }

    explicit operator bool() const noexcept { return ptr != nullptr; }
    bool operator==(std::nullptr_t) const noexcept { return ptr == nullptr; }
    bool operator!=(std::nullptr_t) const noexcept { return ptr != nullptr; }
    bool operator==(const Ref& other) const noexcept { return ptr == other.ptr; }
    bool operator!=(const Ref& other) const noexcept { return ptr != other.ptr; }

    Ref& operator=(std::nullptr_t) noexcept {
        ptr.reset();
        return *this;
    }

private:
    std::shared_ptr<T> ptr;

    template<typename U>
    friend class WeakRef;
};

template<typename T>
class WeakRef {
public:
    WeakRef() = default;

    WeakRef(const Ref<T>& ref) : weakPtr(ref.ptr) {}

    template<typename U>
    WeakRef(const Ref<U>& ref) {
        weakPtr = std::dynamic_pointer_cast<T>(ref.GetShared());
    }

    WeakRef(const WeakRef& other) = default;
    WeakRef& operator=(const WeakRef& other) = default;
    WeakRef(WeakRef&& other) noexcept = default;
    WeakRef& operator=(WeakRef&& other) noexcept = default;

    Ref<T> Lock() const noexcept {
        return Ref<T>(weakPtr.lock());
    }

    explicit operator bool() const noexcept {
        return !weakPtr.expired();
    }

    bool Expired() const {
        return weakPtr.expired();
    }

    long UseCount() const {
        return weakPtr.use_count();
    }

    
private:
    std::weak_ptr<T> weakPtr;
};

// Helper
template<typename T, typename... Args>
Ref<T> CreateRef(Args&&... args) {
    return Ref<T>(std::make_shared<T>(std::forward<Args>(args)...));
}

template<typename T, typename U>
Ref<T> DynamicCast(const Ref<U>& other) {
    return Ref<T>(std::dynamic_pointer_cast<T>(other.GetShared()));
}


}
