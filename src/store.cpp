#include "store.h"

#include <Preferences.h>

static const uint32_t STORE_MAGIC = 0x53505232;  // "SPR2" – bei Strukturänderung erhöhen

Store store;

void storeLoad() {
  Preferences p;
  memset(&store, 0, sizeof store);
  p.begin("st", true);
  size_t n = p.getBytesLength("blob");
  if (n == sizeof(Store)) p.getBytes("blob", &store, sizeof store);
  p.end();
  if (store.magic != STORE_MAGIC) {
    memset(&store, 0, sizeof store);
    store.magic = STORE_MAGIC;
  }
}

void storeSave() {
  Preferences p;
  store.magic = STORE_MAGIC;
  p.begin("st", false);
  p.putBytes("blob", &store, sizeof store);
  p.end();
}

void storeClearHistory() {
  store.nPrev = 0;
  memset(store.prev, 0, sizeof store.prev);
  memset(store.low, 0, sizeof store.low);
  store.lastError = ERR_NONE;
  store.errorMsg[0] = 0;
  store.nStations = 0;
  store.fetched = 0;
  store.wx.fetched = 0;
  storeSave();
}
