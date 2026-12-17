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

static inline bool panel_curve_inputs(const panel_hm_snapshot_t *view,
                                     const panel_room_control_input_t *room)
{
    const panel_hm_reading_t *f = view->fields;
    return room->curve_auto && !room->curve_sync_pending && room->target.known && room->temperature.known &&
        view->mqtt_status == PANEL_HM_LIVE && view->curve_correction.known &&
        f[PANEL_HM_ZONE_SENSOR].known && f[PANEL_HM_ZONE_SENSOR].value == 0 &&
        f[PANEL_HM_MODE].known && f[PANEL_HM_POWER_STATE].known &&
        f[PANEL_HM_VALVE].known && f[PANEL_HM_VALVE].value == 0 &&
        f[PANEL_HM_DEFROST].known && !f[PANEL_HM_DEFROST].value &&
        (!view->error_known || !strcmp(view->error, "No error"));
}

static inline bool panel_curve_ready(const panel_hm_snapshot_t *view,
                                     const panel_room_control_input_t *room)
{
    int mode = (int)view->fields[PANEL_HM_MODE].value;
    return panel_curve_inputs(view, room) && (mode == 0 || mode == 4) &&
        view->fields[PANEL_HM_POWER_STATE].value == 1;
}

static inline bool panel_room_too_warm(const panel_room_control_input_t *room)
{
    int target = (int)lroundf(room->target.value * 10);
    return room->temperature.value > (target + room->cv_margin_tenths) / 10.0f;
}

static inline bool panel_room_cold(const panel_room_control_input_t *room)
{
    int target = (int)lroundf(room->target.value * 10);
    return room->temperature.value <= (target - room->cv_margin_tenths) / 10.0f;
}

static inline bool panel_cv_off(const panel_hm_snapshot_t *view)
{
    const panel_hm_reading_t *f = view->fields;
    return f[PANEL_HM_MODE].known && f[PANEL_HM_POWER_STATE].known &&
        ((f[PANEL_HM_MODE].value == 0 && f[PANEL_HM_POWER_STATE].value == 0) ||
         (f[PANEL_HM_MODE].value == 3 && f[PANEL_HM_POWER_STATE].value == 1));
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

// Pause learning and enforcement on every panel. Keep stored values in sync.
#ifndef PANEL_FLOW_MIN_ENABLED
#define PANEL_FLOW_MIN_ENABLED 0
#endif

/* 6 blocks automatic writes until the curve is known again. */
static inline int panel_curve_limit(const panel_hm_snapshot_t *view, const panel_room_control_input_t *room)
{
    if (!PANEL_FLOW_MIN_ENABLED || !room->flow_min.tenths) return -5;
    double water;
    if (!panel_curve_water(view, &water)) return 6;
    // Bypass only the active limit. A warm room is not a floor-limited trial.
    int target = (int)lroundf(room->target.value * 10);
    if (room->temperature.value == (target + 2) / 10.0f) return -5;
    int shift = (int)ceil(room->flow_min.tenths / 10.0 - water - 1e-6);
    return shift < -5 ? -5 : shift > 5 ? 5 : shift;
}

static inline int panel_restart_offset(const panel_hm_snapshot_t *view,
                                       const panel_room_control_input_t *room)
{
    int limit = panel_curve_limit(view, room);
    if (limit > 5) return limit;
    return limit > room->saved_offset ? limit : room->saved_offset;
}

/* Every regular step starts at the reported correction, including
 * when the learned floor or the room target changes by several degrees. */
static inline int panel_curve_goal(const panel_room_control_input_t *room)
{
    if (room->room_rise) return -5;
    if (room->temperature.value < room->target.value) return 5;
    if (room->temperature.value > room->target.value) return -5;
    return 0;
}

static inline int panel_curve_desired(const panel_hm_snapshot_t *view,
                                      const panel_room_control_input_t *room)
{
    int current = (int)view->curve_correction.value;
    int goal = panel_curve_goal(room);
    // No room demand means hold the reported shift, even if the floor changes.
    if (goal == 0) return current;
    int limit = panel_curve_limit(view, room);
    if (limit > 5) return limit;
    if (goal < limit) goal = limit;
    if (view->cv_warming_up && goal > current) return current;
    return current + (goal > current) - (goal < current);
}

static inline bool panel_curve_step_allowed(const panel_hm_snapshot_t *view,
                                            const panel_room_control_input_t *room, int value)
{
    return value >= -5 && value <= 5 && value != view->curve_correction.value &&
        panel_curve_ready(view, room) && !panel_room_too_warm(room) &&
        value == panel_curve_desired(view, room);
}

static inline bool panel_curve_allowed(const panel_hm_snapshot_t *view,
                                       const panel_room_control_input_t *room, int value)
{
    if (!panel_cv_off(view)) return panel_curve_step_allowed(view, room, value);
    // The controller checks live off-state feedback again at dispatch.
    return value >= -5 && value <= 5 && value != view->curve_correction.value &&
        panel_curve_inputs(view, room) && panel_room_cold(room) && value == panel_restart_offset(view, room);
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
