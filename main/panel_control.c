#define _POSIX_C_SOURCE 200809L
#include "panel_control.h"
#include "panel_sun.h"
#ifdef ESP_PLATFORM
#include "panel_wifi.h"
#endif
#include "panel_tank.h"
#include "panel_room.h"
#include "panel_mqtt_broker.h"
#include "panel_time.h"
#include "panel_master.h"
#include <pthread.h>
#include <stdio.h>
#include <string.h>

static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static bool tank_control_enabled;
static struct {
    enum { CV_IDLE, CV_QUEUED, CV_WAITING } phase;
    bool available;
    panel_cv_action_t action;
    int value, source_mode;
    bool owned, function_command, tank_function;
    bool learn_curve, curve_step, curve_heating;
    uint64_t curve_reset;
    int curve_target;
    uint64_t curve_configuration;
    panel_hm_field_t field;
    const char *command;
    uint64_t revision, deadline, mqtt_generation, master_generation, goal_revision;
    char message[128];
} request;

static struct {
    bool active, tank, automatic;
    int mode, power, source_mode, source_power, demand;
    uint64_t mqtt_generation, master_generation, room_configuration;
} function_change;
static bool cv_manual_paused, room_power_off_owned;
static uint64_t room_power_session, room_power_master;
static bool start_function(bool tank, bool enabled, const panel_hm_snapshot_t *view,
                           bool automatic, uint64_t configuration);
static void prepare_function_change(const panel_hm_snapshot_t *view);
static int mode_class(int mode) { return mode == 7 ? 2 : mode == 8 ? 6 : mode; }

/* One latest user edit, never a queue of intermediate curve commands. */
#define CURVE_SETTLE_MS 400
static struct {
    bool known, pending;
    int desired;
    uint64_t mqtt_generation, edited_ms;
} curve_edit;
static bool tank_failed;
#define CURVE_INTERVAL_MS (60ULL * 60 * 1000)
static struct {
    uint64_t configuration, master_generation, mqtt_generation, reset;
    uint64_t elapsed, last;
    bool active, running, restore, lower, was_at_or_below;
    bool was_heating, raise_on_idle;
    int target, stored;
    int superseded_offset;
    uint64_t superseded_deadline, superseded_revision;
} auto_curve;

static bool night_time(void)
{
#ifdef ESP_PLATFORM
    if (!panel_time_synchronized()) return false;
#endif
    return panel_sun_down(time(NULL));
}

/* Last evaluated demand only: feedback and repeated same-side readings must
 * never resend an automatic command, including after a confirmation timeout. */
static struct {
    bool evaluated, attempted;
    int desired;
    uint64_t configuration, mqtt_generation, master_generation;
} room_decision;

/* Hold one qualifying edit while the normal CV request awaits feedback. */
static struct {
    uint64_t seen, deadline, master_generation, mqtt_generation;
    int stop_attempted_mode;
} powerful;

static void discard_powerful_edit(void)
{
    panel_room_control_input_t input;
    panel_room_control_input(&input);
    powerful.seen = input.powerful_edit;
    powerful.deadline = 0;
    powerful.stop_attempted_mode = 0;
}

/* Pump target and persistent UI goal are deliberately independent. */
static struct {
    bool initialized, heating, attempted;
    int attempted_target;
    uint64_t mqtt_generation, master_generation, goal_revision;
} tank_control;
static uint64_t last_goal_revision, goal_retry_ms, observed_goal_revision, goal_edited_ms;
static bool restore_goal;
static struct {
    bool known; int target;
    uint64_t mqtt_generation, master_generation, goal_revision;
} failed_tank;

static void remember_tank_failure(void)
{
    if (!request.owned || request.action != PANEL_CV_TANK_TARGET) return;
    failed_tank.known = true; failed_tank.target = request.value;
    failed_tank.mqtt_generation = request.mqtt_generation;
    failed_tank.master_generation = request.master_generation;
    failed_tank.goal_revision = request.goal_revision;
}

static void apply_tank_control(bool enabled)
{
    bool changed = tank_control_enabled != enabled;
    tank_control_enabled = enabled;
    if (changed) {
        if (request.phase != CV_IDLE && request.owned && request.action == PANEL_CV_TANK_TARGET) panel_master_cancel_cv();
        tank_control.initialized = tank_control.heating = false;
        failed_tank.known = false;
        if (request.phase != CV_IDLE && request.owned && request.action == PANEL_CV_TANK_TARGET) request.phase = CV_IDLE;
        if (!enabled) restore_goal = true;
    }
}

void panel_control_set_tank_control(bool enabled)
{
    pthread_mutex_lock(&mutex);
    apply_tank_control(enabled);
    pthread_mutex_unlock(&mutex);
}

static bool tank_ready(const panel_hm_snapshot_t *view)
{
    return panel_tank_write_allowed(view) && view->fields[PANEL_HM_TANK_TEMP].known &&
           view->fields[PANEL_HM_TANK_DELTA].known;
}

static int idle_tank_target(const panel_hm_snapshot_t *view, int goal)
{
    int target = goal + (int)view->fields[PANEL_HM_TANK_DELTA].value;
    if (target < PANEL_TANK_TARGET_MIN) return PANEL_TANK_TARGET_MIN;
    return target;
}

static bool cv_command_parameters(panel_cv_action_t action, int value,
                                  panel_hm_field_t *field, const char **command)
{
    switch (action) {
    case PANEL_CV_COMFORT: case PANEL_CV_EFFICIENCY:
        *field = PANEL_HM_HEATING_CONTROL; *command = "SetHeatingControl";
        return value == (action == PANEL_CV_EFFICIENCY ? 1 : 0);
    case PANEL_CV_QUIET:
        *field = PANEL_HM_QUIET; *command = "SetQuietMode"; return value >= 0 && value <= 3;
    case PANEL_CV_POWERFUL:
        *field = PANEL_HM_POWERFUL; *command = "SetPowerfulMode"; return value >= 0 && value <= 3;
    case PANEL_CV_ROOM_TARGET:
        *field = PANEL_HM_ZONE_REQUEST; *command = "SetZ1HeatRequestTemperature";
        return panel_room_setpoint_valid(value);
    case PANEL_CV_SHIFT:
        *field = PANEL_HM_ZONE_REQUEST; *command = "SetZ1HeatRequestTemperature";
        return value >= -5 && value <= 5;
    case PANEL_CV_TANK_TARGET:
        *field = PANEL_HM_TANK_TARGET; *command = "SetDHWTemp";
        return value >= PANEL_TANK_TARGET_MIN && value <= PANEL_TANK_TARGET_MAX;
    case PANEL_CV_HEATING:
        *field = PANEL_HM_MODE; *command = "SetOperationMode"; return value >= 0 && value <= 8;
    case PANEL_CV_POWER:
        *field = PANEL_HM_POWER_STATE; *command = "SetHeatpump"; return value == 0 || value == 1;
    }
    return false;
}

static bool cv_supported(panel_cv_action_t action, panel_hm_field_t field,
                         const panel_hm_snapshot_t *view)
{
    if (view->mqtt_status != PANEL_HM_LIVE || !view->fields[field].known) return false;
    if (action == PANEL_CV_ROOM_TARGET) return panel_internal_thermostat(view);
    if (action == PANEL_CV_SHIFT)
        return view->fields[PANEL_HM_ZONE_SENSOR].known && view->fields[PANEL_HM_ZONE_SENSOR].value == 0 &&
               view->fields[PANEL_HM_HEATING_MODE].known && view->fields[PANEL_HM_HEATING_MODE].value == 0;
    if (action == PANEL_CV_HEATING)
        return view->fields[PANEL_HM_MODE].value == 0 || view->fields[PANEL_HM_MODE].value == 3 ||
            view->fields[PANEL_HM_MODE].value == 4 || (function_change.active && function_change.tank);
    return true;
}

static bool room_ready(const panel_hm_snapshot_t *view, const panel_room_control_input_t *input)
{
    if (cv_manual_paused || !view->fields[PANEL_HM_ZONE_SENSOR].known) return false;
    if (panel_internal_thermostat(view)) return panel_room_setpoint(view, input) != 0;
    return view->fields[PANEL_HM_ZONE_SENSOR].value == 0 && input->temperature.known && input->target.known &&
        cv_supported(PANEL_CV_HEATING, PANEL_HM_MODE, view) &&
        view->fields[PANEL_HM_POWER_STATE].known && (view->fields[PANEL_HM_POWER_STATE].value == 1 || room_power_off_owned) &&
        view->fields[PANEL_HM_DEFROST].known && view->fields[PANEL_HM_DEFROST].value == 0 &&
        (!view->error_known || !strcmp(view->error, "No error"));
}

/* Water control only. Compute both thresholds in tenths without rounding the sensor. */
static int room_demand(const panel_room_control_input_t *input)
{
    if (!input->temperature.known || !input->target.known) return 0;
    int target = (int)lroundf(input->target.value * 10);
    if (input->temperature.value >= (target + input->cv_margin_tenths) / 10.0f) return 3;
    if (input->temperature.value <= (target - input->cv_margin_tenths) / 10.0f) return 4;
    return 0;
}

static bool automatic_switch_current(const panel_hm_snapshot_t *view, bool dispatch)
{
    const panel_hm_reading_t *f = view->fields;
    panel_room_control_input_t room;
    panel_room_control_input(&room);
    int demand = room_demand(&room);
    /* Inside the margin, allow confirmation but never start a switch. */
    return f[PANEL_HM_ZONE_SENSOR].known && f[PANEL_HM_ZONE_SENSOR].value == 0 &&
        !cv_manual_paused && room.temperature.known && room.target.known &&
        (demand == function_change.demand || (!dispatch && !demand)) &&
        room.configuration_revision == function_change.room_configuration &&
        f[PANEL_HM_DEFROST].known && f[PANEL_HM_DEFROST].value == 0 &&
        (!view->error_known || !strcmp(view->error, "No error"));
}

/* The master connection can be delayed by a heartbeat or an MQTT poll.
 * A discarded automatic switch never went on the wire, so allow a fresh decision. */
bool panel_control_validate_cv_switch(const panel_hm_snapshot_t *view)
{
    pthread_mutex_lock(&mutex);
    bool valid = request.phase == CV_WAITING && request.function_command &&
        function_change.active && !function_change.tank;
    if (valid && function_change.automatic) {
        valid = automatic_switch_current(view, true);
        if (!valid) {
            function_change.active = false;
            request.phase = CV_IDLE;
            room_decision.evaluated = false;
            snprintf(request.message, sizeof(request.message), "Request cancelled; heating demand changed");
        }
    }
    pthread_mutex_unlock(&mutex);
    return valid;
}

/* Caller holds mutex; the broker thread is the only publisher. */
static bool queue_request(panel_cv_action_t action, int value, const panel_hm_snapshot_t *view,
                          bool force_publish, bool owned)
{
    panel_hm_field_t field;
    const char *command;
    if (!cv_command_parameters(action, value, &field, &command) || !request.available ||
        !cv_supported(action, field, view)) return false;
    panel_master_snapshot_t master;
    panel_master_snapshot(&master);
    if (action == PANEL_CV_HEATING && !(function_change.active && function_change.tank) && !master.master) return false;
    if (owned && !master.master) return false;
    if (request.phase != CV_IDLE) return false;
    if (action == PANEL_CV_TANK_TARGET && !owned) tank_failed = false;
    if (!force_publish && view->fields[field].value == value) {
        snprintf(request.message, sizeof(request.message), "Already set; no command sent");
        return true;
    }
    panel_tank_goal_t current_goal; panel_tank_goal_snapshot(&current_goal);
    request.goal_revision = current_goal.revision;
    request.mqtt_generation = view->mqtt_generation;
    request.master_generation = master.generation;
    request.source_mode = (int)view->fields[PANEL_HM_MODE].value;
    request.phase = CV_QUEUED;
    request.learn_curve = false;
    request.action = action;
    request.value = value;
    request.owned = owned;
    request.function_command = function_change.active;
    request.tank_function = function_change.active && function_change.tank;
    request.field = field;
    request.command = command;
    request.deadline = panel_now_ms() + 15000;
    snprintf(request.message, sizeof(request.message), "Sending request...");
    return true;
}

static bool start_function(bool tank, bool enabled, const panel_hm_snapshot_t *view,
                           bool automatic, uint64_t configuration)
{
    const panel_hm_reading_t *f = view->fields;
    panel_master_snapshot_t master; panel_master_snapshot(&master);
    if (!request.available || function_change.active || curve_edit.pending ||
        view->mqtt_status != PANEL_HM_LIVE || !f[PANEL_HM_MODE].known || !f[PANEL_HM_POWER_STATE].known ||
        (!tank && !master.master)) return false;
    int mode = (int)f[PANEL_HM_MODE].value, power = (int)f[PANEL_HM_POWER_STATE].value;
    if (!tank && mode != 0 && mode != 3 && mode != 4) return false;
    if (request.phase != CV_IDLE) {
        if (!request.owned || (request.action != PANEL_CV_TANK_TARGET &&
            request.action != PANEL_CV_ROOM_TARGET && request.action != PANEL_CV_SHIFT && request.action != PANEL_CV_POWERFUL)) return false;
        panel_master_cancel_cv();
        if (request.action == PANEL_CV_TANK_TARGET) tank_control.attempted = false;
        else if (request.action == PANEL_CV_ROOM_TARGET) room_decision.evaluated = false;
        request.phase = CV_IDLE;
    }
    bool actual = power && (tank ? panel_mode_has_tank(mode) : mode == 0 || mode == 4);
    if (!tank && !automatic) {
        discard_powerful_edit();
        cv_manual_paused = !enabled; room_power_off_owned = false; room_decision.evaluated = false;
    }
    if (actual == enabled) {
        snprintf(request.message, sizeof(request.message), "Already set; no command sent"); return true;
    }
    int desired_mode = mode, desired_power = power;
    if (tank) {
        if (enabled) {
            desired_mode = !power || mode == 3 ? 3 : mode == 0 ? 4 : mode == 1 ? 5 : mode == 2 ? 6 : mode == 7 ? 8 : mode;
            desired_power = 1;
        } else if (mode == 3) desired_power = 0;
        else desired_mode = mode == 4 ? 0 : mode == 5 ? 1 : mode == 6 ? 2 : mode == 8 ? 7 : mode;
    } else {
        bool dhw = power && panel_mode_has_tank(mode);
        desired_mode = enabled ? (dhw ? 4 : 0) : (dhw ? 3 : mode);
        desired_power = enabled || dhw ? 1 : 0;
    }
    function_change.active = true; function_change.tank = tank; function_change.automatic = automatic;
    function_change.mode = desired_mode; function_change.power = desired_power;
    function_change.source_mode = mode; function_change.source_power = power;
    function_change.mqtt_generation = view->mqtt_generation; function_change.master_generation = master.generation;
    function_change.room_configuration = configuration; function_change.demand = enabled ? 4 : 3;
    if (automatic) room_decision.attempted = true;
    prepare_function_change(view);
    return function_change.active || request.phase != CV_IDLE;
}

static void prepare_function_change(const panel_hm_snapshot_t *view)
{
    if (!function_change.active) return;
    panel_master_snapshot_t master; panel_master_snapshot(&master);
    const panel_hm_reading_t *f = view->fields;
    bool valid = view->mqtt_status == PANEL_HM_LIVE && view->mqtt_generation == function_change.mqtt_generation &&
        f[PANEL_HM_MODE].known && f[PANEL_HM_POWER_STATE].known &&
        (function_change.tank || (master.master && master.generation == function_change.master_generation));
    if (valid && function_change.automatic) valid = automatic_switch_current(view, false);
    bool waiting_mode = request.phase != CV_IDLE && request.function_command && request.action == PANEL_CV_HEATING;
    bool waiting_power = request.phase != CV_IDLE && request.function_command && request.action == PANEL_CV_POWER;
    if (valid) valid = (mode_class((int)f[PANEL_HM_MODE].value) == mode_class(function_change.source_mode) ||
        (waiting_mode && mode_class((int)f[PANEL_HM_MODE].value) == mode_class(function_change.mode))) &&
        ((int)f[PANEL_HM_POWER_STATE].value == function_change.source_power ||
         (waiting_power && (int)f[PANEL_HM_POWER_STATE].value == function_change.power));
    if (!valid) {
        if (!function_change.tank) panel_master_cancel_cv();
        if (request.function_command) request.phase = CV_IDLE;
        function_change.active = false;
        snprintf(request.message, sizeof(request.message), "Request cancelled; function state changed"); return;
    }
    if (request.phase != CV_IDLE) return;
    panel_cv_action_t action;
    int value;
    if (mode_class((int)f[PANEL_HM_MODE].value) != mode_class(function_change.mode)) {
        action = PANEL_CV_HEATING; value = function_change.mode;
    } else if ((int)f[PANEL_HM_POWER_STATE].value != function_change.power) {
        action = PANEL_CV_POWER; value = function_change.power;
    } else {
        /* Only the room controller may resume its own confirmed shutdown. */
        room_power_off_owned = function_change.automatic && !function_change.power;
        room_power_session = view->mqtt_generation;
        room_power_master = master.generation;
        function_change.active = false;
        return;
    }
    if (!queue_request(action, value, view, false, !function_change.tank)) function_change.active = false;
}

bool panel_control_set_function(bool tank, bool enabled)
{
    pthread_mutex_lock(&mutex);
    panel_hm_snapshot_t view; panel_heishamon_snapshot(panel_now_ms(), &view);
    bool accepted = start_function(tank, enabled, &view, false, 0);
    pthread_mutex_unlock(&mutex); return accepted;
}

static bool curve_active(const panel_hm_snapshot_t *view)
{
    return curve_edit.known && curve_edit.mqtt_generation == view->mqtt_generation &&
        (curve_edit.pending || (request.phase != CV_IDLE && request.action == PANEL_CV_SHIFT));
}

static bool edit_curve(int value, const panel_hm_snapshot_t *view)
{
    panel_room_control_input_t room;
    panel_room_control_input(&room);
    if (room.curve_auto || !request.available || value < -5 || value > 5 || !view->curve_correction.known ||
        !cv_supported(PANEL_CV_SHIFT, PANEL_HM_ZONE_REQUEST, view)) return false;
    bool immediate = !function_change.active && request.phase == CV_IDLE && !curve_edit.pending;
    curve_edit.known = true;
    curve_edit.desired = value;
    curve_edit.mqtt_generation = view->mqtt_generation;
    curve_edit.edited_ms = panel_now_ms();
    if (immediate) {
        bool accepted = queue_request(PANEL_CV_SHIFT, value, view, false, false);
        if (request.phase == CV_IDLE) curve_edit.known = false;
        return accepted;
    }
    curve_edit.pending = true;
    return true;
}

bool panel_control_request(panel_cv_action_t action, int value)
{
    pthread_mutex_lock(&mutex);
    panel_hm_snapshot_t view;
    panel_heishamon_snapshot(panel_now_ms(), &view);
    bool allowed = action == PANEL_CV_HEATING ?
        ((value == 3 || value == 4) && start_function(false, value == 4, &view, false, 0)) :
        action == PANEL_CV_SHIFT ? edit_curve(value, &view) :
        (!function_change.active && !curve_edit.pending && action != PANEL_CV_POWER && action != PANEL_CV_ROOM_TARGET &&
         queue_request(action, value, &view, false, false));
    if (allowed && action == PANEL_CV_POWERFUL) discard_powerful_edit();
    pthread_mutex_unlock(&mutex);
    return allowed;
}

bool panel_control_adjust_curve(int step)
{
    if (step != -1 && step != 1) return false;
    pthread_mutex_lock(&mutex);
    panel_hm_snapshot_t view;
    panel_heishamon_snapshot(panel_now_ms(), &view);
    int base = curve_active(&view) ? curve_edit.desired : (int)view.curve_correction.value;
    bool allowed = edit_curve(base + step, &view);
    pthread_mutex_unlock(&mutex);
    return allowed;
}

void panel_control_snapshot(panel_cv_command_snapshot_t *snapshot)
{
    pthread_mutex_lock(&mutex);
    snapshot->available = request.available;
    snapshot->tank_control = tank_control_enabled;
    snapshot->tank_heating = tank_control.initialized && tank_control.heating;
    snapshot->busy = request.phase != CV_IDLE || curve_edit.pending || function_change.active;
    snapshot->cv_busy = function_change.active || curve_edit.pending ||
        (request.phase != CV_IDLE && !request.owned);
    strcpy(snapshot->message, request.message);
    panel_hm_snapshot_t view;
    panel_heishamon_snapshot(panel_now_ms(), &view);
    int pending_goal; uint64_t pending_version;
    snapshot->tank_pending = (request.phase != CV_IDLE && request.action == PANEL_CV_TANK_TARGET) ||
        (!tank_control_enabled && panel_tank_goal_publication(&pending_goal, &pending_version));
    snapshot->tank_failed = tank_failed;
    panel_tank_goal_t goal; panel_tank_goal_snapshot(&goal);
    snapshot->functions_known = view.fields[PANEL_HM_MODE].known && view.fields[PANEL_HM_POWER_STATE].known;
    snapshot->cv_on = snapshot->functions_known && view.fields[PANEL_HM_POWER_STATE].value == 1 &&
        (view.fields[PANEL_HM_MODE].value == 0 || view.fields[PANEL_HM_MODE].value == 4);
    snapshot->tank_on = panel_tank_on(&view);
    snapshot->tank_target = goal.known ? goal.value : PANEL_TANK_TARGET_DEFAULT;
    bool automatic_shift = request.phase != CV_IDLE && request.owned && request.action == PANEL_CV_SHIFT;
    snapshot->curve_pending = automatic_shift || curve_active(&view);
    snapshot->curve_target = automatic_shift ? request.value : snapshot->curve_pending ? curve_edit.desired : (int)view.curve_correction.value;
    pthread_mutex_unlock(&mutex);
}

static void prepare_room_request(const panel_hm_snapshot_t *view)
{
    panel_room_control_input_t input;
    panel_room_control_input(&input);
    if (!panel_master_can_heat() || !room_ready(view, &input)) return;
    panel_master_snapshot_t master;
    panel_master_snapshot(&master);
    bool thermostat = panel_internal_thermostat(view);
    int desired = thermostat ? panel_room_setpoint(view, &input) : room_demand(&input);
    if (!desired) return;
    if (!room_decision.evaluated || room_decision.desired != desired ||
        room_decision.configuration != input.configuration_revision ||
        room_decision.mqtt_generation != view->mqtt_generation ||
        room_decision.master_generation != master.generation) {
        room_decision.evaluated = true;
        room_decision.attempted = false;
        room_decision.desired = desired;
        room_decision.configuration = input.configuration_revision;
        room_decision.mqtt_generation = view->mqtt_generation;
        room_decision.master_generation = master.generation;
    }
    if (thermostat) {
        if (room_decision.attempted) return;
        bool replacing = request.phase != CV_IDLE && request.action == PANEL_CV_ROOM_TARGET;
        if (replacing) {
            /* The previous value may already be on the wire, even if TOP27
             * still matches the newly requested value. */
            panel_master_cancel_cv();
            request.phase = CV_IDLE;
        }
        if (request.phase == CV_IDLE &&
            ((!replacing && view->fields[PANEL_HM_ZONE_REQUEST].value == desired) ||
             queue_request(PANEL_CV_ROOM_TARGET, desired, view, replacing, true)))
            room_decision.attempted = true;
        return;
    }
    bool actual = view->fields[PANEL_HM_POWER_STATE].value == 1 &&
        (view->fields[PANEL_HM_MODE].value == 0 || view->fields[PANEL_HM_MODE].value == 4);
    if (!room_decision.attempted && actual != (desired == 4))
        start_function(false, desired == 4, view, true, input.configuration_revision);
}

void panel_control_broker_stopped(void)
{
    panel_presence_reset();
    pthread_mutex_lock(&mutex);
    request.available = false;
    memset(&auto_curve, 0, sizeof(auto_curve));
    discard_powerful_edit();
    room_power_off_owned = false;
    memset(&curve_edit, 0, sizeof(curve_edit));
    tank_failed = false;
    function_change.active = false;
    if (request.phase != CV_IDLE)
        snprintf(request.message, sizeof(request.message), "Request cancelled; broker stopped");
    request.phase = CV_IDLE;
    pthread_mutex_unlock(&mutex);
}

static void prepare_curve_request(const panel_hm_snapshot_t *view)
{
    panel_room_control_input_t room;
    panel_room_control_input(&room);
    if (room.curve_auto) {
        curve_edit.pending = false;
        return;
    }
    if (!curve_edit.pending || function_change.active) return;
    if (curve_edit.mqtt_generation != view->mqtt_generation || !view->curve_correction.known ||
        !cv_supported(PANEL_CV_SHIFT, PANEL_HM_ZONE_REQUEST, view)) {
        memset(&curve_edit, 0, sizeof(curve_edit));
        return;
    }
    if (panel_now_ms() - curve_edit.edited_ms < CURVE_SETTLE_MS ||
        (request.phase != CV_IDLE && request.action != PANEL_CV_SHIFT)) return;
    /* A settled new user edit supersedes an older curve request. Do not wait
     * for old feedback or let it replace the final requested value. */
    request.phase = CV_IDLE;
    if (queue_request(PANEL_CV_SHIFT, curve_edit.desired, view, true, false))
        curve_edit.pending = false;
}

static void reset_curve_timer(void)
{
    auto_curve.elapsed = 0;
    auto_curve.running = false;
    auto_curve.raise_on_idle = false;
}

/* Called only on fresh feedback for a command initiated by the controller.
 * Lowering the setpoint can also cause CV Off and must not teach a correction. */
static void curve_shutdown_confirmed(void)
{
    if (!function_change.automatic || function_change.demand != 3 ||
        !auto_curve.active || !auto_curve.was_at_or_below ||
        auto_curve.configuration != function_change.room_configuration) return;
    auto_curve.lower = true;
    auto_curve.was_at_or_below = false;
}

static void prepare_auto_curve(const panel_hm_snapshot_t *view)
{
    panel_room_control_input_t room;
    panel_room_control_input(&room);
    panel_master_snapshot_t owner;
    panel_master_snapshot(&owner);
    if (!room.curve_auto || room.curve_sync_pending || !owner.master || !room.target.known ||
        !view->fields[PANEL_HM_ZONE_SENSOR].known || view->fields[PANEL_HM_ZONE_SENSOR].value != 0 ||
        !view->curve_correction.known || view->mqtt_status != PANEL_HM_LIVE) {
        memset(&auto_curve, 0, sizeof(auto_curve));
        return;
    }
    uint64_t now = panel_now_ms();
    int target = (int)lroundf(room.target.value * 10);
    if (!auto_curve.active ||
        auto_curve.master_generation != owner.generation || auto_curve.mqtt_generation != view->mqtt_generation) {
        memset(&auto_curve, 0, sizeof(auto_curve));
        auto_curve.active = true;
        auto_curve.master_generation = owner.generation;
        auto_curve.mqtt_generation = view->mqtt_generation;
    }
    if (auto_curve.target != target) {
        auto_curve.target = target;
        auto_curve.restore = true;
        /* Cancelling a queued shift cannot recall a command already on the wire.
         * Watch for its exact feedback within the original confirmation window. */
        if (request.phase == CV_WAITING && request.action == PANEL_CV_SHIFT && request.owned &&
            request.master_generation == owner.generation && request.mqtt_generation == view->mqtt_generation) {
            auto_curve.superseded_offset = request.value;
            auto_curve.superseded_revision = request.revision;
            auto_curve.superseded_deadline = request.deadline;
        }
    }
    if (now < auto_curve.superseded_deadline && view->curve_correction.value == auto_curve.superseded_offset) {
        bool matches;
        uint64_t revision = panel_heishamon_mqtt_revision(PANEL_HM_ZONE_REQUEST,
            auto_curve.superseded_offset, &matches);
        if (matches && revision > auto_curve.superseded_revision) {
            auto_curve.superseded_deadline = 0;
            auto_curve.restore = true;
        }
    }
    if (room.configuration_revision != auto_curve.configuration) {
        auto_curve.configuration = room.configuration_revision;
        auto_curve.was_at_or_below = auto_curve.lower = false;
        reset_curve_timer();
    }
    if (room.learned_offset != auto_curve.stored) {
        auto_curve.stored = room.learned_offset;
        auto_curve.restore = true;
    }
    if (room.curve_reset != auto_curve.reset) {
        auto_curve.reset = room.curve_reset;
        reset_curve_timer();
    }
    if (!room_ready(view, &room) || !panel_curve_ready(view, &room)) {
        reset_curve_timer();
        auto_curve.was_heating = false;
        auto_curve.lower = false;
        return;
    }
    if (room.temperature.value <= room.target.value) {
        auto_curve.was_at_or_below = true;
        auto_curve.lower = false;
    }
    int current = (int)view->curve_correction.value;
    bool cv_enabled = panel_curve_cv_enabled(view);
    bool heating = cv_enabled && view->fields[PANEL_HM_COMPRESSOR].value > 0;
    if (room.temperature.value >= room.target.value || !cv_enabled ||
        (auto_curve.restore && current != room.learned_offset) ||
        (request.phase != CV_IDLE && request.action == PANEL_CV_SHIFT)) {
        reset_curve_timer();
    } else {
        // A rise resets the timer but cannot arm another idle step mid-cycle.
        if (heating && !auto_curve.was_heating) auto_curve.raise_on_idle = true;
        if (auto_curve.running) auto_curve.elapsed += now - auto_curve.last;
        auto_curve.running = heating;
    }
    auto_curve.was_heating = heating;
    auto_curve.last = now;
    if (function_change.active || request.phase != CV_IDLE) return;
    int next;
    bool learn = false;
    if (auto_curve.restore) {
        auto_curve.restore = false;
        next = room.learned_offset;
    } else if (auto_curve.lower) {
        auto_curve.lower = false;
        next = current - 1;
        learn = true;
    } else if ((!heating && auto_curve.raise_on_idle) || (heating && auto_curve.elapsed >= CURVE_INTERVAL_MS)) {
        next = current + 1;
        learn = true;
        reset_curve_timer();
    } else return;
    if (!panel_curve_allowed(view, &room, next)) return;
    if (queue_request(PANEL_CV_SHIFT, next, view, false, true)) {
        request.curve_configuration = room.configuration_revision;
        request.curve_reset = room.curve_reset;
        request.curve_step = learn;
        request.curve_heating = heating;
        request.curve_target = target;
        request.learn_curve = learn && night_time();
    }
}

/* A daytime step can land on the stored offset. Only a genuine restore may
 * bypass the conditions for raising or lowering the curve. */
bool panel_control_validate_curve_shift(const panel_hm_snapshot_t *view, int value)
{
    pthread_mutex_lock(&mutex);
    bool active = request.phase == CV_WAITING && request.action == PANEL_CV_SHIFT &&
        request.owned && request.value == value;
    if (active) {
        panel_room_control_input_t room;
        panel_room_control_input(&room);
        bool valid = !cv_manual_paused && room.configuration_revision == request.curve_configuration &&
            room.curve_reset == request.curve_reset && panel_curve_ready(view, &room);
        if (request.curve_step) {
            valid = valid && panel_curve_step_allowed(view, &room, value) &&
                (value < view->curve_correction.value ||
                 (view->fields[PANEL_HM_COMPRESSOR].value > 0) == request.curve_heating);
        } else {
            valid = valid && value == room.learned_offset;
        }
        if (!valid) {
            request.phase = CV_IDLE;
            snprintf(request.message, sizeof(request.message), "Request cancelled; curve conditions changed");
        }
        active = valid;
    }
    pthread_mutex_unlock(&mutex);
    return active;
}

static void prepare_goal_change(void)
{
    panel_tank_goal_t goal; panel_tank_goal_snapshot(&goal);
    if (goal.revision != observed_goal_revision) {
        observed_goal_revision = goal.revision;
        goal_edited_ms = panel_now_ms();
    }
    if (goal.known && request.phase != CV_IDLE && request.owned &&
        request.action == PANEL_CV_TANK_TARGET && request.goal_revision != goal.revision &&
        panel_now_ms() - goal_edited_ms >= CURVE_SETTLE_MS) {
        panel_master_cancel_cv();
        request.phase = CV_IDLE;
        tank_control.attempted = false;
    }
}

static void prepare_tank_control(const panel_hm_snapshot_t *view)
{
    panel_tank_goal_t goal; panel_tank_goal_snapshot(&goal);
    panel_master_snapshot_t master; panel_master_snapshot(&master);
    if (!goal.known) return;
    if (!tank_control_enabled) {
        if (function_change.active || request.phase != CV_IDLE || curve_edit.pending ||
            !master.master || !panel_tank_write_allowed(view)) return;
        if (restore_goal || last_goal_revision != goal.revision) {
            if (queue_request(PANEL_CV_TANK_TARGET, goal.value, view, false, true)) {
                restore_goal = false; last_goal_revision = goal.revision;
            }
        }
        return;
    }
    /* Followers and busy panels must observe the end of the cycle too. */
    if (view->mqtt_status != PANEL_HM_LIVE || !view->fields[PANEL_HM_TANK_TEMP].known ||
        !view->fields[PANEL_HM_TANK_DELTA].known) return;
    float measured = view->fields[PANEL_HM_TANK_TEMP].value;
    float threshold = goal.value + view->fields[PANEL_HM_TANK_DELTA].value;
    bool previous_heating = tank_control.heating;
    bool changed = !tank_control.initialized || tank_control.mqtt_generation != view->mqtt_generation ||
        tank_control.master_generation != master.generation;
    const panel_hm_reading_t *fields = view->fields;
    bool activity_known = fields[PANEL_HM_VALVE].known && fields[PANEL_HM_COMPRESSOR].known;
    /* The compressor may continue running for space heating after DHW ends.
     * A space valve reading alone is inconclusive in tank-only mode. */
    bool stopped = activity_known && tank_ready(view) &&
        (fields[PANEL_HM_COMPRESSOR].value == 0 ||
         (fields[PANEL_HM_VALVE].value == 0 && fields[PANEL_HM_MODE].value != 3));
    /* A cycle may have started while disconnected. Re-evaluate an idle tank
     * from fresh activity readings, but keep a known cycle until completion. */
    if (!tank_control.initialized ||
        (!tank_control.heating && tank_control.mqtt_generation != view->mqtt_generation)) {
        if (measured > threshold && !stopped &&
            (!activity_known || !tank_ready(view) || fields[PANEL_HM_VALVE].value != 1 ||
             fields[PANEL_HM_TANK_TARGET].value != goal.value)) return;
        tank_control.initialized = true;
        tank_control.heating = !stopped;
    }
    if (measured <= threshold) tank_control.heating = true;
    else if (measured >= goal.value && stopped) tank_control.heating = false;
    bool phase_changed = tank_control.heating != previous_heating;
    if (changed || phase_changed || tank_control.goal_revision != goal.revision) tank_control.attempted = false;
    tank_control.goal_revision = goal.revision;
    tank_control.mqtt_generation = view->mqtt_generation;
    tank_control.master_generation = master.generation;
    if (!master.master || !tank_ready(view)) return;
    int target = tank_control.heating ? goal.value : idle_tank_target(view, goal.value);
    if (request.phase != CV_IDLE && request.owned && request.action == PANEL_CV_TANK_TARGET &&
        request.value != target && (phase_changed || request.goal_revision == goal.revision ||
        panel_now_ms() - goal_edited_ms >= CURVE_SETTLE_MS)) {
        panel_master_cancel_cv(); request.phase = CV_IDLE; tank_control.attempted = false;
    }
    if (function_change.active || request.phase != CV_IDLE || curve_edit.pending) return;
    if (failed_tank.known && failed_tank.target == target &&
        failed_tank.mqtt_generation == view->mqtt_generation && failed_tank.master_generation == master.generation &&
        failed_tank.goal_revision == goal.revision) return;
    if (view->fields[PANEL_HM_TANK_TARGET].value != target &&
        (!tank_control.attempted || tank_control.attempted_target != target)) {
        tank_control.attempted = true; tank_control.attempted_target = target;
        queue_request(PANEL_CV_TANK_TARGET, target, view, false, true);
    }
    last_goal_revision = goal.revision;
}

static void prepare_powerful(const panel_hm_snapshot_t *view)
{
    panel_room_control_input_t input;
    panel_room_control_input(&input);
    panel_master_snapshot_t master;
    panel_master_snapshot(&master);
    bool at_stop = panel_powerful_at_stop(&input);
    bool can_stop = at_stop && master.master && panel_powerful_ready(view, true);
    if (!can_stop ||
        powerful.mqtt_generation != view->mqtt_generation || powerful.master_generation != master.generation)
        powerful.stop_attempted_mode = 0;
    if (at_stop) {
        /* Stop takes priority when the configured thresholds overlap. */
        powerful.seen = input.powerful_edit;
        powerful.deadline = 0;
        if (!can_stop || function_change.active ||
            request.phase != CV_IDLE || curve_edit.pending) return;
        int mode = (int)view->fields[PANEL_HM_POWERFUL].value;
        if (mode != powerful.stop_attempted_mode &&
            queue_request(PANEL_CV_POWERFUL, 0, view, false, true)) {
            powerful.stop_attempted_mode = mode;
            powerful.master_generation = master.generation;
            powerful.mqtt_generation = view->mqtt_generation;
        }
        return;
    }
    if (!input.powerful_edit) {
        powerful.deadline = 0;
        return;
    }
    if (input.powerful_edit == powerful.seen && !powerful.deadline) return;
    uint64_t now = panel_now_ms();
    if (input.powerful_edit != powerful.seen) {
        powerful.seen = input.powerful_edit;
        powerful.master_generation = master.generation;
        powerful.mqtt_generation = view->mqtt_generation;
        powerful.deadline = now + 20000;
    }
    bool enabling = function_change.active && function_change.automatic && function_change.demand == 4;
    if (cv_manual_paused || !master.master || master.generation != powerful.master_generation ||
        !room_ready(view, &input) ||
        view->mqtt_generation != powerful.mqtt_generation || now >= powerful.deadline ||
        (!panel_powerful_ready(view, false) && !enabling)) {
        powerful.deadline = 0;
        return;
    }
    if (function_change.active || request.phase != CV_IDLE || curve_edit.pending) return;
    powerful.deadline = 0;
    queue_request(PANEL_CV_POWERFUL, 3, view, false, true);
}

void panel_control_broker_tick(void)
{
    panel_presence_tick();
    pthread_mutex_lock(&mutex);
    static uint64_t seed_after, retry_after, target_retry_after;
    uint64_t now = panel_now_ms();
    if (!request.available) {
        discard_powerful_edit();
        seed_after = now + 2000;
        retry_after = target_retry_after = 0;
    }
    /* Give retained delivery time to arrive before seeding an empty broker. */
    bool enabled, publish;
    bool seed = now >= seed_after && panel_master_can_heat();
    if (panel_prevention_get(&enabled, &publish, seed)) {
        apply_tank_control(enabled);
        if (publish && now >= retry_after) {
            if (panel_mqtt_broker_publish_prevention(enabled)) panel_prevention_published(enabled);
            else retry_after = now + 5000;
        }
    }
    request.available = true;
    char target_topic[PANEL_ROOM_TOPIC_MAX + 1];
    int target_tenths;
    if (now >= target_retry_after && panel_target_publication(target_topic, &target_tenths, seed)) {
        if (panel_mqtt_broker_publish_target(target_topic, target_tenths))
            panel_target_published(target_topic, target_tenths);
        else target_retry_after = now + 5000;
    }
    panel_hm_snapshot_t view;
    panel_heishamon_snapshot(panel_now_ms(), &view);
    if (room_power_off_owned) {
        panel_master_snapshot_t owner;
        panel_master_snapshot(&owner);
        if (!view.fields[PANEL_HM_ZONE_SENSOR].known || view.fields[PANEL_HM_ZONE_SENSOR].value != 0 ||
            !owner.master || owner.generation != room_power_master || view.mqtt_generation != room_power_session ||
            !view.fields[PANEL_HM_POWER_STATE].known || view.fields[PANEL_HM_POWER_STATE].value != 0 ||
            !view.fields[PANEL_HM_MODE].known || view.fields[PANEL_HM_MODE].value != 0)
            room_power_off_owned = false;
    }
    if (request.phase != CV_IDLE && request.owned && request.action == PANEL_CV_POWERFUL) {
        panel_room_control_input_t room;
        panel_room_control_input(&room);
        bool superseded = request.value == 0 ? !panel_powerful_at_stop(&room) :
            room.powerful_edit != powerful.seen || panel_powerful_at_stop(&room);
        if (superseded && view.fields[PANEL_HM_POWERFUL].value != request.value) {
            panel_master_cancel_cv();
            request.phase = CV_IDLE;
            snprintf(request.message, sizeof(request.message), "Powerful request superseded");
        }
    }
    prepare_goal_change();
    prepare_function_change(&view);
    prepare_curve_request(&view);
    if (!function_change.active && (request.phase == CV_IDLE ||
        (request.owned && request.action == PANEL_CV_TANK_TARGET) ||
        (request.action == PANEL_CV_ROOM_TARGET && panel_internal_thermostat(&view))))
        prepare_room_request(&view);
    prepare_powerful(&view);
    prepare_auto_curve(&view);
    prepare_tank_control(&view);
    int goal; uint64_t goal_version;
    if (now >= goal_retry_ms &&
        (panel_tank_goal_publication(&goal, &goal_version) ||
         (seed && panel_tank_goal_seed(&goal, &goal_version)))) {
        if (panel_mqtt_broker_publish_tank_goal(goal)) panel_tank_goal_published(goal_version);
        else goal_retry_ms = panel_now_ms() + 5000;
    }
    if (request.phase == CV_IDLE) { pthread_mutex_unlock(&mutex); return; }
    const char *cancel_reason = NULL;
    panel_master_snapshot_t master;
    panel_master_snapshot(&master);
    if (((request.action == PANEL_CV_HEATING && !request.tank_function) || request.owned) &&
        (!master.master || master.generation != request.master_generation))
        cancel_reason = "Request cancelled; control unavailable";
    else if (view.mqtt_generation != request.mqtt_generation)
        cancel_reason = "Request cancelled; MQTT session changed";
    else if (view.mqtt_status != PANEL_HM_LIVE)
        cancel_reason = "Request cancelled; MQTT feedback unavailable";
    else if (!cv_supported(request.action, request.field, &view))
        cancel_reason = "Request cancelled; control settings unavailable or changed";
    if (!cancel_reason && request.action == PANEL_CV_SHIFT) {
        panel_room_control_input_t room;
        panel_room_control_input(&room);
        if (room.curve_auto != request.owned ||
            (request.owned && room.configuration_revision != request.curve_configuration))
            cancel_reason = "Request cancelled; curve control changed";
    }
    if (!cancel_reason && request.action == PANEL_CV_ROOM_TARGET) {
        panel_room_control_input_t room;
        panel_room_control_input(&room);
        if (cv_manual_paused || panel_room_setpoint(&view, &room) != request.value)
            cancel_reason = "Request cancelled; room input changed";
    }
    if (!cancel_reason && request.owned && request.action == PANEL_CV_TANK_TARGET &&
        !(tank_control_enabled ? tank_ready(&view) : panel_tank_write_allowed(&view)))
        cancel_reason = "Request cancelled; tank control inputs unavailable";
    if (!cancel_reason && request.action == PANEL_CV_HEATING && request.phase == CV_QUEUED &&
        view.fields[PANEL_HM_MODE].value != request.source_mode)
        cancel_reason = "Request cancelled; operating mode changed";
    if (cancel_reason || panel_now_ms() >= request.deadline) {
        if (!cancel_reason) remember_tank_failure();
        else if (request.owned && request.action == PANEL_CV_TANK_TARGET) tank_control.attempted = false;
        if (request.action == PANEL_CV_TANK_TARGET) tank_failed = true;
        if (request.owned) panel_master_cancel_cv();
        if (request.function_command) function_change.active = false;
        request.phase = CV_IDLE;
        snprintf(request.message, sizeof(request.message), "%s", cancel_reason ? cancel_reason :
            "No fresh confirmation; check pump status");
    } else if (request.phase == CV_WAITING) {
        bool matches;
        int expected = request.value;
        if (request.function_command && request.action == PANEL_CV_HEATING && view.fields[PANEL_HM_MODE].known &&
            mode_class((int)view.fields[PANEL_HM_MODE].value) == mode_class(request.value)) expected = (int)view.fields[PANEL_HM_MODE].value;
        uint64_t feedback = panel_heishamon_mqtt_revision(request.field, expected, &matches);
        if (feedback > request.revision && matches) {
            if (request.owned) panel_master_cancel_cv();
            if (request.owned && request.action == PANEL_CV_TANK_TARGET) failed_tank.known = false;
            if (request.action == PANEL_CV_TANK_TARGET) tank_failed = false;
            if (request.learn_curve && night_time())
                panel_curve_learn(request.curve_target, request.value);
            if (request.function_command) {
                curve_shutdown_confirmed();
                function_change.source_mode = (int)view.fields[PANEL_HM_MODE].value;
                function_change.source_power = (int)view.fields[PANEL_HM_POWER_STATE].value;
            }
            request.phase = CV_IDLE;
            snprintf(request.message, sizeof(request.message), "Confirmed by heat pump feedback");
        }
    } else {
        char topic[PANEL_HEISHAMON_PREFIX_MAX + 64], payload[16];
        bool matches;
        request.revision = panel_heishamon_mqtt_revision(request.field, request.value, &matches);
        snprintf(payload, sizeof(payload), "%d", request.action == PANEL_CV_HEATING ? mode_class(request.value) : request.value);
        if (panel_heishamon_command_topic(request.command, topic, sizeof(topic)) &&
            (request.tank_function ? panel_mqtt_broker_publish_tank_function_command :
             request.owned ? panel_mqtt_broker_publish_owned_command : panel_mqtt_broker_publish_command)
                (topic, payload, request.deadline, request.mqtt_generation)) {
            request.phase = CV_WAITING;
            snprintf(request.message, sizeof(request.message), "Waiting for heat pump feedback...");
        } else {
            remember_tank_failure();
            if (request.function_command) function_change.active = false;
            request.phase = CV_IDLE;
            if (request.action == PANEL_CV_TANK_TARGET) tank_failed = true;
            snprintf(request.message, sizeof(request.message), "Request unconfirmed; check pump status");
        }
    }
    if (!curve_edit.pending && request.phase == CV_IDLE) curve_edit.known = false;
    pthread_mutex_unlock(&mutex);
}
