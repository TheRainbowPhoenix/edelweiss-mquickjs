/* Half-open client-local clipping. No framebuffer or per-pixel allocation. */
#ifndef QJS_X11_CLIP_H
#define QJS_X11_CLIP_H
#include <X11/Xlib.h>

struct qjs_clip { int active,left,top,right,bottom; };
static inline int qjs_clip_clamp(int n,int max){return n<0?0:n>max?max:n;}
static inline void qjs_clip_set(struct qjs_clip *c,int l,int t,int r,int b){
    *c=(struct qjs_clip){1,l,t,r,b};
}
static inline void qjs_clip_bounds(const struct qjs_clip *c,int w,int h,int v[4]){
    v[0]=c->active?qjs_clip_clamp(c->left,w):0;
    v[1]=c->active?qjs_clip_clamp(c->top,h):0;
    v[2]=c->active?qjs_clip_clamp(c->right,w):w;
    v[3]=c->active?qjs_clip_clamp(c->bottom,h):h;
    if(v[2]<v[0])v[2]=v[0];
    if(v[3]<v[1])v[3]=v[1];
}
static inline void qjs_clip_apply(Display *d,GC gc,const struct qjs_clip *c,int w,int h){
    if(!c->active){XSetClipMask(d,gc,None);return;}
    int v[4];qjs_clip_bounds(c,w,h,v);
    if(v[0]==v[2]||v[1]==v[3]){
        XSetClipRectangles(d,gc,0,0,NULL,0,Unsorted);
        return;
    }
    XRectangle rect={v[0],v[1],v[2]-v[0],v[3]-v[1]};
    XSetClipRectangles(d,gc,0,0,&rect,1,Unsorted);
}
#endif
