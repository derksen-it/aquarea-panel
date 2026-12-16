#pragma once

#include "panel_heishamon.h"
#include <math.h>
#include <string.h>

static inline bool panel_internal_thermostat(const panel_hm_snapshot_t *view)
{
    return view->fields[PANEL_HM_ZONE_SENSOR].known && view->fields[PANEL_HM_ZONE_SENSOR].value == 2;
}

static inline bool panel_room_setpoint_valid(int value)
{
    return value >= 10 && value <= 30;
}

static inline bool panel_curve_ready(const panel_hm_snapshot_t *view,
                                     const panel_room_control_input_t *room)
{
    const panel_hm_reading_t *f = view->fields;
    return room->curve_auto && !room->curve_sync_pending && room->target.known && room->temperature.known &&
        view->mqtt_status == PANEL_HM_LIVE && view->curve_correction.known &&
        f[PANEL_HM_ZONE_SENSOR].known && f[PANEL_HM_ZONE_SENSOR].value == 0 &&
        f[PANEL_HM_MODE].known && (f[PANEL_HM_MODE].value == 0 || f[PANEL_HM_MODE].value == 4) &&
        f[PANEL_HM_POWER_STATE].known && f[PANEL_HM_POWER_STATE].value == 1 &&
        f[PANEL_HM_VALVE].known && f[PANEL_HM_VALVE].value == 0 &&
        f[PANEL_HM_DEFROST].known && !f[PANEL_HM_DEFROST].value &&
        (!view->error_known || !strcmp(view->error, "No error"));
}

/* The endpoints describe the unshifted water target. Clamp outdoors to
 * the configured interval, then round the required whole-K shift upwards. */
static inline bool panel_curve_water(const panel_hm_snapshot_t *view, double *water)
{
    const panel_hm_reading_t *f = view->fields;
    if (!f[PANEL_HM_OUTDOOR_TEMP].known || !f[PANEL_HM_CURVE_HOT].known ||
        !f[PANEL_HM_CURVE_COOL].known || !f[PANEL_HM_CURVE_WARM_OUT].known ||
        !f[PANEL_HM_CURVE_COLD_OUT].known) return false;
    double cold = f[PANEL_HM_CURVE_COLD_OUT].value, warm = f[PANEL_HM_CURVE_WARM_OUT].value;
    double hot = f[PANEL_HM_CURVE_HOT].value, cool = f[PANEL_HM_CURVE_COOL].value;
    if (warm <= cold || hot < cool) return false;
    double outside = fmin(warm, fmax(cold, f[PANEL_HM_OUTDOOR_TEMP].value));
    *water = cool + (hot - cool) * (warm - outside) / (warm - cold);
    return true;
}

/* 6 blocks automatic writes until the curve is known again. */
static inline int panel_curve_limit(const panel_hm_snapshot_t *view, const panel_room_control_input_t *room)
{
    if (!room->flow_min.tenths) return -5;
    double water;
    if (!panel_curve_water(view, &water)) return 6;
    int shift = (int)ceil(room->flow_min.tenths / 10.0 - water - 1e-6);
    return shift < -5 ? -5 : shift > 5 ? 5 : shift;
}

/* The floor constrains the command, never the room hysteresis state. */
static inline int panel_curve_desired(const panel_hm_snapshot_t *view,
                                      const panel_room_control_input_t *room)
{
    int limit = panel_curve_limit(view, room);
    return limit > room->curve_stage ? limit : room->curve_stage;
}

static inline bool panel_curve_allowed(const panel_hm_snapshot_t *view,
                                       const panel_room_control_input_t *room, int value)
{
    return panel_curve_ready(view, room) && value >= -5 && value <= 5 &&
        value != view->curve_correction.value && value == panel_curve_desired(view, room);
}

/* Use the exact panel target, independently of the rounded Panasonic setpoint. */
static inline bool panel_powerful_at_stop(const panel_room_control_input_t *room)
{
    if (!room->powerful_stop_enabled || !room->temperature.known || !room->target.known) return false;
    int boundary = (int)lroundf(room->target.value * 10) - room->powerful_stop_tenths;
    return room->temperature.value >= boundary / 10.0f;
}

/* Automatic Powerful is meaningful only while space heating is enabled. */
static inline bool panel_powerful_ready(const panel_hm_snapshot_t *view, bool stop)
{
    const panel_hm_reading_t *f = view->fields;
    // Keep the installation checks for automatic starts independent of
    // curve control. Stopping an existing Powerful run needs no zone sensor.
    if (!stop) {
        if (!f[PANEL_HM_ZONE_SENSOR].known) return false;
        if (panel_internal_thermostat(view)) {
            if (!f[PANEL_HM_ZONE_REQUEST].known ||
                !panel_room_setpoint_valid((int)f[PANEL_HM_ZONE_REQUEST].value)) return false;
        } else if (f[PANEL_HM_ZONE_SENSOR].value != 0) return false;
    }
    return view->mqtt_status == PANEL_HM_LIVE &&
        f[PANEL_HM_POWER_STATE].known && f[PANEL_HM_POWER_STATE].value == 1 &&
        f[PANEL_HM_MODE].known && (f[PANEL_HM_MODE].value == 0 || f[PANEL_HM_MODE].value == 4) &&
        f[PANEL_HM_POWERFUL].known && (stop ? f[PANEL_HM_POWERFUL].value > 0 : f[PANEL_HM_POWERFUL].value != 3) &&
        f[PANEL_HM_DEFROST].known && f[PANEL_HM_DEFROST].value == 0 &&
        (!view->error_known || !strcmp(view->error, "No error"));
}
