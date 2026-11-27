# 图像模型推理（Mind+ 上传模式）

![图像模型推理封面](extension/public/cover.png)

在行空板K10上部署图像分类和目标检测模型。当前配置作者为 `DFRobot`，扩展 ID 为 `k10ai`，版本为 `0.1.7`。原始还原来源作者为 `jenna`；原包和原有积木 opcode 均未改动。

## 工程结构

- `extension/index.js`：积木、二级菜单与下拉字段定义。
- `extension/func.js`：积木到 Arduino C++ 的代码生成。
- `extension/locales/{zh-cn,en}.json`：中英文翻译；`locales/index.js` 由脚手架生成。
- `extension/icon/`：从原 `main.js` 提取的图标，其中菜单图标跟随积木主色 `#3f7ee1`。
- `extension/public/`：扩展配置、封面及 `libraries/K10AIUnifiedExt/`。封面直接复用本地「时序模式识别」工程 `ext2-ul-time-series-pattern/extension/public/cover.png`。

输入为 `ext-jenna-k10ai@0.1.1/ext-jenna-k10ai@0.1.0/`。原 `main.js` 已是可读的单文件，按 [Mind+ 上传模式扩展开发手册](https://mindplus.dfrobot.com.cn/mp2/Extensions/ExtDevelopmentDocs/upload-mode-extension-development-guide/) 拆为可维护源码，而不是把它原样当构建入口。构建工具和锁文件来自用户指定的本地 `upload-ext-for-mindplus-v2-sh/`，未复制其旧扩展，也未修改该脚手架。

## 支持列表

| 主板 | 模式 | 设备版本声明 | Runtime |
| --- | --- | --- | --- |
| 行空板 K10 (`dev-DFRobot-unihikerK10`) | Arduino C 上传模式 | `^0.0.1` | `0.0.1` |

## 积木

- **图像分类**（10 个）：加载模型、模型推理初始化、打开摄像头开始推理、停止模型推理、设置置信度（默认 `0.6`）、打印模型信息、推理耗时，以及预测类别序号、名称、置信度。预测类别序号直接返回模型的从 `0` 开始的标签 ID，不再加 `1`。例如模型 YAML 中 `labels: {0: U盘, 1: 杯子}`，模型判为 U 盘时返回 `0`，判为杯子时返回 `1`；还没有推理结果时返回 `-1`。固件从模型包内生成的 `model_config.h` 读取标签表，并不在运行时解析 YAML。
- **目标检测**（9 个）：共用操作的另一组积木（置信度默认 `0.3`），以及目标数量和指定目标字段。字段为左上角 X/Y、宽度、高度、置信度、ID。目标位置序号仍从 `1` 开始，字段默认为置信度。`ID` 是从 `0` 开始的模型类别编号，不是跨帧跟踪 ID；指定位置没有目标时返回 `-1`。

两个加载积木使用 `BLOCK_ASSET` 选择外部模型 ZIP，不生成 C++ 语句。模型 ZIP 必须提供与模型匹配的 `model_config.h`。如果 ZIP 提供 `model_data.h`，模型字节会编入固件；否则推理库在运行时从 `model` 分区或文件系统读取 `model.tflite`。扩展 ZIP 自带 `K10AIUnifiedExt` 源码库，但不带模型配置或模型数据；不要用其他模型的头文件替代。

## 示例程序

以下是积木使用顺序示意，不是已在 K10 上编译或运行的示例：

1. 在对应二级菜单用“加载模型”选择与任务匹配的模型 ZIP。
2. 使用“模型推理初始化”，设置置信度阈值，再打开摄像头开始推理。
3. 在循环中读取预测类别，或先检查目标数，再读取第 1 个目标的字段。

## 本地构建与验证

```bash
npm install --ignore-scripts
npm run build:keep
node scripts/verify-restoration.js 'build/ext-DFRobot-k10ai@0.1.6'
```

本次离线安装遇到 npm 缓存缺项，实际构建复用了本地脚手架已安装的 `node_modules`，锁文件保持原样。若在线安装出现问题，可用同一脚手架的本地依赖。

在 Mind+ 上传模式选择行空板 K10，启用开发者模式后，用“加载测试扩展”打开 `build/ext-DFRobot-k10ai@0.1.7/config.json`。保留 `main.js`、封面和整个 `libraries/` 目录。`npm run build` 会清空 `build/`；如需保留旧作者的构建产物，可运行 `npm run build:keep`。作者变更会改变 Mind+ 扩展标识，引用旧标识 `ext-jenna-k10ai` 的项目可能需要重新加载扩展。

比对脚本仅用于加载已信任的 `0.1.6` 本地构建包，验证积木元数据、C++ 代码生成以及资源内容；不覆盖 Mind+ GUI 显示、模型注入与烧录、Arduino 目标固件编译或实机行为。

## 许可证

构建脚手架的许可见根目录 `LICENSE`。随包分发的推理库保留各源文件的版权和许可声明；许可文本见 [Apache 2.0](extension/public/libraries/K10AIUnifiedExt/LICENSE-APACHE-2.0.txt)、[ESP_TF 许可](extension/public/libraries/K10AIUnifiedExt/LICENSE-ESP_TF.txt) 和 [KissFFT 许可](extension/public/libraries/K10AIUnifiedExt/src/kissfft/COPYING)。

## 更新日志

- **0.1.7（文档修订）**：修正模型包所需文件和加载方式的说明，补齐随库分发的上游许可文本，不改变推理行为和版本号。
- **0.1.7**：检测结果下拉框新增 `ID`；图像分类序号改为模型的原始标签 ID。旧项目若按 `1` 起算判定类别，需要将比较值减 `1`；无结果由 `0` 改为 `-1`。
- **0.1.6**：扩展更名为“图像模型推理”；两个二级菜单中的初始化、停止积木统一为“模型推理初始化”和“停止模型推理”。积木 ID 与代码生成不变。
- **0.1.5（外观更新）**：更新名称、描述、作者、积木主色和封面，版本号及积木行为、代码生成和 C++ 库不变。
- **0.1.5（初版）**：从 `0.1.0` 更新扩展版本号并重新构建。
- **0.1.0（源码还原）**：拆分扩展入口、生成器、翻译及图标，保留原有 19 个积木、2 个二级菜单、配置和本地 C++ 库。通过指定脚手架生成可加载的扩展目录。
