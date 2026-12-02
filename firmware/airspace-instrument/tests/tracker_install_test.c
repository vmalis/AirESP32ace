// AirESP32ace
// Created by VM, December 2026
/* Exercise the production installer, atomic save/load, and handoff across a
 * simulated reboot. Only device/RTOS boundaries are substituted on host. */
#include "tracker_storage.h"
#include <assert.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define QUEUE_PATH "tracker.bin"
#define QUEUE_TEMP "tracker.tmp"
#define QUEUE_BACKUP "tracker.bak"
#define MALLOC_CAP_SPIRAM 1
#define MALLOC_CAP_8BIT 2
#define portMAX_DELAY 1
#define ESP_OK 0
static tracker_store_t backing, *store=&backing;
static bool ready=true, primary_trusted, fail_alloc;
static int mutex=1, locked, publications;
static uint32_t generation;
static int64_t last_save, next_tick;
static void xSemaphoreTake(int m,int timeout) { assert(m && timeout && !locked); locked=1; }
static void xSemaphoreGive(int m) { assert(m && locked); locked=0; }
static void *heap_caps_calloc(size_t count,size_t size,unsigned flags)
{ assert(flags==(MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)); return fail_alloc?NULL:calloc(count,size); }
static void heap_caps_free(void *p) { free(p); }
static void publish(void) { assert(locked); ++publications; }
typedef struct {
    char opensky_client_id[2], opensky_client_secret[2], airlabs_api_key[2], flightaware_api_key[2];
    bool opensky_enabled, flightaware_available;
} app_config_t;
static void app_config_get(app_config_t *c) { (void)c; abort(); }
static int app_config_save(const app_config_t *c) { (void)c; abort(); }

bool app_remote_decode_state(const cJSON *item, app_remote_status_t *display)
{
    const cJSON *s=cJSON_GetObjectItemCaseSensitive(item,"deviceSlot");
    const cJSON *meta=cJSON_GetObjectItemCaseSensitive(item,"tracking");
    int64_t dep=app_tracker_timestamp(cJSON_GetObjectItemCaseSensitive(meta,"scheduledDepartureUnix"));
    if (!cJSON_IsNumber(s) || s->valueint<0 || s->valueint>=APP_TRACKER_SLOTS || !dep) return false;
    display->tracked_flight_slot=s->valueint;
    display->tracked_flight_valid=true;
    display->tracked_route_point_count=2;
    strcpy(display->tracked_flight_callsign,"TEST");
    display->tracked_flight_estimated_departure_unix=dep;
    display->tracked_flight_estimated_arrival_unix=dep+3600;
    return true;
}
#include "queue_save.inc"
#include "queue_read.inc"
#include "queue_load.inc"
#include "queue_install.inc"

static cJSON *prescription(unsigned n, int64_t now, bool overlap)
{
    cJSON *root=cJSON_CreateObject(),*q=cJSON_AddArrayToObject(root,"trackerQueue");
    assert(q && cJSON_AddNumberToObject(root,"assetGeneration",n==4?0x1248:0xb1248));
    for (unsigned i=0;i<n;i++) {
        cJSON *row=cJSON_CreateObject(); assert(cJSON_AddItemToArray(q,row));
        assert(cJSON_AddNumberToObject(row,"deviceSlot",i));
        cJSON *tracking=cJSON_AddObjectToObject(row,"tracking");
        char id[12]; snprintf(id,sizeof(id),"test-%u",i);
        assert(cJSON_AddStringToObject(tracking,"planId",id));
        /* New fifth is the earliest; order in storage is not display priority. */
        int days=i==4 ? (overlap ? 2 : 1) : (int)i+2;
        assert(cJSON_AddNumberToObject(tracking,"scheduledDepartureUnix",(double)(now+days*86400)));
        assert(cJSON_AddNumberToObject(tracking,"originLatitude",30));
        assert(cJSON_AddNumberToObject(tracking,"originLongitude",40));
        assert(cJSON_AddNumberToObject(tracking,"destinationLatitude",31));
        assert(cJSON_AddNumberToObject(tracking,"destinationLongitude",41));
    }
    return root;
}

int main(void)
{
    int64_t now=time(NULL);
    cJSON *four=prescription(4,now,false),*five=prescription(5,now,false);
    assert(app_tracker_install(four) && primary_trusted && store->count==4);
    /* Seed a cooldown to prove preserved live state for existing flights. */
    store->flights[0].last_fallback=now-123;
    fail_alloc=true;
    assert(!app_tracker_install(five) && publications==1 && store->count==4);
    fail_alloc=false;
    assert(app_tracker_install(five) && store->count==5 && store->active==4 && generation==2);
    assert(store->flights[0].last_fallback==now-123);
    memset(&backing,0,sizeof(backing)); ready=primary_trusted=false;
    app_tracker_load();
    assert(ready && primary_trusted && store->count==5 && store->active==4);
    assert(store->asset_generation==0xb1248 && store->flights[0].last_fallback==now-123);
    for (unsigned i=0;i<5;i++) {
        char id[12]; snprintf(id,sizeof(id),"test-%u",i);
        assert(store->flights[i].display.tracked_flight_slot==i && !strcmp(store->flights[i].plan_id,id));
    }
    cJSON *six=prescription(6,now,false),*overlap=prescription(5,now,true);
    assert(!app_tracker_install(six) && !app_tracker_install(overlap));
    cJSON *slot=cJSON_GetObjectItemCaseSensitive(cJSON_GetArrayItem(cJSON_GetObjectItemCaseSensitive(five,"trackerQueue"),4),"deviceSlot");
    cJSON_SetNumberValue(slot,5); assert(!app_tracker_install(five));
    cJSON_SetNumberValue(slot,1); assert(!app_tracker_install(five)); /* duplicate */
    memset(&backing,0,sizeof(backing)); app_tracker_load();
    assert(store->count==5 && store->active==4 && store->asset_generation==0xb1248 && generation==2);
    cJSON_Delete(five); cJSON_Delete(six); cJSON_Delete(overlap); cJSON_Delete(four);
    puts("Tracker install: 4->5, earliest fifth, runtime retention, save/reboot, rejects sixth/duplicate/overlap and OOM without changing queue");
}
