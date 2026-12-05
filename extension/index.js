import ArgumentType from '../utils/argument-type';
import BlockType from '../utils/block-type';
import { formatMessage, setLocale, setLocaleData } from '../utils/translation';
import blockIconURI from './icon/blockIcon.svg';
import menuIconURI from './icon/menuIcon.svg';
import Func from './func';
import LocaleData from './locales';

setLocaleData(LocaleData);
setLocale('zh-cn');

export default class K10AIExtension {
    constructor(runtime, extensionId) {
        this.runtime = runtime;
        this.extensionId = extensionId;
        this.funcs = new Func();
    }

    setLocale(locale) {
        const normalized = (locale || '').toLowerCase().replace(/_/g, '-');
        const language = normalized.split('-')[0];
        const fallback = /^zh-hant(?:-|$)/.test(normalized) ? 'zh-tw' :
            language === 'es' ? 'es-419' : language;
        const supported = [normalized, fallback].find(key => Object.prototype.hasOwnProperty.call(LocaleData, key));
        setLocale(supported || 'zh-cn');
    }

    getCodePrimitives() {
        return this.funcs;
    }

    getInfo() {
        const classifyGroup = formatMessage({ id: 'k10ai.group.classify' });
        const detectGroup = formatMessage({ id: 'k10ai.group.detect' });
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
                    opcode: 'initMode',
                    blockType: BlockType.COMMAND,
                    text: formatMessage({ id: 'k10ai.init.mode' }),
                    arguments: {
                        MODE: {
                            type: ArgumentType.STRING,
                            menu: 'modeMenu',
                            defaultValue: 'classification',
                        },
                        MODEL_FILE: {
                            type: ArgumentType.BLOCK_ASSET,
                            defaultValue: '',
                            inputParams: {
                                color1: '#3f7ee1',
                                color2: '#1d5fcb',
                                color3: '#cfe2fa',
                            },
                        },
                    },
                },
                {
                    opcode: 'setThreshold',
                    blockType: BlockType.COMMAND,
                    text: formatMessage({ id: 'k10ai.threshold' }),
                    arguments: {
                        THRESH: { type: ArgumentType.NUMBER, defaultValue: 30 },
                    },
                },
                {
                    opcode: 'clsClassified',
                    blockType: BlockType.BOOLEAN,
                    text: formatMessage({ id: 'k10ai.classified' }),
                    group: classifyGroup,
                    arguments: {},
                },
                {
                    opcode: 'getClassField',
                    blockType: BlockType.REPORTER,
                    text: formatMessage({ id: 'k10ai.field.cls' }),
                    group: classifyGroup,
                    arguments: {
                        FIELD: {
                            type: ArgumentType.STRING,
                            menu: 'classFieldMenu',
                            defaultValue: 'name',
                        },
                    },
                },
                {
                    opcode: 'detDetected',
                    blockType: BlockType.BOOLEAN,
                    text: formatMessage({ id: 'k10ai.detected' }),
                    group: detectGroup,
                    arguments: {},
                },
                {
                    opcode: 'getDetectCount',
                    blockType: BlockType.REPORTER,
                    text: formatMessage({ id: 'k10ai.count.det' }),
                    group: detectGroup,
                    arguments: {},
                },
                {
                    opcode: 'getDetectField',
                    blockType: BlockType.REPORTER,
                    text: formatMessage({ id: 'k10ai.field.det' }),
                    group: detectGroup,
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
                    id: 'k10aiDebugOutput',
                    text: formatMessage({ id: 'k10ai.submenu.debug' }),
                },
                {
                    opcode: 'waitForSerialDebug',
                    blockType: BlockType.COMMAND,
                    submenuId: 'k10aiDebugOutput',
                    text: formatMessage({ id: 'k10ai.debug.waitSerial' }),
                    arguments: {},
                },
            ],
            menus: {
                modeMenu: {
                    acceptReporters: false,
                    items: [
                        { text: formatMessage({ id: 'k10ai.mode.classification' }), value: 'classification' },
                        { text: formatMessage({ id: 'k10ai.mode.detection' }), value: 'detection' },
                    ],
                },
                detectFieldMenu: {
                    acceptReporters: false,
                    items: [
                        { text: formatMessage({ id: 'k10ai.menu.det.name' }), value: 'name' },
                        { text: formatMessage({ id: 'k10ai.menu.det.conf' }), value: 'conf' },
                        { text: formatMessage({ id: 'k10ai.menu.det.x' }), value: 'x' },
                        { text: formatMessage({ id: 'k10ai.menu.det.y' }), value: 'y' },
                        { text: formatMessage({ id: 'k10ai.menu.det.w' }), value: 'w' },
                        { text: formatMessage({ id: 'k10ai.menu.det.h' }), value: 'h' },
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
