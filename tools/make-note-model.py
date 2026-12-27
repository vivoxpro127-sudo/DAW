#!/usr/bin/env python3
# Writes the learned numbers of Spotify's Basic Pitch (Apache licence 2.0) as C++.
# Only needed again if the model changes:  python3 make-note-model.py nmp.onnx > project/thirdparty/basic-pitch/Numbers.cpp
import sys, numpy as np, onnx
from onnx import numpy_helper

graph = onnx.load(sys.argv[1]).graph
value = {i.name: numpy_helper.to_array(i) for i in graph.initializer}
convs = [n for n in graph.node if n.op_type == 'Conv' and value[n.input[1]].shape[2] > 1]       # the others make the picture of the sound, which the program works out itself
names = {(32, 8, 5, 5): 'startsA', (8, 8, 3, 39): 'lineA', (1, 8, 5, 5): 'lineB', (32, 1, 7, 7): 'notesA', (1, 32, 7, 3): 'notesB', (1, 33, 3, 3): 'startsB'}
print('// Made by tools/make-note-model.py from Basic Pitch 0.4.0, copyright 2022 Spotify AB, Apache licence 2.0 (see LICENSE). Change the tool, not this file.')
print('#include "Numbers.h"\n\nnamespace wb::basicPitch {\n')
assert len(convs) == 6
for n in convs:
    w, b = value[n.input[1]], value[n.input[2]]
    for part, a in (('', w), ('Add', b)):
        print(f'const float {names[w.shape]}{part}[{a.size}] {{')
        v = [np.format_float_scientific(x, unique=True, trim='0', exp_digits=1) + 'f' for x in a.ravel()]
        for i in range(0, len(v), 12): print('    ' + ', '.join(v[i:i+12]) + ',')
        print('};\n')
norm = sorted(((k, float(v.ravel()[0])) for k, v in value.items() if 'batch_normalization/FusedBatchNormV3' in k), key=lambda x: x[0])
assert len(norm) == 2 and norm[0][1] > 0 > norm[1][1]
print(f'const float pictureTimes = {norm[0][1]!r}f, pictureAdd = {norm[1][1]!r}f;\n\n}} // namespace wb::basicPitch')
