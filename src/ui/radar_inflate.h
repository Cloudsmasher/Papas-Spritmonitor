// Entpacken der Radardaten (zlib-Strom) mit miniz/tinfl.
// Gerät: miniz aus dem ROM des ESP32-S3 (<miniz.h> aus esp_rom). PC-Vorschau: miniz-Quellcode.
// Wichtig: Der Dekompressor (ca. 11 KB) liegt NICHT auf dem Stack. tinfl_decompress_mem_to_mem legt
// ihn auf den Stack und sprengt damit den 8-KB-Stack der Arduino-Hauptschleife (Fehler in v1.2.0).
#pragma once
#include <miniz.h>
#include <stdlib.h>

namespace radar {

// mem: Speicher für den Dekompressor (sizeof(tinfl_decompressor), z. B. im PSRAM)
inline bool tinflInflate(void *mem, const uint8_t *in, size_t inLen, uint8_t *out, size_t outLen) {
  if (!mem) return false;
  tinfl_decompressor *d = (tinfl_decompressor *)mem;
  tinfl_init(d);
  size_t inSz = inLen, outSz = outLen;
  tinfl_status st = tinfl_decompress(d, in, &inSz, out, out, &outSz,
                                     TINFL_FLAG_PARSE_ZLIB_HEADER | TINFL_FLAG_USING_NON_WRAPPING_OUTPUT_BUF);
  return st == TINFL_STATUS_DONE && outSz == outLen;
}

inline size_t tinflMemSize() { return sizeof(tinfl_decompressor); }

}  // namespace radar
