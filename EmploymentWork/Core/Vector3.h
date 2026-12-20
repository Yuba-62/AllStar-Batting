#pragma once

struct Vector3
{
    float x = 0.0f;

    float y = 0.0f;

    // DirectXではカメラ前方をプラスZとして扱う構成がよく使われ
    float z = 0.0f;
};

inline Vector3 operator+(const Vector3& left, const Vector3& right)
{
    return { left.x + right.x, left.y + right.y, left.z + right.z };
}

inline Vector3 operator-(const Vector3& left, const Vector3& right)
{
    return { left.x - right.x, left.y - right.y, left.z - right.z };
}

inline Vector3 operator*(const Vector3& value, float scale)
{
    return { value.x * scale, value.y * scale, value.z * scale };
}

inline Vector3 operator*(float scale, const Vector3& value)
{
    return value * scale;
}

inline Vector3 operator/(const Vector3& value, float scale)
{
    return { value.x / scale, value.y / scale, value.z / scale };
}

inline Vector3& operator+=(Vector3& left, const Vector3& right)
{
    left.x += right.x;
    left.y += right.y;
    left.z += right.z;
    return left;
}

inline Vector3& operator-=(Vector3& left, const Vector3& right)
{
    left.x -= right.x;
    left.y -= right.y;
    left.z -= right.z;
    return left;
}

inline Vector3& operator*=(Vector3& value, float scale)
{
    value.x *= scale;
    value.y *= scale;
    value.z *= scale;
    return value;
}

inline float Dot(const Vector3& left, const Vector3& right)
{
    return left.x * right.x + left.y * right.y + left.z * right.z;
}

// 2つのVector3の外積を返す。マグヌス力の「回転軸×速度」を計算するために使う
inline Vector3 Cross(const Vector3& left, const Vector3& right)
{
    return {
        left.y * right.z - left.z * right.y,
        left.z * right.x - left.x * right.z,
        left.x * right.y - left.y * right.x,
    };
}

inline float LengthSquared(const Vector3& value)
{
    return Dot(value, value);
}


