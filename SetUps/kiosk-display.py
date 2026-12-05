#!/usr/bin/env python3
"""Size the kiosk on the Beagle display and keep its mouse cursor hidden."""
import ctypes as c
import time
import sys

x = c.CDLL('libX11.so.6')
P, U, I = c.c_void_p, c.c_ulong, c.c_int
x.XOpenDisplay.argtypes = [c.c_char_p]
x.XOpenDisplay.restype = P
x.XDefaultRootWindow.argtypes = [P]
x.XDefaultRootWindow.restype = U
x.XQueryTree.argtypes = [P, U, c.POINTER(U), c.POINTER(U), c.POINTER(c.POINTER(U)), c.POINTER(c.c_uint)]
x.XFetchName.argtypes = [P, U, c.POINTER(c.c_char_p)]
x.XMoveResizeWindow.argtypes = [P, U, I, I, c.c_uint, c.c_uint]
x.XFree.argtypes = [P]
x.XFlush.argtypes = [P]
x.XNoOp.argtypes = [P]
x.XSync.argtypes = [P, I]

class Attr(c.Structure):
    _fields_ = [('x', I), ('y', I), ('width', I), ('height', I), ('border_width', I), ('depth', I), ('visual', P), ('root', U), ('class_', I), ('bit_gravity', I), ('win_gravity', I), ('backing_store', I), ('backing_planes', U), ('backing_pixel', U), ('save_under', I), ('colormap', U), ('map_installed', I), ('map_state', I), ('all_event_masks', c.c_long), ('your_event_mask', c.c_long), ('do_not_propagate_mask', c.c_long), ('override_redirect', I), ('screen', P)]
x.XGetWindowAttributes.argtypes = [P, U, c.POINTER(Attr)]

display = None
for _ in range(2 if "--close" in sys.argv else 60):
    display = x.XOpenDisplay(None)
    if display:
        break
    time.sleep(0.5)
if not display:
    raise SystemExit('Display did not start')
root = x.XDefaultRootWindow(display)
for _ in range(2 if "--close" in sys.argv else 60):
    root_return, parent, children, count = U(), U(), c.POINTER(U)(), c.c_uint()
    x.XQueryTree(display, root, c.byref(root_return), c.byref(parent), c.byref(children), c.byref(count))
    window = None
    for i in range(count.value):
        name = c.c_char_p()
        if x.XFetchName(display, children[i], c.byref(name)):
            if name.value == b'Mozilla Firefox':
                window = children[i]
            x.XFree(c.cast(name, P))
        if window:
            break
    if children:
        x.XFree(c.cast(children, P))
    if window:
        break
    time.sleep(0.5)
if not window:
    raise SystemExit('Firefox window did not appear')
if '--close' in sys.argv:
    class ClientData(c.Union):
        _fields_ = [('l', c.c_long * 5), ('pad', c.c_byte * 20)]
    class ClientEvent(c.Structure):
        _fields_ = [('type', I), ('serial', U), ('send_event', I), ('display', P),
                    ('window', U), ('message_type', U), ('format', I), ('data', ClientData)]
    class Event(c.Union):
        _fields_ = [('client', ClientEvent), ('pad', c.c_long * 24)]
    x.XInternAtom.argtypes = [P, c.c_char_p, I]
    x.XInternAtom.restype = U
    x.XSendEvent.argtypes = [P, U, I, c.c_long, c.POINTER(Event)]
    event = Event()
    event.client.type = 33  # ClientMessage
    event.client.display = display
    event.client.window = window
    event.client.message_type = x.XInternAtom(display, b'WM_PROTOCOLS', 0)
    event.client.format = 32
    event.client.data.l[0] = x.XInternAtom(display, b'WM_DELETE_WINDOW', 0)
    x.XSendEvent(display, window, 0, 0, c.byref(event))
    x.XFlush(display)
    print('Sent close request to game window', flush=True)
    raise SystemExit(0)
attrs = Attr()
if x.XGetWindowAttributes(display, root, c.byref(attrs)):
    x.XMoveResizeWindow(display, window, 0, 0, attrs.width, attrs.height)
try:
    fixes = c.CDLL('libXfixes.so.3')
    fixes.XFixesHideCursor.argtypes = [P, U]
    fixes.XFixesHideCursor(display, root)
except OSError:
    pass
x.XFlush(display)
print('Kiosk window sized and cursor hidden', flush=True)
while True:
    time.sleep(2)
    # Restore full-screen size if the browser changes its window geometry.
    root_attrs, window_attrs = Attr(), Attr()
    if (x.XGetWindowAttributes(display, root, c.byref(root_attrs)) and
        x.XGetWindowAttributes(display, window, c.byref(window_attrs)) and
        (window_attrs.x != 0 or window_attrs.y != 0 or
         window_attrs.width != root_attrs.width or window_attrs.height != root_attrs.height)):
        x.XMoveResizeWindow(display, window, 0, 0, root_attrs.width, root_attrs.height)
    # Detect an exited X server rather than leaving a stale cursor-hiding helper.
    x.XNoOp(display)
    x.XSync(display, 0)
