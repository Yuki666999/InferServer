import onnxruntime as ort
import numpy as np
from tokenizers import Tokenizer


from pathlib import Path

weights = Path(__file__).resolve().parent / "weights"

model_path = str(weights / "model_quantized.onnx")
tokenizer_path = str(weights / "tokenizer.json")

tokenizer = Tokenizer.from_file(tokenizer_path)
tokenizer.enable_truncation(max_length=128)

session = ort.InferenceSession(
    model_path,
    providers=["CPUExecutionProvider"]
)

text = "I love this product."
encoding = tokenizer.encode(text)

inputs = {
    "input_ids": np.array([encoding.ids], dtype=np.int64),
    "attention_mask": np.array([encoding.attention_mask], dtype=np.int64)
}

logits = session.run(None, inputs)[0]

labels = ["NEGATIVE", "POSITIVE"]

print("Input:", text)
print("Result:", labels[np.argmax(logits)])