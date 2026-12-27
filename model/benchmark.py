import http.client
import time
import math
import sys

from concurrent.futures import ThreadPoolExecutor
from collections import Counter


def request(path):
    start = time.perf_counter()
    conn = http.client.HTTPConnection(
        "127.0.0.1", 8080, timeout=15
    )

    try:
        if path == "/infer":
            conn.request(
                "POST",
                path,
                body="I love this product."
            )
        else:
            conn.request("GET", path)

        response = conn.getresponse()
        response.read()
        status = response.status

    except Exception as e:
        status = type(e).__name__

    finally:
        conn.close()

    elapsed = (time.perf_counter() - start) * 1000
    return status, elapsed


def benchmark(path, total, concurrency):
    # Warm up
    for _ in range(5):
        status, _ = request(path)

        if status != 200:
            print("Warm-up failed:", status)
            return

    start = time.perf_counter()

    with ThreadPoolExecutor(max_workers=concurrency) as pool:
        results = list(pool.map(request, [path] * total))

    duration = time.perf_counter() - start

    counts = Counter(status for status, _ in results)

    times = sorted(
        elapsed for status, elapsed in results
        if status == 200
    )

    print("Path:", path)
    print("Concurrency:", concurrency)
    print("Total requests:", total)
    print("Successful requests:", len(times))
    print("Status counts:", counts)
    print("QPS:", round(len(times) / duration, 2))

    if times:
        print("Average latency:", round(sum(times) / len(times), 2), "ms")
        print("P95 latency:", round(times[math.ceil(len(times) * 0.95) - 1], 2), "ms")
        print("Maximum latency:", round(max(times), 2), "ms")


benchmark(sys.argv[1], int(sys.argv[2]), int(sys.argv[3]))