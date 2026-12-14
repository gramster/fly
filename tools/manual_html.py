"""Render the offline Fly manual with Python-Markdown."""
from pathlib import Path

import markdown

DOCS = Path(__file__).resolve().parents[1] / "docs"
HEADER = """<!doctype html><html lang='en'><head><meta charset='utf-8'><meta name='viewport' content='width=device-width,initial-scale=1'><title>Fly user manual</title><style>:root{color-scheme:light dark}body{margin:0;font:16px/1.6 system-ui,sans-serif}main{max-width:980px;margin:0 auto;padding:24px 16px 80px}img{max-width:100%;height:auto;border:1px solid #8884;border-radius:6px;margin:12px 0 4px}table{border-collapse:collapse;display:block;overflow-x:auto}th,td{border:1px solid #8886;padding:6px 10px;vertical-align:top}code,pre{background:#8882;border-radius:4px}pre{padding:10px;overflow-x:auto}blockquote{border-left:4px solid #58f;margin:12px 0;padding:4px 14px;background:#8881}</style></head><body><main>"""


def main():
    source = (DOCS / "MANUAL.md").read_text(encoding="utf-8")
    body = markdown.markdown(source, extensions=["toc", "tables", "fenced_code", "sane_lists"])
    (DOCS / "MANUAL.html").write_text(
        HEADER + body + "</main></body></html>\n", encoding="utf-8")


if __name__ == "__main__":
    main()
