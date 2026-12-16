"""Embed the wasm build into the single-file HTML shell (works from file://, in a WebView, or on any web host)."""
import base64, sys
shell, wasm, out = sys.argv[1:4]
html = open(shell, encoding="utf-8").read()
b64 = base64.b64encode(open(wasm, "rb").read()).decode()
assert "__WASM_BASE64__" in html
open(out, "w", encoding="utf-8").write(html.replace("__WASM_BASE64__", b64))
