#!/usr/bin/env python3
"""Real X11 pixel, resize, sibling isolation and ICCCM-close regression."""
import os
from pathlib import Path
import subprocess
import sys
import time
from Xlib import X, display, protocol
from PIL import ImageGrab, ImageChops

exe=Path(sys.argv[1]).resolve()
out=Path(sys.argv[2]).resolve()
out.mkdir(parents=True,exist_ok=True)
script=Path(__file__).with_name("x11_clip.JS")
d=display.Display()
root=d.screen().root
RED,GREEN,BLUE,BLACK,YELLOW=0xff0000,0x00ff00,0x0000ff,0,0xffff00
# Independent X client window with a sentinel color. It overlaps the
# runtime window, so the server must enforce sibling clipping as well.
neighbor=root.create_window(175,70,80,80,0,d.screen().root_depth,
                            X.InputOutput,X.CopyFromParent,background_pixel=YELLOW)
neighbor.set_wm_name("Independent X11 neighbor")
neighbor.map()
d.sync()
log=out/"window-test.log"
with log.open("w") as f:
    p=subprocess.Popen([str(exe),str(script)],stdout=f,stderr=subprocess.STDOUT)
    def wait(fn,seconds=15):
        end=time.monotonic()+seconds
        while time.monotonic()<end:
            if p.poll() is not None:
                raise RuntimeError(f"runtime exited {p.returncode}: {log.read_text()}")
            d.sync()
            value=fn()
            if value:return value
            time.sleep(.1)
        raise AssertionError(f"timeout: {log.read_text()}")
    def find():
        return next((w for w in root.query_tree().children
                     if w.get_wm_name()=="MQJS clip proof"),None)
    def px(x,y):
        im=root.get_image(x,y,1,1,X.ZPixmap,0xffffffff)
        return int.from_bytes(im.data[:4],sys.byteorder)&0xffffff
    def screenshot(name):
        image=ImageGrab.grab(xdisplay=os.environ["DISPLAY"]).convert("RGB")
        image.save(out/name)
        return image
    try:
        win=wait(find)
        win.configure(x=0,y=0,stack_mode=X.Below)
        d.sync()
        wait(lambda:"DRAW 240 200" in log.read_text())
        def proof(w,h):
            return all(px(x,y)==c for x,y,c in [
                (5,5,GREEN),(19,25,BLACK),(21,20,RED),
                (69,59,GREEN),(70,59,BLACK),(80,20,BLACK),
                (w-2,h-2,BLUE),(w-21,h-2,BLACK),
                (200,100,YELLOW)])
        wait(lambda:proof(240,200))
        clipped=screenshot("clipped-window.png")
        win.configure(width=320,height=240)
        d.sync()
        wait(lambda:"DRAW 320 240" in log.read_text())
        wait(lambda:proof(320,240))
        resized=screenshot("resized-window.png")
        assert ImageChops.difference(clipped,resized).getbbox(),"identical resize evidence"
        assert px(319,0)==0xffffff and px(319,239)==0xffffff,"resized frame missing"
        # Expose the client again after moving the independent sibling.
        neighbor.configure(x=330,y=70)
        d.sync()
        wait(lambda:px(200,100)==BLACK and px(350,100)==YELLOW)
        exposed=screenshot("exposed-window.png")
        assert ImageChops.difference(resized,exposed).getbbox(),"identical expose evidence"
        # X11 button event is relative to the application's window.
        e=protocol.event.ButtonPress(time=X.CurrentTime,root=root,window=win,
            child=X.NONE,root_x=31,root_y=42,event_x=31,event_y=42,
            state=0,detail=1,same_screen=1)
        win.send_event(e,event_mask=X.ButtonPressMask)
        d.flush()
        wait(lambda:"TOUCH 31 42" in log.read_text())
        # Standard window-manager close request, not process termination.
        close=protocol.event.ClientMessage(window=win,
            client_type=d.intern_atom("WM_PROTOCOLS"),
            data=(32,[d.intern_atom("WM_DELETE_WINDOW"),X.CurrentTime,0,0,0]))
        win.send_event(close,event_mask=0)
        d.flush()
        assert p.wait(timeout=10)==0,log.read_text()
        assert "CLOSE PASS" in log.read_text(),log.read_text()
        assert px(350,100)==YELLOW
        print("MQJS X11 CLIP RESIZE EXPOSE SIBLING INPUT CLOSE PASS")
    finally:
        if p.poll() is None:
            screenshot("failure.png")
            p.terminate()
            try:p.wait(timeout=5)
            except subprocess.TimeoutExpired:p.kill();p.wait()
        neighbor.destroy()
        d.close()
