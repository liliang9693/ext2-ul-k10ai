// Usage: node scripts/verify-restoration.js <trusted-0.1.6-package-directory>
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const { createHash } = require('node:crypto');

const [, , input] = process.argv;
assert(input, 'Pass the trusted previous package directory containing main.js and config.json');
const originalRoot = path.resolve(input);
const publicRoot = path.join(__dirname, '../extension/public');
const config = JSON.parse(fs.readFileSync(path.join(publicRoot, 'config.json'), 'utf8'));
const builtRoot = path.join(__dirname, '../build', `ext-${config.author}-${config.id}@${config.version}`);

function resourcePaths(root) {
    function walk(directory) {
        return fs.readdirSync(directory, { withFileTypes: true }).flatMap(entry => {
            const child = path.join(directory, entry.name);
            return entry.isDirectory() ? walk(child) : [path.relative(root, child)];
        });
    }
    return walk(root).filter(relative => relative !== 'main.js').sort();
}

function digest(file) {
    return createHash('sha256').update(fs.readFileSync(file)).digest('hex');
}

const addedLicenses = [
    path.join('libraries', 'K10AIUnifiedExt', 'LICENSE-APACHE-2.0.txt'),
    path.join('libraries', 'K10AIUnifiedExt', 'LICENSE-ESP_TF.txt'),
];
const resources = [...resourcePaths(originalRoot), ...addedLicenses].sort();
for (const root of [publicRoot, builtRoot]) {
    assert.deepEqual(resourcePaths(root), resources, `Resource list: ${root}`);
}

const originalConfig = JSON.parse(fs.readFileSync(path.join(originalRoot, 'config.json'), 'utf8'));
assert.equal(originalConfig.version, '0.1.6', 'Expected the previous build as the baseline');
assert.deepEqual(config, { ...originalConfig, version: '0.1.7' });

const changedResources = new Set([
    ...addedLicenses.map(relative => relative.split(path.sep).join('/')),
    'config.json',
    'libraries/K10AIUnifiedExt/library.properties',
    'libraries/K10AIUnifiedExt/src/K10AIDetect.h',
    'libraries/K10AIUnifiedExt/src/k10ai_core.cpp',
    'libraries/K10AIUnifiedExt/src/k10ai_u_model.h',
]);
for (const relative of resources) {
    const source = digest(path.join(publicRoot, relative));
    assert.equal(digest(path.join(builtRoot, relative)), source, relative);
    if (!changedResources.has(relative.split(path.sep).join('/'))) {
        assert.equal(source, digest(path.join(originalRoot, relative)), relative);
    }
}

const Original = require(path.join(originalRoot, 'main.js')).default;
const Restored = require(path.join(builtRoot, 'main.js')).default;
const extensionId = `ext-${config.author}-${config.id}`;
const original = new Original({}, extensionId);
const restored = new Restored({}, extensionId);

function expectedInfo() {
    const info = original.getInfo();
    return {
        ...info,
        menus: {
            ...info.menus,
            detectFieldMenu: {
                ...info.menus.detectFieldMenu,
                items: [...info.menus.detectFieldMenu.items, { text: 'ID', value: 'id' }],
            },
        },
    };
}

assert.deepEqual(restored.getInfo(), expectedInfo(undefined), 'Initial locale');
const locales = ['en', 'zh-cn', 'en-US', 'fr', undefined];
for (const locale of locales) {
    original.setLocale(locale);
    restored.setLocale(locale);
    const actual = restored.getInfo();
    const expected = expectedInfo();
    assert.deepEqual(actual, expected, `Complete getInfo() with the ID menu item for ${locale}`);
    assert.deepEqual(
        actual.blocks.map(block => Object.keys(block.arguments || {})),
        expected.blocks.map(block => Object.keys(block.arguments || {})),
        `Argument order for ${locale}`,
    );
}

function generate(extension, opcode, parameter) {
    const includes = [];
    const generator = {
        ORDER_UNARY_POSTFIX: 2,
        addInclude: (...args) => includes.push(args),
    };
    const code = extension.getCodePrimitives()[opcode](generator, {}, parameter);
    return { code, includes };
}

const blocks = original.getInfo().blocks.filter(block => block.opcode);
let generatorCases = 0;
for (const block of blocks) {
    const defaults = Object.fromEntries(Object.entries(block.arguments).map(([key, argument]) => [
        key, { code: String(argument.defaultValue) },
    ]));
    let cases = [defaults];
    if (block.arguments.MODEL_FILE) {
        cases.push({ MODEL_FILE: { code: 'selected-model.zip' } });
    } else if (block.arguments.THRESH) {
        cases.push({ THRESH: { code: 'limit + 0.1f' } });
    } else if (block.opcode === 'getDetectField') {
        cases.push(...['x1', 'y1', 'w', 'h', 'conf', 'id', 'unrecognized'].map(field => ({
            INDEX: { code: 'target + 1' },
            FIELD: { code: field },
        })));
    }
    for (const parameter of cases) {
        const expected = generate(original, block.opcode, parameter);
        if (block.opcode === 'getClassIndex') {
            expected.code[0] = 'k10ai_get_class()';
        } else if (block.opcode === 'getDetectField' && parameter.FIELD.code === 'id') {
            expected.code[0] = `k10ai_get_detect_class_id(${parameter.INDEX.code})`;
        }
        assert.deepEqual(generate(restored, block.opcode, parameter), expected, block.opcode);
        generatorCases++;
    }
}

console.log(JSON.stringify({
    status: 'PASS',
    previousVersion: originalConfig.version,
    extensionVersion: config.version,
    detectionFieldAdded: 'id',
    classificationExpression: 'k10ai_get_class()',
    resourcesIdentical: resources.length - changedResources.size,
    blocks: blocks.length,
    submenus: restored.getInfo().blocks.filter(block => block.blockType === 'submenu').length,
    localesCompared: ['initial', 'en', 'zh-cn', 'en-US', 'fr', 'unset'],
    generatorCases,
    scope: 'Node.js interface and generated code only; Mind+ GUI, Arduino target compilation, and hardware not verified.',
}, null, 2));
