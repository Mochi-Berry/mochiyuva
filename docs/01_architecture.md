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

`mochiyuva` menyimpan satu function-table untuk simbol yang dipakai. Semua struct opaque (`uv_loop_t`, `uv_timer_t`, `uv_poll_t`, `uv_async_t`) tetap milik libuv; adaptor hanya meneruskan pointer.

## Modus

- `UV_RUN_DEFAULT = 0`
- `UV_RUN_ONCE = 1`
- `UV_RUN_NOWAIT = 2`

## Cakupan awal

Simbol yang di-adaptasi: `uv_default_loop`, `uv_run`, `uv_loop_close`, `uv_timer_init`, `uv_timer_start`, `uv_timer_stop`, `uv_poll_init`, `uv_poll_start`, `uv_poll_stop`, `uv_async_init`, `uv_async_send`, `uv_close`, `uv_version`, `uv_strerror`, `uv_err_name`, `uv_update_time`, `uv_now`.

Simbol lain bisa ditambah tanpa mengubah nama paket atau ABI versi selama `_abi_version` tetap `MBC1`.
