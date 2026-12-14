#pragma once

#include "panel_heishamon.h"
#include <math.h>
#include <string.h>

/* Zone 1 uses the same wire command for curve shift, water and room targets.
 * Only the internal thermostat may receive an automatic room setpoint. */
static inline bool panel_internal_thermostat(const panel_hm_snapshot_t *view)
{
    return view->fields[PANEL_HM_ZONE_SENSOR].known && view->fields[PANEL_HM_ZONE_SENSOR].value == 2;
}

static inline bool panel_room_setpoint_valid(int value)
{
    return value >= 10 && value <= 30;
}

/* Zero means no permitted request. Compare before rounding, including equality
 * on the no-demand side. Re-evaluate this at dispatch after any network wait. */
static inline int panel_room_setpoint(const panel_hm_snapshot_t *view, const panel_room_control_input_t *room)
{
    const panel_hm_reading_t *f = view->fields;
    if (!panel_internal_thermostat(view) || view->mqtt_status != PANEL_HM_LIVE ||
        !room->temperature.known || !room->target.known ||
        !f[PANEL_HM_ZONE_REQUEST].known || !panel_room_setpoint_valid((int)f[PANEL_HM_ZONE_REQUEST].value) ||
        !f[PANEL_HM_POWER_STATE].known || f[PANEL_HM_POWER_STATE].value != 1 ||
        !f[PANEL_HM_MODE].known || (f[PANEL_HM_MODE].value != 0 && f[PANEL_HM_MODE].value != 4) ||
        !f[PANEL_HM_DEFROST].known || f[PANEL_HM_DEFROST].value != 0 ||
        (view->error_known && strcmp(view->error, "No error"))) return 0;
    int offset = room->temperature.value < room->target.value ? 2 : -2;
    int target = (int)ceilf(room->target.value) + offset;
    return panel_room_setpoint_valid(target) ? target : 0;
}

static inline bool panel_curve_ready(const panel_hm_snapshot_t *view,
                                     const panel_room_control_input_t *room)
{
    const panel_hm_reading_t *f = view->fields;
    return room->curve_auto && !room->curve_sync_pending && room->target.known && room->temperature.known &&
        view->mqtt_status == PANEL_HM_LIVE && view->curve_correction.known &&
        f[PANEL_HM_ZONE_SENSOR].known && f[PANEL_HM_ZONE_SENSOR].value == 0 &&
        f[PANEL_HM_MODE].known && (f[PANEL_HM_MODE].value == 0 ||
            f[PANEL_HM_MODE].value == 3 || f[PANEL_HM_MODE].value == 4) &&
        f[PANEL_HM_POWER_STATE].known && f[PANEL_HM_DEFROST].known && !f[PANEL_HM_DEFROST].value &&
        (!view->error_known || !strcmp(view->error, "No error"));
}

static inline bool panel_curve_cv_enabled(const panel_hm_snapshot_t *view)
{
    const panel_hm_reading_t *f = view->fields;
    return f[PANEL_HM_POWER_STATE].value == 1 && f[PANEL_HM_MODE].value != 3 &&
        f[PANEL_HM_VALVE].known && f[PANEL_HM_VALVE].value == 0 &&
        f[PANEL_HM_COMPRESSOR].known;
}

static inline bool panel_curve_step_allowed(const panel_hm_snapshot_t *view,
                                            const panel_room_control_input_t *room, int value)
{
    int current = (int)view->curve_correction.value;
    if (value == current + 1)
        return room->temperature.value < room->target.value && panel_curve_cv_enabled(view);
    return value == current - 1 && room->temperature.value > room->target.value &&
        (view->fields[PANEL_HM_MODE].value == 3 || view->fields[PANEL_HM_POWER_STATE].value == 0);
}

/* Revalidate the correction on the master connection. The scheduler alone
 * decides when a learning step is due. */
static inline bool panel_curve_allowed(const panel_hm_snapshot_t *view,
                                       const panel_room_control_input_t *room, int value)
{
    if (!panel_curve_ready(view, room) || value < -5 || value > 5) return false;
    if (value == view->curve_correction.value) return false;
    return value == room->learned_offset || panel_curve_step_allowed(view, room, value);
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
    return view->mqtt_status == PANEL_HM_LIVE &&
        f[PANEL_HM_POWER_STATE].known && f[PANEL_HM_POWER_STATE].value == 1 &&
        f[PANEL_HM_MODE].known && (f[PANEL_HM_MODE].value == 0 || f[PANEL_HM_MODE].value == 4) &&
        f[PANEL_HM_POWERFUL].known && (stop ? f[PANEL_HM_POWERFUL].value > 0 : f[PANEL_HM_POWERFUL].value != 3) &&
        f[PANEL_HM_DEFROST].known && f[PANEL_HM_DEFROST].value == 0 &&
        (!view->error_known || !strcmp(view->error, "No error"));
}
