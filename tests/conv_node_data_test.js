const assert = require('assert');
const fs = require('fs');
const path = require('path');

const root = path.join(__dirname, '../extension/public/libraries/K10AIUnifiedExt/src/tensorflow/lite/micro/kernels');
const source = fs.readFileSync(path.join(root, 'conv.cc'), 'utf8');
const depthwise = fs.readFileSync(path.join(root, 'depthwise_conv.cc'), 'utf8');

assert.match(
    source,
    /AllocatePersistentBuffer\(context,\s*sizeof\(NodeData\)\)/,
    'Conv Init must allocate the full NodeData, including the ESP-NN scratch index'
);
assert.match(
    source,
    /esp_nn_scratch_from_internal\(data\.scratch_bytes\)/,
    'Conv Eval must prefer the shared internal-SRAM scratch buffer'
);
assert.match(
    depthwise,
    /esp_nn_scratch_from_internal\(data\.scratch_bytes\)/,
    'Depthwise Eval must share the same internal-SRAM scratch buffer'
);
