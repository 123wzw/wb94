#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
OCR Service - 常驻内存的 OCR 服务进程
通过 stdin/stdout JSON 协议与 C++ Qt 端通信
协议格式：
  请求 (stdin, 单行 JSON):
    {"id": 1, "action": "ocr", "image": "path.png", "lang": "chi_sim+eng"}
    {"id": 2, "action": "export_docx", "text": "...", "output": "out.docx"}
    {"id": 9, "action": "ping"}
    {"id": 0, "action": "exit"}
  响应 (stdout, 单行 JSON):
    {"id": 1, "ok": true,  "data": "...识别结果..."}
    {"id": 2, "ok": false, "error": "...错误信息..."}
"""

import sys
import os
import io
import json
import codecs
import time
import signal

try:
    import pytesseract
    from PIL import Image
except ImportError as e:
    print(json.dumps({"ok": False, "error": f"Missing library: {e}"}, ensure_ascii=False),
          flush=True)
    sys.exit(1)

try:
    from docx import Document
    from docx.shared import Pt
    from docx.enum.text import WD_PARAGRAPH_ALIGNMENT
    DOCX_AVAILABLE = True
except ImportError:
    DOCX_AVAILABLE = False


def setup_tesseract():
    if sys.platform.startswith('win'):
        for p in [
            r'C:\Program Files\Tesseract-OCR\tesseract.exe',
            r'C:\Program Files (x86)\Tesseract-OCR\tesseract.exe',
            r'C:\Users\%s\AppData\Local\Programs\Tesseract-OCR\tesseract.exe' % os.environ.get('USERNAME', ''),
        ]:
            if os.path.exists(p):
                pytesseract.pytesseract.tesseract_cmd = p
                return True
    return True


setup_tesseract()


def log(msg):
    print(f"[ocr_service {time.strftime('%H:%M:%S')}] {msg}", file=sys.stderr, flush=True)


def do_ocr(image_path, lang):
    if not os.path.exists(image_path):
        return False, f"Image not found: {image_path}"
    try:
        image = Image.open(image_path)
        if image.mode != 'L':
            image = image.convert('L')
        custom_config = r'--oem 3 --psm 6'
        text = pytesseract.image_to_string(image, lang=lang, config=custom_config)
        return True, text
    except pytesseract.TesseractNotFoundError:
        return False, ("Tesseract not installed or in PATH. "
                       "Download: https://github.com/UB-Mannheim/tesseract/wiki")
    except pytesseract.TesseractError as e:
        return False, f"Tesseract error: {e}"
    except Exception as e:
        return False, f"OCR error: {e}"


def do_export_docx(text_content, output_path):
    if not DOCX_AVAILABLE:
        return False, "python-docx not installed. Run: pip install python-docx"
    try:
        doc = Document()
        for para_text in text_content.split('\n'):
            if para_text.strip():
                p = doc.add_paragraph()
                run = p.add_run(para_text)
                try:
                    run.font.name = 'SimSun'
                except Exception:
                    pass
                run.font.size = Pt(11)
        doc.save(output_path)
        return True, "OK"
    except Exception as e:
        return False, f"DOCX export error: {e}"


def handle_request(req):
    try:
        rid = req.get("id", -1)
        action = req.get("action", "")
    except Exception:
        return {"ok": False, "error": "Invalid request format"}

    if action == "ping":
        return {"id": rid, "ok": True, "data": "pong"}

    elif action == "ocr":
        image = req.get("image", "")
        lang = req.get("lang", "chi_sim+eng")
        ok, data = do_ocr(image, lang)
        return {"id": rid, "ok": ok, "data": data if ok else "", "error": "" if ok else data}

    elif action == "export_docx":
        text = req.get("text", "")
        output = req.get("output", "")
        ok, msg = do_export_docx(text, output)
        return {"id": rid, "ok": ok, "data": msg if ok else "", "error": "" if ok else msg}

    elif action == "exit" or action == "quit":
        return {"id": rid, "ok": True, "data": "bye", "__exit__": True}

    else:
        return {"id": rid, "ok": False, "error": f"Unknown action: {action}"}


def main():
    log("OCR Service started (PID %d). Waiting for requests..." % os.getpid())

    def on_signal(signum, frame):
        log(f"Signal {signum} received, shutting down.")
        sys.exit(0)

    try:
        signal.signal(signal.SIGINT, on_signal)
        signal.signal(signal.SIGTERM, on_signal)
    except Exception:
        pass

    reader = io.TextIOWrapper(sys.stdin.buffer, encoding='utf-8', errors='replace')

    while True:
        try:
            line = reader.readline()
            if not line:
                log("stdin closed, exiting.")
                break
            line = line.strip()
            if not line:
                continue

            try:
                req = json.loads(line)
            except json.JSONDecodeError as e:
                print(json.dumps({"ok": False, "error": f"JSON parse error: {e}"},
                                 ensure_ascii=False), flush=True)
                continue

            resp = handle_request(req)
            should_exit = resp.pop("__exit__", False)
            try:
                print(json.dumps(resp, ensure_ascii=False), flush=True)
            except Exception as e:
                print(json.dumps({"id": resp.get("id", -1), "ok": False,
                                  "error": f"Response encode error: {e}"},
                                 ensure_ascii=False), flush=True)

            if should_exit:
                log("Exit requested, shutting down.")
                break

        except KeyboardInterrupt:
            log("KeyboardInterrupt, exiting.")
            break
        except Exception as e:
            log(f"Unexpected error in main loop: {e}")
            try:
                print(json.dumps({"ok": False, "error": f"Fatal: {e}"},
                                 ensure_ascii=False), flush=True)
            except Exception:
                pass

    log("OCR Service stopped.")


if __name__ == '__main__':
    main()
