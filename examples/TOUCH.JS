var g=gint;
var x=-1,y=-1;
g.touch_fast(1);
g.dclear(g.C_WHITE);
g.dtext(2,2,g.C_BLACK,"Fast touch | EXE clear | EXIT quit");
g.dupdate();
while(true){
    var e=g.getkeyevent(0);
    if(e.type===g.KEYEV_DOWN){
        if(e.key===g.KEY_EXIT||e.key===g.KEY_ACON)break;
        if(e.key===g.KEY_EXE){g.dclear(g.C_WHITE);g.dupdate();x=-1;y=-1;}
    }else if(e.type===g.KEYEV_TOUCH_UP){x=-1;y=-1;}
    else if(e.type===g.KEYEV_TOUCH_DOWN||e.type===g.KEYEV_TOUCH_DRAG){
        if(e.type===g.KEYEV_TOUCH_DOWN||x<0){x=e.x;y=e.y;g.dpixel(x,y,g.C_BLACK);g.dupdate_rect(x,y,x,y);}
        else if(x!==e.x||y!==e.y){
            g.dline(x,y,e.x,e.y,g.C_BLACK);
            g.dupdate_rect(Math.min(x,e.x),Math.min(y,e.y),Math.max(x,e.x),Math.max(y,e.y));
            x=e.x;y=e.y;
        }
    }
}
g.touch_fast(0);
