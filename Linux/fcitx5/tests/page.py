# Test page server for the typing tests: GET /?n=<name> is a textarea; /?n=<name>&ac=1 is a one-line input that
# autocompletes inline like a browser address bar (the suggestion's tail is selected). Escape clears the field.
# The field's value is POSTed to <outdir>/<name>.txt after each change.
import http.server, sys, os, urllib.parse
OUT = sys.argv[1]
PAGE = """<!doctype html><meta charset=utf-8><title>imtest</title><body style="margin:0">
<textarea id=t style="width:100vw;height:100vh;font-size:28px"></textarea>
<input id=a style="display:none;width:96vw;font-size:28px">
<script>
const q = new URLSearchParams(location.search), n = q.get('n') || 'x', ac = q.get('ac') === '1';
const t = document.getElementById(ac ? 'a' : 't'); if (ac) { document.getElementById('t').remove(); t.style.display = ''; }
const post = () => fetch('/v?n=' + n, {method: 'POST', body: t.value});
const words = ['tooling.dev', 'tien.vn', 'hoc-online.vn', 'nguoi.com'];
t.addEventListener('keydown', e => { if (e.key === 'Escape') { t.value = ''; post(); } });
let tm; t.addEventListener('input', e => {
  if (ac && e.inputType && e.inputType.startsWith('insert') && t.selectionStart === t.value.length) {
    const typed = t.value, w = words.find(w => w.startsWith(typed) && w.length > typed.length);
    if (w) { t.value = w; t.setSelectionRange(typed.length, w.length); }
  }
  clearTimeout(tm); tm = setTimeout(post, 50);
});
document.title = 'imtest-' + n; t.focus();
</script>""".encode()
class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_GET(self):
        self.send_response(200); self.send_header('Content-Type', 'text/html; charset=utf-8'); self.end_headers(); self.wfile.write(PAGE)
    def do_POST(self):
        q = urllib.parse.parse_qs(urllib.parse.urlparse(self.path).query); n = os.path.basename(q.get('n', ['x'])[0])
        body = self.rfile.read(int(self.headers.get('Content-Length', 0)))
        open(os.path.join(OUT, n + '.txt'), 'wb').write(body); self.send_response(204); self.end_headers()
http.server.ThreadingHTTPServer(('127.0.0.1', 8765), H).serve_forever()
