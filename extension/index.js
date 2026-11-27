import ArgumentType from '../utils/argument-type';
import BlockType from '../utils/block-type';
import { formatMessage, setLocale, setLocaleData } from '../utils/translation';
import blockIconURI from './icon/blockIcon.svg';
import menuIconURI from './icon/menuIcon.svg';
import Func from './func';
import LocaleData from './locales';

setLocaleData(LocaleData);
setLocale('zh-cn');

function modelFileArguments() {
    return {
        MODEL_FILE: {
            type: ArgumentType.BLOCK_ASSET,
            defaultValue: '',
            inputParams: {
                color1: '#3f7ee1',
                color2: '#1d5fcb',
                color3: '#cfe2fa',
            },
        },
    };
}

export default class K10AIExtension {
    constructor(runtime, extensionId) {
        this.runtime = runtime;
        this.extensionId = extensionId;
        this.funcs = new Func();
    }

    setLocale(locale) {
        // Preserve the source's English-prefix rule and Chinese fallback.
        setLocale(locale && locale.indexOf('en') === 0 ? 'en' : 'zh-cn');
    }

    getCodePrimitives() {
        return this.funcs;
    }

    getInfo() {
        return {
            name: formatMessage({ id: 'ext.k10ai.name' }),
            blockIconURI,
            menuIconURI,
            blockIconWidth: 36,
            blockIconHeight: 36,
            color1: '#3f7ee1',
            color2: '#00727A',
            color3: '#00727A',
            blocks: [
                {
                    blockType: BlockType.SUBMENU,
                    id: 'k10aiClassify',
                    text: formatMessage({ id: 'k10ai.submenu.classify' }),
                },
                {
                    blockType: BlockType.SUBMENU,
                    id: 'k10aiDetect',
                    text: formatMessage({ id: 'k10ai.submenu.detect' }),
                },
                // Both submenus keep their original opcodes, even for shared actions.
                {
                    opcode: 'clsLoadModel',
                    blockType: BlockType.COMMAND,
                    text: formatMessage({ id: 'k10ai.loadModel.cls' }),
                    submenuId: 'k10aiClassify',
                    arguments: modelFileArguments(),
                },
                {
                    opcode: 'clsInit',
                    blockType: BlockType.COMMAND,
                    text: formatMessage({ id: 'k10ai.init' }),
                    submenuId: 'k10aiClassify',
                    arguments: {},
                },
                {
                    opcode: 'clsStart',
                    blockType: BlockType.COMMAND,
                    text: formatMessage({ id: 'k10ai.start' }),
                    submenuId: 'k10aiClassify',
                    arguments: {},
                },
                {
                    opcode: 'clsStop',
                    blockType: BlockType.COMMAND,
                    text: formatMessage({ id: 'k10ai.stop' }),
                    submenuId: 'k10aiClassify',
                    arguments: {},
                },
                {
                    opcode: 'clsSetThreshold',
                    blockType: BlockType.COMMAND,
                    text: formatMessage({ id: 'k10ai.setThreshold' }),
                    submenuId: 'k10aiClassify',
                    arguments: {
                        THRESH: { type: ArgumentType.NUMBER, defaultValue: 0.6 },
                    },
                },
                {
                    opcode: 'clsPrintModelInfo',
                    blockType: BlockType.COMMAND,
                    text: formatMessage({ id: 'k10ai.printModelInfo' }),
                    submenuId: 'k10aiClassify',
                    arguments: {},
                },
                '---',
                {
                    opcode: 'clsGetInferMs',
                    blockType: BlockType.REPORTER,
                    text: formatMessage({ id: 'k10ai.getInferMs' }),
                    submenuId: 'k10aiClassify',
                    arguments: {},
                },
                {
                    opcode: 'getClassIndex',
                    blockType: BlockType.REPORTER,
                    text: formatMessage({ id: 'k10ai.getClassIndex' }),
                    submenuId: 'k10aiClassify',
                    arguments: {},
                },
                {
                    opcode: 'getClassName',
                    blockType: BlockType.REPORTER,
                    text: formatMessage({ id: 'k10ai.getClassName' }),
                    submenuId: 'k10aiClassify',
                    arguments: {},
                },
                {
                    opcode: 'getConf',
                    blockType: BlockType.REPORTER,
                    text: formatMessage({ id: 'k10ai.getConf' }),
                    submenuId: 'k10aiClassify',
                    arguments: {},
                },
                {
                    opcode: 'detLoadModel',
                    blockType: BlockType.COMMAND,
                    text: formatMessage({ id: 'k10ai.loadModel.det' }),
                    submenuId: 'k10aiDetect',
                    arguments: modelFileArguments(),
                },
                {
                    opcode: 'detInit',
                    blockType: BlockType.COMMAND,
                    text: formatMessage({ id: 'k10ai.init' }),
                    submenuId: 'k10aiDetect',
                    arguments: {},
                },
                {
                    opcode: 'detStart',
                    blockType: BlockType.COMMAND,
                    text: formatMessage({ id: 'k10ai.start' }),
                    submenuId: 'k10aiDetect',
                    arguments: {},
                },
                {
                    opcode: 'detStop',
                    blockType: BlockType.COMMAND,
                    text: formatMessage({ id: 'k10ai.stop' }),
                    submenuId: 'k10aiDetect',
                    arguments: {},
                },
                {
                    opcode: 'detSetThreshold',
                    blockType: BlockType.COMMAND,
                    text: formatMessage({ id: 'k10ai.setThreshold' }),
                    submenuId: 'k10aiDetect',
                    arguments: {
                        THRESH: { type: ArgumentType.NUMBER, defaultValue: 0.3 },
                    },
                },
                {
                    opcode: 'detPrintModelInfo',
                    blockType: BlockType.COMMAND,
                    text: formatMessage({ id: 'k10ai.printModelInfo' }),
                    submenuId: 'k10aiDetect',
                    arguments: {},
                },
                '---',
                {
                    opcode: 'detGetInferMs',
                    blockType: BlockType.REPORTER,
                    text: formatMessage({ id: 'k10ai.getInferMs' }),
                    submenuId: 'k10aiDetect',
                    arguments: {},
                },
                {
                    opcode: 'getDetectCount',
                    blockType: BlockType.REPORTER,
                    text: formatMessage({ id: 'k10ai.getDetectCount' }),
                    submenuId: 'k10aiDetect',
                    arguments: {},
                },
                {
                    opcode: 'getDetectField',
                    blockType: BlockType.REPORTER,
                    text: formatMessage({ id: 'k10ai.getDetectField' }),
                    submenuId: 'k10aiDetect',
                    arguments: {
                        INDEX: { type: ArgumentType.NUMBER, defaultValue: 1 },
                        FIELD: {
                            type: ArgumentType.STRING,
                            menu: 'detectFieldMenu',
                            defaultValue: 'conf',
                        },
                    },
                },
            ],
            menus: {
                detectFieldMenu: {
                    acceptReporters: false,
                    items: [
                        { text: formatMessage({ id: 'k10ai.menu.field.x1' }), value: 'x1' },
                        { text: formatMessage({ id: 'k10ai.menu.field.y1' }), value: 'y1' },
                        { text: formatMessage({ id: 'k10ai.menu.field.w' }), value: 'w' },
                        { text: formatMessage({ id: 'k10ai.menu.field.h' }), value: 'h' },
                        { text: formatMessage({ id: 'k10ai.menu.field.conf' }), value: 'conf' },
                        { text: formatMessage({ id: 'k10ai.menu.field.id' }), value: 'id' },
                    ],
                },
            },
        };
    }
}
