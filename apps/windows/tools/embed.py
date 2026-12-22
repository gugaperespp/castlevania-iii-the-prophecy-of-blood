#!/usr/bin/env python3
# Gera src/res_data.cpp com os recursos embutidos no .exe (patch, imagens, fonte, roteiro da música).
import sys, os
out, files = sys.argv[1], sys.argv[2:]
with open(out, 'w') as f:
    f.write('// gerado por tools/embed.py\n#include "common.hpp"\n#include <cstring>\n')
    names = []
    for i, p in enumerate(files):
        d = open(p, 'rb').read()
        f.write(f'static const unsigned char r{i}[] = {{')
        for k in range(0, len(d), 40):
            f.write(','.join(str(b) for b in d[k:k+40]) + ',\n')
        f.write('0};\n')
        names.append((os.path.basename(p), i, len(d)))
    f.write('Blob res_get(const char* n) {\n')
    for name, i, size in names:
        f.write(f'    if (!strcmp(n, "{name}")) return {{r{i}, {size}}};\n')
    f.write('    return {nullptr, 0};\n}\n')
