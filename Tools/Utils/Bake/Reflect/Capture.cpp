#include "Reflect/Capture.hpp"
#include <algorithm>
#include <cmath>

#include "Common/Image.hpp"
#include <PipCore/Platforms/Desktop/Runtime.hpp>

namespace pip3D
{
    namespace Reflect
    {
        namespace
        {
            const Vector3 kAxis[6] = {Vector3(1, 0, 0), Vector3(-1, 0, 0), Vector3(0, 1, 0),
                                      Vector3(0, -1, 0), Vector3(0, 0, 1), Vector3(0, 0, -1)};
            const Vector3 kUp[6] = {Vector3(0, 1, 0), Vector3(0, 1, 0), Vector3(0, 0, 1),
                                    Vector3(0, 0, 1), Vector3(0, 1, 0), Vector3(0, 1, 0)};

            Vector3 bent(const Vector3 &c, float power) { return Vector3(std::pow(c.x, power), std::pow(c.y, power), std::pow(c.z, power)); }
        }

        bool captureCube(Renderer &r, const Config &cfg, const Vector3 &pos, uint32_t size, std::vector<uint16_t> &out)
        {
            if (!cfg.renderFrame || size < 4)
                return false;
            auto &rt = pipcore::desktop::Runtime::instance();
            const uint32_t W = rt.width(), H = rt.height();
            if (W < H || H < 64)
            {
                Bake::complain("the %ux%u screen is too small for a 90 degree face", W, H);
                return false;
            }

            Camera &cam = r.getCamera();
            const Vector3 savedPos = cam.eye, savedTarget = cam.target, savedUp = cam.up;
            const float savedFov = cam.fovY, savedNear = cam.zNear, savedFar = cam.zFar;

            out.assign(static_cast<size_t>(6) * size * size, 0);
            const float scale = 0.5f * static_cast<float>(H);
            const float cx = 0.5f * static_cast<float>(W), cy = 0.5f * static_cast<float>(H);
            std::vector<Vector3> src(static_cast<size_t>(W) * H);

            for (int f = 0; f < 6; ++f)
            {
                cam.setPose(pos, pos + kAxis[f], kUp[f]);
                cam.setFrustum(90.0f, cfg.zNear, savedFar);
                r.updateCameraView();
                cfg.renderFrame(r);

                const std::vector<uint16_t> &fb = rt.frame565();
                for (size_t i = 0; i < src.size(); ++i)
                {
                    const uint16_t c = static_cast<uint16_t>((fb[i] << 8) | (fb[i] >> 8));
                    src[i] = bent(Vector3(static_cast<float>(c >> 11) / 31.0f, static_cast<float>(c >> 5 & 63u) / 63.0f, static_cast<float>(c & 31u) / 31.0f), 2.2f);
                }

                const Vector3 fwd = cam.forward(), right = cam.right();
                const Vector3 up = right.cross(fwd);

                auto toSrc = [&](float s, float t, float &sx, float &sy) {
                    const Vector3 d = cubeDirection(f, s, t);
                    const float k = 1.0f / d.dot(fwd);
                    sx = cx + scale * d.dot(right) * k;
                    sy = cy - scale * d.dot(up) * k;
                };

                uint16_t *dst = out.data() + static_cast<size_t>(f) * size * size;
                const float inv = 1.0f / static_cast<float>(size);
                for (uint32_t j = 0; j < size; ++j)
                {
                    for (uint32_t i = 0; i < size; ++i)
                    {
                        float ax, ay, bx, by, ccx, ccy, dx, dy;
                        toSrc(static_cast<float>(i) * inv, static_cast<float>(j) * inv, ax, ay);
                        toSrc(static_cast<float>(i + 1) * inv, static_cast<float>(j) * inv, bx, by);
                        toSrc(static_cast<float>(i) * inv, static_cast<float>(j + 1) * inv, ccx, ccy);
                        toSrc(static_cast<float>(i + 1) * inv, static_cast<float>(j + 1) * inv, dx, dy);
                        const float x0 = std::fmax(0.0f, std::fmin(std::fmin(ax, bx), std::fmin(ccx, dx)));
                        const float x1 = std::fmin(static_cast<float>(W), std::fmax(std::fmax(ax, bx), std::fmax(ccx, dx)));
                        const float y0 = std::fmax(0.0f, std::fmin(std::fmin(ay, by), std::fmin(ccy, dy)));
                        const float y1 = std::fmin(static_cast<float>(H), std::fmax(std::fmax(ay, by), std::fmax(ccy, dy)));

                        Vector3 sum;
                        float weight = 0.0f;
                        for (int y = static_cast<int>(y0); y < static_cast<int>(std::ceil(y1)); ++y)
                        {
                            const float wy = std::fmin(static_cast<float>(y + 1), y1) - std::fmax(static_cast<float>(y), y0);
                            if (wy <= 0.0f)
                                continue;
                            for (int x = static_cast<int>(x0); x < static_cast<int>(std::ceil(x1)); ++x)
                            {
                                const float wx = std::fmin(static_cast<float>(x + 1), x1) - std::fmax(static_cast<float>(x), x0);
                                if (wx <= 0.0f)
                                    continue;
                                const Vector3 &p = src[static_cast<size_t>(y) * W + static_cast<size_t>(x)];
                                const float w = wx * wy;
                                sum += p * w;
                                weight += w;
                            }
                        }
                        if (weight <= 0.0f)
                        {
                            const int px = std::min(std::max(static_cast<int>(0.5f * (x0 + x1)), 0), static_cast<int>(W) - 1);
                            const int py = std::min(std::max(static_cast<int>(0.5f * (y0 + y1)), 0), static_cast<int>(H) - 1);
                            sum = src[static_cast<size_t>(py) * W + static_cast<size_t>(px)];
                            weight = 1.0f;
                        }
                        dst[static_cast<size_t>(j) * size + i] = Bake::dither565(bent(sum * (1.0f / weight), 1.0f / 2.2f), i, j);
                    }
                }
            }

            cam.setPose(savedPos, savedTarget, savedUp);
            cam.setFrustum(savedFov, savedNear, savedFar);
            r.updateCameraView();
            return true;
        }
    }
}
