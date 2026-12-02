const DETECT_FIELDS = {
    name: 'k10ai_det_name',
    x: 'k10ai_det_x',
    y: 'k10ai_det_y',
    w: 'k10ai_det_w',
    h: 'k10ai_det_h',
    conf: 'k10ai_det_conf',
};

const CLASS_FIELDS = {
    name: 'k10ai_cls_name',
    conf: 'k10ai_cls_conf',
};

function includeModelLibrary(generator) {
    generator.addInclude('k10ai_u_model', 'k10ai_u_model.h');
}

function percentThreshold(parameter) {
    return `(${parameter.THRESH.code}) / 100.0f`;
}

function selectedModelName(block) {
    if (!block || typeof block.getInputTargetBlock !== 'function') {
        return '';
    }
    const assetBlock = block.getInputTargetBlock('MODEL_FILE');
    if (!assetBlock || typeof assetBlock.getFieldValue !== 'function') {
        return '';
    }
    return assetBlock.getFieldValue('BLOCK_ASSET') || '';
}

function assetFileName(asset) {
    const raw = asset && (asset.name || asset.fileName || asset.filename ||
        asset.originalName || asset.md5ext) || '';
    const slash = Math.max(raw.lastIndexOf('/'), raw.lastIndexOf('\\'));
    return slash >= 0 ? raw.slice(slash + 1) : raw;
}

// K10 一次只能烧一个模型。Mind+ 会把所有仍留在资源管理器中的 ZIP 同时展开到
// TEMP_ASSETS；旧 ZIP 即使没有 blockId 也会参与，造成 model_config.h 覆盖或缺失。
// 因此保留当前文件并删除其他 ZIP，非 ZIP 项目资源不动。
function keepModelAsset(runtime, block) {
    const manager = runtime && runtime.projectAssetManager;
    const assets = manager && manager._assets;
    if (!assets || !block || !block.id) {
        return;
    }
    const name = selectedModelName(block);
    const input = typeof block.getInputTargetBlock === 'function'
        ? block.getInputTargetBlock('MODEL_FILE')
        : null;
    const inputId = input && input.id;
    let chosen = null;
    if (name) {
        for (let i = 0; i < assets.length; i++) {
            if (assets[i] && assetFileName(assets[i]) === name) {
                chosen = assets[i];
            }
        }
    }
    if (!chosen && !name) {
        for (let i = 0; i < assets.length; i++) {
            if (assets[i] &&
                (assets[i].blockId === block.id ||
                 (inputId && assets[i].blockId === inputId))) {
                chosen = assets[i];
                break;
            }
        }
    }
    if (!chosen) {
        return;
    }
    for (let i = assets.length - 1; i >= 0; i--) {
        const asset = assets[i];
        if (!asset || asset === chosen) {
            continue;
        }
        if (/\.zip$/i.test(assetFileName(asset)))
            assets.splice(i, 1);
    }
    // FieldBlockAsset 保存文件时使用 parentBlock_.id；getProjectAssets 也只保留
    // 工作区内真实存在的 blockId。绑定到影子输入 ID 会被过滤，导致 TEMP_ASSETS 为空。
    chosen.blockId = block.id;
}

function modelLine(runtime, block, call) {
    keepModelAsset(runtime, block);
    const name = String(selectedModelName(block) || 'none').replace(/[\r\n*]/g, ' ');
    return `/* [K10AI] model=${name} */\n${call}`;
}

export default class Func {
    constructor(runtime) {
        this.runtime = runtime;
    }

    // 模型文件由 Mind+ 烧进 model 分区，这里只切换推理模式。
    detUseModel(generator, block) {
        includeModelLibrary(generator);
        return modelLine(this.runtime, block, 'k10ai_use_detection();');
    }

    clsUseModel(generator, block) {
        includeModelLibrary(generator);
        return modelLine(this.runtime, block, 'k10ai_use_classification();');
    }

    detSetThreshold(generator, block, parameter) {
        includeModelLibrary(generator);
        return `k10ai_set_conf_threshold(${percentThreshold(parameter)});`;
    }

    clsSetThreshold(generator, block, parameter) {
        return this.detSetThreshold(generator, block, parameter);
    }

    detDetected(generator) {
        includeModelLibrary(generator);
        return ['k10ai_detected()', generator.ORDER_UNARY_POSTFIX];
    }

    clsClassified(generator) {
        includeModelLibrary(generator);
        return ['k10ai_classified()', generator.ORDER_UNARY_POSTFIX];
    }

    getDetectCount(generator) {
        includeModelLibrary(generator);
        return ['k10ai_get_count()', generator.ORDER_UNARY_POSTFIX];
    }

    getClassCount(generator) {
        includeModelLibrary(generator);
        return ['k10ai_get_class_count()', generator.ORDER_UNARY_POSTFIX];
    }

    getDetectField(generator, block, parameter) {
        const index = parameter.INDEX.code;
        const field = parameter.FIELD.code;
        const functionName = DETECT_FIELDS[field] || DETECT_FIELDS.conf;
        includeModelLibrary(generator);
        return [`${functionName}(${index})`, generator.ORDER_UNARY_POSTFIX];
    }

    getClassField(generator, block, parameter) {
        const index = parameter.INDEX.code;
        const field = parameter.FIELD.code;
        const functionName = CLASS_FIELDS[field] || CLASS_FIELDS.conf;
        includeModelLibrary(generator);
        return [`${functionName}(${index})`, generator.ORDER_UNARY_POSTFIX];
    }
}
