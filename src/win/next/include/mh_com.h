#pragma once

// Minimal COM reference wrapper. No exceptions, no runtime type machinery.
template <class T>
class ComRef {
public:
    ComRef() noexcept = default;
    explicit ComRef(T* pointer) noexcept : pointer_(pointer) {}
    ~ComRef() { reset(); }

    ComRef(const ComRef&) = delete;
    ComRef& operator=(const ComRef&) = delete;

    ComRef(ComRef&& other) noexcept : pointer_(other.pointer_) { other.pointer_ = nullptr; }
    ComRef& operator=(ComRef&& other) noexcept {
        if (this != &other) {
            reset();
            pointer_ = other.pointer_;
            other.pointer_ = nullptr;
        }
        return *this;
    }

    void reset(T* pointer = nullptr) noexcept {
        if (pointer_)
            pointer_->Release();
        pointer_ = pointer;
    }

    T* get() const noexcept { return pointer_; }
    T* operator->() const noexcept { return pointer_; }
    explicit operator bool() const noexcept { return pointer_ != nullptr; }
    T** address() noexcept {
        reset();
        return &pointer_;
    }

private:
    T* pointer_ = nullptr;
};
