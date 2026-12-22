# Typing test runner: run.py <target> <delay_ms> [cases file] [rounds]
# Opens one test window, types each case word by word with the virtual keyboard, checks the focused window before
# every word (stops at once if focus moved), and compares the window's text with the Vikey core's own output.
# No Enter is ever typed. follow_mouse is set to 0 for the run and restored after.
import json, os, subprocess, sys, time, signal
HERE = os.path.dirname(os.path.abspath(__file__)); OUT = os.path.join(HERE, 'out'); os.makedirs(OUT, exist_ok=True)
ELECTRON = os.environ.get('ELECTRON', 'electron')
target, delay = sys.argv[1], int(sys.argv[2])
cases = [l.rstrip('\n') for l in open(sys.argv[3] if len(sys.argv) > 3 else os.path.join(HERE, 'cases.txt')) if l.strip()]
rounds = int(sys.argv[4]) if len(sys.argv) > 4 else 1
outf = os.path.join(OUT, target + '.txt')
E = dict(os.environ, IMN=target)
LAUNCH = {
  'ewl':    ([ELECTRON, '--no-sandbox', '--ozone-platform=wayland', '--enable-wayland-ime', '--wayland-text-input-version=3', os.path.join(HERE, 'eapp')], 'imtest-ewl'),
  'ewlac':  ([ELECTRON, '--no-sandbox', '--ozone-platform=wayland', '--enable-wayland-ime', '--wayland-text-input-version=3', os.path.join(HERE, 'eapp')], 'imtest-ewlac'),
  'ex11':   ([ELECTRON, '--no-sandbox', '--ozone-platform=x11', os.path.join(HERE, 'eapp')], 'imtest-ex11'),
  'ex11ac': ([ELECTRON, '--no-sandbox', '--ozone-platform=x11', os.path.join(HERE, 'eapp')], 'imtest-ex11ac'),
  'gtk3':   (['python3', '-I', os.path.join(HERE, 'gtkapp.py'), '3.0', outf], 'imtest-gtk3'),
  'gtk4':   (['python3', '-I', os.path.join(HERE, 'gtkapp.py'), '4.0', outf], 'imtest-gtk4'),
  'ghostty':(['ghostty', '--title=imtest-ghostty', '-e', 'python3', '-I', os.path.join(HERE, 'rawcap.py'), outf], 'imtest-ghostty'),
}
if target.endswith('ac'): E['IMAC'] = '1'
if target.startswith('ex11'): E.pop('GTK_IM_MODULE', None)   # like OpenBot: no IM variables, GTK's default (ibus frontend)
# The fcitx5 frontend each target must reach: the test only stands for a real app if it takes that app's path
# (ex11 = OpenBot: ibus; a test once ran ex11 over dbus and its 6/6 meant nothing). EXPECT_FE overrides.
FRONTEND = {'ewl': 'wayland_v2', 'ewlac': 'wayland_v2', 'ex11': 'ibus', 'ex11ac': 'ibus', 'gtk4': 'wayland_v2', 'ghostty': 'wayland_v2'}
def focused_frontend():
    out = subprocess.run(['busctl', '--user', 'call', 'org.fcitx.Fcitx5', '/controller', 'org.fcitx.Fcitx.Controller1', 'DebugInfo'], capture_output=True, text=True).stdout
    return [l.split('frontend:')[1].split()[0] for l in out.split('\\n') if 'focus:1' in l and 'frontend:' in l]
def hc(*a): return subprocess.run(['hyprctl', *a], capture_output=True, text=True).stdout
def clients(): return json.loads(hc('clients', '-j'))
def active(): 
    try: return json.loads(hc('activewindow', '-j'))
    except Exception: return {}
def core_expect(seq):   # the same core for the whole run, like the live session: warm-up, then Escape + case each time
    out = subprocess.run([os.path.join(HERE, '..', 'build', 'coretest'), 'w\\b', *('\\e' + c for c in seq)], capture_output=True, text=True).stdout
    return [l[4:] for l in out.split('\n') if l.startswith('out=')][1:]
server = None
if target.startswith('e'):
    if subprocess.run(['curl', '-s', '-o', '/dev/null', 'http://127.0.0.1:8765/']).returncode != 0:
        server = subprocess.Popen(['python3', '-I', os.path.join(HERE, 'page.py'), OUT]); time.sleep(0.7)
cmd, title = LAUNCH[target]
if os.path.exists(outf): os.replace(outf, outf + '.old')
app = subprocess.Popen(cmd, env=E, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, start_new_session=True)
fm = hc('getoption', 'input:follow_mouse', '-j'); fm = json.loads(fm).get('int', 1)
hc('keyword', 'input:follow_mouse', '0')
kb = None; results = []; addr = None
try:
    for _ in range(80):
        time.sleep(0.25); w = [c for c in clients() if c['title'] == title]
        if w: addr = w[0]['address']; break
    if not addr: raise SystemExit(f'no window {title}')
    time.sleep(1.5); hc('dispatch', 'focuswindow', 'address:' + addr); time.sleep(0.6)
    kb = subprocess.Popen([os.path.join(HERE, 'vkbd'), '-d', str(delay)], stdin=subprocess.PIPE, stdout=subprocess.PIPE, text=True)
    assert kb.stdout.readline().strip() == 'ready'
    def send(line):
        a = active()
        if a.get('address') != addr: raise SystemExit(f"STOP: focus moved to {a.get('class')!r} {a.get('title')!r}")
        kb.stdin.write(line + '\n'); kb.stdin.flush(); assert kb.stdout.readline().strip() == 'ok'
    def text(): 
        try: return open(outf, encoding='utf-8').read()
        except FileNotFoundError: return ''
    expect = core_expect(cases * rounds)
    send('w\\b'); time.sleep(0.4)  # warm-up word, not scored
    fe, want_fe = focused_frontend(), os.environ.get('EXPECT_FE', FRONTEND.get(target))
    if want_fe and fe != [want_fe]: raise SystemExit(f'STOP: {target} must reach fcitx5 over {want_fe}, focused input contexts use {fe}')
    for r in range(rounds):
        for c in cases:
            send('\\e'); time.sleep(0.3)
            i = 0
            while i < len(c):   # one key per line: the focus is checked before every key
                n = 2 if c[i] == '\\' else 1; send(c[i:i + n]); i += n
            time.sleep(0.6)
            got, want = text(), expect[len(results)]
            if target.startswith('ghostty'): got, want = got.rstrip(), want.rstrip()
            results.append((got == want, want, got))
finally:
    if kb: kb.stdin.close(); kb.wait(5)
    hc('keyword', 'input:follow_mouse', str(fm))
    open(outf + '.stop', 'w').close(); time.sleep(0.5); os.unlink(outf + '.stop')
    if addr and any(c['address'] == addr for c in clients()): hc('dispatch', 'closewindow', 'address:' + addr)
    try: os.killpg(app.pid, signal.SIGTERM)
    except ProcessLookupError: pass
    if server: server.terminate()
ok = sum(r[0] for r in results)
print(f'{target} d={delay}: {ok}/{len(results)}')
for good, want, got in results:
    if not good: print(f'  want {want!r}\n  got  {got!r}')
