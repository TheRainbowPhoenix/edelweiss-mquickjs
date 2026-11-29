var g=gint;
var x=-1,y=-1;
g.touch_fast(1);
g.dclear(g.C_WHITE);
g.dtext(2,2,g.C_BLACK,"Fast touch | EXE clear | EXIT quit");
g.dupdate();
while(true){
    var v=g.waitevent_packed();
    var t=(v>>>19)&7;
    if(t===g.KEYEV_DOWN){
        var k=(v>>>22)&255;
        if(k===g.KEY_EXIT||k===g.KEY_ACON)break;
        if(k===g.KEY_EXE){g.dclear(g.C_WHITE);g.dupdate();x=-1;y=-1;}
    }else if(t===g.KEYEV_TOUCH_UP){x=-1;y=-1;}
    else if(t===g.KEYEV_TOUCH_DOWN||t===g.KEYEV_TOUCH_DRAG){
        var nx=v&1023,ny=(v>>>10)&511;
        if(t===g.KEYEV_TOUCH_DOWN||x<0){x=nx;y=ny;g.dpixel(x,y,g.C_BLACK);g.dupdate_rect(x,y,x,y);}
        else if(x!==nx||y!==ny){
            g.dline(x,y,nx,ny,g.C_BLACK);
            g.dupdate_rect(Math.min(x,nx),Math.min(y,ny),Math.max(x,nx),Math.max(y,ny));
            x=nx;y=ny;
        }
    }
}
g.touch_fast(0);
