#!/usr/bin/env sh

set -eu

echo "=================================="
echo " Native Agent Runtime"
echo " Pre-commit Verification"
echo "=================================="

ROOT_DIR="$(git rev-parse --show-toplevel)"
cd "$ROOT_DIR"

BUILD_DIR="${AGENT_BUILD_DIR:-build/tdd}"
BUILD_CONFIG="${AGENT_BUILD_CONFIG:-Debug}"

# Load local secrets if present (never commit .env)
if [ -f "$ROOT_DIR/.env" ]; then
    set -a
    # shellcheck disable=SC1091
    . "$ROOT_DIR/.env"
    set +a
fi

# 1. 检查 CMake 与 live 测试所需密钥
if ! command -v cmake >/dev/null 2>&1; then
    echo "[ERROR] CMake not found"
    exit 1
fi

if [ -z "${NAR_API_KEY:-}" ]; then
    echo "[ERROR] NAR_API_KEY is required for live API tests (set env or create .env)"
    exit 1
fi

# 2. 配置工程
echo "[1/3] Configuring..."

cmake -S . -B "$BUILD_DIR" \
    -DCMAKE_BUILD_TYPE="$BUILD_CONFIG" \
    -DNAR_BUILD_TESTS=ON

# 3. 编译
echo "[2/3] Building..."

cmake --build "$BUILD_DIR" \
    --config "$BUILD_CONFIG" \
    --parallel

# 4. 确认存在测试
TEST_LIST=$(ctest --test-dir "$BUILD_DIR" \
    --build-config "$BUILD_CONFIG" -N)

echo "$TEST_LIST"

if ! printf '%s\n' "$TEST_LIST" | grep -Eq 'Total Tests: [1-9][0-9]*'; then
    echo "[ERROR] No registered tests found"
    exit 1
fi

# 5. 执行测试
echo "[3/3] Running tests..."

ctest --test-dir "$BUILD_DIR" \
    --build-config "$BUILD_CONFIG" \
    --output-on-failure

echo "=================================="
echo "[SUCCESS] All checks passed"
echo "Commit allowed."
echo "=================================="
