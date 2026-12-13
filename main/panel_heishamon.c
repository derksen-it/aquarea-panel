#include "panel_heishamon.h"

#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

/* One fixed-size model, protected across the MQTT worker and the LVGL thread. */
static uint64_t revision, powerful_edit;
static struct { bool configured, enabled, pending, synced; } prevention;
static int shared_target_tenths;
static bool shared_target_received;
static int powerful_threshold = PANEL_POWERFUL_THRESHOLD_DEFAULT;
static bool curve_auto, curve_dirty, curve_sync_pending;
static panel_curve_table_t offsets = PANEL_CURVE_ZERO;
static uint64_t curve_reset;
static bool powerful_start_enabled = true, powerful_stop_enabled = true;
static int cv_margin = PANEL_CV_MARGIN_DEFAULT;
static int powerful_stop = PANEL_POWERFUL_STOP_DEFAULT;
static struct { panel_tank_goal_t value; bool publish, dirty, published_this_session; } tank_goal;
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static char prefix[PANEL_HEISHAMON_PREFIX_MAX + 1] = PANEL_HEISHAMON_DEFAULT_PREFIX;
static uint64_t stale_ms = PANEL_HEISHAMON_DEFAULT_STALE_MS;
static struct {
    panel_hm_reading_t fields[PANEL_HM_FIELD_COUNT];
    panel_hm_counter_reading_t counters[PANEL_HM_COUNTER_COUNT];
    bool received, offline, unavailable, extra_seen, legacy_seen, error_known, power_epoch_known;
    uint64_t power_epoch_ms;
    uint64_t last_message_ms, error_ms;
    bool mqtt_received, mqtt_offline, mqtt_unavailable, http_received, http_failed;
    uint64_t mqtt_ms, http_ms;
    char error[12];
    struct {
        uint64_t revision, http_attempt_ms;
        enum { SOURCE_NONE, SOURCE_MQTT, SOURCE_HTTP } source;
        bool http_attempted;
    } tracking[PANEL_HM_PARAMETER_COUNT];
    uint64_t availability_revision, mqtt_generation;
} model;

static const panel_hm_definition_t definitions[PANEL_HM_PARAMETER_COUNT] = {
    [PANEL_HM_FLOW_TEMP] = {"main/Main_Outlet_Temp", "TOP6", -40, 120, false},
    [PANEL_HM_RETURN_TEMP] = {"main/Main_Inlet_Temp", "TOP5", -40, 120, false},
    [PANEL_HM_FLOW_TARGET] = {"main/Main_Target_Temp", "TOP7", 5, 80, false},
    [PANEL_HM_ZONE_TARGET] = {"main/Z1_Water_Target_Temp", "TOP42", 5, 80, false},
    [PANEL_HM_TANK_TEMP] = {"main/DHW_Temp", "TOP10", -20, 90, false},
    [PANEL_HM_TANK_TARGET] = {"main/DHW_Target_Temp", "TOP9", 20, 75, false},
    [PANEL_HM_OUTDOOR_TEMP] = {"main/Outside_Temp", "TOP14", -60, 65, false},
    [PANEL_HM_FLOW_RATE] = {"main/Pump_Flow", "TOP1", 0, 200, false},
    [PANEL_HM_COMPRESSOR] = {"main/Compressor_Freq", "TOP8", 0, 200, true},
    [PANEL_HM_POWER_STATE] = {"main/Heatpump_State", "TOP0", 0, 1, true},
    [PANEL_HM_VALVE] = {"main/ThreeWay_Valve_State", "TOP20", 0, 1, true},
    [PANEL_HM_MODE] = {"main/Operating_Mode_State", "TOP4", 0, 8, true},
    [PANEL_HM_DEFROST] = {"main/Defrosting_State", "TOP26", 0, 1, true},
    [PANEL_HM_HEAT_IN] = {"main/Heat_Power_Consumption", "TOP16", 0, 60000, false},
    [PANEL_HM_HEAT_OUT] = {"main/Heat_Power_Production", "TOP15", 0, 60000, false},
    [PANEL_HM_DHW_IN] = {"main/DHW_Power_Consumption", "TOP41", 0, 60000, false},
    [PANEL_HM_DHW_OUT] = {"main/DHW_Power_Production", "TOP40", 0, 60000, false},
    [PANEL_HM_COOL_IN] = {"main/Cool_Power_Consumption", "TOP39", 0, 60000, false},
    [PANEL_HM_COOL_OUT] = {"main/Cool_Power_Production", "TOP38", 0, 60000, false},
    [PANEL_HM_EXTRA_HEAT_IN] = {"extra/Heat_Power_Consumption_Extra", "XTOP0", 0, 60000, false},
    [PANEL_HM_EXTRA_HEAT_OUT] = {"extra/Heat_Power_Production_Extra", "XTOP3", 0, 60000, false},
    [PANEL_HM_EXTRA_DHW_IN] = {"extra/DHW_Power_Consumption_Extra", "XTOP2", 0, 60000, false},
    [PANEL_HM_EXTRA_DHW_OUT] = {"extra/DHW_Power_Production_Extra", "XTOP5", 0, 60000, false},
    [PANEL_HM_EXTRA_COOL_IN] = {"extra/Cool_Power_Consumption_Extra", "XTOP1", 0, 60000, false},
    [PANEL_HM_EXTRA_COOL_OUT] = {"extra/Cool_Power_Production_Extra", "XTOP4", 0, 60000, false},
    [PANEL_HM_WATER_PRESSURE] = {"main/Water_Pressure", "TOP115", 0, 10, false},
    [PANEL_HM_CONTROLLER_TEMP] = {"main/Room_Thermostat_Temp", "TOP33", -20, 50, false},
    [PANEL_HM_HEATING_MODE] = {"main/Heating_Mode", "TOP76", 0, 1, true},
    [PANEL_HM_ZONE_REQUEST] = {"main/Z1_Heat_Request_Temp", "TOP27", -5, 80, true},
    [PANEL_HM_ZONE_SENSOR] = {"main/Z1_Sensor_Settings", "TOP111", 0, 3, true},
    [PANEL_HM_HEATING_CONTROL] = {"main/Heating_Control", "TOP139", 0, 1, true},
    [PANEL_HM_QUIET] = {"main/Quiet_Mode_Level", "TOP18", 0, 3, true},
    [PANEL_HM_POWERFUL] = {"main/Powerful_Mode_Time", "TOP17", 0, 3, true},
    [PANEL_HM_TANK_DELTA] = {"main/DHW_Heat_Delta", "TOP22", -12, -2, true},
    [PANEL_HM_FIELD_COUNT + 0] = {"main/Operations_Hours", "TOP11", 0, 0, true},
    [PANEL_HM_FIELD_COUNT + 1] = {"main/Operations_Counter", "TOP12", 0, 0, true},
    [PANEL_HM_FIELD_COUNT + 2] = {"main/Room_Heater_Operations_Hours", "TOP90", 0, 0, true},
    [PANEL_HM_FIELD_COUNT + 3] = {"main/DHW_Heater_Operations_Hours", "TOP91", 0, 0, true},
    [PANEL_HM_ERROR_PARAMETER] = {"main/Error", "TOP44", 0, 0, false},
};

/* Counters remain exact throughout uint32_t range; never round through float. */
static bool counter_number(const char *text, uint32_t *value)
{
    if (!*text) return false;
    uint32_t result = 0;
    for (; *text; ++text) {
        if (*text < '0' || *text > '9') return false;
        unsigned digit = (unsigned)(*text - '0');
        if (result > (UINT32_MAX - digit) / 10) return false;
        result = result * 10 + digit;
    }
    *value = result;
    return true;
}

static void clear_readings(void)
{
    memset(model.fields, 0, sizeof(model.fields));
    memset(model.counters, 0, sizeof(model.counters));
    model.error_known = false;
    for (unsigned i = 0; i < PANEL_HM_PARAMETER_COUNT; ++i) {
        memset(&model.tracking[i], 0, sizeof(model.tracking[i]));
        model.tracking[i].revision = ++revision;
    }
}

bool panel_heishamon_configure(const char *value, uint64_t expiry)
{
    if (!value || expiry < 1000) return false;
    size_t length = 0;
    while (value[length] && length <= PANEL_HEISHAMON_PREFIX_MAX) ++length;
    if (!length || length > PANEL_HEISHAMON_PREFIX_MAX || value[0] == '/' || value[length - 1] == '/') return false;
    if (strchr(value, '+') || strchr(value, '#')) return false;
    if (pthread_mutex_lock(&mutex) != 0) return false;
    memcpy(prefix, value, length + 1);
    stale_ms = expiry;
    memset(&model, 0, sizeof(model));
    powerful_edit = 0;
    memset(&tank_goal, 0, sizeof(tank_goal));
    memset(&prevention, 0, sizeof(prevention));
    shared_target_tenths = 0;
    shared_target_received = false;
    model.availability_revision = ++revision;
    model.mqtt_generation = model.availability_revision;
    pthread_mutex_unlock(&mutex);
    return true;
}

static bool number(const char *text, float minimum, float maximum, bool integer, float *value)
{
    /* strtof alone also accepts hex, NaN and infinity; accept decimal data only. */
    const char *cursor = text;
    if (*cursor == '-' || *cursor == '+') ++cursor;
    bool digit = false, dot = false;
    for (; *cursor; ++cursor) {
        if (*cursor >= '0' && *cursor <= '9') digit = true;
        else if (*cursor == '.' && !dot) dot = true;
        else return false;
    }
    if (!digit) return false;
    errno = 0;
    char *end;
    double parsed = strtod(text, &end);
    if (errno || *end || !isfinite(parsed) || parsed < minimum || parsed > maximum) return false;
    if (integer && trunc(parsed) != parsed) return false;
    *value = (float)parsed;
    return true;
}

static panel_room_snapshot_t room_model, target_model;
static panel_hm_reading_t local_room_target;
static uint64_t room_control_revision;
static bool target_pending;

void panel_room_set_powerful_enabled(bool start, bool stop)
{
    pthread_mutex_lock(&mutex);
    powerful_start_enabled = start;
    powerful_stop_enabled = stop;
    if (!start) powerful_edit = 0;
    pthread_mutex_unlock(&mutex);
}

void panel_curve_wait_for_sync(bool waiting)
{
    pthread_mutex_lock(&mutex);
    curve_sync_pending = waiting;
    pthread_mutex_unlock(&mutex);
}

void panel_curve_snapshot(panel_curve_table_t *table)
{
    pthread_mutex_lock(&mutex);
    *table = offsets;
    pthread_mutex_unlock(&mutex);
}

void panel_curve_restore(const panel_curve_table_t *table)
{
    pthread_mutex_lock(&mutex);
    offsets = *table;
    curve_dirty = false;
    pthread_mutex_unlock(&mutex);
}

bool panel_curve_take_update(panel_curve_table_t *table)
{
    pthread_mutex_lock(&mutex);
    bool changed = curve_dirty;
    if (changed) *table = offsets;
    curve_dirty = false;
    pthread_mutex_unlock(&mutex);
    return changed;
}

void panel_curve_learn(int target, int offset)
{
    pthread_mutex_lock(&mutex);
    if (panel_curve_update(&offsets, target, offset)) curve_dirty = true;
    pthread_mutex_unlock(&mutex);
}

void panel_room_set_curve_auto(bool enabled)
{
    pthread_mutex_lock(&mutex);
    if (enabled != curve_auto) ++curve_reset;
    curve_auto = enabled;
    pthread_mutex_unlock(&mutex);
}

void panel_room_set_cv_margin(int tenths)
{
    pthread_mutex_lock(&mutex);
    cv_margin = tenths;
    pthread_mutex_unlock(&mutex);
}

void panel_room_set_powerful_stop(int tenths)
{
    pthread_mutex_lock(&mutex);
    powerful_stop = tenths;
    pthread_mutex_unlock(&mutex);
}

void panel_room_set_powerful_threshold(int tenths)
{
    pthread_mutex_lock(&mutex);
    powerful_threshold = tenths;
    powerful_edit = 0;
    pthread_mutex_unlock(&mutex);
}

/* Compare the measured temperature without rounding it to display precision.
 * Subtract in integer tenths so equality is stable for decimal MQTT targets. */
static bool exceeds_powerful_threshold(panel_hm_reading_t target)
{
    if (!room_model.temperature.known || !target.known) return false;
    int boundary = (int)lroundf(target.value * 10) - powerful_threshold;
    return room_model.temperature.value < boundary / 10.0f;
}

static void target_changed(panel_hm_reading_t target, bool live_edit)
{
    ++room_control_revision;
    powerful_edit = powerful_start_enabled && live_edit && exceeds_powerful_threshold(target) ? room_control_revision : 0;
}

static bool external_topic_valid(const char *topic, const char *root, const char *suffix)
{
    if (!topic) return false;
    size_t length = 0, root_length = strlen(root);
    while (length <= PANEL_ROOM_TOPIC_MAX && topic[length]) ++length;
    if (length > PANEL_ROOM_TOPIC_MAX || length <= root_length || strncmp(topic, root, root_length)) return false;
    const char *end = strchr(topic + root_length, '/');
    if (!end || end == topic + root_length || strcmp(end, suffix)) return false;
    for (const unsigned char *p = (const unsigned char *)topic; *p; ++p)
        if (*p < 33 || *p > 126 || *p == '+' || *p == '#') return false;
    return true;
}

bool panel_room_topic_valid(const char *topic)
{
    return external_topic_valid(topic, "sensors/", "/temperature");
}

bool panel_target_topic_valid(const char *topic)
{
    return external_topic_valid(topic, "sensors/", "/target_temperature");
}

static bool external_select(panel_room_snapshot_t *source, const char *topic, bool target)
{
    if (!topic || (*topic && !(target ? panel_target_topic_valid(topic) : panel_room_topic_valid(topic)))) return false;
    pthread_mutex_lock(&mutex);
    if (strcmp(source->selected, topic)) {
        if (target) target_pending = false;
        powerful_edit = 0;
        ++room_control_revision;
        strcpy(source->selected, topic);
        memset(&source->temperature, 0, sizeof(source->temperature));
        for (size_t i = 0; i < source->count; ++i)
            if (!strcmp(source->sensors[i].topic, topic)) source->temperature = source->sensors[i].temperature;
        if (target) {
            shared_target_received = source->temperature.known;
            shared_target_tenths = source->temperature.known ? (int)lroundf(source->temperature.value * 10) : 0;
        }
    }
    pthread_mutex_unlock(&mutex);
    return true;
}

bool panel_room_select(const char *topic) { return external_select(&room_model, topic, false); }
bool panel_target_select(const char *topic) { return external_select(&target_model, topic, true); }

static bool external_receive_locked(panel_room_snapshot_t *source, const char *topic,
                                    const void *payload, size_t length, uint64_t now, bool target, bool replay)
{
    if (!(target ? panel_target_topic_valid(topic) : panel_room_topic_valid(topic))) return false;
    char text[32];
    float value = 0;
    bool valid = payload && length && length < sizeof(text) && !memchr(payload, 0, length);
    if (valid) {
        memcpy(text, payload, length); text[length] = 0;
        valid = number(text, target ? 5 : -50, target ? 35 : 60, false, &value);
        if (valid && target) {
            double tenths = strtod(text, NULL) * 10;
            valid = fabs(tenths - round(tenths)) < 1e-8;
        }
    }
    panel_hm_reading_t reading = {.known = valid, .value = value, .updated_ms = now};
    if (!strcmp(source->selected, topic)) {
        /* A retained subscription snapshot may arrive before or after our first
         * publish. Only live feedback can supersede an explicit pending edit. */
        if (target && replay && (target_pending || shared_target_received ||
                                 (!valid && shared_target_tenths))) return true;
        if (target && valid) shared_target_received = true;
        if (target) target_pending = false;
        if (target && (source->temperature.known != valid ||
            (valid && source->temperature.value != value)))
            target_changed(reading, source->temperature.known && !replay);
        if (!target && (!valid || !source->temperature.known || value > source->temperature.value))
            ++curve_reset;
        source->temperature = reading;
        if (target && valid) shared_target_tenths = (int)lroundf(value * 10);
        if (!target && powerful_edit &&
            !exceeds_powerful_threshold(*target_model.selected ? target_model.temperature : local_room_target))
            powerful_edit = 0;
    }
    size_t index = 0;
    while (index < source->count && strcmp(source->sensors[index].topic, topic)) ++index;
    /* Invalid new publications do not fill the discovery list. */
    if (index == source->count) {
        if (!valid || source->count == PANEL_ROOM_SENSOR_MAX) return true;
        strcpy(source->sensors[index].topic, topic);
        ++source->count;
    }
    source->sensors[index].temperature = reading;
    return true;
}

static void external_snapshot(const panel_room_snapshot_t *source, panel_room_snapshot_t *snapshot)
{
    if (!snapshot) return;
    pthread_mutex_lock(&mutex);
    *snapshot = *source;
    pthread_mutex_unlock(&mutex);
}

void panel_room_snapshot(uint64_t now, panel_room_snapshot_t *snapshot)
{
    (void)now; /* Publishers may report only when the temperature changes. */
    external_snapshot(&room_model, snapshot);
}

void panel_target_snapshot(panel_room_snapshot_t *snapshot)
{
    external_snapshot(&target_model, snapshot);
}

void panel_target_local(int tenths)
{
    if (tenths < 50 || tenths > 350) return;
    pthread_mutex_lock(&mutex);
    panel_hm_reading_t previous = *target_model.selected ? target_model.temperature : local_room_target;
    local_room_target = (panel_hm_reading_t){.known = true, .value = tenths / 10.0f};
    if (!previous.known || previous.value != local_room_target.value)
        target_changed(local_room_target, true);
    target_model.temperature = local_room_target;
    target_pending = *target_model.selected != 0;
    if (*target_model.selected) {
        shared_target_tenths = tenths;
        shared_target_received = true;
        size_t index = 0;
        while (index < target_model.count && strcmp(target_model.sensors[index].topic, target_model.selected)) ++index;
        if (index == target_model.count && index < PANEL_ROOM_SENSOR_MAX) {
            strcpy(target_model.sensors[index].topic, target_model.selected);
            ++target_model.count;
        }
        if (index < target_model.count) target_model.sensors[index].temperature = local_room_target;
    }
    pthread_mutex_unlock(&mutex);
}

void panel_target_receive_local(int tenths, bool replay)
{
    if (tenths < 50 || tenths > 350) return;
    pthread_mutex_lock(&mutex);
    bool known = local_room_target.known;
    if (!known || local_room_target.value != tenths / 10.0f) {
        local_room_target = (panel_hm_reading_t){.known = true, .value = tenths / 10.0f};
        if (!*target_model.selected) target_changed(local_room_target, known && !replay);
    }
    pthread_mutex_unlock(&mutex);
}

bool panel_target_publication(char topic[PANEL_ROOM_TOPIC_MAX + 1], int *tenths, bool seed)
{
    pthread_mutex_lock(&mutex);
    bool ready = (target_pending || (seed && !shared_target_received)) &&
                 *target_model.selected && shared_target_tenths && target_model.temperature.known;
    if (ready) {
        strcpy(topic, target_model.selected);
        *tenths = shared_target_tenths;
    }
    pthread_mutex_unlock(&mutex);
    return ready;
}

void panel_target_published(const char *topic, int tenths)
{
    pthread_mutex_lock(&mutex);
    if (!strcmp(topic, target_model.selected) && tenths == shared_target_tenths) {
        target_pending = false;
        shared_target_received = true;
    }
    pthread_mutex_unlock(&mutex);
}

void panel_target_restore_shared(int tenths)
{
    if (tenths < 50 || tenths > 350) return;
    pthread_mutex_lock(&mutex);
    if (*target_model.selected && !target_model.temperature.known) {
        shared_target_tenths = tenths;
        target_model.temperature = (panel_hm_reading_t){.known = true, .value = tenths / 10.0f};
        target_changed(target_model.temperature, false);
    }
    pthread_mutex_unlock(&mutex);
}

int panel_target_preference(char topic[PANEL_ROOM_TOPIC_MAX + 1])
{
    pthread_mutex_lock(&mutex);
    strcpy(topic, target_model.selected);
    int tenths = shared_target_tenths;
    pthread_mutex_unlock(&mutex);
    return tenths;
}

void panel_target_restore_local(int tenths, bool known)
{
    known &= tenths >= 50 && tenths <= 350;
    pthread_mutex_lock(&mutex);
    panel_hm_reading_t restored = {.known = known, .value = known ? tenths / 10.0f : 0};
    if (restored.known != local_room_target.known || restored.value != local_room_target.value)
        ++room_control_revision;
    powerful_edit = 0;
    local_room_target = restored;
    pthread_mutex_unlock(&mutex);
}

void panel_room_control_input(panel_room_control_input_t *input)
{
    pthread_mutex_lock(&mutex);
    input->temperature = room_model.temperature;
    input->target = *target_model.selected ? target_model.temperature : local_room_target;
    input->configuration_revision = room_control_revision;
    input->powerful_edit = powerful_edit;
    input->powerful_stop_tenths = powerful_stop;
    input->cv_margin_tenths = cv_margin;
    input->curve_auto = curve_auto;
    input->curve_sync_pending = curve_sync_pending;
    input->curve_reset = curve_reset;
    input->learned_offset = input->target.known ?
        panel_curve_lookup(&offsets, (int)lroundf(input->target.value * 10)) : 0;
    input->powerful_stop_enabled = powerful_stop_enabled;
    pthread_mutex_unlock(&mutex);
}

void panel_prevention_set(bool enabled, bool edited)
{
    pthread_mutex_lock(&mutex);
    prevention.configured = true;
    prevention.enabled = enabled;
    prevention.pending = edited;
    pthread_mutex_unlock(&mutex);
}

bool panel_prevention_get(bool *enabled, bool *publish, bool seed)
{
    pthread_mutex_lock(&mutex);
    bool configured = prevention.configured;
    *enabled = prevention.enabled;
    if (publish) *publish = prevention.pending || (seed && !prevention.synced);
    pthread_mutex_unlock(&mutex);
    return configured;
}

void panel_prevention_published(bool enabled)
{
    pthread_mutex_lock(&mutex);
    if (enabled == prevention.enabled) {
        prevention.pending = false;
        prevention.synced = true;
    }
    pthread_mutex_unlock(&mutex);
}

void panel_tank_goal_snapshot(panel_tank_goal_t *goal)
{
    pthread_mutex_lock(&mutex); *goal = tank_goal.value; pthread_mutex_unlock(&mutex);
}
void panel_tank_goal_restore(int value, bool known)
{
    pthread_mutex_lock(&mutex);
    tank_goal.value.known = known && value >= 40 && value <= 75;
    tank_goal.value.value = tank_goal.value.known ? value : 0;
    tank_goal.value.revision = ++revision;
    tank_goal.publish = tank_goal.dirty = tank_goal.published_this_session = false;
    pthread_mutex_unlock(&mutex);
}
bool panel_tank_goal_set(int value)
{
    if (value < 40 || value > 75) return false;
    pthread_mutex_lock(&mutex);
    if (!tank_goal.value.known || tank_goal.value.value != value) {
        tank_goal.value.known = true; tank_goal.value.value = value;
        tank_goal.value.revision = ++revision;
        tank_goal.publish = true; tank_goal.dirty = true;
    }
    pthread_mutex_unlock(&mutex); return true;
}
bool panel_tank_goal_topic(char *topic, size_t capacity)
{
    if (!topic || !capacity) return false;
    pthread_mutex_lock(&mutex);
    int length = snprintf(topic, capacity, "aquarea_panel/%s/tank_target", prefix);
    pthread_mutex_unlock(&mutex);
    return length > 0 && (size_t)length < capacity;
}
bool panel_tank_goal_publication(int *value, uint64_t *version)
{
    pthread_mutex_lock(&mutex);
    bool pending = tank_goal.publish;
    *value = tank_goal.value.value; *version = tank_goal.value.revision;
    pthread_mutex_unlock(&mutex); return pending;
}
bool panel_tank_goal_seed(int *value, uint64_t *version)
{
    pthread_mutex_lock(&mutex);
    bool seed = tank_goal.value.known && !tank_goal.published_this_session && !tank_goal.publish;
    *value = tank_goal.value.value;
    *version = tank_goal.value.revision;
    pthread_mutex_unlock(&mutex);
    return seed;
}
void panel_tank_goal_published(uint64_t version)
{
    pthread_mutex_lock(&mutex);
    if (version == tank_goal.value.revision) {
        tank_goal.publish = false;
        tank_goal.published_this_session = true;
    }
    pthread_mutex_unlock(&mutex);
}
bool panel_tank_goal_save(int *value, uint64_t *version)
{
    pthread_mutex_lock(&mutex);
    bool dirty = tank_goal.dirty;
    *value = tank_goal.value.value; *version = tank_goal.value.revision;
    pthread_mutex_unlock(&mutex); return dirty;
}
void panel_tank_goal_saved(uint64_t version)
{
    pthread_mutex_lock(&mutex);
    if (version == tank_goal.value.revision) tank_goal.dirty = false;
    pthread_mutex_unlock(&mutex);
}

static bool receive_locked(const char *name, const void *payload, size_t length, uint64_t now_ms, bool http)
{
    int field = -1, counter = -1;
    for (int i = 0; i < PANEL_HM_FIELD_COUNT; ++i)
        if (!strcmp(name, definitions[i].topic)) { field = i; break; }
    for (int i = 0; i < PANEL_HM_COUNTER_COUNT; ++i)
        if (!strcmp(name, definitions[PANEL_HM_FIELD_COUNT + i].topic)) { counter = i; break; }
    bool availability = !strcmp(name, "LWT");
    bool error = !strcmp(name, "main/Error");
    if (field < 0 && counter < 0 && !availability && !error) return false;
    char text[64] = {0};
    bool text_valid = length > 0 && length < sizeof(text);
    if (text_valid) {
        memcpy(text, payload, length);
        text_valid = memchr(text, '\0', length) == NULL;
        if (text_valid) {
            while (length && isspace((unsigned char)text[length - 1])) text[--length] = '\0';
            size_t start = 0;
            while (isspace((unsigned char)text[start])) ++start;
            memmove(text, text + start, strlen(text + start) + 1);
        }
    }
    if (availability) {
        if (text_valid && !strcmp(text, "Offline")) {
            model.availability_revision = ++revision;
            model.mqtt_generation = model.availability_revision;
            model.offline = true;
            model.mqtt_offline = true;
            powerful_edit = 0;
            clear_readings();
        } else if (text_valid && !strcmp(text, "Online")) {
            model.availability_revision = ++revision;
            model.offline = false;
            model.mqtt_offline = false;
            model.mqtt_unavailable = false;
            model.unavailable = false;
        }
        goto done;
    }
    if (model.mqtt_offline && !http) goto done;  // Require a new Online after an explicit Offline.
    unsigned parameter = error ? PANEL_HM_ERROR_PARAMETER :
        counter >= 0 ? PANEL_HM_FIELD_COUNT + (unsigned)counter : (unsigned)field;
    model.tracking[parameter].revision = ++revision;
    model.tracking[parameter].source = http ? SOURCE_HTTP : SOURCE_MQTT;
    model.tracking[parameter].http_attempted = false;
    if (http) model.offline = false;
    else {
        model.mqtt_received = true;
        model.mqtt_unavailable = false;
        model.mqtt_ms = now_ms;
    }
    model.received = true;
    model.unavailable = false;
    model.last_message_ms = now_ms;
    if (counter >= 0) {
        panel_hm_counter_reading_t *reading = &model.counters[counter];
        reading->known = text_valid && counter_number(text, &reading->value);
        reading->updated_ms = now_ms;
    } else if (error) {
        model.error_ms = now_ms;
        model.error_known = text_valid && (!strcmp(text, "No error") ||
            (strlen(text) == 3 && (text[0] == 'H' || text[0] == 'F') &&
             isxdigit((unsigned char)text[1]) && isxdigit((unsigned char)text[2])));
        if (model.error_known) {
            memcpy(model.error, text, strlen(text) + 1);
        }
    } else {
        panel_hm_reading_t *reading = &model.fields[field];
        bool legacy_power = field >= PANEL_HM_HEAT_IN && field <= PANEL_HM_COOL_OUT;
        bool extra_power = field >= PANEL_HM_EXTRA_HEAT_IN && field <= PANEL_HM_EXTRA_COOL_OUT;
        // A missing legacy sensor (-200) alone does not prove that the model
        // supports extra data. Switch only after an actual extra topic arrives.
        if (extra_power) model.extra_seen = true;
        if (legacy_power) model.legacy_seen = true;
        float value = 0;
        bool known = text_valid && number(text, definitions[field].minimum,
            definitions[field].maximum, definitions[field].integer, &value);
        /* Keep resets even when a short transition falls between broker ticks. */
        if ((field == PANEL_HM_ZONE_REQUEST && (!known || !reading->known || reading->value != value)) ||
            (field == PANEL_HM_POWER_STATE && (!known || (value == 0 && reading->value != 0))) ||
            (field == PANEL_HM_MODE && (!known || (value != reading->value && value != 0 && value != 4))) ||
            ((field == PANEL_HM_VALVE || field == PANEL_HM_DEFROST) && (!known || value == 1)))
            ++curve_reset;
        if ((field == PANEL_HM_MODE || field == PANEL_HM_VALVE) && known && reading->known && reading->value != value) {
            model.power_epoch_ms = now_ms;
            model.power_epoch_known = true;
        }
        reading->known = known;
        reading->value = value;
        reading->updated_ms = now_ms;
    }
done:
    return true;
}

bool panel_heishamon_receive_mqtt(const char *topic, const void *payload, size_t length,
                                 uint64_t now_ms, bool replay)
{
    if (!topic || (!payload && length)) return false;
    if (pthread_mutex_lock(&mutex) != 0) return false;
    char goal_topic[PANEL_HEISHAMON_PREFIX_MAX + 48];
    snprintf(goal_topic, sizeof(goal_topic), "aquarea_panel/%s/prevent_tank_heating", prefix);
    if (!strcmp(topic, goal_topic)) {
        const char *text = payload;
        if (length == 1 && (text[0] == '0' || text[0] == '1') &&
            !prevention.pending && !(replay && prevention.synced)) {
            prevention.enabled = text[0] == '1';
            prevention.configured = prevention.synced = true;
        }
        pthread_mutex_unlock(&mutex);
        return true;
    }
    snprintf(goal_topic, sizeof(goal_topic), "aquarea_panel/%s/tank_target", prefix);
    if (!strcmp(topic, goal_topic)) {
        const unsigned char *text = payload;
        /* A retained subscription snapshot may arrive even after the last SUBACK.
         * Keep an offline edit until published, then accept live peer changes. */
        if (!tank_goal.publish && !(replay && tank_goal.published_this_session) &&
            length == 2 && text[0] >= '4' && text[0] <= '7' && text[1] >= '0' && text[1] <= '9') {
            int value = (text[0] - '0') * 10 + text[1] - '0';
            if (value <= 75) tank_goal.published_this_session = true;
            if (value <= 75 && (!tank_goal.value.known || tank_goal.value.value != value)) {
                tank_goal.value.known = true; tank_goal.value.value = value;
                tank_goal.value.revision = ++revision;
                tank_goal.dirty = true;
            }
        }
        pthread_mutex_unlock(&mutex); return true;
    }
    bool handled = external_receive_locked(&room_model, topic, payload, length, now_ms, false, replay);
    handled |= external_receive_locked(&target_model, topic, payload, length, now_ms, true, replay);
    size_t prefix_length = strlen(prefix);
    if (!strncmp(topic, prefix, prefix_length) && topic[prefix_length] == '/')
        handled = receive_locked(topic + prefix_length + 1, payload, length, now_ms, false);
    pthread_mutex_unlock(&mutex);
    return handled;
}

const panel_hm_definition_t *panel_heishamon_definition(unsigned parameter)
{
    return parameter < PANEL_HM_PARAMETER_COUNT ? &definitions[parameter] : NULL;
}

static uint64_t updated(unsigned parameter)
{
    if (parameter < PANEL_HM_FIELD_COUNT) return model.fields[parameter].updated_ms;
    if (parameter < PANEL_HM_ERROR_PARAMETER) return model.counters[parameter - PANEL_HM_FIELD_COUNT].updated_ms;
    return model.error_ms;
}

uint64_t panel_heishamon_http_plan(uint64_t now_ms, bool force, bool wanted[PANEL_HM_PARAMETER_COUNT])
{
    pthread_mutex_lock(&mutex);
    for (unsigned i = 0; i < PANEL_HM_PARAMETER_COUNT; ++i) {
        bool recent = model.tracking[i].source != SOURCE_NONE && now_ms >= updated(i) && now_ms - updated(i) < stale_ms;
        bool attempted = model.tracking[i].http_attempted && now_ms >= model.tracking[i].http_attempt_ms &&
                         now_ms - model.tracking[i].http_attempt_ms < stale_ms;
        wanted[i] = force || (!recent && !attempted);
        if (model.extra_seen && i >= PANEL_HM_HEAT_IN && i <= PANEL_HM_COOL_OUT) wanted[i] = false;
        if (!force && !model.extra_seen && i >= PANEL_HM_EXTRA_HEAT_IN && i <= PANEL_HM_EXTRA_COOL_OUT) wanted[i] = false;
    }
    uint64_t ticket = revision;
    pthread_mutex_unlock(&mutex);
    return ticket;
}

bool panel_heishamon_http_apply(const panel_hm_http_update_t *updates, size_t count,
                               uint64_t ticket, uint64_t now_ms)
{
    pthread_mutex_lock(&mutex);
    bool applied = false;
    bool cycle_changed = (model.tracking[PANEL_HM_MODE].source == SOURCE_MQTT &&
                          model.tracking[PANEL_HM_MODE].revision > ticket) ||
                         (model.tracking[PANEL_HM_VALVE].source == SOURCE_MQTT &&
                          model.tracking[PANEL_HM_VALVE].revision > ticket);
    if (model.availability_revision <= ticket) {
        for (size_t i = 0; i < count; ++i) {
            unsigned parameter = updates[i].parameter;
            if (parameter >= PANEL_HM_PARAMETER_COUNT || updates[i].length > sizeof(updates[i].payload) ||
                model.tracking[parameter].revision > ticket) continue;
            if (cycle_changed && parameter >= PANEL_HM_HEAT_IN && parameter <= PANEL_HM_EXTRA_COOL_OUT) continue;
            receive_locked(definitions[parameter].topic, updates[i].payload, updates[i].length, now_ms, true);
            applied = true;
        }
    }
    pthread_mutex_unlock(&mutex);
    return applied;
}

void panel_heishamon_http_missing(unsigned parameter, uint64_t ticket, uint64_t now_ms)
{
    pthread_mutex_lock(&mutex);
    if (parameter < PANEL_HM_PARAMETER_COUNT && model.availability_revision <= ticket &&
        model.tracking[parameter].revision <= ticket) {
        model.tracking[parameter].http_attempted = true;
        model.tracking[parameter].http_attempt_ms = now_ms;
    }
    pthread_mutex_unlock(&mutex);
}

static void invalidate(unsigned parameter)
{
    if (parameter < PANEL_HM_FIELD_COUNT) memset(&model.fields[parameter], 0, sizeof(model.fields[parameter]));
    else if (parameter < PANEL_HM_ERROR_PARAMETER) memset(&model.counters[parameter - PANEL_HM_FIELD_COUNT], 0, sizeof(model.counters[0]));
    else { model.error_known = false; model.error_ms = 0; }
    model.tracking[parameter].source = SOURCE_NONE;
    model.tracking[parameter].revision = ++revision;
}

void panel_heishamon_clear_http(void)
{
    pthread_mutex_lock(&mutex);
    model.http_received = model.http_failed = false;
    model.http_ms = 0;
    model.availability_revision = ++revision;
    model.received = false;
    model.last_message_ms = 0;
    for (unsigned i = 0; i < PANEL_HM_PARAMETER_COUNT; ++i) {
        if (model.tracking[i].source == SOURCE_HTTP) invalidate(i);
        model.tracking[i].http_attempted = false;
        if (model.tracking[i].source != SOURCE_NONE) {
            model.received = true;
            if (updated(i) > model.last_message_ms) model.last_message_ms = updated(i);
        }
    }
    pthread_mutex_unlock(&mutex);
}

void panel_heishamon_http_result(bool success, uint64_t now_ms)
{
    pthread_mutex_lock(&mutex);
    model.http_failed = !success;
    if (success) {
        model.http_received = true;
        model.http_ms = now_ms;
    }
    pthread_mutex_unlock(&mutex);
}

static bool fresh(uint64_t now, uint64_t then)
{
    return now >= then && now - then <= stale_ms;
}

void panel_heishamon_snapshot(uint64_t now_ms, panel_hm_snapshot_t *snapshot)
{
    if (!snapshot) return;
    memset(snapshot, 0, sizeof(*snapshot));
    if (pthread_mutex_lock(&mutex) != 0) return;
    snapshot->mqtt_generation = model.mqtt_generation;
    snapshot->mqtt_status = model.mqtt_unavailable ? PANEL_HM_UNAVAILABLE :
        model.mqtt_offline ? PANEL_HM_OFFLINE : !model.mqtt_received ? PANEL_HM_WAITING :
        fresh(now_ms, model.mqtt_ms) ? PANEL_HM_LIVE : PANEL_HM_STALE;
    snapshot->http_status = model.http_failed ? PANEL_HM_UNAVAILABLE :
        !model.http_received ? PANEL_HM_WAITING : fresh(now_ms, model.http_ms) ? PANEL_HM_LIVE : PANEL_HM_STALE;
    bool fresh_http = false;
    for (unsigned i = 0; i < PANEL_HM_PARAMETER_COUNT; ++i)
        if (model.tracking[i].source == SOURCE_HTTP && fresh(now_ms, updated(i))) fresh_http = true;
    snapshot->status = model.unavailable && !fresh_http ? PANEL_HM_UNAVAILABLE : model.offline ? PANEL_HM_OFFLINE :
        !model.received ? PANEL_HM_WAITING : !fresh(now_ms, model.last_message_ms) ? PANEL_HM_STALE : PANEL_HM_LIVE;
    snapshot->power_source = model.extra_seen ? PANEL_HM_POWER_EXTRA :
        model.legacy_seen ? PANEL_HM_POWER_LEGACY : PANEL_HM_POWER_UNKNOWN;
    if (snapshot->status != PANEL_HM_LIVE) goto done;
    for (int i = 0; i < PANEL_HM_FIELD_COUNT; ++i) {
        snapshot->fields[i] = model.fields[i];
        snapshot->fields[i].known &= fresh(now_ms, model.fields[i].updated_ms);
    }
    for (int i = 0; i < PANEL_HM_COUNTER_COUNT; ++i) {
        snapshot->counters[i] = model.counters[i];
        snapshot->counters[i].known &= fresh(now_ms, model.counters[i].updated_ms);
    }
    if (model.extra_seen) {
        for (int i = PANEL_HM_HEAT_IN; i <= PANEL_HM_COOL_OUT; ++i) snapshot->fields[i].known = false;
    }
    snapshot->error_known = model.error_known && fresh(now_ms, model.error_ms);
    if (snapshot->error_known) memcpy(snapshot->error, model.error, sizeof(snapshot->error));
    panel_hm_reading_t *fields = snapshot->fields;
    if (fields[PANEL_HM_FLOW_TEMP].known && fields[PANEL_HM_RETURN_TEMP].known) {
        snapshot->delta_t = fields[PANEL_HM_FLOW_TEMP];
        snapshot->delta_t.value -= fields[PANEL_HM_RETURN_TEMP].value;
    }
    if (fields[PANEL_HM_HEATING_MODE].known && fields[PANEL_HM_HEATING_MODE].value == 0 &&
        fields[PANEL_HM_ZONE_REQUEST].known && fields[PANEL_HM_ZONE_REQUEST].value >= -5 &&
        fields[PANEL_HM_ZONE_REQUEST].value <= 5) snapshot->curve_correction = fields[PANEL_HM_ZONE_REQUEST];
    if (!fields[PANEL_HM_VALVE].known || !fields[PANEL_HM_MODE].known) goto done;
    int mode = (int)fields[PANEL_HM_MODE].value;
    if (mode == 3 && fields[PANEL_HM_VALVE].value == 0) goto done;
    bool cooling = mode == 1 || mode == 5 || mode == 7 || mode == 8;
    int input = fields[PANEL_HM_VALVE].value == 1 ? PANEL_HM_DHW_IN : cooling ? PANEL_HM_COOL_IN : PANEL_HM_HEAT_IN;
    if (model.extra_seen) input += PANEL_HM_EXTRA_HEAT_IN - PANEL_HM_HEAT_IN;
    if (model.power_epoch_known) {
        // HeishaMon publishes on change: an unchanged power value can be older
        // than its counterpart. Keep it until expiry, but never carry it across
        // a real mode/valve change. Allow two seconds for one decoded data burst.
        for (int i = input; i <= input + 1; ++i) {
            if (model.power_epoch_ms > fields[i].updated_ms && model.power_epoch_ms - fields[i].updated_ms > 2000)
                fields[i].known = false;
        }
    }
    snapshot->electrical_power = fields[input];
    snapshot->thermal_power = fields[input + 1];
    if (!fields[input].known || !fields[input + 1].known || fields[input].value <= 0 ||
        !fields[PANEL_HM_COMPRESSOR].known || fields[PANEL_HM_COMPRESSOR].value <= 0 ||
        !fields[PANEL_HM_POWER_STATE].known || fields[PANEL_HM_POWER_STATE].value == 0 ||
        !fields[PANEL_HM_DEFROST].known || fields[PANEL_HM_DEFROST].value != 0) goto done;
    snapshot->cop = fields[input + 1].value / fields[input].value;
    snapshot->cop_known = isfinite(snapshot->cop) && snapshot->cop > 0 && snapshot->cop <= 20;
done:
    pthread_mutex_unlock(&mutex);
}

void panel_heishamon_transport_lost(void)
{
    if (pthread_mutex_lock(&mutex) != 0) return;
    powerful_edit = 0;
    tank_goal.published_this_session = false;
    /* Keep the unsent room preference across failed reconnect attempts.
     * Changing the selected topic still cancels it. */
    prevention.synced = false;
    shared_target_received = false;
    room_model.temperature.known = false;
    for (size_t i = 0; i < room_model.count; ++i) room_model.sensors[i].temperature.known = false;
    for (size_t i = 0; i < target_model.count; ++i) target_model.sensors[i].temperature.known = false;
    model.unavailable = true;
    model.mqtt_unavailable = true;
    model.availability_revision = ++revision;
    model.mqtt_generation = model.availability_revision;
    for (unsigned i = 0; i < PANEL_HM_PARAMETER_COUNT; ++i)
        if (model.tracking[i].source == SOURCE_MQTT) invalidate(i);
    pthread_mutex_unlock(&mutex);
}

uint64_t panel_heishamon_mqtt_revision(panel_hm_field_t field, int expected, bool *matches)
{
    *matches = false;
    if ((unsigned)field >= PANEL_HM_FIELD_COUNT) return 0;
    pthread_mutex_lock(&mutex);
    uint64_t result = model.tracking[field].source == SOURCE_MQTT ? model.tracking[field].revision : 0;
    *matches = model.fields[field].known && model.fields[field].value == expected;
    pthread_mutex_unlock(&mutex);
    return result;
}

bool panel_heishamon_command_topic(const char *command, char *topic, size_t capacity)
{
    if (!command || !*command || !topic || !capacity || strchr(command, '/') ||
        strchr(command, '+') || strchr(command, '#')) return false;
    pthread_mutex_lock(&mutex);
    int length = snprintf(topic, capacity, "%s/commands/%s", prefix, command);
    pthread_mutex_unlock(&mutex);
    return length > 0 && (size_t)length < capacity;
}

bool panel_heishamon_prefix(char *output, size_t capacity)
{
    if (!output || !capacity) return false;
    pthread_mutex_lock(&mutex);
    bool fits = strlen(prefix) < capacity;
    if (fits) strcpy(output, prefix);
    pthread_mutex_unlock(&mutex);
    return fits;
}
