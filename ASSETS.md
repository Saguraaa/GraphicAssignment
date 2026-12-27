# 场景素材与来源

## 校园与展品

| 目录 | 使用方式 |
| --- | --- |
| `assets/meshes/buildings/` | 三栋校园建筑共用 16 种楼层、屋顶和立柱构件。C++ 在装配时补齐窗框、玻璃、灯具和遮阳片 |
| `assets/meshes/environment/` | 外梯、长椅、楼名、草坪和植被，合计 12 个 GLB |
| `assets/textures/` | 材质按名称分目录。墙面、地面、木材和草地采用项目自制贴图，`settings.png` 是菜单字形图集 |
| `assets/gaussians/statue/` | 校园雕塑，共 273,755 个高斯。`proxy.bin` 为辅助投影网格 |
| `assets/gaussians/exhibit/` | 第二广场的高达，共 449,145 个高斯 |

两件展品均由实拍环绕视频重建。每个目录中的 `pbr.ply` 存储可重光照的几何和材质，`sh3.ply` 存储三阶球谐颜色，`transform.txt` 是从重建坐标到展品局部坐标的 4 × 4 配准矩阵。更换展品时请成对更新 PLY，核对配准、交互中心和碰撞范围。

可编辑源文件保存在源码仓库的 `blender/` 中。`buildings.blend` 保存建筑主体，`outdoor_stairs.blend` 保留外梯踏步阵列和镜像，`campus.blend` 用于检查整体布局和高斯中心。请保持该目录与 `assets/` 同级。修改源模型后，需将相应构件导出为 GLB 并保留材质槽名、UV 和局部原点，程序才会使用新模型。

项目使用 Blender 和 AI 辅助制作大部分建筑主体及外梯。台座、步道、天桥、树池和角色等网格由程序按场景尺寸装配。实拍展品经过 COLMAP、LichtFeld Studio 和 R3DG 处理，AI 辅助了掩码、离线训练与渲染实现。

## 外部材质与模型

以下资源采用 [CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/)。站点说明见 [ambientCG](https://docs.ambientcg.com/license/) 和 [Poly Haven](https://polyhaven.com/license)。下表列出项目使用的原件。每张图片的原名、尺寸、来源页和 SHA-256 存放在 [CC0-maps.json](assets/CC0-maps.json)。文件仅按材质槽改名，39 张图片的字节与下载原件一致。

| 原作者与作品 | 取用内容 | 程序中的位置与处理 |
| --- | --- | --- |
| Lennart Demes，ambientCG [Facade 023 A](https://ambientcg.com/view?id=Facade023A) | 4K JPG 基色、OpenGL 法线、粗糙度、金属度、AO | Glass_Facade，按窗格选取 UV。玻璃按有光泽的不透明面计算反射，不模拟折射 |
| Lennart Demes，ambientCG [Metal 012](https://ambientcg.com/view?id=Metal012) | 2K JPG 基色、OpenGL 法线、粗糙度、金属度 | Frame_Steel，窗框、栏杆、灯身、台座和长椅支脚。通过材质因子调色 |
| Lennart Demes，ambientCG [Metal 057 A](https://ambientcg.com/view?id=Metal057A) | 2K JPG 铜材质四通道 | Trim_Copper，入口门框、格栅、扶手和遮阳立片 |
| Rico Cilliers，Rob Tuytel 指导，[Jacaranda Tree](https://polyhaven.com/a/jacaranda_tree) | Blender 源模型及 2K 树干、树枝、叶片贴图 | jacaranda_walk.glb 与 jacaranda_grove.glb，原模型 LOD1 裁减小枝并简化网格，按完整叶簇抽取并调整大小，保留 UV。18 株近景、61 株外围 |
| Rico Cilliers，[Shrub 02](https://polyhaven.com/a/shrub_02) 和 [Shrub 04](https://polyhaven.com/a/shrub_04) | glTF 模型、2K 贴图和原始遮罩 | shrub_02.glb 与 shrub_04.glb，转换为 GLB，按草地边界缩放、旋转和摆放 |
| Rob Tuytel、Rico Cilliers，[Fern 02](https://polyhaven.com/a/fern_02) | 4 个蕨类网格及 2K 材质 | fern_02.glb，按原始节点关系放在林下 |
| Amal Kumar，[Periwinkle Plant](https://polyhaven.com/a/periwinkle_plant) | 6 个长春花网格和 2K 材质 | periwinkle_plant.glb，改用原图阈值遮罩，栽在花境前沿 |

植被 GLB 保存原始 UV 与材质槽，贴图由 ResourceManager 统一从 `assets/textures/` 目录加载。单独在其他软件中导入 GLB 时需要按槽名重连通道。ARM 的红、绿、蓝分别保存遮蔽、粗糙度和金属度。主渲染、太阳深度及全局光照的世界空间求交都会检查叶片遮罩。

## 技术参考与依赖

- [COLMAP](https://colmap.github.io/)、[LichtFeld Studio](https://github.com/MrNeRF/LichtFeld-Studio) 和 [Relightable 3D Gaussian](https://github.com/NJU-3DV/Relightable3DGaussian) 用于离线重建、预览与材质训练。
- 高斯投影与透明合成参考 [3D Gaussian Splatting](https://repo-sam.inria.fr/fungraph/3d-gaussian-splatting/)，网格与高斯混合光线追踪参考 [3DGS-GI](https://hineven.github.io/3DGS_GI/)。实时管线使用 OpenGL 和 GLSL 实现。
- GLFW、GLAD、GLM、cgltf、stb_image 等随附依赖的授权声明见 [third_party/NOTICE.txt](third_party/NOTICE.txt)。
