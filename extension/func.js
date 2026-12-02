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

export default class Func {
    initMode(generator, block, parameter) {
        includeModelLibrary(generator);
        // 模型资源由 Mind+ 管理；这里只读取文件名用于调试注释。
        const name = String(selectedModelName(block) || 'none').replace(/[\r\n*]/g, ' ');
        const call = parameter.MODE.code === 'detection' ? 'k10ai_use_detection();' : 'k10ai_use_classification();';
        return `/* [K10AI] model=${name} */\n${call}`;
    }

    setThreshold(generator, block, parameter) {
        includeModelLibrary(generator);
        return `k10ai_set_conf_threshold(${percentThreshold(parameter)});`;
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
