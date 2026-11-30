// AirESP32ace
// Created by VM, November 2026
#pragma once
#include "tracker.h"

/* Capture only the public prescription identity under the queue mutex.
 * Do not copy large per-flight runtime structures onto a transport stack. */
typedef struct {
    char plan_id[sizeof(((app_tracker_flight_t *)0)->plan_id)];
    char number[sizeof(((app_remote_status_t *)0)->tracked_flight_number)];
    unsigned slot;
} app_receipt_slot_t;
typedef bool (*app_receipt_masks_fn)(unsigned, uint32_t, unsigned *, unsigned *);
static inline cJSON *app_receipt_slots(const app_receipt_slot_t *items,unsigned count,
                                       uint32_t banks,app_receipt_masks_fn read_masks)
{
    if (count>APP_TRACKER_SLOTS) return NULL;
    cJSON *array=cJSON_CreateArray();
    if (!array) return NULL;
    unsigned used=0;
    for (unsigned i=0;i<count;i++) {
        const app_receipt_slot_t *s=&items[i];
        unsigned maps,flags;
        if (s->slot>=APP_TRACKER_SLOTS || (used&(1U<<s->slot)) ||
            !read_masks(s->slot,banks,&maps,&flags) || maps>3 || flags>3) goto fail;
        used|=1U<<s->slot;
        cJSON *v=cJSON_CreateObject();
        if (!v || !cJSON_AddItemToArray(array,v)) { cJSON_Delete(v); goto fail; }
        if (!cJSON_AddNumberToObject(v,"deviceSlot",s->slot) ||
            !cJSON_AddStringToObject(v,"planId",s->plan_id) ||
            !cJSON_AddStringToObject(v,"flightNumber",s->number) ||
            !cJSON_AddNumberToObject(v,"routeMapMask",maps) ||
            !cJSON_AddNumberToObject(v,"routeFlagMask",flags)) goto fail;
    }
    return array;
fail:
    cJSON_Delete(array); return NULL;
}
