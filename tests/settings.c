/*******************************************************************************
 *                _____   _   _   ____   _____                                 *
 *       ======  |  ___| | | | | / ___| | ____|  ======      15.12.2026        *
 *       ======  | |_    | | | | \___ \ |  _|    ======        FUSE            *
 *       ======  |  _|   | |_| |  ___) || |___   ======                        *
 *       ======  |_|      \___/  |____/ |_____|  ======                        *
 *                                                                             *
 ******************************************************************************/
/*******************************************************************************
 * Include files
 ******************************************************************************/
#include "flash.h"

/*******************************************************************************
 * Local pre-processor symbols/macros ('#define')
 ******************************************************************************/
/*******************************************************************************
 * Local type definitions ('typedef')
 ******************************************************************************/
typedef enum
{
  LEVEL = 0,
  PERIOD = 700,
  NAME = 3,
  LOW = 4,
  ENABLE = 6,
  KEY = 8,
  PAIR = 9,
  SCALE = 10,
  OPAQUE = 11
} test_id_t;

typedef struct
{
  uint8_t threshold, secret;
  char name[6];
  uint32_t interval, calls;
  bool busy_f, locked_f;
  fuse_settings_probe_t probe;
  fuse_settings_report_t report;
  fuse_settings_config_t config;
} test_settings_ctx_t;

/*******************************************************************************
 * Global variable definitions (declared in header file with 'extern')
 ******************************************************************************/
/*******************************************************************************
 * Local variable definitions ('static')
 ******************************************************************************/
static test_settings_ctx_t test_ctx_s =
{
  .threshold = 0U,
  .secret = 0U,
  .name = {0},
  .interval = 0U,
  .calls = 0U,
  .busy_f = false,
  .locked_f = false,
  .probe =
  {
    .schema_status = FUSE_NOT_READY,
    .provision_status = FUSE_NOT_READY,
    .version = 0U,
    .compatible = false,
    .provisioned = false
  },
  .report =
  {
    .state = FUSE_SETTINGS_CLOSED,
    .status = FUSE_NOT_READY,
    .created = false,
    .rebuilt = false,
    .schema_written = false,
    .repaired = false,
    .restored = 0U,
    .recovered = false
  },
  .config =
  {
    .partition = FUSE_PART_SETTINGS,
    .table = NULL,
    .count = 0U,
    .consumers = NULL,
    .consumer_count = 0U,
    .version = 0U,
    .flags = FUSE_SETTINGS_NONE,
    .lock = NULL,
    .unlock = NULL
  }
};
static const struct fdb_kvdb test_empty_db_s =
{
  .parent =
  {
    .fuse_read_only = false,
    .fuse_io_error = false,
    .fuse_needs_recovery = false,
    .name = NULL,
    .type = FDB_DB_TYPE_KV,
    .storage = { .part = NULL },
    .sec_size = 0U,
    .max_size = 0U,
    .oldest_addr = 0U,
    .init_ok = false,
    .file_mode = false,
    .not_formatable = false,
    .lock = NULL,
    .unlock = NULL,
    .user_data = NULL
  },
  .default_kvs = { .kvs = NULL, .num = 0U },
  .gc_request = false,
  .in_recovery_check = false,
  .cur_kv =
  {
    .status = FDB_KV_UNUSED,
    .crc_is_ok = false,
    .name_len = 0U,
    .magic = 0U,
    .len = 0U,
    .value_len = 0U,
    .name = {0},
    .addr = { .start = 0U, .value = 0U }
  },
  .cur_sector =
  {
    .check_ok = false,
    .status = { .store = FDB_SECTOR_STORE_UNUSED, .dirty = FDB_SECTOR_DIRTY_UNUSED },
    .addr = 0U,
    .magic = 0U,
    .combined = 0U,
    .remain = 0U,
    .empty_kv = 0U
  },
  .last_is_complete_del = false,
#ifdef FDB_KV_USING_CACHE
  .kv_cache_table = { { .name_crc = 0U, .active = 0U, .addr = 0U } },
  .sector_cache_table =
  {
    {
      .check_ok = false,
      .status = { .store = FDB_SECTOR_STORE_UNUSED, .dirty = FDB_SECTOR_DIRTY_UNUSED },
      .addr = 0U,
      .magic = 0U,
      .combined = 0U,
      .remain = 0U,
      .empty_kv = 0U
    }
  },
#endif
  .user_data = NULL
};

static const uint8_t test_pair_s[2] = {1, 2};

/*******************************************************************************
 * Function implementation - global ('extern') and local ('static')
 ******************************************************************************/
/*******************************************************************************
 * @brief  Acquire the mock lock and detect recursive acquisition.
 * @param  None.
 * @return False when the simulated device is busy.
 ******************************************************************************/
static bool test_lock(void)
{
  test_settings_ctx_t* ctx = &test_ctx_s;
  assert(!ctx->locked_f);
  if(ctx->busy_f) return false;
  ctx->locked_f = true;
  return true;
}

/*******************************************************************************
 * @brief  Check and release the mock lock.
 * @param  None.
 * @return None.
 ******************************************************************************/
static void test_unlock(void)
{
  test_settings_ctx_t* ctx = &test_ctx_s;
  assert(ctx->locked_f);
  ctx->locked_f = false;
}

/*******************************************************************************
 * @brief  Check callback ordering and the set of changed consumer fields.
 * @param  changes Set of modified settings.
 * @return None.
 ******************************************************************************/
static void test_apply(const fuse_settings_changes_t* changes)
{
  test_settings_ctx_t* ctx = &test_ctx_s;
  assert(!ctx->locked_f);
  assert(fuse_changed(changes, LEVEL) || fuse_changed(changes, PERIOD) ||
         fuse_changed(changes, KEY) || fuse_changed(changes, NAME));
  ++ctx->calls;
}

/*******************************************************************************
 * @brief  Validate a custom two-byte increasing pair.
 * @param  bytes Raw value.
 * @param  size Byte count.
 * @param  user Expected default array.
 * @return True for a correctly ordered pair with the expected context.
 ******************************************************************************/
static bool test_ordered(const void* bytes, size_t size, const void* user)
{
  const uint8_t* p = bytes;
  return size == 2 && p[0] < p[1] && user == test_pair_s;
}

/*******************************************************************************
 * Settings and consumer tables
 ******************************************************************************/
FUSE_TABLE(static const fuse_settings_entry_t, test_table_s,
  // ID     Key       Type              Access   Size                Initial                  Range (min, max)                    Validate      User
  { LEVEL,  "level",  FUSE_TYPE_U8,     FUSE_RW, sizeof(uint8_t),    &(const uint8_t){3},     { .integer = {   1,          8 } }, NULL,         NULL },
  { PERIOD, "period", FUSE_TYPE_U32,    FUSE_RW, sizeof(uint32_t),   &(const uint32_t){300},  { .integer = {   0, UINT32_MAX } }, NULL,         NULL },
  { NAME,   "name",   FUSE_TYPE_STRING, FUSE_RW, 6,                  (const char[6]){"VEGA"}, { .integer = {   0,          0 } }, NULL,         NULL },
  { LOW,    "low",    FUSE_TYPE_I8,     FUSE_RW, sizeof(int8_t),     &(const int8_t){-10},    { .integer = { -30,          5 } }, NULL,         NULL },
  { ENABLE, "enable", FUSE_TYPE_BOOL,   FUSE_RO, sizeof(uint8_t),    &(const uint8_t){1},     { .integer = {   0,          1 } }, NULL,         NULL },
  { KEY,    "secret", FUSE_TYPE_U8,     FUSE_WO, sizeof(uint8_t),    &(const uint8_t){0},     { .integer = {   0,        255 } }, NULL,         NULL },
  { PAIR,   "pair",   FUSE_TYPE_USER,   FUSE_RW, sizeof test_pair_s, test_pair_s,             { .integer = {   0,          0 } }, test_ordered, test_pair_s },
  { SCALE,  "scale",  FUSE_TYPE_FLOAT,  FUSE_RW, sizeof(float),      &(const float){1},       { .real    = {  -5,          5 } }, NULL,         NULL },
  { OPAQUE, "blob",   FUSE_TYPE_BLOB,   FUSE_RW, sizeof test_pair_s, test_pair_s,             { .integer = {   0,          0 } }, NULL,         NULL }
);

FUSE_TABLE(static const fuse_settings_field_t, test_fields_s,
  // ID     Destination            Size
  { LEVEL,  &test_ctx_s.threshold, sizeof test_ctx_s.threshold },
  { PERIOD, &test_ctx_s.interval,  sizeof test_ctx_s.interval },
  { KEY,    &test_ctx_s.secret,    sizeof test_ctx_s.secret },
  { NAME,   &test_ctx_s.name,      sizeof test_ctx_s.name }
);

const fuse_settings_consumer_t test_consumer_g =
{
  .fields = test_fields_s,
  .count = test_fields_s_count,
  .apply = test_apply
};

static const fuse_settings_consumer_t* const test_consumers_s[] = { &test_consumer_g };
static const fuse_settings_config_t test_config_s =
{
  .partition = FUSE_PART_SETTINGS,
  .table = test_table_s,
  .count = test_table_s_count,
  .consumers = test_consumers_s,
  .consumer_count = sizeof test_consumers_s / sizeof test_consumers_s[0],
  .version = 1,
  .flags = FUSE_SETTINGS_PROVISIONING | FUSE_SETTINGS_RESET_OLDER_SCHEMA | FUSE_SETTINGS_FALLBACK,
  .lock = test_lock,
  .unlock = test_unlock
};

/*******************************************************************************
 * @brief  Bind the current test configuration.
 * @param  ctx Active test configuration and application fields.
 * @return None.
 ******************************************************************************/
static void test_start(test_settings_ctx_t* ctx)
{
  assert(fuse_settings_init(&ctx->config) == FUSE_OK);
}

/*******************************************************************************
 * @brief  Close the test database and check the lock balance.
 * @param  ctx Active test configuration and application fields.
 * @return None.
 ******************************************************************************/
static void test_stop(test_settings_ctx_t* ctx)
{
  assert(fuse_settings_close() == FUSE_OK && !ctx->locked_f);
}

/*******************************************************************************
 * @brief  Require a fully operational settings store.
 * @param  ctx Active test configuration and application fields.
 * @return None.
 ******************************************************************************/
static void test_open_ok(test_settings_ctx_t* ctx)
{
  assert(fuse_settings_open(&ctx->report) == FUSE_OK && ctx->report.state == FUSE_SETTINGS_READY);
}

/*******************************************************************************
 * @brief  Reject inconsistent tables and bindings before touching flash.
 * @param  ctx Active test configuration and application fields.
 * @return None.
 ******************************************************************************/
static void test_config(test_settings_ctx_t* ctx)
{
  test_flash_ctx_t* flash = test_flash_get();
  fuse_settings_config_t bad = ctx->config;
  fuse_settings_entry_t dup[] = { test_table_s[0], test_table_s[0] };
  bad.table = dup;
  bad.count = 2;
  assert(fuse_settings_init(&bad) == FUSE_CONFIG);
  bad.count = 1U;
  bad.consumers = NULL;
  bad.consumer_count = 0U;
  dup[0].key = "schema_version";
  assert(fuse_settings_init(&bad) == FUSE_CONFIG);
  dup[0].key = "provisioned";
  assert(fuse_settings_init(&bad) == FUSE_CONFIG);
  bad = ctx->config;
  bad.flags = UINT32_C(0x80000000);
  assert(fuse_settings_init(&bad) == FUSE_CONFIG);
  bad = ctx->config;
  bad.partition = FUSE_PART_COUNT;
  assert(fuse_settings_init(&bad) == FUSE_CONFIG);
  bad = ctx->config;
  bad.lock = NULL;
  assert(fuse_settings_init(&bad) == FUSE_CONFIG);
  bad = ctx->config;
  const fuse_settings_field_t wrong[] = { { .id = LEVEL, .dest = &ctx->interval, .size = sizeof ctx->interval } };
  const fuse_settings_consumer_t c = { .fields = wrong, .count = 1, .apply = NULL };
  const fuse_settings_consumer_t* list[] = { &c };
  bad.consumers = list;
  assert(fuse_settings_init(&bad) == FUSE_CONFIG);
  assert(!flash->writes && !flash->erases && !flash->reads);
}

/*******************************************************************************
 * @brief  Verify descriptor iteration independently of flash and sparse IDs.
 * @param  ctx Settings configuration and application fields.
 * @return None.
 ******************************************************************************/
static void test_iteration(test_settings_ctx_t* ctx)
{
  const test_flash_ctx_t* flash = test_flash_get();
  assert(fuse_settings_count() == 0);
  assert(fuse_settings_at(0) == NULL);
  test_start(ctx);
  assert(fuse_settings_count() == ctx->config.count);
  assert(fuse_settings_at(1)->id == PERIOD);
  assert(fuse_settings_at(PERIOD) == NULL);
  assert(fuse_settings_at(SIZE_MAX) == NULL);
  assert(fuse_settings_at(ctx->config.count) == NULL);

  for(size_t i = 0; i < fuse_settings_count(); ++i)
  {
    const fuse_settings_entry_t* setting = fuse_settings_at(i);
    assert(setting == &ctx->config.table[i]);
    assert(fuse_settings_find(setting->id) == setting);
  }
  assert(!flash->reads && !flash->writes && !flash->erases);
}

/*******************************************************************************
 * @brief  Check validation, callbacks, deferred updates and retained values.
 * @param  ctx Active test configuration and application fields.
 * @return None.
 ******************************************************************************/
static void test_settings(test_settings_ctx_t* ctx)
{
  test_flash_ctx_t* flash = test_flash_get();
  test_start(ctx);
  assert(test_flash_probe(&ctx->probe) == FUSE_EMPTY);
  test_open_ok(ctx);
  assert(ctx->report.created && ctx->report.schema_written && ctx->report.restored == test_config_s.count);
  assert(ctx->threshold == 3 && ctx->interval == 300 && !ctx->calls);
  assert(test_table_s_count == 9 && test_consumer_g.count == 4);
  assert(test_consumer_g.fields[3].size == sizeof ctx->name);
  assert(!memcmp(ctx->name, (const char[6]){"VEGA"}, sizeof ctx->name));
  assert(test_flash_probe(&ctx->probe) == FUSE_BUSY);
  uint8_t a = 7;
  uint32_t b = UINT32_MAX;
  uint32_t before = flash->writes;
  assert(fuse_settings_set(LEVEL, &a, 2) == FUSE_SIZE);
  assert(fuse_settings_set(ENABLE, &a, 1) == FUSE_ACCESS);
  assert(fuse_settings_set(LEVEL, &(uint8_t){0}, 1) == FUSE_RANGE);
  assert(fuse_settings_set(NAME, "abcdef", 6) == FUSE_RANGE);
  assert(fuse_settings_set(PAIR, "21", 2) == FUSE_RANGE);
  assert(fuse_settings_set(LOW, &(int8_t){-40}, 1) == FUSE_RANGE);
  assert(fuse_settings_set(SCALE, &(float){6.0f}, sizeof(float)) == FUSE_RANGE);
  assert(fuse_settings_get(KEY, &a, 1) == FUSE_ACCESS);
  assert(fuse_settings_get(2, &a, 1) == FUSE_UNKNOWN_ID);
  ctx->busy_f = true;
  assert(fuse_settings_set(LEVEL, &a, 1) == FUSE_BUSY);
  ctx->busy_f = false;
  fuse_settings_write_t items[] =
  {
    { .id = LEVEL, .data = &a, .size = 1 },
    { .id = LEVEL, .data = &a, .size = 1 }
  };
  assert(fuse_settings_set_many(items, 2, NULL, NULL) == FUSE_DUPLICATE);
  items[1] = (fuse_settings_write_t){ .id = PERIOD, .data = &b, .size = 1 };
  assert(fuse_settings_set_many(items, 2, NULL, NULL) == FUSE_SIZE);
  assert(flash->writes == before && !ctx->calls);
  items[1].size = sizeof b;
  fuse_settings_changes_t pending = { .bits = {0} };
  size_t completed;
  assert(fuse_settings_set_many(items, 2, &completed, &pending) == FUSE_OK);
  assert(completed == 2 && ctx->threshold == 7 && ctx->interval == b && !ctx->calls);
  assert(fuse_changed(&pending, PERIOD) && fuse_changed(&pending, LEVEL));
  fuse_settings_apply(&pending);
  fuse_settings_apply(&pending);
  before = flash->writes;
  assert(fuse_settings_set(LEVEL, &a, 1) == FUSE_OK && flash->writes == before && ctx->calls == 1);
  ctx->threshold = 0;
  assert(fuse_settings_load(&test_consumer_g) == FUSE_OK && ctx->threshold == 7);
  assert(fuse_settings_set(KEY, &a, 1) == FUSE_OK && ctx->secret == 7 && ctx->calls == 2);
  assert(fuse_settings_provisioned_set(true) == FUSE_OK);
  test_stop(ctx);
  assert(test_flash_probe(&ctx->probe) == FUSE_OK && ctx->probe.provisioned && ctx->probe.compatible);
  before = flash->writes;
  test_open_ok(ctx);
  assert(!ctx->report.repaired && ctx->threshold == 7 && ctx->interval == UINT32_MAX && flash->writes == before);
  test_stop(ctx);

  // Toggle provisioning in the same build. Keep the stored flag intact while disabled.
  fuse_settings_config_t disabled = ctx->config;
  disabled.flags = FUSE_SETTINGS_NONE;
  assert(fuse_settings_init(&disabled) == FUSE_OK);
  assert(test_flash_probe(&ctx->probe) == FUSE_OK && !ctx->probe.provisioned);
  test_open_ok(ctx);
  bool provisioned = false;
  assert(fuse_settings_provisioned_get(&provisioned) == FUSE_CONFIG);
  assert(fuse_settings_provisioned_set(false) == FUSE_CONFIG);
  test_stop(ctx);
  test_start(ctx);
  assert(test_flash_probe(&ctx->probe) == FUSE_OK && ctx->probe.provisioned);
  assert(flash->writes == before);
}

/*******************************************************************************
 * @brief  Emulate a direct write by a previous firmware revision.
 * @param  key Persistent key.
 * @param  data Value bytes.
 * @param  n Byte count.
 * @return None.
 ******************************************************************************/
static void test_raw_value(const char* key, const void* data, size_t n)
{
  struct fdb_kvdb db = test_empty_db_s;
  struct fdb_blob blob =
  {
    .buf = NULL,
    .size = 0U,
    .saved = { .meta_addr = 0U, .addr = 0U, .len = 0U }
  };
  bool no_format_f = true;
  fdb_kvdb_control(&db, FDB_KVDB_CTRL_SET_NOT_FORMAT, &no_format_f);
  assert(fdb_kvdb_init(&db, "settings", "settings", NULL, NULL) == FDB_NO_ERR);
  assert(fdb_kv_set_blob(&db, key, fdb_blob_make(&blob, data, n)) == FDB_NO_ERR);
  assert(fdb_kvdb_deinit(&db) == FDB_NO_ERR);
}

/*******************************************************************************
 * @brief  Verify local recovery, provisioning and schema transitions.
 * @param  ctx Active test configuration and application fields.
 * @return None.
 ******************************************************************************/
static void test_repair(test_settings_ctx_t* ctx)
{
  test_flash_ctx_t* flash = test_flash_get();
  test_raw_value("level", &(uint8_t){10}, 1);
  test_open_ok(ctx);
  bool flag;
  assert(ctx->report.restored == 1 && ctx->threshold == 3 && ctx->interval == UINT32_MAX);
  assert(fuse_settings_provisioned_get(&flag) == FUSE_OK && !flag);
  assert(fuse_settings_provisioned_set(true) == FUSE_OK);
  uint32_t before = ctx->calls;
  assert(fuse_settings_restore_defaults() == FUSE_OK && ctx->calls == before + 1);
  assert(ctx->threshold == 3 && ctx->interval == 300 && !ctx->secret);
  assert(fuse_settings_provisioned_get(&flag) == FUSE_OK && !flag);
  test_stop(ctx);
  test_raw_value("schema_version", &(uint32_t){2}, 4);
  assert(test_flash_probe(&ctx->probe) == FUSE_OK && !ctx->probe.compatible && ctx->probe.version == 2);
  uint32_t w = flash->writes, e = flash->erases;
  assert(fuse_settings_open(&ctx->report) == FUSE_INCOMPATIBLE && ctx->report.state == FUSE_SETTINGS_DEFAULTS_ONLY);
  assert(fuse_settings_get(PERIOD, &ctx->interval, 4) == FUSE_DEFAULTED && ctx->interval == 300);
  assert(fuse_settings_set(LEVEL, &(uint8_t){1}, 1) == FUSE_NOT_READY);
  assert(w == flash->writes && e == flash->erases);
  test_stop(ctx);
  ctx->config.version = 3;
  test_start(ctx);
  test_open_ok(ctx);
  assert(ctx->report.schema_written && ctx->report.restored == ctx->config.count && ctx->threshold == 3);
  test_stop(ctx);
}

/*******************************************************************************
 * @brief  Detect a bad CRC on a cached but otherwise plausible value.
 * @param  ctx Active test configuration and application fields.
 * @return None.
 ******************************************************************************/
static void test_crc(test_settings_ctx_t* ctx)
{
  test_flash_ctx_t* flash = test_flash_get();
  struct fdb_kvdb db = test_empty_db_s;
  struct fdb_kv kv =
  {
    .status = FDB_KV_UNUSED,
    .crc_is_ok = false,
    .name_len = 0U,
    .magic = 0U,
    .len = 0U,
    .value_len = 0U,
    .name = {0},
    .addr = { .start = 0U, .value = 0U }
  };
  bool no_format_f = true;
  fdb_kvdb_control(&db, FDB_KVDB_CTRL_SET_NOT_FORMAT, &no_format_f);
  assert(fdb_kvdb_init(&db, "settings", "settings", NULL, NULL) == FDB_NO_ERR);
  assert(fdb_kv_get_obj(&db, "level", &kv));
  assert(fdb_kvdb_deinit(&db) == FDB_NO_ERR);
  ctx->config.flags |= FUSE_SETTINGS_REPAIR_ON_READ;
  test_start(ctx);
  test_open_ok(ctx);
  uint8_t repaired_value = 0U;
  flash->memory[kv.addr.value] ^= 1U;
  assert(fuse_settings_get(LEVEL, &repaired_value, 1U) == FUSE_DEFAULTED && repaired_value == 3U);
  assert(fuse_settings_get(LEVEL, &repaired_value, 1U) == FUSE_OK);
  test_stop(ctx);
  ctx->config.flags &= ~FUSE_SETTINGS_REPAIR_ON_READ;
  test_start(ctx);
  db = test_empty_db_s;
  fdb_kvdb_control(&db, FDB_KVDB_CTRL_SET_NOT_FORMAT, &no_format_f);
  assert(fdb_kvdb_init(&db, "settings", "settings", NULL, NULL) == FDB_NO_ERR);
  assert(fdb_kv_get_obj(&db, "level", &kv));
  assert(fdb_kvdb_deinit(&db) == FDB_NO_ERR);
  test_open_ok(ctx);
  uint8_t value;
  assert(fuse_settings_get(LEVEL, &value, 1) == FUSE_OK && value == 3);
  flash->memory[kv.addr.value] ^= 1; /* A still in-range value with a bad CRC. */
  assert(fuse_settings_get(LEVEL, &value, 1) != FUSE_OK);
  test_stop(ctx);
  test_open_ok(ctx);
  assert(ctx->report.restored == 1 && !ctx->report.rebuilt && ctx->threshold == 3);
  test_stop(ctx);
}

/*******************************************************************************
 * @brief  Interrupt writes, inject device failures and check recovery boundaries.
 * @param  ctx Active test configuration and application fields.
 * @return None.
 ******************************************************************************/
static void test_failures(test_settings_ctx_t* ctx)
{
  test_flash_ctx_t* flash = test_flash_get();
  uint32_t w = flash->writes, e = flash->erases;
  flash->fail_read = flash->reads + 1;
  assert(test_flash_probe(&ctx->probe) == FUSE_IO);
  ctx->config.flags |= FUSE_SETTINGS_REBUILD_CORRUPT;
  test_start(ctx);
  flash->fail_read = flash->reads + 2;
  assert(fuse_settings_open(&ctx->report) == FUSE_IO && w == flash->writes && e == flash->erases);
  test_stop(ctx);
  test_open_ok(ctx);
  uint32_t before = ctx->calls;
  flash->fail_write = flash->writes + 1;
  assert(fuse_settings_set(LEVEL, &(uint8_t){6}, 1) == FUSE_IO);
  assert(ctx->threshold == 3 && ctx->calls == before && flash->erases == e);
  test_stop(ctx);

  static uint8_t saved[FUSE_LENGTH];
  memcpy(saved, flash->memory, sizeof saved);
  uint32_t needs_recovery = 0;
  for(uint32_t cut = 1; cut <= 10; ++cut)
  {
    memcpy(flash->memory, saved, sizeof saved);
    test_open_ok(ctx);
    flash->fail_write = flash->writes + cut;
    fuse_status_t result = fuse_settings_set(LEVEL, &(uint8_t){6}, 1);
    flash->fail_write = 0;
    assert(result == FUSE_OK || result == FUSE_IO);
    test_stop(ctx);
    result = test_flash_probe(&ctx->probe);
    if(result == FUSE_NEEDS_RECOVERY) ++needs_recovery;
    else assert(result == FUSE_OK);
    test_open_ok(ctx);
    assert(!ctx->report.rebuilt && (ctx->threshold == 3 || ctx->threshold == 6));
    test_stop(ctx);
  }
  assert(needs_recovery > 0);

  /* Force an I/O error on the second write and verify the committed prefix. */
  memcpy(flash->memory, saved, sizeof saved);
  test_open_ok(ctx);
  w = flash->writes;
  assert(fuse_settings_set(LEVEL, &(uint8_t){5}, 1) == FUSE_OK);
  uint32_t first_cost = flash->writes - w;
  test_stop(ctx);
  memcpy(flash->memory, saved, sizeof saved);
  test_open_ok(ctx);
  before = ctx->calls;
  flash->fail_write = flash->writes + first_cost + 1;
  fuse_settings_write_t batch[] =
  {
    { .id = LEVEL, .data = &(uint8_t){5}, .size = 1 },
    { .id = PERIOD, .data = &(uint32_t){99}, .size = 4 }
  };
  size_t completed;
  assert(fuse_settings_set_many(batch, 2, &completed, NULL) == FUSE_IO);
  assert(completed == 1 && ctx->calls == before + 1 && ctx->threshold == 5 && ctx->interval == 300);
  test_stop(ctx);
  test_open_ok(ctx);
  assert(ctx->threshold == 5 && ctx->interval == 300);
  test_stop(ctx);

  memset(flash->memory, 0, 64);
  assert(test_flash_probe(&ctx->probe) == FUSE_INVALID);
  ctx->config.flags &= ~FUSE_SETTINGS_REBUILD_CORRUPT;
  test_start(ctx);
  w = flash->writes;
  e = flash->erases;
  assert(fuse_settings_open(&ctx->report) == FUSE_NEEDS_RECOVERY && w == flash->writes && e == flash->erases);
  test_stop(ctx);
  ctx->config.flags |= FUSE_SETTINGS_REBUILD_CORRUPT;
  test_start(ctx);
  flash->fail_erase = flash->erases + 1;
  assert(fuse_settings_open(&ctx->report) == FUSE_IO && flash->erases == e + 1 && w == flash->writes);
  test_stop(ctx);
  test_open_ok(ctx);
  assert(ctx->report.rebuilt && ctx->report.created);
  test_stop(ctx);
}

/*******************************************************************************
 * @brief  Exercise all change-set words with sparse IDs and 88 settings.
 * @param  ctx Active test configuration and application fields.
 * @return None.
 ******************************************************************************/
static void test_wide(test_settings_ctx_t* ctx)
{
  test_flash_blank();
  static fuse_settings_entry_t wide[88];
  static char keys[88][16];
  for(uint32_t i = 0; i < 88; ++i)
  {
    snprintf(keys[i], sizeof keys[i], "s.%u", i);
    wide[i] = test_table_s[0];
    wide[i].id = 100 + i;
    wide[i].key = keys[i];
  }
  wide[87].id = LEVEL;
  const fuse_settings_field_t last[] = { { .id = LEVEL, .dest = &ctx->threshold, .size = sizeof ctx->threshold } };
  const fuse_settings_consumer_t c = { .fields = last, .count = 1, .apply = test_apply };
  const fuse_settings_consumer_t* const list[] = { &c };
  ctx->config.table = wide;
  ctx->config.count = 88;
  ctx->config.consumers = list;
  test_start(ctx);
  test_open_ok(ctx);
  uint32_t before = ctx->calls;
  assert(fuse_settings_count() == 88 && fuse_settings_at(87) == &wide[87]);
  assert(ctx->report.restored == 88 && fuse_settings_set(LEVEL, &(uint8_t){4}, 1) == FUSE_OK);
  assert(ctx->threshold == 4 && ctx->calls == before + 1);
  test_stop(ctx);
  assert(fuse_settings_count() == 88 && fuse_settings_at(88) == NULL);
  test_open_ok(ctx);
  assert(!ctx->report.repaired && ctx->threshold == 4);
  test_stop(ctx);
  ctx->config = test_config_s;
}

/*******************************************************************************
 * @brief  Exercise plain C descriptors, signed limits and unaligned writes.
 * @param  ctx Test configuration restored after the check.
 * @return None.
 ******************************************************************************/
static void test_explicit_settings(test_settings_ctx_t* ctx)
{
  static const uint16_t level = 10;
  static const int16_t offset = -1;
  static const int32_t counter = INT32_MIN;
  static const fuse_settings_entry_t settings[] =
  {
    {
      .id = 0,
      .key = "level",
      .type = FUSE_TYPE_U16,
      .access = FUSE_RW,
      .size = sizeof level,
      .initial = &level,
      .range.integer = { .min = 1, .max = 100 },
      .validate = NULL,
      .user = NULL
    },
    {
      .id = 5,
      .key = "offset",
      .type = FUSE_TYPE_I16,
      .access = FUSE_RW,
      .size = sizeof offset,
      .initial = &offset,
      .range.integer = { .min = -20, .max = 20 },
      .validate = NULL,
      .user = NULL
    },
    {
      .id = 7,
      .key = "counter",
      .type = FUSE_TYPE_I32,
      .access = FUSE_RW,
      .size = sizeof counter,
      .initial = &counter,
      .range.integer = { .min = INT32_MIN, .max = INT32_MAX },
      .validate = NULL,
      .user = NULL
    }
  };

  test_flash_blank();
  ctx->config.table = settings;
  ctx->config.count = sizeof settings / sizeof settings[0];
  ctx->config.consumers = NULL;
  ctx->config.consumer_count = 0;

  fuse_settings_entry_t invalid = settings[0];
  fuse_settings_config_t config = ctx->config;
  config.table = &invalid;
  config.count = 1;
  invalid.range.integer.min = -1;
  assert(fuse_settings_init(&config) == FUSE_CONFIG);
  invalid = settings[1];
  invalid.range.integer.max = INT16_MAX + 1L;
  assert(fuse_settings_init(&config) == FUSE_CONFIG);

  test_start(ctx);
  test_open_ok(ctx);
  assert(fuse_settings_set(0, &(uint16_t){100}, 2) == FUSE_OK);
  assert(fuse_settings_set(0, &(uint16_t){101}, 2) == FUSE_RANGE);
  assert(fuse_settings_set(5, &(int16_t){-20}, 2) == FUSE_OK);
  assert(fuse_settings_set(5, &(int16_t){-21}, 2) == FUSE_RANGE);

  int32_t value = INT32_MAX;
  uint8_t bytes[sizeof value + 1];
  memcpy(bytes + 1, &value, sizeof value);
  assert(fuse_settings_set(7, bytes + 1, sizeof value) == FUSE_OK);
  test_stop(ctx);
  test_open_ok(ctx);
  value = 0;
  assert(fuse_settings_get(7, &value, sizeof value) == FUSE_OK && value == INT32_MAX);
  assert(!ctx->report.repaired);
  test_stop(ctx);
  ctx->config = test_config_s;
}

/*******************************************************************************
 * @brief  Run the settings profile selected at build time.
 * @param  None.
 * @return Zero on success. An assertion stops the test on failure.
 ******************************************************************************/
int main(void)
{
  test_settings_ctx_t* ctx = &test_ctx_s;
  ctx->config = test_config_s;
  test_flash_blank();
  test_config(ctx);
  test_iteration(ctx);
  test_settings(ctx);
  test_repair(ctx);
  test_crc(ctx);
  test_failures(ctx);
  test_wide(ctx);
  test_explicit_settings(ctx);
  printf("PASS gran=%d: iteration, batches, provisioning, repair, probe, I/O, interrupted writes, 88 IDs\n",
         FUSE_WRITE_GRAN);
  return 0;
}
