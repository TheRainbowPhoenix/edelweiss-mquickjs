var g=gint,x=-1,y=-1,level=2;
g.touch_fast(1);
g.touch_stabilize(level);
function banner(){
 g.drect(0,0,500,17,g.C_WHITE);
 g.dtext(2,2,g.C_BLACK,"Touch | EXE stabilize "+level+"/4 | DEL clear | EXIT quit");
 g.dupdate_rect(0,0,500,17);
}
g.dclear(g.C_WHITE);
g.dtext(2,2,g.C_BLACK,"Touch | EXE stabilize "+level+"/4 | DEL clear | EXIT quit");
g.dupdate();
while(true){
 var v=g.waitevent_packed();
 var t=(v>>>19)&7;
 if(t===1){
  var k=(v>>>22)&255;
  if(k===116||k===7)break;
  if(k===21){level=(level+1)%5;g.touch_stabilize(level);banner();}
  if(k===68){g.dclear(g.C_WHITE);banner();g.dupdate();x=-1;y=-1;}
 }else if(t===7){x=-1;y=-1;}
 else if(t===5||t===6){
  var nx=v&1023,ny=(v>>>10)&511;
  if(t===5||x<0){x=nx;y=ny;g.dpixel(x,y,g.C_BLACK);g.dupdate_rect(x,y,x,y);}
  else if(x!==nx||y!==ny){
   g.dline(x,y,nx,ny,g.C_BLACK);
   g.dupdate_rect(x<nx?x:nx,y<ny?y:ny,x>nx?x:nx,y>ny?y:ny);
   x=nx;y=ny;
  }
 }
}
g.touch_stabilize(0);
g.touch_fast(0);
