"""Заглушка OpenAI-совместимого сервера для проверки ИИ в PosFiles.

Отвечает на POST /v1/chat/completions готовой командой и пишет запрос в лог,
чтобы видеть, что именно ушло модели. Запуск:

    python tools/ai_stub.py --port 8765 --answer "echo stub-works" --log %TEMP%\\ai-stub.log
"""

import argparse
import json
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, default=8765)
    ap.add_argument("--answer", default="echo stub-works")
    ap.add_argument("--log", default="")
    args = ap.parse_args()

    class Handler(BaseHTTPRequestHandler):
        def do_POST(self) -> None:  # noqa: N802 (имя задано базовым классом)
            length = int(self.headers.get("Content-Length", "0") or 0)
            body = self.rfile.read(length).decode("utf-8", "replace")
            if args.log:
                with open(args.log, "a", encoding="utf-8") as fh:
                    fh.write(f"--- {time.strftime('%H:%M:%S')} {self.path}\n{body}\n")
            payload = {
                "choices": [
                    {
                        "index": 0,
                        "message": {"role": "assistant", "content": args.answer},
                        "finish_reason": "stop",
                    }
                ],
                "usage": {"prompt_tokens": 10, "completion_tokens": 5, "total_tokens": 15},
            }
            data = json.dumps(payload, ensure_ascii=False).encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "application/json; charset=utf-8")
            self.send_header("Content-Length", str(len(data)))
            self.end_headers()
            self.wfile.write(data)

        def log_message(self, *a) -> None:  # без шума в консоли
            return

    srv = ThreadingHTTPServer(("127.0.0.1", args.port), Handler)
    print(f"stub on http://127.0.0.1:{args.port}/v1, answer={args.answer!r}", flush=True)
    srv.serve_forever()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
