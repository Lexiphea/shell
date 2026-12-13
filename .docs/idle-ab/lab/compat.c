#include <wayland-client.h>
#include <stdarg.h>
#include <string.h>
#include <dlfcn.h>
struct wl_proxy* wl_proxy_marshal_flags(struct wl_proxy* p, uint32_t op, const struct wl_interface* i, uint32_t ver,uint32_t flags,...) {
    void* args=__builtin_apply_args();
    static __typeof__(&wl_proxy_marshal_flags) real;
    if(!real) real=dlsym(RTLD_NEXT,"wl_proxy_marshal_flags");
    if(i && ver == 6 && (!strcmp(i->name,"wl_compositor") || !strcmp(i->name,"xdg_wm_base")) && !strcmp(wl_proxy_get_class(p),"wl_registry")){
        va_list values;
        va_start(values,flags);
        unsigned id=va_arg(values,unsigned);
        va_end(values);
        unsigned v=i->name[0]=='x'?3:5; return real(p,op,i,v,flags,id,i->name,v,NULL);
    }
    __builtin_return(__builtin_apply((void(*)())real,args,128));
}
