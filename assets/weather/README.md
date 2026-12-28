# 风向 / 风级图集

[`wind-atlas.png`](wind-atlas.png) 是项目自绘的透明底 PNG，由 [`tools/generate_wind_atlas.cpp`](../../tools/generate_wind_atlas.cpp) 生成，不依赖 `n_nine.png`、外部字体或图片服务。

- 图像尺寸 **1824 × 1824**，**19 行 × 19 列**，每格 **96 × 96** 像素。
- 列（从 0 开始）：风级 **0–17**；第 **18** 列为未知风级 `—`。
- 行（从 0 开始）：`n nne ne ene e ese se sse s ssw sw wsw w wnw nw nnw`；第 **16** 行 `none`（无固定方向，实线圆环），第 **17** 行 `vrb`（方向多变，虚线圆环），第 **18** 行为未知方向（暗色圆环）。这三行均不绘制方向箭头。
- 每格圆环中心严格为 **(48, 48)**；箭头向风的来向，每相邻风向顺时针旋转 **22.5°**，数字保持正立。四周仅保留防裁切的紧凑透明留白。
- 单位数使用较大的字形，两位数缩小并整体居中；圆环灰蓝色、数字浅白色，适配面板深色背景。
- `2-3` 等范围显示上限 `3`，完整原始范围保留在悬浮提示中。无效或超出 0–17 的等级显示 `—`，不伪造为 0 或 17；方向和等级分别处理缺失状态。

## 重新生成

在已配置 Qt/CMake/Ninja/MSVC 的 Windows 开发终端，或具备 Qt 的 Linux 开发环境中，从仓库根目录执行：

```bash
cmake -S tools -B build/wind-artwork -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/wind-artwork
```

Windows（需 Qt DLL 在当前终端的 PATH 中）：

```powershell
./build/wind-artwork/aiomon-generate-wind-atlas.exe assets/weather/wind-atlas.png
```

Linux：

```bash
./build/wind-artwork/aiomon-generate-wind-atlas assets/weather/wind-atlas.png
```

Qt 不在默认搜索路径时，配置命令添加 `-DCMAKE_PREFIX_PATH=<Qt SDK 路径>`。完整 GUI 工程配置后，也可用 `cmake --build build/<预设> --target aiomon-generate-wind-atlas` 构建此可选工具（产物位于构建目录的 `tools/` 下）。

应用直接使用提交的 PNG，无须在运行时生成。修改图集格式时须同步 [`src/core/wind_icon.h`](../../src/core/wind_icon.h)、[`qml/WindIcon.qml`](../../qml/WindIcon.qml) 和对应测试。组件通过源图裁切显示实况、三日预报及小时预报的小图标。
