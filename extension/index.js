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
        this.funcs = new Func(runtime);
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
                    id: 'k10aiDetect',
                    text: formatMessage({ id: 'k10ai.submenu.detect' }),
                },
                {
                    opcode: 'detUseModel',
                    blockType: BlockType.COMMAND,
                    text: formatMessage({ id: 'k10ai.switch.det' }),
                    submenuId: 'k10aiDetect',
                    arguments: modelFileArguments(),
                },
                {
                    opcode: 'detSetThreshold',
                    blockType: BlockType.COMMAND,
                    text: formatMessage({ id: 'k10ai.threshold.det' }),
                    submenuId: 'k10aiDetect',
                    arguments: {
                        THRESH: { type: ArgumentType.NUMBER, defaultValue: 50 },
                    },
                },
                {
                    opcode: 'detDetected',
                    blockType: BlockType.BOOLEAN,
                    text: formatMessage({ id: 'k10ai.detected' }),
                    submenuId: 'k10aiDetect',
                    arguments: {},
                },
                {
                    opcode: 'getDetectCount',
                    blockType: BlockType.REPORTER,
                    text: formatMessage({ id: 'k10ai.count.det' }),
                    submenuId: 'k10aiDetect',
                    arguments: {},
                },
                {
                    opcode: 'getDetectField',
                    blockType: BlockType.REPORTER,
                    text: formatMessage({ id: 'k10ai.field.det' }),
                    submenuId: 'k10aiDetect',
                    arguments: {
                        INDEX: { type: ArgumentType.NUMBER, defaultValue: 1 },
                        FIELD: {
                            type: ArgumentType.STRING,
                            menu: 'detectFieldMenu',
                            defaultValue: 'name',
                        },
                    },
                },
                {
                    blockType: BlockType.SUBMENU,
                    id: 'k10aiClassify',
                    text: formatMessage({ id: 'k10ai.submenu.classify' }),
                },
                {
                    opcode: 'clsUseModel',
                    blockType: BlockType.COMMAND,
                    text: formatMessage({ id: 'k10ai.switch.cls' }),
                    submenuId: 'k10aiClassify',
                    arguments: modelFileArguments(),
                },
                {
                    opcode: 'clsSetThreshold',
                    blockType: BlockType.COMMAND,
                    text: formatMessage({ id: 'k10ai.threshold.cls' }),
                    submenuId: 'k10aiClassify',
                    arguments: {
                        THRESH: { type: ArgumentType.NUMBER, defaultValue: 50 },
                    },
                },
                {
                    opcode: 'clsClassified',
                    blockType: BlockType.BOOLEAN,
                    text: formatMessage({ id: 'k10ai.classified' }),
                    submenuId: 'k10aiClassify',
                    arguments: {},
                },
                {
                    opcode: 'getClassCount',
                    blockType: BlockType.REPORTER,
                    text: formatMessage({ id: 'k10ai.count.cls' }),
                    submenuId: 'k10aiClassify',
                    arguments: {},
                },
                {
                    opcode: 'getClassField',
                    blockType: BlockType.REPORTER,
                    text: formatMessage({ id: 'k10ai.field.cls' }),
                    submenuId: 'k10aiClassify',
                    arguments: {
                        INDEX: { type: ArgumentType.NUMBER, defaultValue: 1 },
                        FIELD: {
                            type: ArgumentType.STRING,
                            menu: 'classFieldMenu',
                            defaultValue: 'name',
                        },
                    },
                },
            ],
            menus: {
                detectFieldMenu: {
                    acceptReporters: false,
                    items: [
                        { text: formatMessage({ id: 'k10ai.menu.det.name' }), value: 'name' },
                        { text: formatMessage({ id: 'k10ai.menu.det.x' }), value: 'x' },
                        { text: formatMessage({ id: 'k10ai.menu.det.y' }), value: 'y' },
                        { text: formatMessage({ id: 'k10ai.menu.det.w' }), value: 'w' },
                        { text: formatMessage({ id: 'k10ai.menu.det.h' }), value: 'h' },
                        { text: formatMessage({ id: 'k10ai.menu.det.conf' }), value: 'conf' },
                    ],
                },
                classFieldMenu: {
                    acceptReporters: false,
                    items: [
                        { text: formatMessage({ id: 'k10ai.menu.cls.name' }), value: 'name' },
                        { text: formatMessage({ id: 'k10ai.menu.cls.conf' }), value: 'conf' },
                    ],
                },
            },
        };
    }
}
