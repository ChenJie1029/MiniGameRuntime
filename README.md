# Pose Catch · 用右手腕接金币

移动右手腕，控制屏幕底部的柴犬接住掉落的金币。接住一枚加 1 分，漏掉一枚扣 1 条命。开局有 3 条命，用完后按 `R` 再玩一局。也可以全程用键盘玩。

游戏基于自制的 MiniGameRuntime v2。C++20、SDL2 和 OpenGL 3.3 Core 负责游戏与渲染，Python 和 MMPose 在另一个进程中识别右手腕。两个进程通过本机 UDP 传递手腕数据。

## 先用键盘试玩

1. 在 Windows x64 上准备支持 C++20 的 Visual Studio、桌面 C++ 工作负载、CMake 工具、Git，以及支持 OpenGL 3.3 Core 的显卡驱动。初次配置需要联网获取 SDL2 和 GLAD，生成 GLAD 代码需要 Python 3 和 Jinja2。
2. 在 Visual Studio 中打开包含 `CMakePresets.json` 的仓库根目录，选择 `x64 Debug`，等待 CMake 配置完成。
3. 选择 `MiniGameRuntime.exe` 为启动目标，生成并运行。保留 `MiniGameRuntime/assets/` 中的 `player.png` 和 `coin.png`。
4. 单击游戏窗口，按一次 `T`，等标题栏显示 `Keyboard` 后用 `A` 和 `D` 左右移动。键盘玩法无需摄像头或姿态模型。

也可以在能找到 CMake 和 Ninja 的 Visual Studio x64 开发人员命令提示符中进入仓库根目录，依次执行以下命令。

```bat
cmake --preset x64-debug
cmake --build out/build/x64-debug --target MiniGameRuntime
.\out\build\x64-debug\bin\MiniGameRuntime.exe
```

## 用摄像头玩

需要摄像头和能运行 RTMPose-S 的 MMPose 环境。发送脚本使用 PyTorch、OpenCV、Pillow 和 Tkinter。模型权重需另行准备。

1. 在 PyCharm 中选择已配置好的 MMPose 解释器，把运行脚本设为仓库内的 [tools/send_wrist.py](tools/send_wrist.py)。
2. 将工作目录设为包含以下两个相对路径的 MMPose 项目根目录。请保留原有的 `configs/` 目录结构，模型配置还会引用 `configs/_base_/default_runtime.py`。

   ```text
   configs/body_2d_keypoint/rtmpose/coco/rtmpose-s_8xb256-420e_coco-256x192.py
   checkpoints/rtmpose-s_simcc-coco_pt-aic-coco_420e-256x192-8edcf0d7_20230127.pth
   ```

3. 运行脚本，确认镜像预览中右手腕附近出现绿点。启动游戏，或按 `T` 切回 `Live Pose`。游戏默认使用手腕输入。
4. 将绿点移到左侧或右侧，离中间区域越远，角色移动越快。回到两条黄线之间就会停下。

脚本只向本机 `127.0.0.1:5005` 发送经过时间（毫秒）、归一化的手腕横坐标和有效标记，例如 `2000,0.75,1`。预览的 `RAW` 显示原始输入。游戏对连续有效的移动数据进行平滑，回到停止区时直接采用新坐标。收到无效标记或至少 300 毫秒没有收到可解析的数据时，姿态模式下的角色会停下。

## 操作

按键由游戏窗口接收。若标题栏显示 `No Focus`，先单击游戏画面。

| 操作 | 功能 |
| --- | --- |
| `T` | 切换手腕和键盘输入 |
| `A` / `D` | 键盘模式下向左或向右移动 |
| `P` | 暂停或继续 |
| `R` | 重新开始，分数归零并恢复 3 条命 |
| `F5` / `F9` | 保存或读取进度 |
| `Esc` | 退出游戏 |

存档位于程序工作目录中的 `scene_save.json`。读档会恢复玩家横向位置、分数和剩余生命。未结束的对局会重新生成金币。

## 排查输入问题

- 在 `Live Pose` 模式下，若误按了调试键 `X` 禁用姿态控制，再按一次即可恢复。误按 `Delete` 删除了角色时，按 `R` 重开。
- 方向键用于调试镜头。若镜头偏移，按 `R` 可以重开并让镜头归位。
- 游戏本身会监听 UDP 端口。运行游戏时请关闭旧测试接收器 `tools/pose_udp_receiver.py`。使用摄像头时也请关闭旧的 CSV 发送脚本 `tools/pose_udp_sender.py`，避免两路输入混在一起。

## 代码入口

- [main.cpp](MiniGameRuntime/src/main.cpp) 负责接收 UDP 数据、选择输入模式、更新游戏和绘制画面。
- [PoseInput.cpp](MiniGameRuntime/src/Input/PoseInput.cpp) 负责解析姿态数据、平滑坐标和计算移动方向。
- [Scene.cpp](MiniGameRuntime/src/Core/Scene.cpp) 负责创建角色、刷新金币、重置场景和存读档。
- [World.cpp](MiniGameRuntime/src/Core/World.cpp) 管理实体和组件。[移动系统](MiniGameRuntime/src/Systems/MovementSystem.cpp) 更新位置，[碰撞系统](MiniGameRuntime/src/Systems/CollisionSystem.cpp) 判断碰撞盒是否重叠。

## 早期开发记录

- [阶段 4 验收记录](MiniGameRuntime/docs/Stage4_Test_Report.md)
- [阶段 5 渲染总结](MiniGameRuntime/docs/Stage5_Rendering_Summary.md)
