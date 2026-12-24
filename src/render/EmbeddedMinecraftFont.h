#pragma once
#include <cstdint>
#include <vector>

namespace EmbeddedMinecraftFont {
    inline constexpr const char* kUnifontDisplayName = "GNU Unifont";
    inline constexpr const char* kMojangDisplayName  = "Mojang-Regular";

    // 返回解压后的 gnu-unifont-16px-square.ttf 字节数据（仅首次调用时解压并缓存于进程内存中）
    const std::vector<uint8_t>& GetUnifontData();

    // 返回解压后的 Mojang-Regular.ttf 字节数据（仅首次调用时解压并缓存于进程内存中）
    const std::vector<uint8_t>& GetMojangData();
} // namespace EmbeddedMinecraftFont
