# 图像模型推理（Mind+ 上传模式）

![图像模型推理封面](extension/public/cover.png)

在行空板 K10 上部署图像分类和目标检测模型。当前配置作者为 `DFRobot`，扩展 ID 为 `k10ai`，版本为 `0.1.10`。原始还原来源作者为 `jenna`。

## 工程结构

- `extension/index.js`：积木、分组标题与下拉字段定义。
- `extension/func.js`：积木到 Arduino C++ 的代码生成。
- `extension/locales/*.json`：简体中文、英文、繁体中文、韩语、葡萄牙语、西班牙语、法语和日语翻译；`locales/index.js` 由脚手架生成。
- `extension/icon/`：从原 `main.js` 提取的图标，其中菜单图标跟随积木主色 `#3f7ee1`。
- `extension/public/`：扩展配置、封面及 `libraries/K10AIUnifiedExt/`。封面直接复用本地「时序模式识别」工程 `ext2-ul-time-series-pattern/extension/public/cover.png`。

输入为 `ext-jenna-k10ai@0.1.1/ext-jenna-k10ai@0.1.0/`。原 `main.js` 已是可读的单文件，按 [Mind+ 上传模式扩展开发手册](https://mindplus.dfrobot.com.cn/mp2/Extensions/ExtDevelopmentDocs/upload-mode-extension-development-guide/) 拆为可维护源码，而不是把它原样当构建入口。构建工具和锁文件来自用户指定的本地 `upload-ext-for-mindplus-v2-sh/`，未复制其旧扩展，也未修改该脚手架。

## 支持列表

| 主板 | 模式 | 设备版本声明 | Runtime |
| --- | --- | --- | --- |
| 行空板 K10 (`dev-DFRobot-unihikerK10`) | Arduino C 上传模式 | `^0.0.1` | `0.0.1` |

## 积木

- **共用积木**：初始化积木用于选择图像分类或目标检测模式，并在同一块积木中选择自训练模型文件。置信度阈值可单独设置（积木默认 `30%`）。同一个程序只选择一种模式和一个与之匹配的模型 ZIP。
- **图像分类结果**：判断有无分类结果、获取分类总数、获取第几个图像的标签或置信度。序号从 `1` 开始。
- **目标检测结果**：判断是否检测到目标、获取目标总数、获取第几个目标的标签、置信度、X、Y、宽或高。序号从 `1` 开始。

初始化积木使用 `BLOCK_ASSET` 选择外部模型 ZIP。模型资源由 Mind+ 管理。扩展生成器只读取所选文件名用于调试注释，并生成对应的模式初始化调用，不操作项目资源，也不在运行时读取 ZIP。模型 ZIP 必须提供与模型匹配的 `model_config.h`。如果 ZIP 提供 `model_data.h`，模型字节会编入固件；否则推理库在运行时从 `model` 分区或文件系统读取 `model.tflite`。扩展 ZIP 自带 `K10AIUnifiedExt` 源码库，但不带模型配置或模型数据；不要用其他模型的头文件替代。

## 示例程序

以下是积木使用顺序示意，不是已在 K10 上编译或运行的示例：

1. 在主程序开始处使用“初始化为 [图像分类／目标检测] 模式，加载自训练模型文件”，并在同一块积木上选择匹配的模型 ZIP。
2. 需要时接上阈值积木。
3. 在循环中先判断是否有结果，再读取对应分组中的数量或字段。

## 本地构建与验证

```bash
npm install --ignore-scripts
npm run build:keep
```

在 Mind+ 上传模式选择行空板 K10，启用开发者模式后，用“加载测试扩展”打开 `build/ext-DFRobot-k10ai@0.1.10/config.json`。保留 `main.js`、封面和整个 `libraries/` 目录。`npm run build` 会清空 `build/`；`npm run build:keep` 会保留旧构建产物。

`scripts/verify-restoration.js` 是历史版本（`0.1.6` 到 `0.1.7`）的比对脚本，不用于检查当前积木布局。

## 许可证

构建脚手架的许可见根目录 `LICENSE`。随包分发的推理库保留各源文件的版权和许可声明；许可文本见 [Apache 2.0](extension/public/libraries/K10AIUnifiedExt/LICENSE-APACHE-2.0.txt)、[ESP_TF 许可](extension/public/libraries/K10AIUnifiedExt/LICENSE-ESP_TF.txt) 和 [KissFFT 许可](extension/public/libraries/K10AIUnifiedExt/src/kissfft/COPYING)。

## 更新日志

- **0.1.10**：移除扩展生成器对模型资源列表的修改，由 Mind+ 管理模型文件；保留文件名调试注释和模式初始化，底层推理库不变。
- **0.1.9**：取消二级菜单，改用两个结果分组；用一块积木选择初始化模式和模型文件，合并阈值积木（默认 `30%`）。移除旧的切换模式和阈值积木；六个结果积木的生成逻辑和底层推理库不变。
- **0.1.7（文档修订）**：修正模型包所需文件和加载方式的说明，补齐随库分发的上游许可文本，不改变推理行为和版本号。
- **0.1.7**：检测结果下拉框新增 `ID`；图像分类序号改为模型的原始标签 ID。旧项目若按 `1` 起算判定类别，需要将比较值减 `1`；无结果由 `0` 改为 `-1`。
- **0.1.6**：扩展更名为“图像模型推理”；两个二级菜单中的初始化、停止积木统一为“模型推理初始化”和“停止模型推理”。积木 ID 与代码生成不变。
- **0.1.5（外观更新）**：更新名称、描述、作者、积木主色和封面，版本号及积木行为、代码生成和 C++ 库不变。
- **0.1.5（初版）**：从 `0.1.0` 更新扩展版本号并重新构建。
- **0.1.0（源码还原）**：拆分扩展入口、生成器、翻译及图标，保留原有 19 个积木、2 个二级菜单、配置和本地 C++ 库。通过指定脚手架生成可加载的扩展目录。
