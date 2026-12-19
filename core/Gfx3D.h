#ifndef GFX3D_H
#define GFX3D_H

#include <cmath>

// 簡易 3D 數學：世界座標 X 向右、Y 往桌子深處、Z 向上
struct Vec3 {
    float x, y, z;
    Vec3(float x_ = 0, float y_ = 0, float z_ = 0) : x(x_), y(y_), z(z_) {}
    Vec3 operator+(const Vec3& o) const { return Vec3(x + o.x, y + o.y, z + o.z); }
    Vec3 operator-(const Vec3& o) const { return Vec3(x - o.x, y - o.y, z - o.z); }
    Vec3 operator*(float s) const { return Vec3(x * s, y * s, z * s); }
};

inline float dot(const Vec3& a, const Vec3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline Vec3 cross(const Vec3& a, const Vec3& b) {
    return Vec3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
}
inline Vec3 normalize(const Vec3& v) {
    float l = std::sqrt(dot(v, v));
    return l > 1e-6f ? v * (1.0f / l) : v;
}
inline Vec3 lerp(const Vec3& a, const Vec3& b, float t) { return a + (b - a) * t; }

// 透視相機：把 3D 座標投影到螢幕
struct Camera {
    Vec3 eye, fwd, right, up;
    float focal = 900, cx = 640, cy = 360;

    void lookAt(const Vec3& e, const Vec3& target, float fovYDeg, float screenW, float screenH) {
        eye = e;
        fwd = normalize(target - e);
        right = normalize(cross(fwd, Vec3(0, 0, 1)));
        up = cross(right, fwd);
        cx = screenW / 2;
        cy = screenH / 2;
        focal = (screenH / 2) / std::tan(fovYDeg * 3.14159265f / 360.0f);
    }

    bool project(const Vec3& p, float& sx, float& sy, float* depth = nullptr) const {
        Vec3 d = p - eye;
        float z = dot(d, fwd);
        if (z < 0.1f) return false;
        sx = cx + focal * dot(d, right) / z;
        sy = cy - focal * dot(d, up) / z;
        if (depth) *depth = z;
        return true;
    }

    float depthOf(const Vec3& p) const { return dot(p - eye, fwd); }
};

#endif
