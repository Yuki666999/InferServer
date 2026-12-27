# InferServer

基于 C++17、Linux epoll 和 ONNX Runtime 的 Transformer
推理服务，支持 HTTP 请求处理、线程池及动态批处理调度。

## 系统架构

Client → C++ HTTP Server → Python Inference Server → DistilBERT

## 核心功能

- epoll IO 多路复用
- 基于生产者—消费者模型的线程池
- 有界任务队列与过载保护
- HTTP 请求解析与路由
- 基于 libcurl 的服务间通信
- ONNX Runtime CPU 模型推理
- Transformer 动态批处理
- 请求耗时统计与性能压测

## 环境依赖

- Linux
- C++17
- CMake
- libcurl
- Python 3

## 编译

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j4
```

## Python 环境

```bash
python3 -m venv .venv
.venv/bin/pip install -r requirements.txt
```

模型使用 Xenova/distilbert-base-uncased-finetuned-sst-2-english。

将 model_quantized.onnx 和 tokenizer.json 下载到
model/weights/ 目录。

## 启动

```bash
chmod +x start.sh
./start.sh
```

## API 测试

```bash
curl http://127.0.0.1:8080/health

curl -d "I love this product." \
    http://127.0.0.1:8080/infer
```

## 性能测试

| 并发数 | 优化前 QPS | 优化后 QPS |
|---|---:|---:|
| 1 | 106.43 | 77.40 |
| 4 | 108.05 | 131.47 |
| 16 | 121.28 | 146.36 |

测试条件：本地 CPU 虚拟机、回环网络、短连接，
每组300次请求，成功率100%。

优化后采用多线程 HTTP 推理服务及动态批处理。
4并发下吞吐量提升约21.68%。

以上为开发阶段单轮压测结果，尚未验证长期稳定性。

## 当前限制

- 支持简化版 HTTP 请求解析
- 暂不支持 HTTPS、Chunked 编码和长连接
- 当前为本地开发与学习项目