# AW-Remap — ANIMAL WELL（动物井）改键 + 传送 + 地图标记 mod

[English](README.md)

一个放进游戏文件夹就能用的小 mod：一个 `xinput9_1_0.dll` 加一个配置文件。
不需要注入器、不需要后台程序，也不改动游戏本体文件。

动物井本身不支持改键，这个 mod 补上了这个功能（键盘、鼠标都行，含侧键），
另外加了几种传送方式，省掉来回跑图。

## 功能

- **改键**：按「动作」配置，例如 `跳 = K`，一个动作可绑多个键。
  游戏没写在键位图上的备用键也一并处理，不会出现一个键触发两个动作。
- **按键提示同步**：游戏里弹出的按键图标会显示成你的键（用手柄时不受影响，手柄照常可用）。
- **自定义传送点**：`Shift+F1~F4` 记录当前位置，`F1~F4` 随时传回来；每个存档独立保存，并在地图上用菱形印章标出。
- **地图传送（F5）**：开着地图时光标对准印章（或任意位置）按 F5，关掉地图就到了；
  不开地图时按 F5 传到最新放的印章。只能传到已探索过的地方，落地时自动避开墙。
- **收集品标记（F6，可选，⚠️ 剧透）**：在地图上标出还没拿到的东西，按 F6 显示 / 隐藏。
  直接读取当前正在玩的存档，换存档自动对应。

所有按键都可以在 `keymap.ini` 里改。

## 下载与安装

1. 下载 **[xinput9_1_0.dll](https://github.com/IrisVess/animal-well-remap/raw/main/dist/xinput9_1_0.dll)**
   和 **[keymap.ini](https://github.com/IrisVess/animal-well-remap/raw/main/dist/keymap.ini)**。
2. Steam 里右键 ANIMAL WELL → 管理 → 浏览本地文件。
3. 把两个文件放到 `Animal Well.exe` 旁边。
4. 用记事本编辑 `keymap.ini`，保存后启动游戏。

卸载：删掉 `xinput9_1_0.dll` 即可。

运行一次游戏后，同目录会生成 `awremap.log`，里面写明了每项功能是否启用成功。

### 配置示例

```ini
跳 = SPACE
互动 = MOUSE2
使用物品 = MOUSE1
物品栏 = I, C
地图 = TAB
上一个物品 = MOUSE4
下一个物品 = MOUSE5
```

### 收集品标记图标

| 图标 | 含义 |
|---|---|
| 金色宝箱 | 彩蛋 |
| 橙色菱形 | 装备 / 道具 |
| 粉色爱心 | 兔子 |
| 绿色骷髅 | 动物头 |
| 棕色螺旋 | 松鼠 |
| 青色火焰 | 蜡烛 |
| 灰色网格 | 隐藏通道 |

## 这个 DLL 安全吗？

这类 DLL mod 需要加载进游戏进程，偶尔会被杀毒软件误报。完整源码在 [`src/remap.c`](src/remap.c)，
而且构建可复现：自己编译出来的文件和这里提供的逐字节一致。

```
dist/xinput9_1_0.dll 的 SHA-256：
c363e0d688b27d3ad5ce9fb6cb7f93969d7355515e5b69e2dddba313cd2e086e
```

## 构建

不需要 Windows SDK，也不链接 C 运行库，只需要 LLVM：

```sh
./build.sh        # 需要 clang、lld-link、llvm-dlltool；输出 out/xinput9_1_0.dll
```

## 工作原理（简述）

- 游戏每帧通过 `GetKeyboardState` 读一次键盘；mod 替换这个导入函数，在游戏读到之前按配置改写按键表。
- 手柄相关的 XInput 调用原样转发给系统的 `xinput9_1_0.dll`。
- 按键提示、地图绘制、传送检查等处通过特征码在内存中定位后挂钩；找不到时只关闭对应功能，日志里会说明。
- 传送走的是游戏自己的传送流程：在游戏检查「是否传送」的位置插入一小段跳板代码，写入目标后交给原代码处理。

在当前 Steam 版（Windows）上测试通过。仅供单人游玩，请勿用于速通成绩或排行榜。

## 致谢

- 游戏数据结构、部分特征码和收集品对照表参考了 [Dregu/MAXWELL](https://github.com/Dregu/maxwell)
  （MIT 许可证，见 `THIRD_PARTY_MAXWELL_LICENSE.txt`）。
- 存档格式参考了 [apocalyptech/animalwellsave](https://github.com/apocalyptech/animalwellsave)。
- ANIMAL WELL 由 Billy Basso / Shared Memory 开发，Bigmode 发行。本项目为非官方玩家 mod。

## 许可证

[MIT](LICENSE)
