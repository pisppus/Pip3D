#pragma once

#include <cstddef>
#include <cstdint>
#include <type_traits>

#include "Core/Mem.hpp"
#include "Core/Platform.hpp"

namespace pip3D::detail
{
    template <typename T>
    class List
    {
        static_assert(std::is_trivially_copyable_v<T>, "List holds plain values");

    public:
        List() noexcept = default;
        ~List() { memFree(data_); }
        List(const List &) = delete;
        List &operator=(const List &) = delete;

        bool reserve(size_t n) noexcept
        {
            if (n <= cap_)
                return true;
            T *grown = static_cast<T *>(memAlloc(n * sizeof(T), alignof(T) < 4 ? 4 : alignof(T)));
            if (!grown)
            {
                memSqueeze();
                return false;
            }
            if (size_)
                __builtin_memcpy(grown, data_, size_ * sizeof(T));
            memFree(data_);
            data_ = grown;
            cap_ = n;
            return true;
        }

        PIP3D_FORCE_INLINE bool push_back(const T &v) noexcept
        {
            if (unlikely(size_ == cap_) && !reserve(cap_ ? cap_ * 2 : 16))
                return false;
            data_[size_++] = v;
            return true;
        }

        bool resize(size_t n) noexcept
        {
            if (n > cap_ && !reserve(n))
                return false;
            size_ = n;
            return true;
        }

        void erase(size_t i) noexcept
        {
            if (i >= size_)
                return;
            --size_;
            for (size_t k = i; k < size_; ++k)
                data_[k] = data_[k + 1];
        }

        void clear() noexcept { size_ = 0; }
        size_t size() const noexcept { return size_; }
        bool empty() const noexcept { return size_ == 0; }
        T *data() noexcept { return data_; }
        const T *data() const noexcept { return data_; }
        T &operator[](size_t i) noexcept { return data_[i]; }
        const T &operator[](size_t i) const noexcept { return data_[i]; }
        T *begin() noexcept { return data_; }
        T *end() noexcept { return data_ + size_; }
        const T *begin() const noexcept { return data_; }
        const T *end() const noexcept { return data_ + size_; }

    private:
        T *data_ = nullptr;
        size_t size_ = 0, cap_ = 0;
    };
}
