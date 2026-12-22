# GTK test window: gtkapp.py <3.0|4.0> <outfile>. Writes its text on every change; Escape clears it.
import sys, gi
ver, out = sys.argv[1], sys.argv[2]
gi.require_version('Gtk', ver); from gi.repository import Gtk, Gdk
def save(buf, *a): open(out, 'w').write(buf.get_text(buf.get_start_iter(), buf.get_end_iter(), False))
def build(win):
    tv = Gtk.TextView(); buf = tv.get_buffer(); buf.connect('changed', save)
    def esc(keyval): 
        if keyval == Gdk.KEY_Escape: buf.set_text(''); return True
        return False
    if ver == '3.0': tv.connect('key-press-event', lambda w, e: esc(e.keyval)); win.add(tv)
    else:
        c = Gtk.EventControllerKey(); c.connect('key-pressed', lambda c, kv, kc, st: esc(kv)); tv.add_controller(c); win.set_child(tv)
    win.set_default_size(600, 300)
if ver == '3.0':
    w = Gtk.Window(title='imtest-gtk3'); build(w); w.connect('destroy', Gtk.main_quit); w.show_all(); Gtk.main()
else:
    app = Gtk.Application(application_id='imtest.gtk4')
    def act(a): w = Gtk.ApplicationWindow(application=a, title='imtest-gtk4'); build(w); w.present()
    app.connect('activate', act); app.run([])
