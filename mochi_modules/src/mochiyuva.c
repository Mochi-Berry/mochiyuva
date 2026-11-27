#include "mbjs_runtime.h"
#include "mochiyuva.h"
#include "mochiyuva_abi.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <dlfcn.h>
#endif

#define YUVA_HANDLE_SIZE 512

static MBJSRuntime rt;

typedef struct {
    uv_loop_t *(*default_loop)(void);
    int (*run)(uv_loop_t *loop, int mode);
    int (*loop_close)(uv_loop_t *loop);
    int (*timer_init)(uv_loop_t *loop, uv_timer_t *handle);
    int (*timer_start)(uv_timer_t *handle, uv_timer_cb cb, uint64_t timeout, uint64_t repeat);
    int (*timer_stop)(uv_timer_t *handle);
    void (*close)(uv_handle_t *handle, uv_close_cb cb);
    int (*poll_init)(uv_loop_t *loop, uv_poll_t *handle, uintptr_t fd_or_socket);
    int (*poll_start)(uv_poll_t *handle, int events, uv_poll_cb cb);
    int (*poll_stop)(uv_poll_t *handle);
    int (*async_init)(uv_loop_t *loop, uv_async_t *handle, uv_async_cb cb);
    int (*async_send)(uv_async_t *handle);
    unsigned int (*version)(void);
    const char *(*strerror)(int err);
    const char *(*err_name)(int err);
    void (*update_time)(uv_loop_t *loop);
    uint64_t (*now)(const uv_loop_t *loop);
} UVApi;

static UVApi api;
static void *uv_lib = NULL;
static char error_buf[512];
static char source_buf[512];
static void **owned_handles = NULL;
static size_t owned_len = 0;
static size_t owned_cap = 0;

static void set_error(const char *fmt, const char *arg)
{
    snprintf(error_buf, sizeof(error_buf), fmt, arg);
}

static void *lib_open(const char *path)
{
#ifdef _WIN32
    return (void *)LoadLibraryA(path);
#else
    return dlopen(path, RTLD_NOW | RTLD_LOCAL);
#endif
}

static void lib_close(void *handle)
{
    if (!handle)
        return;
#ifdef _WIN32
    FreeLibrary((HMODULE)handle);
#else
    dlclose(handle);
#endif
}

static void *lib_sym(void *handle, const char *name)
{
    void *out = NULL;
#ifdef _WIN32
    FARPROC p = GetProcAddress((HMODULE)handle, name);
    if (!p)
        return NULL;
    memcpy(&out, &p, sizeof(p));
#else
    out = dlsym(handle, name);
#endif
    return out;
}

static int bind_symbols(void *handle)
{
#define BIND(field, name)                                                   \
    do {                                                                    \
        void *p = lib_sym(handle, name);                                    \
        if (!p) {                                                           \
            set_error("missing libuv symbol: %s", name);                    \
            return 0;                                                       \
        }                                                                   \
        memcpy(&api.field, &p, sizeof(p));                                  \
    } while (0)

    BIND(default_loop, "uv_default_loop");
    BIND(run, "uv_run");
    BIND(loop_close, "uv_loop_close");
    BIND(timer_init, "uv_timer_init");
    BIND(timer_start, "uv_timer_start");
    BIND(timer_stop, "uv_timer_stop");
    BIND(close, "uv_close");
    BIND(poll_init, "uv_poll_init");
    BIND(poll_start, "uv_poll_start");
    BIND(poll_stop, "uv_poll_stop");
    BIND(async_init, "uv_async_init");
    BIND(async_send, "uv_async_send");
    BIND(version, "uv_version");
    BIND(strerror, "uv_strerror");
    BIND(err_name, "uv_err_name");
    BIND(update_time, "uv_update_time");
    BIND(now, "uv_now");

#undef BIND
    return 1;
}

static int try_bind(const char *path)
{
    void *handle;

    if (!path || !*path)
        return 0;
    handle = lib_open(path);
    if (!handle) {
        set_error("cannot load libuv: %s", path);
        return 0;
    }
    if (!bind_symbols(handle)) {
        lib_close(handle);
        return 0;
    }
    uv_lib = handle;
    snprintf(source_buf, sizeof(source_buf), "%s", path);
    error_buf[0] = 0;
    return 1;
}

static int ensure_path(const char *path)
{
    static const char *builtin[] = {
        "libuv/uv.dll", "libuv/libuv.dll", "libuv/libuv-1.dll", "libuv/uv_x86_64.dll",
        "libuv/libuv.so.1", "libuv/libuv.so", "libuv/libuv.dylib",
        "uv.dll", "libuv.dll", "libuv-1.dll", "uv_x86_64.dll",
        "libuv.so.1", "libuv.so", "libuv.dylib"
    };
    const char *env_path;
    size_t i;

    if (api.version)
        return 1;
    if (path && try_bind(path))
        return 1;
    env_path = getenv("MOCHIYUVA_LIBUV");
    if (env_path && *env_path && try_bind(env_path))
        return 1;
    for (i = 0; i < sizeof(builtin) / sizeof(builtin[0]); i++) {
        if (try_bind(builtin[i]))
            return 1;
    }
    if (!error_buf[0])
        snprintf(error_buf, sizeof(error_buf), "%s", "libuv is not available");
    return 0;
}

static int ensure_adapter(void)
{
    return ensure_path(NULL);
}

static int own_handle(void *p)
{
    void **next;

    if (!p)
        return 0;
    if (owned_len < owned_cap) {
        owned_handles[owned_len++] = p;
        return 1;
    }
    next = (void **)realloc(owned_handles, sizeof(void *) * (owned_cap + 16));
    if (!next)
        return 0;
    owned_handles = next;
    owned_cap += 16;
    owned_handles[owned_len++] = p;
    return 1;
}

static int is_owned_handle(void *p)
{
    size_t i;

    for (i = 0; i < owned_len; i++) {
        if (owned_handles[i] == p)
            return 1;
    }
    return 0;
}

static void drop_owned_handle(void *p)
{
    size_t i;

    for (i = 0; i < owned_len; i++) {
        if (owned_handles[i] == p) {
            owned_handles[i] = owned_handles[owned_len - 1];
            owned_len--;
            return;
        }
    }
}

static void owned_close_cb(uv_handle_t *handle)
{
    drop_owned_handle(handle);
    free(handle);
}

static void *alloc_handle(void)
{
    void *p = calloc(1, YUVA_HANDLE_SIZE);

    if (!p)
        return NULL;
    if (!own_handle(p)) {
        free(p);
        return NULL;
    }
    return p;
}

uv_loop_t *uv_default_loop(void)
{
    if (!ensure_adapter() || !api.default_loop)
        return NULL;
    return api.default_loop();
}

int uv_run(uv_loop_t *loop, int mode)
{
    if (!ensure_adapter() || !api.run)
        return 0;
    return api.run(loop, mode);
}

int uv_loop_close(uv_loop_t *loop)
{
    if (!ensure_adapter() || !api.loop_close)
        return 0;
    return api.loop_close(loop);
}

int uv_timer_init(uv_loop_t *loop, uv_timer_t *handle)
{
    if (!ensure_adapter() || !api.timer_init)
        return 0;
    return api.timer_init(loop, handle);
}

int uv_timer_start(uv_timer_t *handle, uv_timer_cb cb, uint64_t timeout, uint64_t repeat)
{
    if (!ensure_adapter() || !api.timer_start)
        return 0;
    return api.timer_start(handle, cb, timeout, repeat);
}

int uv_timer_stop(uv_timer_t *handle)
{
    if (!ensure_adapter() || !api.timer_stop)
        return 0;
    return api.timer_stop(handle);
}

int uv_poll_init(uv_loop_t *loop, uv_poll_t *handle, uintptr_t fd_or_socket)
{
    if (!ensure_adapter() || !api.poll_init)
        return 0;
    return api.poll_init(loop, handle, fd_or_socket);
}

int uv_poll_start(uv_poll_t *handle, int events, uv_poll_cb cb)
{
    if (!ensure_adapter() || !api.poll_start)
        return 0;
    return api.poll_start(handle, events, cb);
}

int uv_poll_stop(uv_poll_t *handle)
{
    if (!ensure_adapter() || !api.poll_stop)
        return 0;
    return api.poll_stop(handle);
}

int uv_async_init(uv_loop_t *loop, uv_async_t *handle, uv_async_cb cb)
{
    if (!ensure_adapter() || !api.async_init)
        return 0;
    return api.async_init(loop, handle, cb);
}

int uv_async_send(uv_async_t *handle)
{
    if (!ensure_adapter() || !api.async_send)
        return 0;
    return api.async_send(handle);
}

void uv_close(uv_handle_t *handle, uv_close_cb close_cb)
{
    if (!ensure_adapter() || !api.close)
        return;
    api.close(handle, close_cb);
}

unsigned int uv_version(void)
{
    if (!ensure_adapter() || !api.version)
        return 0;
    return api.version();
}

const char *uv_strerror(int err)
{
    if (!ensure_adapter() || !api.strerror)
        return "";
    return api.strerror(err);
}

const char *uv_err_name(int err)
{
    if (!ensure_adapter() || !api.err_name)
        return "";
    return api.err_name(err);
}

void uv_update_time(uv_loop_t *loop)
{
    if (!ensure_adapter() || !api.update_time)
        return;
    api.update_time(loop);
}

uint64_t uv_now(const uv_loop_t *loop)
{
    if (!ensure_adapter() || !api.now)
        return 0;
    return api.now(loop);
}

int mochiyuva_libuv_loaded(void)
{
    return ensure_adapter();
}

unsigned int mochiyuva_libuv_version(void)
{
    return uv_version();
}

const char *mochiyuva_libuv_error(void)
{
    return error_buf[0] ? error_buf : "";
}

static char *js_cstr(MBJSContext *ctx, MBJSValueConst value)
{
    size_t len = 0;
    const char *ptr;
    char *out;

    if (!rt.ready)
        return NULL;
    ptr = rt.ToCStringLen(ctx, &len, value);
    if (!ptr)
        return NULL;
    out = (char *)malloc(len + 1);
    if (!out) {
        rt.FreeCString(ctx, ptr);
        return NULL;
    }
    memcpy(out, ptr, len);
    out[len] = 0;
    rt.FreeCString(ctx, ptr);
    return out;
}

static int js_ptr(MBJSContext *ctx, MBJSValueConst value, void **out)
{
    double number = 0;

    if (!rt.ready || rt.ToFloat64(ctx, &number, value) < 0 || number <= 0)
        return -1;
    *out = (void *)(uintptr_t)number;
    return 0;
}

static int js_u64(MBJSContext *ctx, MBJSValueConst value, uint64_t *out)
{
    double number = 0;

    if (!rt.ready || rt.ToFloat64(ctx, &number, value) < 0 || number < 0)
        return -1;
    *out = (uint64_t)number;
    return 0;
}

static int js_int(MBJSContext *ctx, MBJSValueConst value, int *out)
{
    double number = 0;

    if (!rt.ready || rt.ToFloat64(ctx, &number, value) < 0)
        return -1;
    *out = (int)number;
    return 0;
}

static MBJSValue ptr_to_js(MBJSContext *ctx, void *ptr)
{
    return MBJS_NewFloat64(ctx, (double)(uintptr_t)ptr);
}

static MBJSValue status_json(MBJSContext *ctx)
{
    char buf[2048];

    ensure_adapter();
    snprintf(buf, sizeof(buf),
             "{\"loaded\":%s,\"version\":%u,\"abi\":\"%s\",\"source\":\"%s\",\"error\":\"%s\"}",
             api.version ? "true" : "false",
             api.version ? api.version() : 0,
             MOCHIYUVA_ABI_VERSION,
             source_buf[0] ? source_buf : "",
             error_buf[0] ? error_buf : "");
    return rt.NewStringLen(ctx, buf, strlen(buf));
}

static MBJSValue y_load(MBJSContext *ctx, MBJSValueConst this_val, int argc, MBJSValueConst *argv)
{
    char *path = NULL;

    if (argc > 0)
        path = js_cstr(ctx, argv[0]);
    ensure_path(path);
    free(path);
    return status_json(ctx);
}

static MBJSValue y_is_loaded(MBJSContext *ctx, MBJSValueConst this_val, int argc, MBJSValueConst *argv)
{
    return MBJS_NewInt32(ctx, ensure_adapter() ? 1 : 0);
}

static MBJSValue y_version(MBJSContext *ctx, MBJSValueConst this_val, int argc, MBJSValueConst *argv)
{
    return MBJS_NewInt32(ctx, (int)uv_version());
}

static MBJSValue y_status(MBJSContext *ctx, MBJSValueConst this_val, int argc, MBJSValueConst *argv)
{
    return status_json(ctx);
}

static MBJSValue y_default_loop(MBJSContext *ctx, MBJSValueConst this_val, int argc, MBJSValueConst *argv)
{
    return ptr_to_js(ctx, (void *)uv_default_loop());
}

static MBJSValue y_run(MBJSContext *ctx, MBJSValueConst this_val, int argc, MBJSValueConst *argv)
{
    void *loop = NULL;
    int mode = 0;

    if (js_ptr(ctx, argv[0], &loop) < 0 || js_int(ctx, argv[1], &mode) < 0)
        return MBJS_NewInt32(ctx, -1);
    return MBJS_NewInt32(ctx, uv_run((uv_loop_t *)loop, mode));
}

static MBJSValue y_loop_close(MBJSContext *ctx, MBJSValueConst this_val, int argc, MBJSValueConst *argv)
{
    void *loop = NULL;

    if (js_ptr(ctx, argv[0], &loop) < 0)
        return MBJS_NewInt32(ctx, -1);
    return MBJS_NewInt32(ctx, uv_loop_close((uv_loop_t *)loop));
}

static MBJSValue y_timer_init(MBJSContext *ctx, MBJSValueConst this_val, int argc, MBJSValueConst *argv)
{
    void *loop = NULL;
    void *handle;

    if (js_ptr(ctx, argv[0], &loop) < 0 || !ensure_adapter())
        return MBJS_NewFloat64(ctx, 0);
    handle = alloc_handle();
    if (!handle)
        return MBJS_NewFloat64(ctx, 0);
    if (uv_timer_init((uv_loop_t *)loop, (uv_timer_t *)handle) < 0) {
        drop_owned_handle(handle);
        free(handle);
        return MBJS_NewFloat64(ctx, 0);
    }
    return ptr_to_js(ctx, handle);
}

static MBJSValue y_timer_start(MBJSContext *ctx, MBJSValueConst this_val, int argc, MBJSValueConst *argv)
{
    void *handle = NULL;
    uint64_t callback = 0;
    uint64_t timeout = 0;
    uint64_t repeat = 0;

    if (js_ptr(ctx, argv[0], &handle) < 0 || js_u64(ctx, argv[1], &callback) < 0 ||
        js_u64(ctx, argv[2], &timeout) < 0 || js_u64(ctx, argv[3], &repeat) < 0)
        return MBJS_NewInt32(ctx, -1);
    return MBJS_NewInt32(ctx,
        uv_timer_start((uv_timer_t *)handle, (uv_timer_cb)(uintptr_t)callback, timeout, repeat));
}

static MBJSValue y_timer_stop(MBJSContext *ctx, MBJSValueConst this_val, int argc, MBJSValueConst *argv)
{
    void *handle = NULL;

    if (js_ptr(ctx, argv[0], &handle) < 0)
        return MBJS_NewInt32(ctx, -1);
    return MBJS_NewInt32(ctx, uv_timer_stop((uv_timer_t *)handle));
}

static MBJSValue y_poll_init(MBJSContext *ctx, MBJSValueConst this_val, int argc, MBJSValueConst *argv)
{
    void *loop = NULL;
    uint64_t fd = 0;
    int events = 0;
    void *handle;

    if (js_ptr(ctx, argv[0], &loop) < 0 || js_u64(ctx, argv[1], &fd) < 0 ||
        js_int(ctx, argv[2], &events) < 0 || !ensure_adapter())
        return MBJS_NewFloat64(ctx, 0);
    handle = alloc_handle();
    if (!handle)
        return MBJS_NewFloat64(ctx, 0);
    if (uv_poll_init((uv_loop_t *)loop, (uv_poll_t *)handle, (uintptr_t)fd) < 0) {
        drop_owned_handle(handle);
        free(handle);
        return MBJS_NewFloat64(ctx, 0);
    }
    return ptr_to_js(ctx, handle);
}

static MBJSValue y_poll_start(MBJSContext *ctx, MBJSValueConst this_val, int argc, MBJSValueConst *argv)
{
    void *handle = NULL;
    int events = 0;
    uint64_t callback = 0;

    if (js_ptr(ctx, argv[0], &handle) < 0 || js_int(ctx, argv[1], &events) < 0 ||
        js_u64(ctx, argv[2], &callback) < 0)
        return MBJS_NewInt32(ctx, -1);
    return MBJS_NewInt32(ctx,
        uv_poll_start((uv_poll_t *)handle, events, (uv_poll_cb)(uintptr_t)callback));
}

static MBJSValue y_poll_stop(MBJSContext *ctx, MBJSValueConst this_val, int argc, MBJSValueConst *argv)
{
    void *handle = NULL;

    if (js_ptr(ctx, argv[0], &handle) < 0)
        return MBJS_NewInt32(ctx, -1);
    return MBJS_NewInt32(ctx, uv_poll_stop((uv_poll_t *)handle));
}

static MBJSValue y_async_init(MBJSContext *ctx, MBJSValueConst this_val, int argc, MBJSValueConst *argv)
{
    void *loop = NULL;
    uint64_t callback = 0;
    void *handle;

    if (js_ptr(ctx, argv[0], &loop) < 0 || js_u64(ctx, argv[1], &callback) < 0 ||
        !ensure_adapter())
        return MBJS_NewFloat64(ctx, 0);
    handle = alloc_handle();
    if (!handle)
        return MBJS_NewFloat64(ctx, 0);
    if (uv_async_init((uv_loop_t *)loop, (uv_async_t *)handle,
                      (uv_async_cb)(uintptr_t)callback) < 0) {
        drop_owned_handle(handle);
        free(handle);
        return MBJS_NewFloat64(ctx, 0);
    }
    return ptr_to_js(ctx, handle);
}

static MBJSValue y_async_send(MBJSContext *ctx, MBJSValueConst this_val, int argc, MBJSValueConst *argv)
{
    void *handle = NULL;

    if (js_ptr(ctx, argv[0], &handle) < 0)
        return MBJS_NewInt32(ctx, -1);
    return MBJS_NewInt32(ctx, uv_async_send((uv_async_t *)handle));
}

static MBJSValue y_close(MBJSContext *ctx, MBJSValueConst this_val, int argc, MBJSValueConst *argv)
{
    void *handle = NULL;

    if (js_ptr(ctx, argv[0], &handle) < 0)
        return MBJS_NewInt32(ctx, -1);
    if (is_owned_handle(handle))
        uv_close((uv_handle_t *)handle, owned_close_cb);
    else
        uv_close((uv_handle_t *)handle, NULL);
    return MBJS_NewInt32(ctx, 0);
}

static MBJSValue y_strerror(MBJSContext *ctx, MBJSValueConst this_val, int argc, MBJSValueConst *argv)
{
    int err = 0;
    const char *text;

    if (js_int(ctx, argv[0], &err) < 0)
        return rt.NewStringLen(ctx, "", 0);
    text = uv_strerror(err);
    return rt.NewStringLen(ctx, text, strlen(text));
}

static MBJSValue y_err_name(MBJSContext *ctx, MBJSValueConst this_val, int argc, MBJSValueConst *argv)
{
    int err = 0;
    const char *text;

    if (js_int(ctx, argv[0], &err) < 0)
        return rt.NewStringLen(ctx, "", 0);
    text = uv_err_name(err);
    return rt.NewStringLen(ctx, text, strlen(text));
}

static MBJSValue y_update_time(MBJSContext *ctx, MBJSValueConst this_val, int argc, MBJSValueConst *argv)
{
    void *loop = NULL;

    if (js_ptr(ctx, argv[0], &loop) == 0)
        uv_update_time((uv_loop_t *)loop);
    return MBJS_UNDEFINED;
}

static MBJSValue y_now(MBJSContext *ctx, MBJSValueConst this_val, int argc, MBJSValueConst *argv)
{
    void *loop = NULL;

    if (js_ptr(ctx, argv[0], &loop) < 0)
        return MBJS_NewFloat64(ctx, 0);
    return MBJS_NewFloat64(ctx, (double)uv_now((const uv_loop_t *)loop));
}

static const MBJSCFunctionListEntry module_exports[] = {
    MBJS_CFUNC_DEF("load", 1, y_load),
    MBJS_CFUNC_DEF("isLoaded", 0, y_is_loaded),
    MBJS_CFUNC_DEF("libuvVersion", 0, y_version),
    MBJS_CFUNC_DEF("status", 0, y_status),
    MBJS_CFUNC_DEF("defaultLoop", 0, y_default_loop),
    MBJS_CFUNC_DEF("run", 2, y_run),
    MBJS_CFUNC_DEF("loopClose", 1, y_loop_close),
    MBJS_CFUNC_DEF("timerInit", 1, y_timer_init),
    MBJS_CFUNC_DEF("timerStart", 4, y_timer_start),
    MBJS_CFUNC_DEF("timerStop", 1, y_timer_stop),
    MBJS_CFUNC_DEF("pollInit", 3, y_poll_init),
    MBJS_CFUNC_DEF("pollStart", 3, y_poll_start),
    MBJS_CFUNC_DEF("pollStop", 1, y_poll_stop),
    MBJS_CFUNC_DEF("asyncInit", 2, y_async_init),
    MBJS_CFUNC_DEF("asyncSend", 1, y_async_send),
    MBJS_CFUNC_DEF("close", 1, y_close),
    MBJS_CFUNC_DEF("strerror", 1, y_strerror),
    MBJS_CFUNC_DEF("errName", 1, y_err_name),
    MBJS_CFUNC_DEF("updateTime", 1, y_update_time),
    MBJS_CFUNC_DEF("now", 1, y_now)
};

static int module_init(MBJSContext *ctx, MBJSModuleDef *module)
{
    return rt.SetModuleExportList(ctx, module, module_exports,
                                  (int)(sizeof(module_exports) / sizeof(module_exports[0])));
}

MBJSModuleDef *mbjs_init_module(MBJSContext *ctx, const char *module_name)
{
    MBJSModuleDef *module;

    if (mbjs_runtime_resolve(&rt)) {
        rt.ThrowTypeError(ctx, "mochiyuva: MBJS runtime ABI unavailable");
        return NULL;
    }
    module = rt.NewCModule(ctx, module_name ? module_name : "mochiyuva", module_init);
    if (!module)
        return NULL;
    rt.AddModuleExportList(ctx, module, module_exports,
                           (int)(sizeof(module_exports) / sizeof(module_exports[0])));
    return module;
}
