# Terminal test target: rawcap.py <outfile>. Raw tty, so no Enter is needed: keeps the typed text (DEL/BS erase one
# character, Escape clears) and writes it on every read. Exits when <outfile>.stop appears.
import os, sys, tty, termios, codecs, select
out = sys.argv[1]; fd = sys.stdin.fileno(); old = termios.tcgetattr(fd); tty.setraw(fd)
dec = codecs.getincrementaldecoder('utf-8')(); text = ''
try:
    while not os.path.exists(out + '.stop'):
        if not select.select([fd], [], [], 0.2)[0]: continue
        b = os.read(fd, 1024)
        if not b: break
        for ch in dec.decode(b):
            if ch in '\x7f\x08': text = text[:-1]
            elif ch == '\x1b': text = ''
            elif ch == '\x03': raise SystemExit
            elif ch >= ' ': text += ch
        open(out, 'w').write(text)
        sys.stdout.write('\r\x1b[K' + text); sys.stdout.flush()
finally: termios.tcsetattr(fd, termios.TCSADRAIN, old)
