#pragma once
#include <FreeRTOS.h>
#include <queue.h> // QueueHandle_t
#include "K10AIDetect.h" // K10AiModelConfig

/// 初始化 TFLite 解释器 (外部模型数组 + 配置 -> 校验 -> arena 分配 -> 输出张量识别)
/// 并跑开机自检。不创建任务; 成功后才可 aiTaskStart()
/// from_mmap: 模型来自 flash "model" 分区 mmap (长度=分区大小≠文件长度),
///            尺寸/SHA 校验必失败, 置 true 跳过校验 (TFL3 魔数已确认是 tflite)
bool aiTaskInit(const unsigned char *model_data, unsigned int model_len,
                const K10AiModelConfig *cfg, bool from_mmap = false);

/// 创建推理任务 (独占 core 1); 重复调用只创建一次
bool aiTaskStart(QueueHandle_t jpegQueue);

/// 停止推理任务 (可再次 aiTaskStart 复用已初始化的解释器)
void aiTaskStop();

/// 运行时置信度阈值 (覆盖模型配置默认值)
void aiTaskSetConfThreshold(float threshold);
float aiTaskGetConfThreshold();
