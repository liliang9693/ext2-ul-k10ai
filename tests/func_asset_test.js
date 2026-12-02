import assert from 'assert';
import Func from '../extension/func';

const assets = [
    { name: 'Experience_classification.zip', blockId: '' },
    { name: 'Experience_detection.zip', blockId: 'asset-input' },
    { name: 'notes.txt', blockId: null },
];
const assetBlock = {
    id: 'asset-input',
    getFieldValue: field => field === 'BLOCK_ASSET' ? 'Experience_detection.zip' : '',
};
const block = {
    id: 'detect-block',
    getInputTargetBlock: input => input === 'MODEL_FILE' ? assetBlock : null,
};
const generator = {
    ORDER_UNARY_POSTFIX: 0,
    addInclude() {},
};

const funcs = new Func({ projectAssetManager: { _assets: assets } });
funcs.detUseModel(generator, block);

assert.strictEqual(assets.some(asset => asset.name === 'Experience_classification.zip'), false);
assert.strictEqual(assets.find(asset => asset.name === 'Experience_detection.zip').blockId,
    'detect-block');
assert.strictEqual(assets.some(asset => asset.name === 'notes.txt'), true);
