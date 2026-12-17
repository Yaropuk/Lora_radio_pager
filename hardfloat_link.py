Import("env")

# build_flags применяются к объектным файлам, но PlatformIO не переносит
# параметры FPU в команду линковки автоматически.
env.Append(
    LINKFLAGS=[
        "-mcpu=cortex-m33",
        "-mthumb",
        "-mfpu=fpv5-sp-d16",
        "-mfloat-abi=hard",
    ]
)
