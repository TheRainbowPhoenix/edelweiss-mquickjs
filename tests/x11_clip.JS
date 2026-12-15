/* Native X11 regression, deliberately oversized drawing requests. */
var g=gint;
x11.setTitle("MQJS clip proof");
var sprite;
function draw(){
    var size=x11.size(),w=size[0],h=size[1];
    if(g.DWIDTH!==w || g.DHEIGHT!==h || g.width()!==w || g.height()!==h)
        throw new Error("stale compatibility dimensions");
    g.dclear(g.C_BLACK);
    x11.setClip(20,20,70,60);
    var c=g.dwindow_get();
    if(c[0]!==20||c[1]!==20||c[2]!==70||c[3]!==60)throw new Error("clip bounds");
    g.drect(-400,-400,400,400,g.C_RED);
    if(sprite===undefined){
        var pixels=[];
        for(var i=0;i<256;i++)pixels.push(g.C_GREEN);
        // Upload while the window has a nonzero clip: sprite data must
        // not inherit the window GC's clipping rectangle.
        sprite=g.image_rgb565(16,16,pixels);
    }
    g.dimage(60,45,sprite);
    x11.resetClip();
    g.dimage(5,5,sprite);
    x11.setClip(50,50,40,40);
    g.drect(0,0,w,h,g.C_WHITE); // empty clip must draw nothing
    x11.setClip(w-20,h-20,w+50,h+50);
    x11.clear(g.C_BLUE);
    x11.resetClip();
    // Make actual resize visible even on a black Xvfb desktop.
    // These are rendered by the JS client, not added by the host.
    g.dline(0,0,w-1,0,g.C_WHITE);
    g.dline(0,0,0,h-1,g.C_WHITE);
    g.dline(w-1,0,w-1,h-1,g.C_WHITE);
    g.dline(0,h-1,w-1,h-1,g.C_WHITE);
    g.dtext(82,8,g.C_WHITE,w+" x "+h);
    x11.present();
    print("DRAW "+w+" "+h);
}
draw();
while(!x11.closed()){
    var e=x11.nextEvent(250);
    if(e.type===x11.CLOSE){print("CLOSE PASS");break;}
    if(e.type===x11.EXPOSE||e.type===x11.RESIZE)draw();
    if(e.type===x11.TOUCH_DOWN)print("TOUCH "+e.x+" "+e.y);
}
