/* Native window API: redrawing on exposure and resize needs no backing pixmap. */
var g=gint;
x11.setTitle("Windowed MicroQuickJS");
function draw(){
    var size=x11.size(),w=size[0],h=size[1];
    g.dclear(g.C_BLACK);
    var l=(w/4)|0,t=(h/4)|0,r=(3*w/4)|0,b=(3*h/4)|0;
    x11.setClip(l,t,r,b);
    // Deliberately overshoot the content area: all drawing remains clipped.
    g.drect(-100,-100,w+100,h+100,g.C_BLUE);
    g.dline(0,0,w,h,g.C_RED);
    g.dline(0,h,w,0,g.C_GREEN);
    x11.resetClip();
    g.dtext(4,4,g.C_WHITE,"Local "+w+" x "+h);
    x11.present();
}
draw();
while(!x11.closed()){
    var e=x11.nextEvent(250);
    if(e.type===x11.CLOSE || (e.type===x11.KEY_DOWN && e.key===g.KEY_EXIT))break;
    if(e.type===x11.RESIZE || e.type===x11.EXPOSE)draw();
    if(e.type===x11.TOUCH_DOWN){g.dpixel(e.x,e.y,g.C_WHITE);x11.present();}
}
