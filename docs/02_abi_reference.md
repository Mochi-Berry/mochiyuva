# 02 — ABI Reference

## Versi

- `ABI_VERSION = MBC1` (stabil, tidak berubah saat libuv di-upgrade)
- `adapter version = 0.2.0`
- libuv upstream: `v1.51.0` (`0x013300`)
- registry: 296 simbol `uv_*`

## Tiga lapis API

### 1. C ABI stabil

Fungsi typed tetap diekspor untuk jalur yang paling sering dipakai:

```c
int mochiyuva_load(const char *path);
int mochiyuva_is_loaded(void);
unsigned int mochiyuva_libuv_version(void);
const char *mochiyuva_libuv_version_string(void);
const char *mochiyuva_status(void);

uv_loop_t *mochiyuva_default_loop(void);
int mochiyuva_run(uv_loop_t *loop, int mode);
int mochiyuva_loop_close(uv_loop_t *loop);
int mochiyuva_loop_init(uv_loop_t *loop);
int mochiyuva_loop_alive(uv_loop_t *loop);
void mochiyuva_loop_stop(uv_loop_t *loop);
int mochiyuva_loop_size(void);

int mochiyuva_timer_init(uv_loop_t *loop);
int mochiyuva_timer_start(void *timer, double cbPtr, double timeout, double repeat);
int mochiyuva_timer_stop(void *timer);
int mochiyuva_poll_init(uv_loop_t *loop, double fd);
int mochiyuva_poll_init_socket(uv_loop_t *loop, double socket);
int mochiyuva_async_init(uv_loop_t *loop, double cbPtr);
int mochiyuva_async_send(void *handle);
void mochiyuva_close(void *handle);

const char *mochiyuva_strerror(int err);
const char *mochiyuva_err_name(int err);
int mochiyuva_translate_sys_error(int err);
void mochiyuva_update_time(uv_loop_t *loop);
uint64_t mochiyuva_now(uv_loop_t *loop);
uint64_t mochiyuva_hrtime(void);
int mochiyuva_handle_size(int type);
int mochiyuva_req_size(int type);
```

Nama C di atas adalah wrapper adapter; simbol libuv aslinya tidak di-replace. Semua struct tetap opaque dan menjadi milik libuv.

### 2. Registry generik

`mochiyuva.c` menyimpan tabel `YSymbol` berisi nama, metadata, dan alamat simbol hasil `dlsym`/`GetProcAddress`.

Exports registry:

| Fungsi | Return |
|---|---|
| `available(name)` | boolean; nama boleh `uv_*` atau tanpa prefix |
| `symbolCount()` | jumlah simbol terdaftar |
| `symbolName(index)` | nama simbol, atau string kosong |
| `symbolMeta(index)` | `name\|ret\|args\|nargs\|available` |
| `symbols()` | JSON array berisi `{name,ret,args,nargs,available}` |
| `invoke(name, ...)` | memanggil simbol; `uv_` ditambahkan otomatis bila belum ada |

Metadata `ret`: `i` int, `p` pointer, `u` unsigned/uint64, `s` string, `v` void.
Metadata `args`: tiap argumen `n` number atau `s` string; argumen tambahan dilewatkan sebagai `void*`/double sesuai posisi.

Contoh C/JS generik:

```js
yuva.invoke('version');                       // -> 78592
yuva.invoke('uv_version_string');             // -> "1.51.0"
yuva.invoke('uv_fs_open', req, path, flags, 0o644);
yuva.available('uv_timer_start');             // -> true
```

### 3. JS face

`node_modules/src/index.js` dan `mochi_modules/script/index.js` mengekspor:

- `constants` — konstanta libuv (`UV_RUN_*`, handle/req types, errno, fs flags, dll.)
- `uv` — namespace per grup: `loop`, `handle`, `req`, `timer`, `prepare`, `check`, `idle`, `poll`, `async`, `signal`, `stream`, `tcp`, `udp`, `pipe`, `tty`, `fs`, `fsEvent`, `fsPoll`, `process`, `thread`, `mutex`, `rwlock`, `sem`, `cond`, `barrier`, `key`, `os`, `dns`, `util`, `misc`
- `flat` — semua simbol dengan dua kunci: `uv_version` dan `version`
- `invoke`, `available`, `symbolCount`, `symbolName`, `symbolMeta`, `symbols`
- helper `alloc`, `free`, `bufAlloc`, `bufData`, `bufLen`, `bufSet`, `bufFree`, `readString`, `writeString`, `readDouble`, `readInt`, `readUInt`

Contoh:

```js
import * as yuva from 'mochiyuva';

yuva.load();
const loop = yuva.uv.loop.default();
yuva.uv.loop.run(loop, yuva.constants.UV_RUN_NOWAIT);
yuva.uv.loop.close(loop);

yuva.uv.timer.start(timer, cbPtr, 1000, 0);
yuva.uv.fs.open(req, path, yuva.constants.UV_FS_O_RDONLY, 0o644, cbPtr);
yuva.invoke('uv_os_homedir', buffer, size);
```

Callback `cbPtr` adalah alamat fungsi native dalam bentuk number. JS biasa tidak bisa mengirim closure sebagai callback; gunakan C ABI atau addon native untuk callback asli.

## Pencarian libuv

Urutan:

1. argumen `load(path)` bila diberikan
2. environment `MOCHIYUVA_LIBUV`
3. kandidat bawaan: `libuv/uv.dll`, `libuv/libuv.dll`, `libuv/libuv-1.dll`, `libuv/libuv.so.1`, `libuv/libuv.so`, `libuv/libuv.dylib`
4. fallback nama sistem: `uv.dll`, `libuv.dll`, `libuv-1.dll`, `libuv.so.1`, `libuv.so`, `libuv.dylib`

## Handle dan memori

- Handle/pointer dikirim lewat `double`; pointer berada di bawah 2^53 pada target yang didukung.
- Handle yang dibuat wrapper typed dibebaskan oleh `close()` memakai callback internal.
- Untuk API dengan `uv_buf_t`, pakai `bufAlloc(size)`, `bufSet(buf, data, len)`, `bufData(buf)`, `bufLen(buf)`, lalu `bufFree(buf)`.
- Untuk API dengan `char*`, pakai `alloc`/`readString`/`writeString` atau `free`.
