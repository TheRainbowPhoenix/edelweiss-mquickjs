/* Native X11 client backend, derived from the DP5 Linux adapter.
 * Every graphics request targets this client's own window or sprite.
 * X11 supplies sibling/child clipping; no root writes or screen takeover. */
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include "x11_clip.h"
#include <X11/keysym.h>
#include <arpa/inet.h>
#include <netdb.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <poll.h>
#include <fcntl.h>
#include <unistd.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include "mquickjs.h"

static Display *d;
static Window win;
static GC gc, sprite_gc;
static Atom wm_delete, wm_protocols;
static int w=240,h=200,closing,pen, destroyed;
static struct qjs_clip clip;
enum { EV_NONE=0, EV_DOWN=1, EV_UP=2, EV_TOUCH_DOWN=5,
       EV_TOUCH_DRAG=6, EV_TOUCH_UP=7, EV_EXPOSE=8, EV_RESIZE=9, EV_CLOSE=10 };
static void update_clip(void) { qjs_clip_apply(d,gc,&clip,w,h); }
static int clamp(int x,int a,int b){return x<a?a:x>b?b:x;}
static int coords(const int *v,int n){
    for(int i=0;i<n;i++)if(v[i]<-4096||v[i]>4096)return -1;
    return 0;
}
static uint32_t milliseconds(void){
    struct timespec t;clock_gettime(CLOCK_MONOTONIC,&t);
    return (uint32_t)((uint64_t)t.tv_sec*1000+t.tv_nsec/1000000);
}
static unsigned char held[256];
static struct {Pixmap p;int w,h;} sprites[24];
static unsigned nsprites, sprite_bytes;
static int args(JSContext *ctx,int n,JSValue *a,int *v,int count)
{
    if(n<count)return -1;
    for(int i=0;i<count;i++)if(JS_ToInt32(ctx,&v[i],a[i]))return -1;
    return 0;
}
static JSValue bad(JSContext *ctx){return JS_ThrowTypeError(ctx,"invalid gint arguments");}
static unsigned long pixel(int color)
{
    unsigned v=(unsigned)color&65535;
    Visual *vis=DefaultVisual(d,DefaultScreen(d));
    unsigned long masks[]={vis->red_mask,vis->green_mask,vis->blue_mask};
    unsigned vals[]={v>>11,(v>>5)&63,v&31},max[]={31,63,31};
    unsigned long p=0;
    for(int i=0;i<3;i++){
        unsigned long m=masks[i];int shift=0;
        if(!m)continue;
        while(!(m&1)){m>>=1;shift++;}
        p|=((vals[i]*m/max[i])<<shift)&masks[i];
    }
    return p;
}
static void color(int c){XSetForeground(d,gc,pixel(c));}
static void fill_rect(int x1,int y1,int x2,int y2,int c){
    if(c<0||x2<x1||y2<y1||destroyed)return;
    color(c);XFillRectangle(d,win,gc,x1,y1,x2-x1+1,y2-y1+1);
}
static void sort_pair(int *a,int *b){if(*a>*b){int t=*a;*a=*b;*b=t;}}
static JSValue int_array(JSContext *ctx,const int *v,int n){
    JSGCRef ref;JSValue *o=JS_PushGCRef(ctx,&ref);*o=JS_NewArray(ctx,n);
    if(!JS_IsException(*o))for(int i=0;i<n;i++){
        if(JS_IsException(JS_SetPropertyUint32(ctx,*o,i,JS_NewInt32(ctx,v[i])))){
            *o=JS_EXCEPTION;break;
        }
    }
    return JS_PopGCRef(ctx,&ref);
}
#define FN(name) static JSValue js_gint_##name(JSContext *ctx,JSValue *this_val,int argc,JSValue *argv)
/* Legacy dclear clears this entire client, not the physical LCD.
 * All other drawing obeys the half-open local clip. */
FN(dclear){
    int v[1]={65535};if(argc&&args(ctx,argc,argv,v,1))return bad(ctx);
    if(v[0]<0||destroyed)return JS_UNDEFINED;
    XSetClipMask(d,gc,None);fill_rect(0,0,w-1,h-1,v[0]);update_clip();return JS_UNDEFINED;
}
FN(dline){int v[5];if(args(ctx,argc,argv,v,5)||coords(v,4))return bad(ctx);if(v[4]>=0&&!destroyed){color(v[4]);XDrawLine(d,win,gc,v[0],v[1],v[2],v[3]);}return JS_UNDEFINED;}
FN(dpixel){int v[3];if(args(ctx,argc,argv,v,3)||coords(v,2))return bad(ctx);if(v[2]>=0&&!destroyed){color(v[2]);XDrawPoint(d,win,gc,v[0],v[1]);}return JS_UNDEFINED;}
FN(drect){int v[5];if(args(ctx,argc,argv,v,5)||coords(v,4))return bad(ctx);sort_pair(v,v+2);sort_pair(v+1,v+3);fill_rect(v[0],v[1],v[2],v[3],v[4]);return JS_UNDEFINED;}
FN(drect_border){
    int v[7];if(args(ctx,argc,argv,v,7)||coords(v,4)||v[5]<0||v[5]>4096)return bad(ctx);
    sort_pair(v,v+2);sort_pair(v+1,v+3);
    int x=v[0],y=v[1],r=v[2],b=v[3],n=v[6]<0?0:v[5];
    if(n){fill_rect(x,y,r,clamp(y+n-1,y,b),v[6]);fill_rect(x,clamp(b-n+1,y,b),r,b,v[6]);
        fill_rect(x,y+n,clamp(x+n-1,x,r),b-n,v[6]);fill_rect(clamp(r-n+1,x,r),y+n,r,b-n,v[6]);}
    fill_rect(x+n,y+n,r-n,b-n,v[4]);return JS_UNDEFINED;
}
FN(dhline){int v[2];if(args(ctx,argc,argv,v,2)||coords(v,1))return bad(ctx);fill_rect(0,v[0],w-1,v[0],v[1]);return JS_UNDEFINED;}
FN(dvline){int v[2];if(args(ctx,argc,argv,v,2)||coords(v,1))return bad(ctx);fill_rect(v[0],0,v[0],h-1,v[1]);return JS_UNDEFINED;}
static void ellipse(int x,int y,int r,int b,int fill,int border){
    if(destroyed)return;
    if(r==x||b==y){fill_rect(x,y,r,b,border>=0?border:fill);return;}
    if(fill>=0){color(fill);XFillArc(d,win,gc,x,y,r-x+1,b-y+1,0,360*64);}
    if(border>=0){color(border);XDrawArc(d,win,gc,x,y,r-x,b-y,0,360*64);}
}
FN(dcircle){int v[5];if(args(ctx,argc,argv,v,5)||coords(v,2)||v[2]<0||v[2]>4096)return bad(ctx);ellipse(v[0]-v[2],v[1]-v[2],v[0]+v[2],v[1]+v[2],v[3],v[4]);return JS_UNDEFINED;}
FN(dellipse){int v[6];if(args(ctx,argc,argv,v,6)||coords(v,4))return bad(ctx);sort_pair(v,v+2);sort_pair(v+1,v+3);ellipse(v[0],v[1],v[2],v[3],v[4],v[5]);return JS_UNDEFINED;}
FN(dpoly){
    if(argc<3||!JS_IsArray(ctx,argv[0]))return bad(ctx);
    int v[2],n;if(args(ctx,argc-1,argv+1,v,2)||JS_ToInt32(ctx,&n,JS_GetPropertyStr(ctx,argv[0],"length"))||n<6||n>64||(n&1))return bad(ctx);
    XPoint pts[33];
    for(int i=0;i<n;i+=2){int xy[2];for(int j=0;j<2;j++)if(JS_ToInt32(ctx,&xy[j],JS_GetPropertyUint32(ctx,argv[0],i+j)))return JS_EXCEPTION;
        if(coords(xy,2))return bad(ctx);pts[i/2]=(XPoint){xy[0],xy[1]};}
    pts[n/2]=pts[0];
    if(!destroyed&&v[0]>=0){color(v[0]);XFillPolygon(d,win,gc,pts,n/2,Complex,CoordModeOrigin);}
    if(!destroyed&&v[1]>=0){color(v[1]);XDrawLines(d,win,gc,pts,n/2+1,CoordModeOrigin);}
    return JS_UNDEFINED;
}
FN(dtext){int v[3];if(argc<4||args(ctx,argc,argv,v,3)||coords(v,2))return bad(ctx);if(v[2]<0||destroyed)return JS_UNDEFINED;JSCStringBuf buf;size_t len;const char *s=JS_ToCStringLen(ctx,&len,argv[3],&buf);if(!s)return JS_EXCEPTION;color(v[2]);XDrawString(d,win,gc,v[0],v[1]+9,s,len>512?512:(int)len);return JS_UNDEFINED;}
FN(dwindow_set){int v[4];if(args(ctx,argc,argv,v,4)||coords(v,4))return bad(ctx);qjs_clip_set(&clip,v[0],v[1],v[2],v[3]);update_clip();return JS_UNDEFINED;}
FN(dwindow_get){int v[4];qjs_clip_bounds(&clip,w,h,v);return int_array(ctx,v,4);}
FN(dupdate){XFlush(d);return JS_UNDEFINED;}
FN(width){return JS_NewInt32(ctx,w);}
FN(height){return JS_NewInt32(ctx,h);}
FN(wait){int v[1];if(args(ctx,argc,argv,v,1)||v[0]<0||v[0]>10000)return bad(ctx);XFlush(d);poll(NULL,0,v[0]);return JS_UNDEFINED;}
FN(ticks){return JS_NewInt32(ctx,milliseconds());}
FN(rgb){int v[3];if(args(ctx,argc,argv,v,3))return bad(ctx);return JS_NewInt32(ctx,((clamp(v[0],0,255)>>3)<<11)|((clamp(v[1],0,255)>>2)<<5)|(clamp(v[2],0,255)>>3));}
FN(C_RGB){int v[3];if(args(ctx,argc,argv,v,3))return bad(ctx);return JS_NewInt32(ctx,((v[0]&31)<<11)|((v[1]&63)<<5)|(v[2]&31));}
static int mapkey(KeySym k)
{
    switch(k){case XK_Left:return 133;case XK_Up:return 134;case XK_Escape:return 116;case XK_Down:return 117;case XK_Right:return 118;case XK_Return:return 21;case XK_BackSpace:return 68;case XK_2:return 34;case XK_5:return 50;case XK_8:return 66;default:return 0;}
}
static JSValue event_obj(JSContext *ctx,int type,int key,int x,int y)
{
    JSGCRef ref;JSValue *o=JS_PushGCRef(ctx,&ref);*o=JS_NewObject(ctx);
    if(!JS_IsException(*o)){
        const char *names[]={"type","key","x","y","width","height"};int values[]={type,key,x,y,w,h};
        for(int i=0;i<6;i++)if(JS_IsException(JS_SetPropertyStr(ctx,*o,names[i],JS_NewInt32(ctx,values[i])))){*o=JS_EXCEPTION;break;}
    }
    return JS_PopGCRef(ctx,&ref);
}
static JSValue getevent(JSContext *ctx,int ms,int legacy)
{
    XFlush(d);
    uint32_t start=milliseconds();
    if(closing)return event_obj(ctx,EV_NONE,0,0,0);
    for(;;){
        while(XPending(d)){
            XEvent e;XNextEvent(d,&e);
            if(e.type==ConfigureNotify){
                if(w==e.xconfigure.width&&h==e.xconfigure.height)continue;
                w=e.xconfigure.width;h=e.xconfigure.height;update_clip();
                return event_obj(ctx,EV_RESIZE,0,0,0);
            }
            if(e.type==Expose){if(e.xexpose.count==0)return event_obj(ctx,EV_EXPOSE,0,0,0);continue;}
            if((e.type==ClientMessage&&e.xclient.message_type==wm_protocols&&e.xclient.format==32&&(Atom)e.xclient.data.l[0]==wm_delete)||e.type==DestroyNotify){
                destroyed=e.type==DestroyNotify;closing=1;pen=0;memset(held,0,sizeof held);
                return event_obj(ctx,legacy?EV_DOWN:EV_CLOSE,116,0,0);
            }
            if(e.type==FocusOut){memset(held,0,sizeof held);pen=0;continue;}
            if(e.type==KeyPress||e.type==KeyRelease){
                int k=mapkey(XLookupKeysym(&e.xkey,0));
                if(k){held[k]=e.type==KeyPress;return event_obj(ctx,held[k]?EV_DOWN:EV_UP,k,0,0);}
            }
            if((e.type==ButtonPress||e.type==ButtonRelease)&&e.xbutton.button==Button1){
                pen=e.type==ButtonPress;
                return event_obj(ctx,pen?EV_TOUCH_DOWN:EV_TOUCH_UP,0,e.xbutton.x,e.xbutton.y);
            }
            if(e.type==MotionNotify&&pen)return event_obj(ctx,EV_TOUCH_DRAG,0,e.xmotion.x,e.xmotion.y);
        }
        uint32_t elapsed=milliseconds()-start;
        if(elapsed>=(uint32_t)ms)return event_obj(ctx,EV_NONE,0,0,0);
        struct pollfd p={ConnectionNumber(d),POLLIN,0};
        if(poll(&p,1,ms-elapsed)<=0)return event_obj(ctx,EV_NONE,0,0,0);
    }
}
FN(getkeyevent){int v[1];if(args(ctx,argc,argv,v,1)||v[0]<0||v[0]>10000)return bad(ctx);return getevent(ctx,v[0],1);}
FN(pollevent){return getevent(ctx,0,1);}
FN(keydown){int v[1];if(args(ctx,argc,argv,v,1)||v[0]<0||v[0]>255)return bad(ctx);return JS_NewInt32(ctx,held[v[0]]);}
/* Small, deliberately window-scoped JS API. No arbitrary XIDs or raw Xlib
 * pointers are exposed. A tiling WM remains free to override size requests. */
#define XF(name) static JSValue js_x11_##name(JSContext *ctx,JSValue *this_val,int argc,JSValue *argv)
XF(readonly){return JS_ThrowTypeError(ctx,"window dimensions are read-only");}
XF(title){
    if(!argc)return bad(ctx);JSCStringBuf buf;size_t n;
    const char *s=JS_ToCStringLen(ctx,&n,argv[0],&buf);if(!s)return JS_EXCEPTION;
    if(n>128||strlen(s)!=n)return bad(ctx);if(!destroyed)XStoreName(d,win,s);
    return JS_UNDEFINED;
}
XF(size){int v[]={w,h};return int_array(ctx,v,2);}
XF(request_size){int v[2];if(args(ctx,argc,argv,v,2)||v[0]<1||v[1]<1||v[0]>4096||v[1]>4096)return bad(ctx);if(!destroyed){XResizeWindow(d,win,v[0],v[1]);XFlush(d);}return JS_UNDEFINED;}
XF(reset_clip){clip.active=0;update_clip();return JS_UNDEFINED;}
XF(clear){int v[1];if(args(ctx,argc,argv,v,1))return bad(ctx);fill_rect(0,0,w-1,h-1,v[0]);return JS_UNDEFINED;}
XF(next_event){int v[1]={0};if(argc&&(args(ctx,argc,argv,v,1)||v[0]<0||v[0]>10000))return bad(ctx);return getevent(ctx,v[0],0);}
XF(closed){return JS_NewBool(closing);}
XF(close){closing=1;return JS_UNDEFINED;}
FN(image_rgb565){
    int v[2];if(argc<3||args(ctx,argc,argv,v,2)||v[0]<1||v[1]<1||v[0]>128||v[1]>128||nsprites>=24||sprite_bytes+v[0]*v[1]*2>65536)return bad(ctx);
    Pixmap p=XCreatePixmap(d,win,v[0],v[1],DefaultDepth(d,DefaultScreen(d)));
    for(int y=0;y<v[1];y++)for(int x=0;x<v[0];x++){
        JSValue a=JS_GetPropertyUint32(ctx,argv[2],y*v[0]+x);int c;
        if(JS_IsException(a)||JS_ToInt32(ctx,&c,a)){XFreePixmap(d,p);return JS_EXCEPTION;}
        XSetForeground(d,sprite_gc,pixel(c));XDrawPoint(d,p,sprite_gc,x,y);
    }
    unsigned id=nsprites++;sprites[id].p=p;sprites[id].w=v[0];sprites[id].h=v[1];sprite_bytes+=v[0]*v[1]*2;
    return JS_NewInt32(ctx,id);
}
FN(dimage){int v[3];if(args(ctx,argc,argv,v,3)||coords(v,2)||v[2]<0||(unsigned)v[2]>=nsprites)return bad(ctx);if(!destroyed)XCopyArea(d,sprites[v[2]].p,win,gc,0,0,sprites[v[2]].w,sprites[v[2]].h,v[0],v[1]);return JS_UNDEFINED;}
FN(dsubimage){
    int v[7];if(args(ctx,argc,argv,v,7)||coords(v,2)||v[2]<0||(unsigned)v[2]>=nsprites)return bad(ctx);
    int sw=sprites[v[2]].w,sh=sprites[v[2]].h;
    if(v[3]<0||v[4]<0||v[3]>sw||v[4]>sh||v[5]<=0||v[6]<=0||v[5]>sw-v[3]||v[6]>sh-v[4])return bad(ctx);
    if(!destroyed)XCopyArea(d,sprites[v[2]].p,win,gc,v[3],v[4],v[5],v[6],v[0],v[1]);return JS_UNDEFINED;
}
static JSValue js_print(JSContext *ctx,JSValue *this_val,int argc,JSValue *argv)
{
    for(int i=0;i<argc;i++){JSCStringBuf b;size_t n;const char *s=JS_ToCStringLen(ctx,&n,argv[i],&b);if(!s)return JS_EXCEPTION;if(i)fputc(' ',stdout);fwrite(s,1,n,stdout);}
    puts("");fflush(stdout);return JS_UNDEFINED;
}
static JSValue js_net_get(JSContext *ctx,JSValue *this_val,int argc,JSValue *argv)
{
    JSCStringBuf b;size_t len;
    const char *url=argc?JS_ToCStringLen(ctx,&len,argv[0],&b):NULL;
    char host[256],path[512],service[8]="80",request[1024],*reply=NULL;
    int fd=-1;struct addrinfo hints={0},*res=NULL;JSValue result=JS_EXCEPTION;
    if(!url||len<8||len>700||strncmp(url,"http://",7)||strlen(url)!=len)goto invalid;
    const char *p=url+7,*slash=strchr(p,'/');size_t hn=slash?(size_t)(slash-p):strlen(p);
    if(!hn||hn>=sizeof(host))goto invalid;
    memcpy(host,p,hn);host[hn]=0;
    if(slash&&strlen(slash)>=sizeof(path))goto invalid;
    strcpy(path,slash?slash:"/");
    char *port=strchr(host,':');
    if(port){*port++=0;char *end;long v=strtol(port,&end,10);if(!*port||*end||v<1||v>65535)goto invalid;snprintf(service,sizeof(service),"%ld",v);}
    if(!host[0]||strspn(host,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789.-")!=strlen(host))goto invalid;
    for(p=path;*p;p++)if((unsigned char)*p<=32||(unsigned char)*p>=127)goto invalid;
    hints.ai_family=AF_INET;hints.ai_socktype=SOCK_STREAM;
    if(getaddrinfo(host,service,&hints,&res))goto fail;
    fd=socket(res->ai_family,res->ai_socktype,res->ai_protocol);if(fd<0)goto fail;
    if(fcntl(fd,F_SETFL,O_NONBLOCK)<0)goto fail;
    if(connect(fd,res->ai_addr,res->ai_addrlen)<0){
        if(errno!=EINPROGRESS)goto fail;
        struct pollfd f={fd,POLLOUT,0};int error=0;socklen_t n=sizeof(error);
        if(poll(&f,1,8000)<=0||getsockopt(fd,SOL_SOCKET,SO_ERROR,&error,&n)||error)goto fail;
    }
    if(fcntl(fd,F_SETFL,0)<0)goto fail;
    struct timeval tv={8,0};
    if(setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&tv,sizeof(tv))||setsockopt(fd,SOL_SOCKET,SO_SNDTIMEO,&tv,sizeof(tv)))goto fail;
    int n=snprintf(request,sizeof(request),"GET %s HTTP/1.0\r\nHost: %s:%s\r\nConnection: close\r\nAccept: text/plain, text/html\r\n\r\n",path,host,service);
    if(n<0||n>=(int)sizeof(request))goto invalid;
    for(int sent=0;sent<n;){ssize_t k=send(fd,request+sent,n-sent,MSG_NOSIGNAL);if(k<=0)goto fail;sent+=k;}
    reply=malloc(16385);if(!reply)goto fail;
    size_t used=0;struct timespec begin,now;clock_gettime(CLOCK_MONOTONIC,&begin);
    for(;;){
        if(used==16384)goto fail;
        clock_gettime(CLOCK_MONOTONIC,&now);if(now.tv_sec-begin.tv_sec>15)goto fail;
        ssize_t k=recv(fd,reply+used,16384-used,0);if(k<0)goto fail;if(!k)break;used+=k;
    }
    reply[used]=0;
    char *body=strstr(reply,"\r\n\r\n");
    if(!body||strncmp(reply,"HTTP/1.",7)||reply[8]!=' '||reply[9]!='2')goto fail;
    body+=4;
    result=JS_NewStringLen(ctx,body,used-(body-reply));goto done;
invalid: result=JS_ThrowTypeError(ctx,"expected http://host[:port]/path");goto done;
fail: result=JS_ThrowTypeError(ctx,"HTTP request failed or exceeded 16 KiB"); 
done: if(fd>=0)close(fd);if(res)freeaddrinfo(res);free(reply);return result;
}
#include "mqjs_stdlib.h"
static void logfn(void *opaque,const void *buf,size_t len){fwrite(buf,1,len,stderr);}
int main(int argc,char **argv)
{
    if(argc<2){fprintf(stderr,"usage: mqjs script.js [args...]\n");return 2;}
    FILE *f=fopen(argv[1],"rb");if(!f){perror(argv[1]);return 2;}
    if(fseek(f,0,SEEK_END)){fclose(f);return 2;}long n=ftell(f);
    if(n<0||n>98304||fseek(f,0,SEEK_SET)){fclose(f);return 2;}
    char *source=malloc(n+1);void *mem=malloc(160*1024);
    if(!source||!mem||fread(source,1,n,f)!=(size_t)n){fclose(f);free(source);free(mem);return 2;}
    fclose(f);source[n]=0;
    d=XOpenDisplay(NULL);if(!d){fprintf(stderr,"cannot open DISPLAY\n");return 2;}
    int s=DefaultScreen(d);win=XCreateSimpleWindow(d,RootWindow(d,s),0,0,w,h,0,0,WhitePixel(d,s));
    XStoreName(d,win,"MicroQuickJS");
    wm_delete=XInternAtom(d,"WM_DELETE_WINDOW",False);wm_protocols=XInternAtom(d,"WM_PROTOCOLS",False);
    XSetWMProtocols(d,win,&wm_delete,1);
    XSelectInput(d,win,ExposureMask|StructureNotifyMask|KeyPressMask|KeyReleaseMask|ButtonPressMask|ButtonReleaseMask|PointerMotionMask|FocusChangeMask);
    gc=XCreateGC(d,win,0,NULL);sprite_gc=XCreateGC(d,win,0,NULL);
    XSetGraphicsExposures(d,gc,False);
    XFontStruct *font=XLoadQueryFont(d,"fixed");if(font)XSetFont(d,gc,font->fid);
    XMapWindow(d,win);XSync(d,False);
    XWindowAttributes attr;if(XGetWindowAttributes(d,win,&attr)){w=attr.width;h=attr.height;}
    update_clip();
    JSContext *ctx=JS_NewContext(mem,160*1024,&js_stdlib);if(!ctx)return 2;
    JS_SetLogFunc(ctx,logfn);
    JSGCRef ref;JSValue *arr=JS_PushGCRef(ctx,&ref);*arr=JS_NewArray(ctx,0);
    int rc=0;
    if(JS_IsException(*arr))rc=1;
    for(int i=2;!rc&&i<argc;i++){
        JSValue val=JS_NewString(ctx,argv[i]);
        if(JS_IsException(val)||JS_IsException(JS_SetPropertyUint32(ctx,*arr,i-2,val)))rc=1;
    }
    if(!rc&&JS_IsException(JS_SetPropertyStr(ctx,JS_GetGlobalObject(ctx),"scriptArgs",*arr)))rc=1;
    JS_PopGCRef(ctx,&ref);
    if(!rc&&JS_IsException(JS_Eval(ctx,source,n,argv[1],0)))rc=1;
    if(rc){
        fprintf(stderr,"MicroQuickJS script failed: ");
        JS_PrintValueF(ctx,JS_GetException(ctx),JS_DUMP_LONG);
        fputc('\n',stderr);
    }
    JS_FreeContext(ctx);free(mem);free(source);
    for(unsigned i=0;i<nsprites;i++)XFreePixmap(d,sprites[i].p);
    if(font)XFreeFont(d,font);XFreeGC(d,sprite_gc);XFreeGC(d,gc);XCloseDisplay(d);return rc;
}
