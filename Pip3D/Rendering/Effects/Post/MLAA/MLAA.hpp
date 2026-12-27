#pragma once

namespace pip3D
{
    class Renderer;
    namespace detail
    {
        struct AaScratch;
    }

    class Antialias
    {
    public:
        Antialias() = default;
        ~Antialias();
        Antialias(const Antialias &) = delete;
        Antialias &operator=(const Antialias &) = delete;

        void setEnabled(bool on) noexcept;
        bool isEnabled() const noexcept { return mem_ != nullptr; }

        void setStrength(float strength) noexcept;
        float getStrength() const noexcept { return strength_; }

    private:
        friend class Renderer;

        detail::AaScratch *mem_ = nullptr;
        float strength_ = 0.6f;
        int level_ = 6;
    };
}
