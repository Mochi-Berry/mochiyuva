# OTA

`mochiyuva` menautkan libuv sebagai git submodule di `libuv/` (upstream, tanpa patch). Update libuv dilakukan dengan mengganti biner hasil build di path tersebut; adapter tidak ikut berubah.

## Alur

1. Pilih asset yang sesuai di `manifest.json`.
2. Isi `sha256` dan `size` dari build upstream resmi.
3. Download ke file temporary.
4. Verifikasi checksum.
5. Simpan biner lama sebagai `<target>.prev`.
6. Atomic rename ke `target`.
7. Restart proses MBJS.

## Path aktif

Default resolver mencari:

- `libuv/uv.dll`, `libuv/libuv.dll`, `libuv/libuv-1.dll`, `libuv/uv_x86_64.dll`
- `libuv/libuv.so.1`, `libuv/libuv.so`, `libuv/libuv.dylib`
- fallback sistem: `uv.dll`, `libuv.dll`, `libuv-1.dll`, `libuv.so.1`, `libuv.so`, `libuv.dylib`

Launcher bisa menimpa urutan dengan:

```bash
MOCHIYUVA_LIBUV=/path/ke/uv.dll mbjs app.js
```

## Kenapa OTA-friendly

- ABI `MBC1` tidak berubah saat libuv minor/patch berubah.
- `mochiyuva.dll` tidak di-link statis ke libuv.
- Libuv tidak dipatch, jadi bisa diganti dengan biner upstream.
- Rollback cukup menukar file biner lama.
