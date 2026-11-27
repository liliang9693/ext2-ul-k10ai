#pragma once
// =====================================================================
// k10ai_u_model.h —— 外部模型版用户库 K10AIUnifiedExt 唯一入口头
// 模型配置来源: model_config.h (纯常量, 由模型 zip 内携带, Mind+ 经
//               BLOCK_ASSET 解到临时库编译, 本库引用其常量装配配置)
// 模型字节来源: 模型 ZIP 包含 model_data.h 时，将其中的字节内嵌到固件;
//               否则在运行时从 flash 加载 model.tflite (model 分区或文件系统)。
// 用途   : k10ai 扩展生成的代码通过本头文件调用推理引擎。
//          扩展 ZIP 自带 K10AIUnifiedExt 源码库，但不自带模型配置或模型数据。
//          换模型时，重新选择匹配的模型 ZIP 并上传，无需改本库。
// =====================================================================
#include "K10AIDetect.h" // 引擎 API + K10AiModelConfig (同库 src)

extern const K10AiModelConfig k10ai_model_cfg;
