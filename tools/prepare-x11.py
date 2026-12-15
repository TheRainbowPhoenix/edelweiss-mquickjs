#!/usr/bin/env python3
"""Generate the X11-only stdlib and checked SH/Linux GC source copy."""
import argparse
import pathlib
import re
import make_stdlib as m

p=argparse.ArgumentParser(description=__doc__)
p.add_argument("engine",type=pathlib.Path)
p.add_argument("out",type=pathlib.Path)
p.add_argument("--sh4eb",action="store_true")
a=p.parse_args()
engine,out=a.engine,a.out
out.mkdir(parents=True,exist_ok=True)
supported=set("dclear dtext drect drect_border dpixel dline dhline dvline dcircle dellipse dpoly image_rgb565 dimage dsubimage dwindow_set dwindow_get dupdate ticks getkeyevent pollevent keydown width height wait rgb C_RGB".split())
m.GINT_PROPS="\n".join(line for line in m.GINT_PROPS.splitlines()
    if not (match:=re.search(r'JS_CFUNC_DEF\("([^"]+)"',line)) or match[1] in supported)
# Old scripts that use DWIDTH/DHEIGHT see the actual current client size.
m.GINT_PROPS=m.GINT_PROPS.replace('JS_PROP_DOUBLE_DEF("DWIDTH", 528, 0)', 'JS_CGETSET_DEF("DWIDTH", js_gint_width, js_x11_readonly)')
m.GINT_PROPS=m.GINT_PROPS.replace('JS_PROP_DOUBLE_DEF("DHEIGHT", 320, 0)', 'JS_CGETSET_DEF("DHEIGHT", js_gint_height, js_x11_readonly)')
m.GINT_PROPS += """
static const JSPropDef linux_x11_props[] = {
    JS_CFUNC_DEF("setTitle", 1, js_x11_title),
    JS_CFUNC_DEF("size", 0, js_x11_size),
    JS_CFUNC_DEF("requestSize", 2, js_x11_request_size),
    JS_CFUNC_DEF("setClip", 4, js_gint_dwindow_set),
    JS_CFUNC_DEF("clip", 0, js_gint_dwindow_get),
    JS_CFUNC_DEF("resetClip", 0, js_x11_reset_clip),
    JS_CFUNC_DEF("clear", 1, js_x11_clear),
    JS_CFUNC_DEF("present", 0, js_gint_dupdate),
    JS_CFUNC_DEF("nextEvent", 1, js_x11_next_event),
    JS_CFUNC_DEF("closed", 0, js_x11_closed),
    JS_CFUNC_DEF("close", 0, js_x11_close),
    JS_PROP_DOUBLE_DEF("NONE", 0, 0),
    JS_PROP_DOUBLE_DEF("KEY_DOWN", 1, 0),
    JS_PROP_DOUBLE_DEF("KEY_UP", 2, 0),
    JS_PROP_DOUBLE_DEF("TOUCH_DOWN", 5, 0),
    JS_PROP_DOUBLE_DEF("TOUCH_DRAG", 6, 0),
    JS_PROP_DOUBLE_DEF("TOUCH_UP", 7, 0),
    JS_PROP_DOUBLE_DEF("EXPOSE", 8, 0),
    JS_PROP_DOUBLE_DEF("RESIZE", 9, 0),
    JS_PROP_DOUBLE_DEF("CLOSE", 10, 0),
    JS_PROP_END,
};
static const JSClassDef linux_x11_obj = JS_OBJECT_DEF("x11", linux_x11_props);
static const JSPropDef linux_net_props[] = {
    JS_CFUNC_DEF("get", 1, js_net_get),
    JS_PROP_END,
};
static const JSClassDef linux_net_obj = JS_OBJECT_DEF("net", linux_net_props);
"""
p=out/"port_stdlib.c"
m.prepare(engine/"mqjs_stdlib.c",p)
s=p.read_text()
marker='JS_PROP_CLASS_DEF("gint", &exword_gint_obj),'
assert s.count(marker)==1
p.write_text(s.replace(marker,marker+'\n    JS_PROP_CLASS_DEF("x11", &linux_x11_obj),\n    JS_PROP_CLASS_DEF("net", &linux_net_obj),'))
if a.sh4eb:
    s=(engine/"mquickjs.c").read_text()
    a=s.index("static JSValue js_value_from_pval(")
    b=s.index("static void gc_thread_pointer(",a)
    preamble=s[a:b]
    assert "return JS_VALUE_FROM_PTR(pval);" in preamble and "return JS_VALUE_TO_PTR(val);" in preamble
    # On 32-bit big-endian Linux, user pointers have bit 31 clear.
    # The GC's temporary reference chain must use the native gc_mark bit,
    # not the low pointer tag (which can also occur in a block header).
    preamble=preamble.replace("return JS_VALUE_FROM_PTR(pval);",
        "assert(!((uintptr_t)pval & 0x80000000u));\n    return JS_VALUE_FROM_PTR(pval) | 0x80000000u;")
    preamble=preamble.replace("return JS_VALUE_TO_PTR(val);","return JS_VALUE_TO_PTR(val & 0x7fffffffu);")
    s=s[:a]+preamble+s[b:]
    a=s.index("static void gc_update_threaded_pointers(")
    b=s.index("\n}",a)+2
    part=s[a:b]
    assert part.count("JS_IsPtr(val)")==2
    s=s[:a]+part.replace("JS_IsPtr(val)","(val & 0x80000000u)")+s[b:]
    (out/"mquickjs.c").write_text(s)
else:
    (out/"mquickjs.c").write_text((engine/"mquickjs.c").read_text())
