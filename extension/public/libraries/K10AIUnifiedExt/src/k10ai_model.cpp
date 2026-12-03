// k10ai_model.cpp —— 外部模型版: 库内不含模型数据, 模型字节运行时从 flash 加载
// 配置常量来自 model_config.h (Mind+ BLOCK_ASSET 解模型 zip 注入临时库编译);
// 模型字节 model.tflite 由 Mind+ 上传时写入 flash, 固件运行时加载:
//   路径 0: 模型 zip 内嵌 model_data.h (固件自带模型字节, 不依赖 flash 烧写)
//   路径 A: mmap "model" DATA 分区 (零拷贝, 不占 PSRAM; 官方分区表自带该分区)
//   路径 B: SPIFFS /model.tflite 读入 PSRAM (精确长度, 可做尺寸+SHA256 校验)
// mmap 分区长度 = 分区大小 (含擦除填充) ≠ 真实文件长度, 尺寸/SHA 校验必失败,
// 故 mmap 路径跳过校验 (TFL3 魔数 + 模式/输入尺寸双重兜底), SPIFFS 路径精确校验.
// 模型配置自动分二种模式 (K10AiModelConfig):
//   分类: model_config.h 带 MODEL_IS_BINARY 宏 -> anchors=0
//   检测: 无 MODEL_IS_BINARY 宏, 带 kAnchors 等 anchor 常量 -> anchors>0
#include "model_config.h" // MODEL_* / k* 常量 (BLOCK_ASSET 注入, 无模型字节)
// 固件标签表选择: 新版 model_config.h 用 SOURCE_MODEL_LABELS (中文, 训练侧
// source_labels 原文), 并以宏 K10AI_LABELS_TABLE 指明; 旧版头文件没有该宏
// 时自动回退 MODEL_LABELS (英文), 保证旧模型 zip 仍然可编译.
#ifndef K10AI_LABELS_TABLE
#define K10AI_LABELS_TABLE MODEL_LABELS // 旧版兼容回退
#endif
// 内嵌模型路径 (优先): 模型 zip 携带 model_data.h (由 model.tflite 生成的字节
// 数组), BLOCK_ASSET 解包时一并进入临时库编译, 固件自带模型字节, 不依赖
// Mind+ 烧写 flash 模型分区. const 数组位于 flash DROM, 零拷贝直接喂 TFLM.
#if __has_include("model_data.h")
#include "model_data.h" // model_tflite_data[] / model_tflite_data_len
#define K10AI_HAS_EMBEDDED_MODEL 1
#endif
#include "k10ai_u_model.h"
#include "K10AIDetect.h"
#include <SPIFFS.h>
#include <LittleFS.h>
#include <FS.h>
#include "esp_partition.h"
#include "esp_idf_version.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include <string.h>
#include <stdio.h>
#include <dirent.h>
#include <sys/stat.h>

extern "C" {
#include "esp_littlefs.h"
}

// 打开摄像头时 unihiker_k10 会带入 SDLib::File，不能再用裸 File。

#define LOCAL_TAG "K10AI_MODEL"

// 诊断直出 (USB CDC 串口, Mind+ 监视器可见; ESP_LOG 可能走 UART0 不可见)

// 统一配置装配: 分类模型 (带 MODEL_IS_BINARY 宏) 与检测模型 (无该宏) 双形态
// 注意: 不能用 #ifdef kAnchors 判定 —— 检测配置里 kAnchors 是 static const
// 变量而非宏, ifdef 恒假; MODEL_IS_BINARY 在分类配置里是 #define 宏, 可靠.
const K10AiModelConfig k10ai_model_cfg = {
    MODEL_NAME,                   // 模型名 (日志用)
    K10AI_LABELS_TABLE,           // 类别标签数组 (下标 = 类别 id)
    MODEL_NUM_CLASSES,            // 类别数 C
    MODEL_INPUT_SIZE,             // 网络输入边长
    MODEL_SOURCE_SIZE,            // 摄像头帧边长
    TENSOR_ARENA_BYTES,           // tensor arena 字节数
    (unsigned)MODEL_TFLITE_SIZE,  // 模型字节数 (SPIFFS 路径启动校验)
    (unsigned)MODEL_SHA256_32,    // 模型 sha256 前 4 字节 (SPIFFS 路径启动校验)
#ifdef MODEL_IS_BINARY
    // ===== 分类模型: anchor 字段全 0, 引擎自动走分类分支 =====
    {0, 0, 0},                    // 特征图边长 (未用)
    {0, 0, 0},                    // anchor 起始索引 (未用)
    0,                            // anchors=0 -> 分类模式
    nullptr,                      // anchor (w,h) 表 (未用)
    0.1f, 0.2f,                   // 方差 (未用)
    kConfThreshold,               // 默认置信度门限 (分类: sigmoid 判定阈值)
    0.5f,                         // NMS IoU (未用)
    8,                            // 框上限 (未用)
    MODEL_IS_BINARY               // 1=单 logit sigmoid 二分类; 0=C 路 argmax
#else
    // ===== 检测模型专属: anchor 解码参数 =====
    {kFeatureSizes[0], kFeatureSizes[1], kFeatureSizes[2]}, // 3 尺度特征图边长
    {kScaleOffset[0], kScaleOffset[1], kScaleOffset[2]},    // 各尺度 anchor 起始索引
    kAnchors,                     // anchor 总数 (>0 = 检测模式)
    kAnchorWH,                    // 每尺度 4 anchor 的 (w,h) 归一化
    kVarianceCenter,              // cx/cy 编码方差
    kVarianceSize,                // w/h 编码方差
    kConfThreshold,               // 默认置信度门限
    kNmsIouThreshold,             // NMS IoU 门限
    kMaxDetections,               // 输出框上限
    0,                            // is_binary (检测模型忽略)
#endif
};

/// 直接调 esp_littlefs 挂载 "model" 分区 (Arduino LittleFS.begin 会吞掉具体错误码)
static bool try_mount_littlefs(const char *base)
{
    if (esp_littlefs_mounted("model"))
    {
        K10AI_LOGF("littlefs already mounted (base=%s)", base);
        return true;
    }
    esp_vfs_littlefs_conf_t conf = {
        .base_path = base,
        .partition_label = "model",
        .format_if_mount_failed = false,
        .dont_mount = false};
    esp_err_t err = esp_vfs_littlefs_register(&conf);
    K10AI_LOGF("littlefs mount @%s err=%d (%s)", base, (int)err, esp_err_to_name(err));
    return err == ESP_OK;
}

/// 原生 VFS 列目录 (dirent), 打印文件名+大小
/// user=true: 积木「打印模型信息」始终输出; 否则受 K10AI_DEBUG_SERIAL 控制
static void list_dir_raw(const char *dirpath, bool user)
{
    DIR *d = opendir(dirpath);
    if (!d)
    {
        if (user)
            K10AI_USER_LOGF("opendir %s FAILED", dirpath);
        else
            K10AI_LOGF("opendir %s FAILED", dirpath);
        return;
    }
    struct dirent *e;
    while ((e = readdir(d)) != nullptr)
    {
        char fp[128];
        snprintf(fp, sizeof(fp), "%s%s%s", dirpath,
                 (dirpath[strlen(dirpath) - 1] == '/') ? "" : "/", e->d_name);
        struct stat st;
        unsigned sz = 0;
        if (stat(fp, &st) == 0)
            sz = (unsigned)st.st_size;
        if (user)
            K10AI_USER_PRINTF(" %s(%u)", e->d_name, sz);
        else
            K10AI_PRINTF(" %s(%u)", e->d_name, sz);
    }
    closedir(d);
}

/// k10ai_init() 自动调用: 运行时从 flash 加载模型并装配解释器
/// 优先内嵌 model_data.h (zip 自带), 再 mmap "model" 分区 (TFL3 魔数检测),
/// 无有效模型则回退 SPIFFS /model.tflite
bool k10ai_load_default_model()
{
#ifdef K10AI_HAS_EMBEDDED_MODEL
    // ===== 路径 0: 固件内嵌 model_data.h (最高优先, 不依赖 flash 模型分区) =====
    K10AI_LOGF("embedded model_data.h: len=%u (expect=%u)",
               (unsigned)model_tflite_data_len, (unsigned)MODEL_TFLITE_SIZE);
    if (model_tflite_data_len == (size_t)(unsigned)MODEL_TFLITE_SIZE)
    {
        // 数据在 flash DROM (内存映射), 用 from_mmap=true 跳过分区尺寸/SHA 校验
        bool ok = k10ai_load_model_from((const uint8_t *)model_tflite_data,
                                        (unsigned)model_tflite_data_len,
                                        &k10ai_model_cfg, /*from_mmap=*/true);
        K10AI_LOGF("embedded path result: %s", ok ? "OK" : "FAIL");
        return ok;
    }
    K10AI_LOGF("WARN: embedded size mismatch, fallback to flash paths");
#else
    K10AI_LOGF("no embedded model_data.h, use flash paths");
#endif
    // ===== 路径 A: "model" 分区 flash mmap (零拷贝) =====
    const esp_partition_t *part = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "model");
    if (part == nullptr)
    {
        K10AI_LOGF("partition 'model' NOT FOUND");
    }
    else
    {
        const uint8_t *map = nullptr;
        // IDF 5.x 与 4.x 的 mmap 句柄/内存枚举类型不同, 按版本兼容
#if ESP_IDF_VERSION >= ESP_IDF_VERSION_VAL(5, 0, 0)
        esp_partition_mmap_handle_t mmap_handle;
        esp_err_t err = esp_partition_mmap(part, 0, part->size,
                                           ESP_PARTITION_MMAP_DATA,
                                           (const void **)&map, &mmap_handle);
#else
        spi_flash_mmap_handle_t mmap_handle;
        esp_err_t err = esp_partition_mmap(part, 0, part->size,
                                           SPI_FLASH_MMAP_DATA,
                                           (const void **)&map, &mmap_handle);
#endif
        K10AI_LOGF("partition 'model' @0x%08X size=%uKB mmap err=%d",
                   (unsigned)part->address, (unsigned)(part->size / 1024), (int)err);
        // 前 16 字节十六进制: 判断 Mind+ 写入的是裸 tflite 还是其他格式
        if (err == ESP_OK)
        {
            K10AI_PRINT("[K10AI] head16:");
            for (int i = 0; i < 16 && i < (int)part->size; i++)
                K10AI_PRINTF(" %02X", map[i]);
            K10AI_PRINTLN();
        }
        // tflite flatbuffer 魔数 "TFL3" 位于偏移 4; 未烧录/非 tflite 时回退 SPIFFS
        const bool tfl3 = (err == ESP_OK && part->size > 8 &&
                           map[4] == 'T' && map[5] == 'F' &&
                           map[6] == 'L' && map[7] == '3');
        if (tfl3)
        {
            K10AI_LOGF("mmap path: TFL3 ok, load %u bytes (from_mmap)",
                       (unsigned)part->size);
            // 分区含填充, 长度≠文件长度: from_mmap=true 让校验跳过尺寸/SHA
            bool ok = k10ai_load_model_from(map, part->size, &k10ai_model_cfg,
                                            nullptr, /*from_mmap=*/true);
            K10AI_LOGF("mmap path result: %s", ok ? "OK" : "FAIL");
            return ok;
        }
        K10AI_LOGF("magic@4 != TFL3, fallback to SPIFFS");
    }

    // ===== 路径 B: LittleFS /model.tflite 读入 PSRAM (精确长度, 可校验) =====
    // head16 确认 model 分区是 LittleFS ("littlefs" magic@8)。
    // 先 dump superblock 几何 (version/block_size/block_count), 再直接调 esp_littlefs
    // 挂载拿真实错误码 (Arduino begin 会吞掉), 挂载成功后用原生 VFS 读文件。
    if (part != nullptr)
    {
        uint8_t sb[40] = {0};
        if (esp_partition_read(part, 0, sb, sizeof(sb)) == ESP_OK)
        {
            const uint32_t ver = (uint32_t)sb[16] | ((uint32_t)sb[17] << 8) |
                                 ((uint32_t)sb[18] << 16) | ((uint32_t)sb[19] << 24);
            const uint32_t bsz = (uint32_t)sb[20] | ((uint32_t)sb[21] << 8) |
                                 ((uint32_t)sb[22] << 16) | ((uint32_t)sb[23] << 24);
            const uint32_t bcnt = (uint32_t)sb[24] | ((uint32_t)sb[25] << 8) |
                                  ((uint32_t)sb[26] << 16) | ((uint32_t)sb[27] << 24);
            K10AI_LOGF("lfs superblock: version=0x%08lx block_size=%lu block_count=%lu part_bytes=%u",
                       (unsigned long)ver, (unsigned long)bsz, (unsigned long)bcnt,
                       (unsigned)part->size);
        }
    }

    bool littlefsOk = try_mount_littlefs("/lf");
    if (!littlefsOk)
    {
        K10AI_LOGF("littlefs mount FAILED, try SPIFFS fallback");
        if (!SPIFFS.begin(false))
        {
            K10AI_LOGF("SPIFFS mount FAILED too");
            ESP_LOGE(LOCAL_TAG, "Failed to mount fs on model partition");
            return false;
        }
        // SPIFFS 兜底 (Arduino API)
        K10AI_PRINT("[K10AI] spiffs files:");
        fs::File root = SPIFFS.open("/");
        if (root)
        {
            fs::File f = root.openNextFile();
            while (f)
            {
                K10AI_PRINTF(" %s(%u)", f.name(), (unsigned)f.size());
                f = root.openNextFile();
            }
        }
        K10AI_PRINTLN();
        fs::File file = SPIFFS.open("/model.tflite", FILE_READ);
        if (!file)
        {
            K10AI_LOGF("open /model.tflite FAILED");
            ESP_LOGE(LOCAL_TAG, "Failed to open /model.tflite");
            return false;
        }
        unsigned int len = file.size();
        uint8_t *buf = (uint8_t *)ps_malloc(len);
        if (!buf)
        {
            K10AI_LOGF("ps_malloc(%u) FAILED", len);
            file.close();
            return false;
        }
        bool rdok = (file.read(buf, len) == len);
        file.close();
        if (!rdok)
        {
            K10AI_LOGF("file read incomplete");
            free(buf);
            return false;
        }
        if (!k10ai_load_model_from(buf, len, &k10ai_model_cfg, nullptr, /*from_mmap=*/false))
        {
            free(buf);
            K10AI_LOGF("spiffs path result: FAIL");
            return false;
        }
        K10AI_LOGF("spiffs path result: OK");
        return true;
    }

    // LittleFS 已挂载到 /lf: 原生 VFS 列目录 + 读模型
    K10AI_PRINT("[K10AI] littlefs files:");
    list_dir_raw("/lf", false);
    K10AI_PRINTLN();

    // 找模型文件: 优先 /lf/model.tflite, 否则取根目录第一个文件
    char fpath[128] = {0};
    DIR *d = opendir("/lf");
    if (d)
    {
        struct dirent *e;
        while ((e = readdir(d)) != nullptr)
        {
            if (strcmp(e->d_name, "model.tflite") == 0)
            {
                snprintf(fpath, sizeof(fpath), "/lf/model.tflite");
                break;
            }
            if (fpath[0] == 0)
                snprintf(fpath, sizeof(fpath), "/lf/%s", e->d_name);
        }
        closedir(d);
    }
    if (fpath[0] == 0)
    {
        K10AI_LOGF("no model file found in /lf");
        ESP_LOGE(LOCAL_TAG, "No model file in littlefs");
        return false;
    }
    FILE *fp = fopen(fpath, "rb");
    if (!fp)
    {
        K10AI_LOGF("fopen %s FAILED", fpath);
        ESP_LOGE(LOCAL_TAG, "Failed to open model file");
        return false;
    }
    fseek(fp, 0, SEEK_END);
    long len = ftell(fp);
    fseek(fp, 0, SEEK_SET);
    K10AI_LOGF("model file '%s' size=%ld, expect=%u, sha32=%08lx",
               fpath, len, (unsigned)MODEL_TFLITE_SIZE, (unsigned long)MODEL_SHA256_32);
    // 后面的读文件和创建解释器可能要几十秒。先打出这一行，避免串口停在校验信息上看起来像死机。
    K10AI_LOGF("reading %ld bytes into PSRAM, free=%u",
               len, (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM));
    K10AI_FLUSH();
    if (len != (long)(unsigned)MODEL_TFLITE_SIZE)
        K10AI_LOGF("WARN: size mismatch with model_config.h!");
    uint8_t *buf = (uint8_t *)ps_malloc(len);
    if (!buf)
    {
        K10AI_LOGF("ps_malloc(%ld) FAILED", len);
        fclose(fp);
        return false;
    }
    size_t rd = fread(buf, 1, len, fp);
    fclose(fp);
    if (rd != (size_t)len)
    {
        K10AI_LOGF("file read incomplete (%u/%ld)", (unsigned)rd, len);
        free(buf);
        return false;
    }
    K10AI_LOGF("read %u bytes, creating interpreter", (unsigned)rd);
    K10AI_FLUSH();
    // 成功后缓冲被 aiTaskInit 持有 (推理全程使用), 仅失败时释放
    if (!k10ai_load_model_from(buf, len, &k10ai_model_cfg, nullptr, /*from_mmap=*/false))
    {
        free(buf);
        K10AI_LOGF("littlefs path result: FAIL");
        return false;
    }
    K10AI_LOGF("littlefs path result: OK");
    return true;
}

/// 积木「打印模型信息到串口」: 随时/反复调用, 诊断模型配置/装配状态/flash 存储
void k10ai_print_model_info()
{
    K10AI_USER_LOGF("==== model info ====");
    // 1) 模型配置常量 (来自 model_config.h, 随模型 zip 编入固件)
    K10AI_USER_LOGF("cfg: name=%s classes=%d input=%d source=%d arena=%uKB mode=%s",
               MODEL_NAME, MODEL_NUM_CLASSES, MODEL_INPUT_SIZE, MODEL_SOURCE_SIZE,
               (unsigned)(TENSOR_ARENA_BYTES / 1024),
#ifdef MODEL_IS_BINARY
               k10ai_model_cfg.is_binary ? "binary-classify" : "multi-classify"
#else
               "detection"
#endif
    );
    K10AI_USER_LOGF("cfg: tflite_size=%u sha32=%08lx",
               (unsigned)MODEL_TFLITE_SIZE, (unsigned long)MODEL_SHA256_32);
    K10AI_USER_PRINT("[K10AI] labels:");
    for (int i = 0; i < MODEL_NUM_CLASSES && K10AI_LABELS_TABLE && K10AI_LABELS_TABLE[i]; i++)
        K10AI_USER_PRINTF(" %s", K10AI_LABELS_TABLE[i]);
    K10AI_USER_PRINTLN();
    // 2) 装配状态 (k10ai_core.cpp 快照)
    K10AI_USER_LOGF("state: model_ready=%d running=%d",
               k10ai_model_ready() ? 1 : 0, k10ai_running() ? 1 : 0);
    // 3) "model" 分区: 是否存在 + 前 16 字节 (esp_partition_read, 不做 mmap)
    const esp_partition_t *part = esp_partition_find_first(
        ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_ANY, "model");
    if (part == nullptr)
    {
        K10AI_USER_LOGF("partition 'model' NOT FOUND (分区表无此分区)");
    }
    else
    {
        K10AI_USER_LOGF("partition 'model' @0x%08X size=%uKB",
                   (unsigned)part->address, (unsigned)(part->size / 1024));
        uint8_t head[16] = {0};
        esp_err_t rerr = esp_partition_read(part, 0, head, sizeof(head));
        if (rerr != ESP_OK)
        {
            K10AI_USER_LOGF("head16: read FAILED err=%d", (int)rerr);
        }
        else
        {
            K10AI_USER_PRINT("[K10AI] head16:");
            for (int i = 0; i < 16; i++)
                K10AI_USER_PRINTF(" %02X", head[i]);
            K10AI_USER_PRINTLN();
            const bool tfl3 = (part->size > 8 && head[4] == 'T' &&
                               head[5] == 'F' && head[6] == 'L' && head[7] == '3');
            K10AI_USER_LOGF("head16: %s", tfl3 ? "TFL3 magic @4 OK (裸 tflite)"
                                          : "no TFL3 magic @4");
        }
    }
    // 4) 文件系统 (挂在 model 分区): 优先 LittleFS (直接调 esp_littlefs 拿错误码), 回退 SPIFFS
    if (try_mount_littlefs("/lf"))
    {
        K10AI_USER_PRINT("[K10AI] littlefs files:");
        list_dir_raw("/lf", true);
        K10AI_USER_PRINTLN();
        char fpath[128];
        snprintf(fpath, sizeof(fpath), "/lf/model.tflite");
        FILE *fp = fopen(fpath, "rb");
        if (fp)
        {
            fseek(fp, 0, SEEK_END);
            K10AI_USER_LOGF("littlefs /model.tflite size=%ld (expect=%u)",
                       ftell(fp), (unsigned)MODEL_TFLITE_SIZE);
            fclose(fp);
        }
        else
        {
            K10AI_USER_LOGF("littlefs: /model.tflite NOT FOUND");
        }
    }
    else if (SPIFFS.begin(false))
    {
        K10AI_USER_LOGF("SPIFFS mounted (fallback)");
        K10AI_USER_PRINT("[K10AI] spiffs files:");
        fs::File root = SPIFFS.open("/");
        if (root)
        {
            fs::File f = root.openNextFile();
            while (f)
            {
                K10AI_USER_PRINTF(" %s(%u)", f.name(), (unsigned)f.size());
                f = root.openNextFile();
            }
        }
        K10AI_USER_PRINTLN();
        if (SPIFFS.exists("/model.tflite"))
        {
            fs::File mf = SPIFFS.open("/model.tflite", FILE_READ);
            K10AI_USER_LOGF("spiffs /model.tflite size=%u (expect=%u)",
                       (unsigned)mf.size(), (unsigned)MODEL_TFLITE_SIZE);
            mf.close();
        }
        else
        {
            K10AI_USER_LOGF("spiffs: /model.tflite NOT FOUND");
        }
        SPIFFS.end();
    }
    else
    {
        K10AI_USER_LOGF("fs: mount FAILED (LittleFS/SPIFFS 均失败)");
    }
    K10AI_USER_LOGF("==== end ====");
}
