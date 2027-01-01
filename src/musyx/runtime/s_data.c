
#include "musyx/assert.h"
#include "musyx/hardware.h"
#include "musyx/aramdma.h"
#include "musyx/s3d.h"
#include "musyx/seq.h"
#include "musyx/voice.h"
#include "musyx/synth.h"
#include "musyx/synthdata.h"
#if MUSY_TARGET == MUSY_TARGET_PC
#include "hw_pc_assets.h"
#include "musyx/sal.h"
#include <string.h>
#endif

#if MUSY_VERSION <= MUSY_VERSION_CHECK(2, 0, 0)
static GSTACK gs[128];
#define GS_CURRENT gs
#define GS_GSI gs
static s16 sp;
#define SP_CURRENT sp
#define SP_GSI sp
#else
static GSTACK_INST gsDefault;
#define GS_CURRENT gsCurrent->gs
#define GS_GSI gsi->gs
#define SP_CURRENT gsCurrent->sp
#define SP_GSI gsi->sp
#endif

#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1)
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 2)
static GSTACK_INST* gsRoot;
static GSTACK_INST* gsCurrent;
static unsigned long gsNextID;
#else
static unsigned long gsNextID;
static GSTACK_INST* gsCurrent;
static GSTACK_INST* gsRoot;
#endif
static void dataInitStackInstance(GSTACK_INST* inst, unsigned long id, unsigned long aramBase,
                                  unsigned long aramSize) {
  inst->id = id;
  inst->sp = 0;
#if MUSY_VERSION < MUSY_VERSION_CHECK(2, 0, 4)
  inst->aramInfo.aramBase = aramBase;
  inst->aramInfo.aramWrite = aramBase;
  inst->aramInfo.aramTop = aramBase + aramSize;
#endif
  inst->next = gsRoot;
  gsRoot = inst;
}
#endif

void dataInitStack(
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1) && MUSY_VERSION < MUSY_VERSION_CHECK(2, 0, 4)
    unsigned long aramBase, unsigned long aramSize
#endif
) {
#if MUSY_VERSION <= MUSY_VERSION_CHECK(2, 0, 0)
  sp = 0;
#else
  gsRoot = NULL;
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 4)
  dataInitStackInstance(&gsDefault, (u32)-2, 0, 0);
#else
  dataInitStackInstance(&gsDefault, (u32)-2, aramBase, aramSize);
#endif
  gsNextID = 0;
  gsCurrent = &gsDefault;
#endif
}

#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1)
ARAMInfo* dataARAMGetInfo() { return &gsCurrent->aramInfo; }

ARAMInfo* dataARAMDefaultGetInfo() { return &gsDefault.aramInfo; }
#endif

static MEM_DATA* GetPoolAddr(u16 id, MEM_DATA* m) {
#if MUSY_TARGET == MUSY_TARGET_PC
  /* SDK curve sizes can leave later MEM_DATA headers only two-byte aligned. */
  while (m) {
    u32 next;
    u16 current;
    memcpy(&next, (const u8*)m, sizeof(next));
    if (next == UINT32_MAX)
      break;
    memcpy(&current, (u8*)m + 4, sizeof(current));
    if (current == id)
      return m;
    m = (MEM_DATA*)((u8*)m + next);
  }
#else
  while (m->nextOff != 0xFFFFFFFF) {
    if (m->id == id) {
      return m;
    }

    m = (MEM_DATA*)((u8*)m + m->nextOff);
  }
#endif
  return NULL;
}

static MEM_DATA* GetMacroAddr(u16 id, POOL_DATA* pool) {
#if MUSY_TARGET == MUSY_TARGET_PC
  if (pool && !pool->macroOff)
    return NULL;
#endif
#if MUSY_VERSION >= MUSY_VERSION_CHECK(1, 5, 1)
  if (pool == NULL) {
    return NULL;
  }
#endif
  return GetPoolAddr(id, (MEM_DATA*)((u8*)pool + pool->macroOff));
}
static MEM_DATA* GetCurveAddr(u16 id, POOL_DATA* pool) {
#if MUSY_TARGET == MUSY_TARGET_PC
  if (pool && !pool->curveOff)
    return NULL;
#endif
#if MUSY_VERSION >= MUSY_VERSION_CHECK(1, 5, 1)
  if (pool == NULL) {
    return NULL;
  }
#endif
  return GetPoolAddr(id, (MEM_DATA*)((u8*)pool + pool->curveOff));
}
static MEM_DATA* GetKeymapAddr(u16 id, POOL_DATA* pool) {
#if MUSY_TARGET == MUSY_TARGET_PC
  if (pool && !pool->keymapOff)
    return NULL;
#endif
#if MUSY_VERSION >= MUSY_VERSION_CHECK(1, 5, 1)
  if (pool == NULL) {
    return NULL;
  }
#endif
  return GetPoolAddr(id, (MEM_DATA*)((u8*)pool + pool->keymapOff));
}
static MEM_DATA* GetLayerAddr(u16 id, POOL_DATA* pool) {
#if MUSY_TARGET == MUSY_TARGET_PC
  if (pool && !pool->layerOff)
    return NULL;
#endif
#if MUSY_VERSION >= MUSY_VERSION_CHECK(1, 5, 1)
  if (pool == NULL) {
    return NULL;
  }
#endif
  return GetPoolAddr(id, (MEM_DATA*)((u8*)pool + pool->layerOff));
}

static void InsertData(u16 id, void* data, u8 dataType, u32 remove) {
  MEM_DATA* m; // r30

  switch (dataType) {
  case 0:
    if (!remove) {
      if ((m = GetMacroAddr(id, (POOL_DATA*)data)) != NULL) {
        dataInsertMacro(id, &m->data.cmd);
      }
#if MUSY_VERSION >= MUSY_VERSION_CHECK(1, 5, 1)
      else {
        dataInsertMacro(id, NULL);
      }
#endif
    } else {
      dataRemoveMacro(id);
    }
    break;
  case 2: {
    id |= 0x4000;
    if (!remove) {
      if ((m = GetKeymapAddr(id, (POOL_DATA*)data)) != NULL) {
        dataInsertKeymap(id, &m->data.map);
      }
#if MUSY_VERSION >= MUSY_VERSION_CHECK(1, 5, 1)
      else {
        dataInsertKeymap(id, NULL);
      }
#endif
    } else {
      dataRemoveKeymap(id);
    }
  } break;
  case 3: {
    id |= 0x8000;
    if (!remove) {
      if ((m = GetLayerAddr(id, (POOL_DATA*)data)) != NULL) {
        dataInsertLayer(id, &m->data.layer.entry, m->data.layer.num);
      }
#if MUSY_VERSION >= MUSY_VERSION_CHECK(1, 5, 1)
      else {
        dataInsertLayer(id, NULL, 0);
      }
#endif
    } else {
      dataRemoveLayer(id);
    }
  } break;
  case 4:
    if (!remove) {
      if ((m = GetCurveAddr(id, (POOL_DATA*)data)) != NULL) {
        dataInsertCurve(id, &m->data.tab
#if MUSY_TARGET == MUSY_TARGET_PC
                        ,
                        m->nextOff - 8 - m->reserved
#endif
        );
      }
#if MUSY_VERSION >= MUSY_VERSION_CHECK(1, 5, 1)
      else {
        dataInsertCurve(id, NULL
#if MUSY_TARGET == MUSY_TARGET_PC
                        ,
                        0
#endif
        );
      }
#endif
    } else {
      dataRemoveCurve(id);
    }
    break;
  case 1:
    if (!remove) {
#if MUSY_VERSION <= MUSY_VERSION_CHECK(2, 0, 0)
      dataAddSampleReference(id);
#else
      dataAddSampleReference(id, &gsCurrent->aramInfo);
#endif
    } else {
#if MUSY_VERSION <= MUSY_VERSION_CHECK(2, 0, 0)
      dataRemoveSampleReference(id);
#else
      dataRemoveSampleReference(id, &gsCurrent->aramInfo);
#endif
    }
    break;
  }
}

static void ScanIDList(u16* ref, void* data, u8 dataType, u32 remove) {
  u16 id; // r30

  while (*ref != 0xFFFF) {
    if ((*ref & 0x8000)) {
      id = *ref & 0x3fff;
      while (id <= ref[1]) {
        InsertData(id, data, dataType, remove);
        ++id;
      }
      ref += 2;

    } else {
      InsertData(*ref++, data, dataType, remove);
    }
  }
}

static void ScanIDListReverse(u16* refBase, void* data, u8 dataType, u32 remove) {
  s16 id;
  u16* ref;

  if (*refBase != 0xffff) {
    ref = refBase;
    while (*ref != 0xffff) {
      ref++;
    }
    ref--;

    while (ref >= refBase) {
      if (ref != refBase) {
        if ((ref[-1] & 0x8000) != 0) {
          id = *ref;
          while (id >= (s16)(ref[-1] & 0x3fff)) {
            InsertData(id, data, dataType, remove);
            id--;
          }
          ref -= 2;
        } else {
          InsertData(*ref, data, dataType, remove);
          ref--;
        }
      } else {
        InsertData(*ref, data, dataType, remove);
        ref--;
      }
    }
  }
}

static void InsertMacros(unsigned short* ref, void* pool) { ScanIDList(ref, pool, 0, 0); }

static void InsertCurves(unsigned short* ref, void* pool) { ScanIDList(ref, pool, 4, 0); }

static void InsertKeymaps(unsigned short* ref, void* pool) { ScanIDList(ref, pool, 2, 0); }

static void InsertLayers(unsigned short* ref, void* pool) { ScanIDList(ref, pool, 3, 0); }

static void RemoveMacros(unsigned short* ref) { ScanIDList(ref, NULL, 0, 1); }

static void RemoveCurves(unsigned short* ref) { ScanIDList(ref, NULL, 4, 1); }

static void RemoveKeymaps(unsigned short* ref) { ScanIDList(ref, NULL, 2, 1); }

static void RemoveLayers(unsigned short* ref) { ScanIDList(ref, NULL, 3, 1); }

static void InsertSamples(u16* ref, void* samples, void* sdir) {
  samples = hwTransAddr(samples);
  if (dataInsertSDir((SDIR_DATA*)sdir, samples)) {
    ScanIDList(ref, sdir, 1, 0);
  }
}

#if MUSY_VERSION >= MUSY_VERSION_CHECK(1, 5, 1)
static void RemoveSamples(unsigned short* ref, void* sdir) {
  ScanIDListReverse(ref, NULL, 1, 1);
  dataRemoveSDir((SDIR_DATA*)sdir);
}
#else
// 1.5 Patch 1 (note 36): the last sample reference removed its directory
static void RemoveSamples(unsigned short* ref) { ScanIDListReverse(ref, NULL, 1, 1); }
#endif

static void InsertFXTab(unsigned short gid, FX_DATA* fd) { dataInsertFX(gid, fd->fx, fd->num); }

static void RemoveFXTab(unsigned short gid) { dataRemoveFX(gid); }

#if MUSY_VERSION >= MUSY_VERSION_CHECK(1, 5, 2)
void sndSetSampleDataUploadCallback(void* (*callback)(u32, u32), u32 chunckSize) {
  hwSetSaveSampleCallback(callback, chunckSize);
}
#endif

#if MUSY_TARGET == MUSY_TARGET_PC
/* The public entry point owns format conversion and registration. A group is
 * published only after all allocations, uploads and capacity checks succeed. */
typedef struct PCRegistration {
  u16 id, count;
  u32 size;
  u8 type;
  void* payload;
} PCRegistration;
typedef struct PCGroup {
  MusyPCGroupData assets;
  struct PCGroup *next;
  size_t count;
  bool popped;
  PCRegistration records[];
} PCGroup;
/* A registration shared across stacks still points into its first group's decoded data. */
static PCGroup *pcGroups;

static size_t pcListCount(const u16* list) {
  size_t count = 0;
  while (*list != 0xffff) {
    if (*list & 0x8000) {
      count += list[1] - (*list & 0x3fff) + 1;
      list += 2;
    } else {
      ++count;
      ++list;
    }
  }
  return count;
}

static bool pcPrepareRecord(PCRegistration* record, u16 id, u8 type, void* pool, u32 newCount[5]) {
  MEM_DATA* data = NULL;
  void* existing = NULL;
  record->type = type;
  record->count = 0;
  switch (type) {
  case 0:
    data = GetMacroAddr(id, pool);
    existing = dataGetMacro(id);
    break;
  case 1:
    break;
  case 2:
    id |= 0x4000;
    data = GetKeymapAddr(id, pool);
    existing = dataGetKeymap(id);
    break;
  case 3:
    id |= 0x8000;
    data = GetLayerAddr(id, pool);
    existing = dataGetLayer(id, &record->count);
    break;
  case 4:
    data = GetCurveAddr(id, pool);
    existing = dataGetCurve(id);
    break;
  }
  record->id = id;
  record->payload = data ? (u8*)data + 8 : NULL;
  record->size = data && type == 4 ? data->nextOff - 8 - data->reserved : 0;
  if (type == 3 && data) {
    u32 count;
    memcpy(&count, record->payload, sizeof(count));
    if (count > UINT16_MAX)
      return false;
    record->count = (u16)count;
    record->payload = (u8*)record->payload + 4;
  }
  if (type != 1 && !existing) {
    if (!data)
      return false;
    ++newCount[type];
  }
  return true;
}

static void pcRemoveRecord(const PCRegistration* record) {
  switch (record->type) {
  case 0:
    dataRemoveMacro(record->id);
    break;
  case 1:
    dataRemoveSampleReference(
      record->id
      #if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1)
        , NULL
      #endif
    );
    break;
  case 2:
    dataRemoveKeymap(record->id);
    break;
  case 3:
    dataRemoveLayer(record->id);
    break;
  case 4:
    dataRemoveCurve(record->id);
    break;
  }
}

bool sndPushGroup(void* prj_data, u16 gid, void* samples, void* sdir, void* pool) {
  if (!sndActive || !prj_data || !sdir)
    return false;
  SND_PC_GROUP_ASSETS raw = {
      {prj_data, SIZE_MAX}, {pool, SIZE_MAX}, {sdir, SIZE_MAX}, {samples, SIZE_MAX}};
  MusyPCGroupData assets;
  PCGroup *prepared = NULL;
  if (!salPCDecodeGroup(&raw, &assets, NULL))
    return false;
  GROUP_DATA *group = assets.project;
  while (group->nextOff != UINT32_MAX && group->id != gid)
    group = (GROUP_DATA *)((u8 *)assets.project + group->nextOff);
  if (group->nextOff == UINT32_MAX)
    goto failed;
  /* Samples first: they are the only registrations which can allocate. */
  u32 offsets[] = {group->sampleOff, group->macroOff, group->curveOff, group->keymapOff,
                   group->layerOff};
  const u8 types[] = {1, 0, 4, 2, 3};
  size_t count = 0;
  for (u32 i = 0; i < 5; ++i)
    count += pcListCount((u16 *)((u8 *)assets.project + offsets[i]));
  if (count > (SIZE_MAX - sizeof(*prepared)) / sizeof(PCRegistration))
    goto failed;
  prepared = salMalloc(sizeof(*prepared) + count * sizeof(PCRegistration));
  if (!prepared)
    goto failed;
  prepared->assets = assets;
  prepared->count = count;
  hwDisableIrq();
  if (SP_CURRENT == 128)
    goto unlockFailed;
  u32 newCount[5] = {0};
  size_t index = 0;
  for (u32 i = 0; i < 5; ++i) {
    const u16 *list = (u16 *)((u8 *)assets.project + offsets[i]);
    while (*list != 0xffff) {
      u16 first = *list, last = *list;
      if (first & 0x8000) {
        first &= 0x3fff;
        last = *++list;
      }
      ++list;
      for (u32 id = first; id <= last; ++id) {
        if (!pcPrepareRecord(&prepared->records[index++], id, types[i], assets.pool, newCount))
          goto unlockFailed;
      }
    }
  }
  if (!salPCRegistrationSpace(newCount[0], newCount[4], newCount[2], newCount[3]))
    goto unlockFailed;
  if (!dataInsertSDir(assets.directory, samples))
    goto unlockFailed;
  size_t inserted = 0;
  for (; inserted < prepared->count; ++inserted) {
    PCRegistration *record = &prepared->records[inserted];
    switch (record->type) {
    case 1:
      if (!dataAddSampleReference(
        record->id
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1)
            , NULL
#endif
      )) {
        while (inserted)
          pcRemoveRecord(&prepared->records[--inserted]);
        dataRemoveSDir(assets.directory);
        goto unlockFailed;
      }
      break;
    case 0:
      dataInsertMacro(record->id, record->payload);
      break;
    case 2:
      dataInsertKeymap(record->id, record->payload);
      break;
    case 3:
      dataInsertLayer(record->id, record->payload, record->count);
      break;
    case 4:
      dataInsertCurve(record->id, record->payload, record->size);
      break;
    }
  }
  salPCFinishSampleUpload();
  if (group->type == 1)
    InsertFXTab(gid, (FX_DATA *)((u8 *)assets.project + group->data.fx.tableOff));
  GS_CURRENT[SP_CURRENT].gAddr = group;
#if MUSY_VERSION >= MUSY_VERSION_CHECK(1, 5, 1)
  GS_CURRENT[SP_CURRENT].sdirAddr = assets.directory;
#endif
  GS_CURRENT[SP_CURRENT++].prjAddr = assets.project;
  prepared->popped = false;
  prepared->next = pcGroups;
  pcGroups = prepared;
  hwEnableIrq();
  return true;
unlockFailed:
  hwEnableIrq();
failed:
  if (prepared)
    salFree(prepared);
  salPCFreeGroupData(&assets);
  return false;
}

bool sndPopGroup(void) {
  if (!sndActive)
    return false;
  hwDisableIrq();
  if (!SP_CURRENT) {
    hwEnableIrq();
    return false;
  }
  GROUP_DATA* group = GS_CURRENT[--SP_CURRENT].gAddr;
  PCGroup *owned = pcGroups;
  while (owned->assets.project != GS_CURRENT[SP_CURRENT].prjAddr)
    owned = owned->next;
  if (group->type == 1) {
    FX_DATA* fx = (FX_DATA*)((u8*)owned->assets.project + group->data.fx.tableOff);
    s3dKillEmitterByFXID(fx->fx, fx->num);
  } else {
    seqKillInstancesByGroupID(group->id);
  }
  synthKillVoicesByMacroReferences((u16*)((u8*)owned->assets.project + group->macroOff));
  for (size_t i = owned->count; i; --i)
    pcRemoveRecord(&owned->records[i - 1]);
  if (group->type == 1)
    RemoveFXTab(group->id);
  owned->popped = true;
  memset(&GS_CURRENT[SP_CURRENT], 0, sizeof(GS_CURRENT[SP_CURRENT]));

  PCGroup **link = &pcGroups;
  while (*link) {
    PCGroup *entry = *link;
    if (entry->popped) {
      if (entry->assets.directory && dataRemoveSDir(entry->assets.directory)) {
        salFree(entry->assets.directory);
        entry->assets.directory = NULL;
      }
      if (!entry->assets.directory && !salPCGroupDataInUse(&entry->assets)) {
        *link = entry->next;
        salPCFreeGroupData(&entry->assets);
        salFree(entry);
        continue;
      }
    }
    link = &entry->next;
  }
  salPCCollectSongs();
  hwEnableIrq();
  return true;
}

void salPCPopAllGroups(void) {
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1)
  for (gsCurrent = gsRoot; gsCurrent; gsCurrent = gsCurrent->next) {
    while (sndPopGroup()) {
    }
  }
  gsCurrent = &gsDefault;
#else
  while (sndPopGroup()) {
  }
#endif
}
#else
bool sndPushGroup(void* prj_data, u16 gid, void* samples, void* sdir, void* pool) {
  GROUP_DATA* g; // r31
  MUSY_ASSERT_MSG(prj_data != NULL, "Project data pointer is NULL");
#if MUSY_VERSION < MUSY_VERSION_CHECK(1, 5, 1)
  MUSY_ASSERT_MSG(samples != NULL, "Sample data pointer is NULL");
#endif
  MUSY_ASSERT_MSG(sdir != NULL, "Sample directory pointer is NULL");
#if MUSY_VERSION < MUSY_VERSION_CHECK(1, 5, 1)
  MUSY_ASSERT_MSG(pool != NULL, "Pool data pointer is NULL");
#endif

  if (sndActive && SP_CURRENT < 128) {
    g = (GROUP_DATA*)prj_data;

    while (g->nextOff != 0xFFFFFFFF) {
      if (g->id == gid) {
        GS_CURRENT[SP_CURRENT].gAddr = g;
        GS_CURRENT[SP_CURRENT].prjAddr = prj_data;
#if MUSY_VERSION >= MUSY_VERSION_CHECK(1, 5, 1)
        GS_CURRENT[SP_CURRENT].sdirAddr = (SDIR_DATA*)sdir;
#endif
        InsertSamples((u16*)((u8*)prj_data + g->sampleOff), samples, sdir);
        InsertMacros((u16*)((u8*)prj_data + g->macroOff), pool);
        InsertCurves((u16*)((u8*)prj_data + g->curveOff), pool);
        InsertKeymaps((u16*)((u8*)prj_data + g->keymapOff), pool);
        InsertLayers((u16*)((u8*)prj_data + g->layerOff), pool);
        if (g->type == 1) {
          InsertFXTab(gid, (FX_DATA*)((u8*)prj_data + g->data.song.normpageOff));
        }
        hwSyncSampleMem();
        ++SP_CURRENT;
        return TRUE;
      }

      g = (GROUP_DATA*)((u8*)prj_data + g->nextOff);
    }
  }

  MUSY_DEBUG("Group ID=%d could not be pushed.\n", gid);
  return FALSE;
}

/*










*/
bool sndPopGroup() {
  GROUP_DATA* g;
#if MUSY_VERSION >= MUSY_VERSION_CHECK(1, 5, 1)
  SDIR_DATA* sdir;
#endif
  void* prj;
  FX_DATA* fd;

  MUSY_ASSERT_MSG(sndActive != FALSE, "Sound system is not initialized.");
  MUSY_ASSERT_MSG(SP_CURRENT != 0, "Soundstack is empty.");
  g = GS_CURRENT[--SP_CURRENT].gAddr;
  prj = GS_CURRENT[SP_CURRENT].prjAddr;
#if MUSY_VERSION >= MUSY_VERSION_CHECK(1, 5, 1)
  sdir = GS_CURRENT[SP_CURRENT].sdirAddr;
  hwDisableIrq();
#endif

  if (g->type == 1) {
    fd = (FX_DATA*)((u8*)prj + g->data.song.normpageOff);
    s3dKillEmitterByFXID(fd->fx, fd->num);
  } else {
    seqKillInstancesByGroupID(g->id);
  }

  synthKillVoicesByMacroReferences((u16*)((u8*)prj + g->macroOff));
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1)
  synthKillVoicesBySampleReferences((u16*)((u8*)prj + g->sampleOff));
#endif
#if MUSY_VERSION >= MUSY_VERSION_CHECK(1, 5, 1)
  hwEnableIrq();
  RemoveSamples((u16*)((u8*)prj + g->sampleOff), sdir);
#else
  RemoveSamples((u16*)((u8*)prj + g->sampleOff));
#endif
  RemoveMacros((u16*)((u8*)prj + g->macroOff));
  RemoveCurves((u16*)((u8*)prj + g->curveOff));
  RemoveKeymaps((u16*)((u8*)prj + g->keymapOff));
  RemoveLayers((u16*)((u8*)prj + g->layerOff));
  if (g->type == 1) {
    RemoveFXTab(g->id);
  }
  return TRUE;
}

/*












*/

#endif

#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 2)
size_t sndStackGetSize(void) { return sizeof(GSTACK_INST); }

u32 sndStackAdd(void* stackWorkMem, u32 aramBase, u32 aramSize) {
  GSTACK_INST* gs; // r31
  u32 id;          // r30

  MUSY_ASSERT_MSG(sndActive != FALSE, "Sound system is not initialized.");
  MUSY_ASSERT_MSG((aramBase & 31) == 0, "ARAM area base must be 32-byte aligned.");
  MUSY_ASSERT_MSG((aramSize & 31) == 0, "ARAM area size must be a multiple of 32 bytes.");
#if MUSY_TARGET == MUSY_TARGET_PC
  hwDisableIrq();
#endif
  do {
    for (;;) {
      id = gsNextID;
      gsNextID = id + 1;
      if (id == -2) {
        continue;
      }
      if (id == -1) {
        continue;
      }
      break;
    }
    for (gs = gsRoot; gs != NULL; gs = gs->next) {
      if (gs->id == id) {
        break;
      }
    }
  } while (gs != NULL);
  dataInitStackInstance((GSTACK_INST*)stackWorkMem, id, aramBase, aramSize);
#if MUSY_TARGET == MUSY_TARGET_PC
  hwEnableIrq();
#endif
  return id;
}

u32 sndStackRemove(u32 id) {
  GSTACK_INST* gs;  // r31
  GSTACK_INST* lgs; // r29

  MUSY_ASSERT_MSG(sndActive != FALSE, "Sound system is not initialized.");
  MUSY_ASSERT_MSG(id != -2, "Default sound stack cannot be removed.");

#if MUSY_TARGET == MUSY_TARGET_PC
  hwDisableIrq();
#endif
  lgs = NULL;
  for (gs = gsRoot; gs != NULL; gs = gs->next) {
    if (gs->id == id) {
#if MUSY_TARGET == MUSY_TARGET_PC
      if (gs == &gsDefault || gs->sp != 0)
        break;
      if (gs == gsCurrent)
        gsCurrent = &gsDefault;
#endif
      MUSY_ASSERT_MSG(gs->sp == 0, "Sound stack is not empty.");
      if (lgs == NULL) {
        gsRoot = gs->next;
      } else {
        lgs->next = gs->next;
      }
#if MUSY_TARGET == MUSY_TARGET_PC
      hwEnableIrq();
#endif
      return 1;
    }
    lgs = gs;
  }
#if MUSY_TARGET == MUSY_TARGET_PC
  hwEnableIrq();
#endif
  return 0;
}

bool sndStackSetCurrent(u32 id) {
  GSTACK_INST* gs; // r31

  MUSY_ASSERT_MSG(sndActive != FALSE, "Sound system is not initialized.");
#if MUSY_TARGET == MUSY_TARGET_PC
  hwDisableIrq();
#endif
  for (gs = gsRoot; gs != NULL; gs = gs->next) {
    if (gs->id == id) {
      gsCurrent = gs;
#if MUSY_TARGET == MUSY_TARGET_PC
      hwEnableIrq();
#endif
      return 1;
    }
  }
#if MUSY_TARGET == MUSY_TARGET_PC
  hwEnableIrq();
#endif
  return 0;
}

u32 sndStackGetARAMAddressRange(u32 id, u32* start, u32* end) {
  GSTACK_INST* gs; // r31

  MUSY_ASSERT_MSG(sndActive != FALSE, "Sound system is not initialized.");
  for (gs = gsRoot; gs != NULL; gs = gs->next) {
    if (gs->id == id) {
      *start = gs->aramInfo.aramBase;
      *end = gs->aramInfo.aramTop;
      return 1;
    }
  }
  return 0;
}

u32 sndStackGetAvailableSampleMemory(unsigned long id) {
  GSTACK_INST* gs; // r31

  MUSY_ASSERT_MSG(sndActive != FALSE, "Sound system is not initialized.");
  for (gs = gsRoot; gs != NULL; gs = gs->next) {
    if (gs->id == id) {
      return hwGetAvailableSampleMemory(&gs->aramInfo);
    }
  }
  return 0;
}
#endif

u32 seqPlaySong(u16 sgid, u16 sid, void* arrfile, SND_PLAYPARA* para, u8 irq_call, u8 studio) {
  int i;
  GROUP_DATA* g;
  PAGE* norm;
  PAGE* drum;
  MIDISETUP* midiSetup;
  u32 seqId;
  void* prj;
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1)
  GSTACK_INST* gsi;
#endif
  MUSY_ASSERT_MSG(sndActive != FALSE, "Sound system is not initialized.");

#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1)
  for (gsi = gsRoot; gsi != NULL; gsi = gsi->next) {
#endif
    for (i = 0; i < SP_GSI; ++i) {
      if (GS_GSI[i].gAddr->id != sgid) {
        continue;
      }

      if (GS_GSI[i].gAddr->type == 0) {
        g = GS_GSI[i].gAddr;
        prj = GS_GSI[i].prjAddr;
        norm = (PAGE*)((size_t)prj + g->data.song.normpageOff);
        drum = (PAGE*)((size_t)prj + g->data.song.drumpageOff);
        midiSetup = (MIDISETUP*)((size_t)prj + g->data.song.midiSetupOff);
        while (
#if MUSY_TARGET == MUSY_TARGET_PC
            (u8*)midiSetup + sizeof(*midiSetup) <= (u8*)prj + g->nextOff &&
#endif
            midiSetup->songId != 0xFFFF) {
          if (midiSetup->songId == sid) {
            if (irq_call != 0) {
              seqId = seqStartPlay(norm, drum, midiSetup, (u32*)arrfile, para, studio, sgid);
            } else {
              hwDisableIrq();
              seqId = seqStartPlay(norm, drum, midiSetup, (u32*)arrfile, para, studio, sgid);
              hwEnableIrq();
            }
            return seqId;
          }

          ++midiSetup;
#if MUSY_VERSION < MUSY_VERSION_CHECK(1, 5, 1)
          (void)midiSetup; // 1.5.0 debug register allocation (midiSetup before gs)
#endif
        }

#if MUSY_VERSION < MUSY_VERSION_CHECK(2, 0, 0)
        MUSY_DEBUG("Song ID=%d is not in group ID=%d.", sid, sgid);
#else
      MUSY_DEBUG("Song ID=%d is not in group ID=%d.\n", sid, sgid);
#endif
        return 0xffffffff;
      } else {
#if MUSY_VERSION < MUSY_VERSION_CHECK(2, 0, 0)
        MUSY_DEBUG("Group ID=%d is no songgroup.", sgid);
#else
      MUSY_DEBUG("Group ID=%d is no songgroup.\n", sgid);
#endif
        return 0xffffffff;
      }
    }
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1)
  }
#endif

#if MUSY_VERSION < MUSY_VERSION_CHECK(2, 0, 0)
  MUSY_DEBUG("Group ID=%d is not on soundstack.", sgid);
#elif MUSY_VERSION < MUSY_VERSION_CHECK(2, 0, 1)
  MUSY_DEBUG("Group ID=%d is not on soundstack.\n", sgid);
#else
  MUSY_DEBUG("Group ID=%d is not on any soundstack.\n", sgid);
#endif
  return 0xffffffff;
}

// The 2.0.2+ GC release library inlines seqPlaySong into sndSeqPlayEx; the debug and Wii libraries call it
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 2) && !defined(MUSY_BUILD_DEBUG) && MUSY_VERSION < MUSY_VERSION_CHECK(2, 0, 4)
#if MUSY_TARGET != MUSY_TARGET_DOLPHIN
static // C99 needs another definition wherever the compiler doesn't inline it
#endif
inline u32 _seqPlaySong(u16 sgid, u16 sid, void* arrfile, SND_PLAYPARA* para, u8 irq_call,
                        u8 studio) {
  int i;
  GROUP_DATA* g;
  PAGE* norm;
  PAGE* drum;
  MIDISETUP* midiSetup;
  u32 seqId;
  void* prj;
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1)
  GSTACK_INST* gsi;
#endif
  MUSY_ASSERT_MSG(sndActive != FALSE, "Sound system is not initialized.");

#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1)
  for (gsi = gsRoot; gsi != NULL; gsi = gsi->next) {
#endif
    for (i = 0; i < SP_GSI; ++i) {
      if (GS_GSI[i].gAddr->id != sgid) {
        continue;
      }

      if (GS_GSI[i].gAddr->type == 0) {
        g = GS_GSI[i].gAddr;
        prj = GS_GSI[i].prjAddr;
        norm = (PAGE*)((size_t)prj + g->data.song.normpageOff);
        drum = (PAGE*)((size_t)prj + g->data.song.drumpageOff);
        midiSetup = (MIDISETUP*)((size_t)prj + g->data.song.midiSetupOff);
        while (
#if MUSY_TARGET == MUSY_TARGET_PC
            (u8*)midiSetup + sizeof(*midiSetup) <= (u8*)prj + g->nextOff &&
#endif
            midiSetup->songId != 0xFFFF) {
          if (midiSetup->songId == sid) {
            if (irq_call != 0) {
              seqId = seqStartPlay(norm, drum, midiSetup, (u32*)arrfile, para, studio, sgid);
            } else {
              hwDisableIrq();
              seqId = seqStartPlay(norm, drum, midiSetup, (u32*)arrfile, para, studio, sgid);
              hwEnableIrq();
            }
            return seqId;
          }

          ++midiSetup;
        }

#if MUSY_VERSION < MUSY_VERSION_CHECK(2, 0, 0)
        MUSY_DEBUG("Song ID=%d is not in group ID=%d.", sid, sgid);
#else
      MUSY_DEBUG("Song ID=%d is not in group ID=%d.\n", sid, sgid);
#endif
        return 0xffffffff;
      } else {
#if MUSY_VERSION < MUSY_VERSION_CHECK(2, 0, 0)
        MUSY_DEBUG("Group ID=%d is no songgroup.", sgid);
#else
      MUSY_DEBUG("Group ID=%d is no songgroup.\n", sgid);
#endif
        return 0xffffffff;
      }
    }
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 1)
  }
#endif

#if MUSY_VERSION < MUSY_VERSION_CHECK(2, 0, 0)
  MUSY_DEBUG("Group ID=%d is not on soundstack.", sgid);
#elif MUSY_VERSION < MUSY_VERSION_CHECK(2, 0, 1)
  MUSY_DEBUG("Group ID=%d is not on soundstack.\n", sgid);
#else
  MUSY_DEBUG("Group ID=%d is not on any soundstack.\n", sgid);
#endif
  return 0xffffffff;
}
#endif

u32 sndSeqPlayEx(u16 sgid, u16 sid, void* arrfile, SND_PLAYPARA* para, u8 studio) {
#if MUSY_TARGET == MUSY_TARGET_PC
  if (!sndActive || !arrfile || studio >= salMaxStudioNum || !hwIsStudioActive(studio))
    return SND_ID_ERROR;
  hwDisableIrq();
  salPCCollectSongs();
  u32 result = seqPlaySong(sgid, sid, arrfile, para, 1, studio);
  hwEnableIrq();
  return result;
#else
#if MUSY_VERSION >= MUSY_VERSION_CHECK(2, 0, 2) && !defined(MUSY_BUILD_DEBUG) && MUSY_VERSION < MUSY_VERSION_CHECK(2, 0, 4)
  return _seqPlaySong(sgid, sid, arrfile, para, 0, studio);
#else
  return seqPlaySong(sgid, sid, arrfile, para, 0, studio);
#endif
#endif
}
