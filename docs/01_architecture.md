# 01 — Architecture

## Keputusan

MochiBerry tidak membuat shim libuv penuh. `mochiyuva` adalah adaptor eksternal yang memuat libuv resmi secara dynamic loading.

Alasan:

- libuv sudah mature dan netral; meniru seluruh API hanya menambah bloat.
- Engine MBJS tetap <1 MB dan RAM rendah; tidak ada event loop tambahan yang dijalankan default.
- OTA lebih aman karena biner libuv bisa diganti independent dari adapter.
- Tidak ada risiko patch upstream hilang saat libuv update.

## Boundary

```text
JS / native addon
        |
        v
mochiyuva.dll  (adaptor, ABI stabil, tidak menyimpan state libuv)
        |
        v dlopen / LoadLibraryA
libuv/uv.dll | libuv/libuv.so | libuv/libuv.dylib  (dari submodule upstream)
```

`libuv/` adalah git submodule ke `https://github.com/libuv/libuv.git` pada tag `v1.51.0`. Isinya tidak dipatch; repo ini hanya menyimpan pointer commit.

`mochiyuva` menyimpan satu function-table berisi 296 simbol `uv_*` (v1.51.0) plus metadata ringan. Tidak ada struct yang disalin; semua struct opaque (`uv_loop_t`, `uv_timer_t`, `uv_poll_t`, `uv_async_t`, dll.) tetap milik libuv dan adaptor hanya meneruskan pointer.

## Modus

- `UV_RUN_DEFAULT = 0`
- `UV_RUN_ONCE = 1`
- `UV_RUN_NOWAIT = 2`

## Cakupan saat ini

Registry mencakup seluruh keluarga API libuv yang stabil di v1.51.0: loop, handle/req, timer, prepare/check/idle, poll, async, signal, stream, TCP, UDP, pipe, TTY, fs, fs-event, fs-poll, process, DNS, thread/sinkronisasi, OS, utilitas, error, dan versi.

Wrapper typed disediakan untuk jalur panas; sisanya dipanggil lewat `invoke(name, ...)`. Menambah simbol cukup mendaftarkan nama + metadata di `YUVA_SYMBOL_LIST`; ABI `MBC1` dan nama paket tetap.
