# 02 — ABI Reference

## Versi

`ABI_VERSION = MBC1`

## C ABI

Fungsi-fungsi ini diekspor dari `mochiyuva.dll` dan meneruskan ke libuv yang dimuat:

```c
uv_loop_t *uv_default_loop(void);
int uv_run(uv_loop_t *loop, int mode);
int uv_loop_close(uv_loop_t *loop);
int uv_timer_init(uv_loop_t *loop, uv_timer_t *handle);
int uv_timer_start(uv_timer_t *handle, uv_timer_cb cb, uint64_t timeout, uint64_t repeat);
int uv_timer_stop(uv_timer_t *handle);
int uv_poll_init(uv_loop_t *loop, uv_poll_t *handle, uintptr_t fd_or_socket);
int uv_poll_start(uv_poll_t *handle, int events, uv_poll_cb cb);
int uv_poll_stop(uv_poll_t *handle);
int uv_async_init(uv_loop_t *loop, uv_async_t *handle, uv_async_cb cb);
int uv_async_send(uv_async_t *handle);
void uv_close(uv_handle_t *handle, uv_close_cb close_cb);
unsigned int uv_version(void);
const char *uv_strerror(int err);
const char *uv_err_name(int err);
void uv_update_time(uv_loop_t *loop);
uint64_t uv_now(const uv_loop_t *loop);
```

## JS exports

`node_modules/src/index.js` mengekspor nama yang sama dalam bentuk MNCS-style function list:

| Fungsi | Argumen | Return |
|---|---|---|
| `load` | `path?` | objek status JSON |
| `isLoaded` | — | boolean |
| `libuvVersion` | — | number |
| `status` | — | JSON string |
| `defaultLoop` | — | handle number |
| `run` | `loop, mode` | int |
| `loopClose` | `loop` | int |
| `timerInit` | `loop` | handle number |
| `timerStart` | `timer, cbPtr, timeout, repeat` | int |
| `timerStop` | `timer` | int |
| `pollInit` | `loop, fd, events` | handle number |
| `pollStart` | `poll, events, cbPtr` | int |
| `pollStop` | `poll` | int |
| `asyncInit` | `loop, cbPtr` | handle number |
| `asyncSend` | `async` | int |
| `close` | `handle` | int |
| `strerror` | `err` | string |
| `errName` | `err` | string |
| `updateTime` | `loop` | void |
| `now` | `loop` | number |

Callback `cbPtr` adalah alamat fungsi native dalam bentuk number. JS biasa tidak bisa mengirim closure sebagai callback; gunakan C ABI untuk callback asli.

## Pencarian libuv

Urutan:

1. argumen `load(path)` bila diberikan
2. environment `MOCHIYUVA_LIBUV`
3. kandidat bawaan: `libuv/uv.dll`, `libuv/libuv.dll`, `libuv/libuv-1.dll`, `libuv/libuv.so.1`, `libuv/libuv.so`, `libuv/libuv.dylib`
4. fallback nama sistem: `uv.dll`, `libuv.dll`, `libuv-1.dll`, `libuv.so.1`, `libuv.so`, `libuv.dylib`

## Handle

Handle dikirim lewat `double`; pointer berada di bawah 2^53 pada target yang didukung. Handle yang dibuat oleh JS face akan dibebaskan oleh `close()` memakai callback internal.
