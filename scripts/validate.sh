#!/usr/bin/env bash
set -euo pipefail

PROJECT_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$PROJECT_ROOT"
BUILD_DIRECTORY="${DAL_RAMOS_BUILD_DIR:-build}"
BUILD_CONFIGURATION="${DAL_RAMOS_BUILD_CONFIG:-Release}"
PYTHON_COMMAND="${PYTHON:-python3}"
NODE_COMMAND="${NODE:-node}"

echo '[1/5] Configure and build (all test suites enabled)'
cmake -S . -B "$BUILD_DIRECTORY" -DBUILD_TESTING=ON \
    -DCMAKE_BUILD_TYPE="$BUILD_CONFIGURATION"
cmake --build "$BUILD_DIRECTORY" --config "$BUILD_CONFIGURATION" --parallel

echo '[2/5] CTest: C++, persistence, OpenSky fixtures, HTTP operations, frontend'
ctest --test-dir "$BUILD_DIRECTORY" -C "$BUILD_CONFIGURATION" --output-on-failure

echo '[3/5] Python and JavaScript syntax'
"$PYTHON_COMMAND" - <<'PY'
from pathlib import Path
for directory in ('web', 'scripts', 'tests'):
    for file in Path(directory).glob('*.py'):
        compile(file.read_bytes(), str(file), 'exec')
PY
"$NODE_COMMAND" --check web/app.js
"$NODE_COMMAND" --check web/map.js

echo '[4/5] Asset JSON validation'
"$PYTHON_COMMAND" - <<'PY'
import json
from pathlib import Path
for file in Path('web/assets').glob('*.json'):
    json.loads(file.read_text(encoding='utf-8'))
PY

echo '[5/5] Source whitespace check'
if [ -d .git ] || [ -f .git ]; then
    git diff --check
else
    echo 'Source archive has no Git metadata; git diff --check is not applicable.'
fi

echo 'DAL-RAMOS VALIDATION PASSED'
echo 'External OpenSky access is a separate, network-dependent verification.'
