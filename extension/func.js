const FIELD_FUNCTIONS = {
    x1: 'k10ai_get_x1',
    y1: 'k10ai_get_y1',
    w: 'k10ai_get_w',
    h: 'k10ai_get_h',
    conf: 'k10ai_get_conf',
    id: 'k10ai_get_detect_class_id',
};

function includeModelLibrary(generator) {
    generator.addInclude('k10ai_u_model', 'k10ai_u_model.h');
}

export default class Func {
    // Mind+ handles BLOCK_ASSET resources; these blocks emit no Arduino code.
    clsLoadModel() {
        return '';
    }

    detLoadModel() {
        return '';
    }

    clsInit(generator) {
        includeModelLibrary(generator);
        return 'k10ai_init();';
    }

    detInit(generator) {
        return this.clsInit(generator);
    }

    clsStart(generator) {
        includeModelLibrary(generator);
        return 'k10ai_start();';
    }

    detStart(generator) {
        return this.clsStart(generator);
    }

    clsStop(generator) {
        includeModelLibrary(generator);
        return 'k10ai_stop();';
    }

    detStop(generator) {
        return this.clsStop(generator);
    }

    clsSetThreshold(generator, block, parameter) {
        includeModelLibrary(generator);
        return `k10ai_set_conf_threshold(${parameter.THRESH.code});`;
    }

    detSetThreshold(generator, block, parameter) {
        return this.clsSetThreshold(generator, block, parameter);
    }

    clsPrintModelInfo(generator) {
        includeModelLibrary(generator);
        return 'k10ai_print_model_info();';
    }

    detPrintModelInfo(generator) {
        return this.clsPrintModelInfo(generator);
    }

    clsGetInferMs(generator) {
        includeModelLibrary(generator);
        return ['k10ai_get_infer_ms()', generator.ORDER_UNARY_POSTFIX];
    }

    detGetInferMs(generator) {
        return this.clsGetInferMs(generator);
    }

    getClassIndex(generator) {
        // Return the training label ID as-is (zero-based, or -1 before a result).
        includeModelLibrary(generator);
        return ['k10ai_get_class()', generator.ORDER_UNARY_POSTFIX];
    }

    getClassName(generator) {
        includeModelLibrary(generator);
        return ['k10ai_get_class_name()', generator.ORDER_UNARY_POSTFIX];
    }

    getConf(generator) {
        includeModelLibrary(generator);
        return ['k10ai_get_top_conf()', generator.ORDER_UNARY_POSTFIX];
    }

    getDetectCount(generator) {
        includeModelLibrary(generator);
        return ['k10ai_get_count()', generator.ORDER_UNARY_POSTFIX];
    }

    getDetectField(generator, block, parameter) {
        const index = parameter.INDEX.code;
        const field = parameter.FIELD.code;
        const functionName = FIELD_FUNCTIONS[field] || FIELD_FUNCTIONS.conf;
        includeModelLibrary(generator);
        return [`${functionName}(${index})`, generator.ORDER_UNARY_POSTFIX];
    }
}
