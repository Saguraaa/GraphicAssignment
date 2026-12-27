# 沧海校区漫游 · Canghai Campus

用 C++17 和 OpenGL 漫游深圳大学沧海校区。建筑、步道和植被采用网格与 PBR 材质，校园雕塑和高达采用实拍重建的 3D Gaussian Splatting。你可以在同一个场景里改变太阳方向、切换昼夜，观察网格和高斯展品的投影与间接光。

## 获取项目

请先安装 Git 和 Git LFS。在 PowerShell 中执行以下命令，建议使用英文路径。

```powershell
git lfs install
git clone https://github.com/Saguraaa/GraphicAssignment.git
cd GraphicAssignment
git lfs pull
```

场景素材展开后约 1.33 GiB。为本地 LFS 缓存、工作目录和构建输出合计预留约 5 GiB。若模型文件只有一百多字节，请在克隆目录重新执行 `git lfs pull`，再运行 CMake。

## 在 Windows x64 上构建

使用 CMake 3.20 或更高版本和支持 C++17 的 MinGW-w64。先确认 `cmake`、`gcc`、`g++`、`mingw32-make` 已加入 PATH。项目已包含 GLFW、GLAD、GLM、cgltf 和 stb_image，运行时无需安装 Blender、CUDA 或训练框架。

```powershell
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel 6
.\build\Campus.exe
```

默认启用 OpenGL 4.3 全局光照。若显卡无法创建该上下文，程序会尝试 OpenGL 3.3 兼容光照。也可以运行 `.\build\Campus.exe --gl33` 手动启用兼容模式。若提示缺少 `VCRUNTIME140.dll`，请安装 x64 版 Microsoft Visual C++ 运行库。

用 `cmake --install build --prefix dist` 导出运行目录。移动程序时保留同级的 `glfw3.dll`、`assets/` 和 `shaders/`。

## 操作

出生点正前方是雕塑，转身沿中央步道走向第二广场即可找到高达。靠近展品或长椅时，画面下方会出现 **F** 提示。

| 操作 | 输入 |
| --- | --- |
| 行走、观察 | W / A / S / D 移动，鼠标转动视角 |
| 跳跃、下蹲 | 空格跳跃，按住 C 蹲下 |
| 检视展品、坐下或返回 | 按 F 进入或退出，检视时移动鼠标旋转展品 |
| 第一、第三人称切换 | V |
| 时间流逝、暂停 | T |
| 调整太阳方位和高度 | J / L 调整方位，I / K 调整高度 |
| 设置 | Esc 打开或返回。用鼠标选择时间、光照、展品材质和渲染选项 |

## 工程结构

| 路径 | 内容 |
| --- | --- |
| [src/main.cpp](src/main.cpp) | 创建窗口、初始化资源、绑定输入并执行主循环 |
| [src/app/](src/app/) | 键鼠交互、昼夜参数和设置菜单 |
| [src/assets/](src/assets/) | 资源管理器、GLB 和 PLY 解析、PBR 贴图与 GPU 上传 |
| [src/scene/](src/scene/) | 校园资源清单、场景树、角色、相机与碰撞 |
| [src/render/](src/render/) | 网格与高斯绘制、阴影、光线求交和全局光照 |
| [shaders/](shaders/) | `raster/` 光栅化，`gi/` 间接光计算，`common/` 共享光照函数 |
| [assets/](assets/) | `meshes/` 模型、`textures/` 贴图、`gaussians/` 高斯展品 |
| [blender/](blender/) | 可编辑的建筑主体、外梯和校园装配工程 |
| [third_party/](third_party/) | 编译依赖、运行库和[第三方声明](third_party/NOTICE.txt) |

修改布局可从 [Scene.cpp](src/scene/Scene.cpp) 的 `buildCampus` 开始。新增模型先在 [CampusAssets.cpp](src/scene/CampusAssets.cpp) 的 `preloadCampus` 中登记，再通过资源管理器取引用并装配实例。修改素材或着色器后，重新执行构建命令即可同步到运行目录。

素材来源、贴图通道和展品文件说明见 [ASSETS.md](ASSETS.md)。
