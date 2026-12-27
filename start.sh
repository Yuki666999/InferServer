#!/bin/bash
set -e

cd "$(dirname "$0")"

PY_PID=""
CPP_PID=""

cleanup() {
    echo "Stopping services..."

    if [ -n "$CPP_PID" ]; then
        kill "$CPP_PID" 2>/dev/null || true
        wait "$CPP_PID" 2>/dev/null || true
    fi

    if [ -n "$PY_PID" ]; then
        kill "$PY_PID" 2>/dev/null || true
        wait "$PY_PID" 2>/dev/null || true
    fi
}

trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM

if [ -n "$(ss -H -ltn 'sport = :8080 or sport = :9000')" ]; then
    echo "Port 8080 or 9000 is already in use."
    exit 1
fi

if [ ! -x .venv/bin/python ] || [ ! -x build/server ]; then
    echo "Python environment or C++ executable is missing."
    exit 1
fi

echo "Starting Python inference server..."

.venv/bin/python model/inference_server.py &
PY_PID=$!

READY=0

for i in {1..30}; do
    kill -0 "$PY_PID" 2>/dev/null || exit 1

    if curl -fsS --max-time 2 \
        -d "warm up" \
        http://127.0.0.1:9000/predict >/dev/null 2>&1; then
        READY=1
        break
    fi

    sleep 1
done

if [ "$READY" -ne 1 ]; then
    echo "Inference server failed to become ready."
    exit 1
fi

echo "Starting C++ server..."

./build/server &
CPP_PID=$!

wait -n "$PY_PID" "$CPP_PID"