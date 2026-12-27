from http.server import ThreadingHTTPServer, BaseHTTPRequestHandler
from pathlib import Path
import json
import numpy as np
import onnxruntime as ort
from tokenizers import Tokenizer
import threading
import time

from queue import Queue, Empty, Full
from concurrent.futures import Future, TimeoutError as FutureTimeout

# 加载模型和分词器
weights = Path(__file__).resolve().parent / "weights"

tokenizer = Tokenizer.from_file(str(weights / "tokenizer.json"))
tokenizer.enable_truncation(max_length=128)
tokenizer.enable_padding(pad_id=0, pad_token="[PAD]")

session = ort.InferenceSession(
    str(weights / "model_quantized.onnx"),
    providers=["CPUExecutionProvider"]
)

labels = ["NEGATIVE", "POSITIVE"]


def predict_batch(texts):
    if not texts:
        return []

    encodings = tokenizer.encode_batch(texts)

    inputs = {
        "input_ids": np.array(
            [e.ids for e in encodings],
            dtype=np.int64
        ),
        "attention_mask": np.array(
            [e.attention_mask for e in encodings],
            dtype=np.int64
        )
    }

    logits = session.run(None, inputs)[0]

    scores = np.exp(
        logits - np.max(logits, axis=1, keepdims=True)
    )

    scores = scores / scores.sum(axis=1, keepdims=True)

    results = []

    for row in scores:
        index = int(np.argmax(row))

        results.append({
            "label": labels[index],
            "score": float(row[index])
        })

    return results


def predict(text):
    return predict_batch([text])[0]

# 创建批处理调度器
class BatchScheduler:

    def __init__(self):
        self.tasks = Queue(maxsize=128)

        threading.Thread(
            target=self.run,
            daemon=True
        ).start()

    def submit(self, text):
        future = Future()

        self.tasks.put_nowait((text, future))

        return future.result(timeout=8)

    def run(self):
        while True:
            batch = [self.tasks.get()]
            deadline = time.monotonic() + 0.003

            while len(batch) < 4:
                remaining = deadline - time.monotonic()

                if remaining <= 0:
                    break

                try:
                    batch.append(
                        self.tasks.get(timeout=remaining)
                    )
                except Empty:
                    break

            try:
                texts = [text for text, future in batch]

                results = predict_batch(texts)

                print("Batch size:", len(batch), flush=True)

                for (_, future), result in zip(batch, results):
                    future.set_result(result)

            except Exception as e:
                for _, future in batch:
                    if not future.done():
                        future.set_exception(e)

            finally:
                for _ in batch:
                    self.tasks.task_done()

class Handler(BaseHTTPRequestHandler):

    def send_json(self, status, result):
        body = json.dumps(result).encode("utf-8")

        self.send_response(status)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_POST(self):
        if self.path != "/predict":
            self.send_json(404, {"error": "Not found"})
            return

        try:
            length = int(self.headers.get("Content-Length", "0"))

            if length <= 0 or length > 65536:
                raise ValueError()

            self.connection.settimeout(5)
            data = self.rfile.read(length)

            if len(data) != length:
                raise ValueError()

            text = data.decode("utf-8")

        except (ValueError, OSError):
            self.send_json(400, {"error": "Invalid input"})
            return

        try:
            result = scheduler.submit(text)

        except Full:
            self.send_json(503, {"error": "Queue full"})

        except FutureTimeout:
            self.send_json(504, {"error": "Inference timeout"})

        except Exception as e:
            print(e)
            self.send_json(500, {"error": "Inference failed"})

        else:
            self.send_json(200, result)


if __name__ == "__main__":
    scheduler = BatchScheduler()

    print("Model loaded successfully", flush=True)
    print("Inference server listening on port 9000", flush=True)

    ThreadingHTTPServer(
        ("127.0.0.1", 9000),
        Handler
    ).serve_forever()