import { getLocale } from '../utils/translation';
import LocaleData from './locales';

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

function hasConnectedK10CameraBlock(block) {
    const cameraType = /^dev-DFRobot-unihikerK10@[^_]+_esp32s3bit_initCamera$/;
    // 和 Mind+ 生成器一样，从带程序入口的顶层积木开始查找。
    return block.workspace.getTopBlocks(true).some(root => {
        if (!root.startHat_ || root.disabled) {
            return false;
        }
        return root.getDescendants(true).some(candidate =>
            cameraType.test(candidate.type) &&
            !candidate.disabled &&
            !candidate.getInheritedDisabled()
        );
    });
}

function addCompileError(generator, id) {
    const locale = getLocale();
    const messages = LocaleData[locale === 'en' ? 'zh-cn' : locale] || {};
    const localized = messages[id] || LocaleData['zh-cn'][id];
    const lines = [LocaleData.en[id], localized].map(text => `#error ${JSON.stringify(`[K10AI] ${text}`)}`);
    generator.addErrorPrompt(lines.join('\n'));
    return '';
}

export default class Func {
    initMode(generator, block, parameter) {
        // 模型资源由 Mind+ 管理；这里只读取当前选择的文件名。
        const name = String(selectedModelName(block));
        if (!name.trim()) {
            return addCompileError(generator, 'k10ai.error.noModel');
        }
        if (!name.toLowerCase().endsWith('.zip')) {
            return addCompileError(generator, 'k10ai.error.modelZip');
        }
        if (!hasConnectedK10CameraBlock(block)) {
            return addCompileError(generator, 'k10ai.error.noCamera');
        }
        includeModelLibrary(generator);
        const call = parameter.MODE.code === 'detection' ? 'k10ai_use_detection();' : 'k10ai_use_classification();';
        return `/* [K10AI] model=${name.replace(/[\r\n*]/g, ' ')} */\n${call}`;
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

    getDetectField(generator, block, parameter) {
        const index = parameter.INDEX.code;
        const field = parameter.FIELD.code;
        const functionName = DETECT_FIELDS[field] || DETECT_FIELDS.conf;
        includeModelLibrary(generator);
        return [`${functionName}(${index})`, generator.ORDER_UNARY_POSTFIX];
    }

    getClassField(generator, block, parameter) {
        const field = parameter.FIELD.code;
        const functionName = CLASS_FIELDS[field] || CLASS_FIELDS.conf;
        includeModelLibrary(generator);
        return [`${functionName}(1)`, generator.ORDER_UNARY_POSTFIX];
    }

    waitForSerialDebug(generator) {
        includeModelLibrary(generator);
        return 'k10ai_wait_serial_debug();';
    }
}
