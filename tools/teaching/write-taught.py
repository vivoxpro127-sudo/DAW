#!/usr/bin/env python3
# Writes what the two finders were taught as C++:  write-taught.py bass.trees tune.trees drums.pkl > project/src/Taught.cpp
import sys, pickle, numpy as np

def num(x): return np.format_float_positional(np.float32(x), unique=True, trim='0') if 1e-4 < abs(x) < 1e6 else np.format_float_scientific(np.float32(x), unique=True, trim='0', exp_digits=1)
def rows(v, n=14): return '\n'.join('    ' + ', '.join(v[i:i + n]) + ',' for i in range(0, len(v), n))
def trees(name, model):
    questions, answers, qf, af = [], [], [], []
    for t in model['tree_info']:
        qf.append(len(questions)); af.append(len(answers)); here, leaves = [], []
        def walk(n):
            if 'split_feature' not in n: leaves.append(n['leaf_value']); return -len(leaves)
            assert n['decision_type'] == '<='; at = len(here); here.append(None); low, high = walk(n['left_child']), walk(n['right_child']); here[at] = (n['threshold'], n['split_feature'], low, high); return at
        if walk(t['tree_structure']) != 0: here.append((0., 0, -1, -1))
        questions += here; answers += leaves
    print(f'static const int {name}Q[] {{\n{rows([str(x) for x in qf], 24)}\n}}, {name}A[] {{\n{rows([str(x) for x in af], 24)}\n}};')
    print(f'static const Question {name}Questions[] {{\n' + rows(['{ %sf, %d, %d, %d }' % (num(a), b, c, d) for a, b, c, d in questions], 7) + '\n};')
    print(f'static const float {name}Answers[] {{\n{rows([num(x) + "f" for x in answers])}\n}};')
    print(f'const Trees {name} {{ {len(qf)}, {name}Q, {name}A, {name}Questions, {name}Answers, 0 }};\n')
print('// Made by tools/teaching/write-taught.py. Change what is taught, not this file.\n#include "Taught.h"\n\nnamespace wb::taught {\n')
for name, f in (('bass', sys.argv[1]), ('tune', sys.argv[2])):
    one, two = pickle.load(open(f, 'rb')); trees(name + 'First', one); trees(name + 'Second', two)
p, sure = pickle.load(open(sys.argv[3], 'rb'))
for letter, k in zip('ABCDEFG', ('c0', 'c1', 'c2', 'd', 't0', 't1', 'o')):
    for part, a in zip(('', 'Add'), p[k]): a = np.asarray(a); print(f'const float drum{letter}{part}[{a.size}] {{\n{rows([num(x) + "f" for x in a.ravel()])}\n}};')
print(f'const float drumSure[{len(sure)}] {{ {", ".join(num(x) + "f" for x in sure)} }};\n\n}} // namespace wb::taught')
