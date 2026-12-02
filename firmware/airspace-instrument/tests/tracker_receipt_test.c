// AirESP32ace
// Created by VM, November 2026
/* Actual transport snapshot, bank naming, mask reader and cleanup bodies;
 * substitute only the mutex, FAT directory and serial driver on host. */
#include "tracker_receipt.h"
#include "tracker_storage.h"
#include <assert.h>
#include <errno.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>
#define MAP_STORAGE_BASE_PATH "."
#define portMAX_DELAY 1
static tracker_store_t fake_store, *store=&fake_store;
static uint32_t generation;
static bool ready;
static atomic_bool banks_ready;
static int mutex=1, lock_count, stats, io_error, swap_after_stat;
static void xSemaphoreTake(int m,int limit) { assert(m && limit && !lock_count); lock_count=1; }
static void xSemaphoreGive(int m) { assert(m && lock_count); lock_count=0; }
#include "receipt_slot.inc"
typedef int esp_err_t;
typedef const char httpd_req_t;
enum { ESP_OK=0, ESP_ERR_NOT_FOUND=1 };
static int active_tracked_flight_slot(void) { return 2; }
static esp_err_t httpd_req_get_url_query_str(const char *q,char *buf,size_t n) {
    if (!q) return ESP_ERR_NOT_FOUND;
    if (strlen(q)>=n) return 2;
    strcpy(buf,q); return ESP_OK;
}
#include "receipt_http_slot.inc"
static int checked_stat(const char *p,struct stat *st) {
    assert(lock_count==0); stats++;
    if (swap_after_stat && stats==1) generation++; /* concurrent queue commit */
    if (io_error) { errno=EIO; return -1; }
    return stat(p,st);
}
#define stat(p,s) checked_stat(p,s)
#include "receipt_path.inc"
#include "receipt_masks.inc"
#undef stat
#include "receipt_snapshot.inc"

enum { PACKAGE_NONE, PACKAGE_USB, PACKAGE_WIFI };
static atomic_int package_owner;
static bool usb_package_active, stream_open, paused;
static int abort_calls, pause_calls, usb_package_last_activity_tick;
static unsigned confirmed_files;
static int xTaskGetTickCount(void) { return 101; }
static void app_data_set_paused(bool v) { paused=v; ++pause_calls; }
static void usb_file_abort(void) {
    ++abort_calls;
    if (stream_open && usb_package_active) {
        stream_open=false; usb_package_active=false; atomic_store(&package_owner,PACKAGE_NONE); app_data_set_paused(false);
    }
}
#include "receipt_cancel.inc"
#define USB_FILE_CACHED_PREFIX "ASTFILE:CACHED:"
static void usb_config_send(const char *prefix,const char *name)
{
    assert(!strcmp(prefix,USB_FILE_CACHED_PREFIX) && !strcmp(name,"route_globe_1"));
    assert(usb_package_last_activity_tick==101); /* touch before replying */
}
static bool checksum_match;
static bool file_hash_matches(const char *p,size_t n,uint32_t h)
{ (void)p; (void)n; (void)h; return checksum_match; }
static void begin_cached(const char *final_path,size_t expected_size,uint32_t expected_hash,unsigned bit,const char *name)
{
#include "receipt_cached_branch.inc"
}
static cJSON *field(cJSON *o,const char *key) { return cJSON_GetObjectItemCaseSensitive(o,key); }
static int number(cJSON *o,const char *key) { cJSON *v=field(o,key); assert(cJSON_IsNumber(v));return v->valueint; }
static void asset(const char *p,size_t n)
{
    FILE *f=fopen(p,"wb"); assert(f && n);
    assert(fseek(f,(long)n-1,SEEK_SET)==0 && fputc(0,f)!=EOF && fclose(f)==0);
}
int main(void)
{
    assert(route_slot_from_request(NULL)==2 && route_slot_from_request("view=globe")==2 &&
           route_slot_from_request("view=frame&slot=4")==4 && route_slot_from_request("slot=0&view=globe")==0);
    const char *bad[]={"slot=5","slot=","slot","slot=2&slot=3","slot=xx","slot=-1","slot=4.0",
        "view=globe&slot=45555555555555555555555555555555555555555555555555555555555555"};
    for (unsigned i=0;i<sizeof(bad)/sizeof(*bad);i++) assert(route_slot_from_request(bad[i])==-1);
    assert(!app_tracker_snapshot() && !lock_count);
    ready=true; atomic_store(&banks_ready,true); store->active=-1;
    cJSON *r=app_tracker_snapshot(); assert(r && cJSON_IsArray(field(r,"preparedSlots")));
    assert(cJSON_GetArraySize(field(r,"preparedSlots"))==0 && !field(r,"deviceSlot") && !stats);
    assert(number(r,"preparedFlightCapacity")==5); cJSON_Delete(r);
    store->count=2; store->active=1;
    store->flights[0].display.tracked_flight_slot=2; strcpy(store->flights[0].plan_id,"plan-a");
    strcpy(store->flights[0].display.tracked_flight_number,"AA11");
    store->flights[1].display.tracked_flight_slot=0; strcpy(store->flights[1].plan_id,"plan-b");
    strcpy(store->flights[1].display.tracked_flight_number,"BB22");
    /* Slot 2 uses alternate globe + destination flag; slot 0 is on original banks. */
    store->asset_generation=(1U<<8)|(1U<<11);
    asset("rg2.alt",APP_REMOTE_MAP_BYTES); asset("rf2.rgb",APP_REMOTE_MAP_BYTES);
    asset("fo2.rgb",APP_REMOTE_ROUTE_FLAG_BYTES); asset("fd2.alt",APP_REMOTE_ROUTE_FLAG_BYTES);
    asset("rg.rgb",1); asset("rg.alt",APP_REMOTE_MAP_BYTES); /* wrong size/bank */
    asset("rf.rgb",APP_REMOTE_MAP_BYTES); asset("fd.rgb",APP_REMOTE_ROUTE_FLAG_BYTES);
    generation=7; r=app_tracker_snapshot();
    assert(r && !lock_count && stats==8 && number(r,"queueRevision")==7 &&
           number(r,"assetGeneration")==((1<<8)|(1<<11)) && number(r,"deviceSlot")==0);
    cJSON *a=field(r,"preparedSlots"); assert(cJSON_GetArraySize(a)==2);
    cJSON *x=cJSON_GetArrayItem(a,0),*y=cJSON_GetArrayItem(a,1);
    assert(number(x,"deviceSlot")==2 && !strcmp(field(x,"planId")->valuestring,"plan-a") &&
           !strcmp(field(x,"flightNumber")->valuestring,"AA11") && number(x,"routeMapMask")==3 && number(x,"routeFlagMask")==3);
    assert(number(y,"deviceSlot")==0 && number(y,"routeMapMask")==2 && number(y,"routeFlagMask")==2);
    cJSON_Delete(r);
    store->count=4; store->flights[2].display.tracked_flight_slot=1; store->flights[3].display.tracked_flight_slot=3;
    strcpy(store->flights[2].plan_id,"plan-c"); strcpy(store->flights[3].plan_id,"plan-d");
    stats=0; r=app_tracker_snapshot(); assert(r && stats==16 && number(r,"preparedFlightCount")==4);
    a=field(r,"preparedSlots"); assert(cJSON_GetArraySize(a)==4);
    assert(number(cJSON_GetArrayItem(a,3),"deviceSlot")==3 && !number(cJSON_GetArrayItem(a,2),"routeFlagMask"));
    cJSON_Delete(r);
    store->count=5; store->active=4; store->flights[4].display.tracked_flight_slot=4;
    strcpy(store->flights[4].plan_id,"plan-e");
    store->asset_generation|=0x90000; /* high bit 19: fifth destination flag */
    asset("rg4.alt",APP_REMOTE_MAP_BYTES); asset("rf4.rgb",APP_REMOTE_MAP_BYTES);
    asset("fo4.rgb",APP_REMOTE_ROUTE_FLAG_BYTES); asset("fd4.alt",APP_REMOTE_ROUTE_FLAG_BYTES);
    stats=0; r=app_tracker_snapshot();
    assert(r && stats==20 && number(r,"preparedFlightCount")==5 && number(r,"deviceSlot")==4);
    a=field(r,"preparedSlots"); assert(cJSON_GetArraySize(a)==5); x=cJSON_GetArrayItem(a,4);
    assert(number(x,"deviceSlot")==4 && number(x,"routeMapMask")==3 && number(x,"routeFlagMask")==3 &&
           !strcmp(field(x,"planId")->valuestring,"plan-e")); cJSON_Delete(r);
    store->count=6; assert(!app_tracker_snapshot()); store->count=5;
    io_error=1; assert(!app_tracker_snapshot() && !lock_count); io_error=0;
    swap_after_stat=1;stats=0; assert(!app_tracker_snapshot() && !lock_count); swap_after_stat=0;
    store->flights[1].display.tracked_flight_slot=2; assert(!app_tracker_snapshot()); /* no duplicate slots */
    store->flights[1].display.tracked_flight_slot=0; atomic_store(&banks_ready,false); assert(!app_tracker_snapshot());
    /* Late cache-hit after a slow disk scan extends the USB package deadline. */
    begin_cached("x",1,0,16,"route_globe_1"); assert(!confirmed_files && !usb_package_last_activity_tick);
    checksum_match=true; begin_cached("x",1,0,16,"route_globe_1");
    assert(confirmed_files==16 && usb_package_last_activity_tick==101);
    /* Invalid JSON or explicit abort releases USB with or without an open file,
     * but a request on USB can never reset Wi-Fi's ownership. */
    atomic_store(&package_owner,PACKAGE_WIFI); usb_cancel_own_package(); assert(!abort_calls && atomic_load(&package_owner)==PACKAGE_WIFI);
    for (int i=0;i<=1;i++) {
        atomic_store(&package_owner,PACKAGE_USB); usb_package_active=true; paused=true; stream_open=i; pause_calls=0;
        usb_cancel_own_package(); assert(!usb_package_active && !paused && !stream_open && pause_calls==1 &&
                                         atomic_load(&package_owner)==PACKAGE_NONE);
    }
    puts("Tracker receipt: true bank lengths/IDs, missing/short maps and flags, generation race, busy storage, malformed package cleanup, scoped abort, cache keepalive passed");
}
