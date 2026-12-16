#!/usr/bin/env python3
"""Independent tank hysteresis and explicit function switches; no real pump writes."""
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

ROOT = Path(__file__).resolve().parents[1]
HARNESS = r'''
#define _POSIX_C_SOURCE 200809L
#include "panel_control.h"
#include "panel_room.h"
#include "panel_heishamon.h"
#include "panel_mqtt_broker.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
extern bool panel_master_test_allowed;
extern uint64_t panel_master_test_generation;
static uint64_t now_ms = 100;
static struct { char command[64]; int value; } sent[64];
static int sends, publications, confirmed;
int heisha_test_clock(clockid_t clock, struct timespec *time) {
    (void)clock; time->tv_sec = now_ms / 1000; time->tv_nsec = now_ms % 1000 * 1000000; return 0;
}
bool panel_mqtt_broker_publish_command(const char *topic, const char *payload, uint64_t deadline, uint64_t session) {
    (void)session; assert(deadline > now_ms && sends < 64);
    const char *command = strrchr(topic, '/'); assert(command);
    snprintf(sent[sends].command, sizeof(sent[sends].command), "%s", command + 1);
    sent[sends++].value = atoi(payload); return true;
}
bool panel_mqtt_broker_publish_owned_command(const char *topic, const char *payload, uint64_t deadline, uint64_t session) {
    assert(panel_master_test_allowed); return panel_mqtt_broker_publish_command(topic, payload, deadline, session);
}
bool panel_mqtt_broker_publish_tank_function_command(const char *topic, const char *payload, uint64_t deadline, uint64_t session) {
    return panel_mqtt_broker_publish_command(topic, payload, deadline, session);
}
static int target_attempts, last_target;
bool panel_mqtt_broker_publish_target(const char *topic, int tenths) {
    assert(!strcmp(topic, "sensors/room/target_temperature"));
    last_target = tenths;
    return ++target_attempts > 1;
}
bool panel_mqtt_broker_publish_prevention(bool enabled) { (void)enabled; return true; }
bool panel_mqtt_broker_publish_tank_goal(int value) { assert(value >= 40 && value <= 75); ++publications; return true; }
static void feedback(const char *name, const char *value) {
    char topic[128]; snprintf(topic, sizeof(topic), "pump/main/%s", name);
    assert(panel_heishamon_receive(topic, value, strlen(value), now_ms));
}
static void tick(void) { panel_control_broker_tick(); }
static void expect(int index, const char *name, int value) {
    if (!(index < sends && !strcmp(sent[index].command, name) && sent[index].value == value)) {
        fprintf(stderr, "Expected %d %s=%d, sends=%d\n", index, name, value, sends);
        for (int i=0; i<sends; ++i) fprintf(stderr, "%d %s=%d\n", i,sent[i].command,sent[i].value);
        abort();
    }
}
static void confirm(void) {
    assert(sends > confirmed); const char *command = sent[confirmed].command;
    const char *field = !strcmp(command, "SetZ1HeatRequestTemperature") ? "Z1_Heat_Request_Temp" :
        !strcmp(command, "SetPowerfulMode") ? "Powerful_Mode_Time" :
        !strcmp(command, "SetDHWTemp") ? "DHW_Target_Temp" :
        !strcmp(command, "SetHeatpump") ? "Heatpump_State" : !strcmp(command,"SetQuietMode") ? "Quiet_Mode_Level" : "Operating_Mode_State";
    char value[8]; snprintf(value,sizeof(value),"%d",sent[confirmed++].value);
    ++now_ms; feedback(field,value); tick();
}
static panel_cv_command_snapshot_t state(void) {
    panel_cv_command_snapshot_t snapshot; panel_control_snapshot(&snapshot); return snapshot;
}
static void drain_function(void) {
    for (int i=0; i<10 && state().cv_busy; ++i) { if (sends>confirmed) confirm(); else tick(); }
    assert(!state().cv_busy);
}
static void function_case(const char *name) {
    bool tank = strstr(name,"tank") != NULL, on = strstr(name,"_on_") != NULL || !strcmp(name + strlen(name) - 3,"_on");
    int initial_mode=4, initial_power=1, mode=3, power=1;
    if (!strcmp(name,"func_cv_on")) { initial_mode=3; mode=4; }
    else if (!strcmp(name,"func_cv_off")) { mode=3; }
    else if (!strcmp(name,"func_cv_on_both_off")) { initial_mode=3; initial_power=0; mode=0; }
    else if (!strcmp(name,"func_cv_off_only")) { initial_mode=0; mode=0; power=0; }
    else if (!strcmp(name,"func_tank_off_cv")) { mode=0; }
    else if (!strcmp(name,"func_tank_on_cv")) { initial_mode=0; mode=4; }
    else if (!strcmp(name,"func_tank_off_only")) { initial_mode=3; mode=3; power=0; }
    else if (!strcmp(name,"func_tank_on_both_off")) { initial_mode=0; initial_power=0; mode=3; }
    else if (!strcmp(name,"func_tank_on_cool")) { initial_mode=1; mode=5; }
    else if (!strcmp(name,"func_tank_off_cool")) { initial_mode=5; mode=1; }
    else if (!strcmp(name,"func_tank_on_auto")) { initial_mode=2; mode=6; }
    else if (!strcmp(name,"func_tank_off_auto")) { initial_mode=8; mode=2; }
    else if (!strcmp(name,"func_follower_tank_off")) { tank=true; on=false; mode=0; panel_master_test_allowed=false; }
    else if (!strcmp(name,"func_follower_cv_on")) { panel_master_test_allowed=false; assert(!panel_control_set_function(false,true)); return; }
    char value[8]; snprintf(value,sizeof(value),"%d",initial_mode); feedback("Operating_Mode_State",value);
    snprintf(value,sizeof(value),"%d",initial_power); feedback("Heatpump_State",value);
    assert(panel_control_set_function(tank,on)); tick(); drain_function();
    panel_hm_snapshot_t model; panel_heishamon_snapshot(now_ms,&model);
    assert(model.fields[PANEL_HM_MODE].value == mode && model.fields[PANEL_HM_POWER_STATE].value == power);
    for(int i=0;i<sends;++i) assert(strcmp(sent[i].command,"SetDHWTemp"));
}
static void room_reading(const char *text) {
    assert(panel_heishamon_receive("sensors/room/temperature", text, strlen(text), now_ms));
}
static time_t clock_utc = 1735689600; // 2025-01-01 00:00 UTC
time_t test_utc(time_t *out) { if (out) *out = clock_utc; return clock_utc; }
static panel_flow_min_t minimum(void) {
    panel_room_control_input_t room;
    panel_room_control_input(&room);
    return room.flow_min;
}
static void flow_case(const char *name) {
    const uint64_t hour = 3600000;
    const char *shift = "SetZ1HeatRequestTemperature";
    feedback("Z1_Heat_Curve_Target_High_Temp","52");
    feedback("Z1_Heat_Curve_Target_Low_Temp","25");
    feedback("Z1_Heat_Curve_Outside_High_Temp","15");
    feedback("Z1_Heat_Curve_Outside_Low_Temp","-10");
    feedback("Outside_Temp","10");
    feedback("Z1_Water_Target_Temp","30.4");
    feedback("Main_Target_Temp","44");
    feedback("Main_Outlet_Temp","31.4");
    tick(); assert(!sends);
    if (!strcmp(name,"curve_flow_bounds")) {
        panel_hm_snapshot_t view; double water;
        panel_heishamon_snapshot(now_ms,&view);
        assert(panel_curve_water(&view,&water) && fabs(water - 30.4) < 1e-6);
        feedback("Outside_Temp","-20"); panel_heishamon_snapshot(now_ms,&view);
        assert(panel_curve_water(&view,&water) && water == 52);
        feedback("Outside_Temp","18"); panel_heishamon_snapshot(now_ms,&view);
        assert(panel_curve_water(&view,&water) && water == 25);
        feedback("Z1_Heat_Curve_Outside_High_Temp","-10"); panel_heishamon_snapshot(now_ms,&view);
        assert(!panel_curve_water(&view,&water));
        feedback("Compressor_Freq","0"); tick(); assert(!sends && !minimum().tenths);
        return;
    }
    if (!strcmp(name,"curve_flow_target_drop")) {
        // The target drops at shutdown. The outlet never exceeded the heating target.
        feedback("Main_Outlet_Temp","30.4"); tick();
        feedback("Z1_Water_Target_Temp","29.4"); feedback("Compressor_Freq","0"); tick();
        assert(!sends && !minimum().tenths);
        return;
    }
    if (!strcmp(name,"curve_flow_unreachable")) {
        // +5 K is still below the floor. Three hours here cannot justify a lower floor.
        panel_flow_min_restore((panel_flow_min_t){310,0});
        feedback("Outside_Temp","15"); room_reading("20.0"); tick();
        expect(0,shift,5); confirm(); feedback("Z1_Water_Target_Temp","30"); tick();
        now_ms+=3*hour; tick(); assert(minimum().tenths==310 && sends==1);
        return;
    }
    if (!strcmp(name,"curve_flow_guards")) {
        feedback("Main_Outlet_Temp","31.39");
        feedback("Compressor_Freq","0"); tick(); assert(!sends && !minimum().tenths);
        feedback("Main_Outlet_Temp","32"); tick(); assert(!sends);
        feedback("Compressor_Freq","35"); tick();
        assert(panel_heishamon_receive_mqtt("pump/main/Compressor_Freq","0",1,now_ms,true));
        tick(); assert(!sends && !minimum().tenths);
        feedback("Compressor_Freq","35"); tick();
        feedback("Defrosting_State","1"); feedback("Defrosting_State","0");
        feedback("Compressor_Freq","0"); tick(); assert(!sends && !minimum().tenths);
        feedback("Compressor_Freq","35"); tick();
        feedback("ThreeWay_Valve_State","1"); feedback("Compressor_Freq","0"); tick();
        feedback("ThreeWay_Valve_State","0"); tick(); assert(!sends && !minimum().tenths);
        feedback("Compressor_Freq","35"); tick(); room_reading("20.0");
        feedback("Compressor_Freq","0"); tick(); assert(!sends && !minimum().tenths);
        feedback("Compressor_Freq","35"); room_reading("19.9"); tick();
        ++panel_master_test_generation; feedback("Compressor_Freq","0"); tick();
        assert(!sends && !minimum().tenths);
        return;
    }
    if (strcmp(name,"curve_flow_night")) clock_utc += 43200;
    feedback("Compressor_Freq","0"); tick(); expect(0,shift,1);
    assert(minimum().tenths==314 && !minimum().lowered_at);
    panel_hm_snapshot_t view; panel_heishamon_snapshot(now_ms,&view);
    assert(panel_control_validate_curve_shift(&view,1));
    if (!strcmp(name,"curve_flow_inflight")) {
        // The floor no longer binds before the original shift arrives.
        feedback("Outside_Temp","0"); tick(); assert(sends==1);
        confirm(); tick(); expect(1,shift,0); confirm(); tick();
        assert(sends==2 && minimum().tenths==314);
        return;
    }
    if (!strcmp(name,"curve_flow_cancel")) {
        room_reading("19.79"); panel_heishamon_snapshot(now_ms,&view);
        assert(!panel_control_validate_curve_shift(&view,1));
        tick(); expect(1,shift,5);
        return;
    }
    if (!strcmp(name,"curve_flow_dispatch")) {
        feedback("Outside_Temp","12"); panel_heishamon_snapshot(now_ms,&view);
        assert(!panel_control_validate_curve_shift(&view,1)); tick(); expect(1,shift,4);
        return;
    }
    confirm(); tick(); assert(sends==1);
    feedback("Compressor_Freq","0"); tick(); assert(sends==1 && minimum().tenths==314);
    if (!strcmp(name,"curve_flow_weather")) {
        feedback("Z1_Heat_Request_Temp","-2"); tick(); expect(1,shift,1); confirm(); tick();
        feedback("Outside_Temp","15"); tick(); expect(2,shift,5); confirm(); tick();
        feedback("Outside_Temp","0"); tick(); expect(3,shift,0); confirm(); tick();
        assert(minimum().tenths==314);
        return;
    }
    feedback("Z1_Water_Target_Temp","31.4");
    feedback("Main_Outlet_Temp","32.4");
    feedback("Compressor_Freq","30"); tick();
    if (!strcmp(name,"curve_flow_night")) {
        feedback("Compressor_Freq","0"); tick(); expect(1,shift,2);
        confirm(); tick(); assert(minimum().tenths==324);
        return;
    }
    // Keep room demand neutral so only the water floor limits all three hours.
    room_reading("20.0"); tick();
    now_ms+=hour/2; tick();
    now_ms+=hour/2; room_reading("20.0"); tick();
    if (!strcmp(name,"curve_flow_reset")) {
        room_reading("19.9"); room_reading("20.0"); tick();
        now_ms+=hour; feedback("Compressor_Freq","0"); feedback("Compressor_Freq","31"); tick();
    }
    now_ms+=(!strcmp(name,"curve_flow_reset") ? 3 : 2)*hour-1; tick();
    assert(sends==1 && minimum().tenths==314);
    ++now_ms; tick(); expect(1,shift,0); confirm(); tick();
    assert(minimum().tenths==304 && minimum().lowered_at==clock_utc);
    feedback("Outside_Temp","11"); tick(); expect(2,shift,2); confirm();
    feedback("Z1_Water_Target_Temp","31"); tick();
    now_ms+=3*hour; clock_utc+=86399; tick(); assert(minimum().tenths==304 && sends==3);
    ++clock_utc; tick(); expect(3,shift,1); assert(minimum().tenths==294);
}
static void curve_case(const char *name) {
    const char *shift = "SetZ1HeatRequestTemperature";
    feedback("Operating_Mode_State", "4");
    feedback("Heating_Mode", "0");
    feedback("Z1_Heat_Request_Temp", "0");
    feedback("Compressor_Freq", "39");
    panel_target_restore_local(200, true);
    assert(panel_room_select("sensors/room/temperature"));
    room_reading("19.9");
    panel_room_set_curve_auto(true);
    tick(); assert(!sends && !panel_control_adjust_curve(1));
    if (!strncmp(name, "curve_flow_", 11)) { flow_case(name); return; }
    if (!strcmp(name,"curve_powerful")) {
        feedback("Powerful_Mode_Time","0");
        panel_target_local(215); tick(); expect(0,"SetPowerfulMode",3); confirm();
        tick(); expect(1,shift,5); confirm();
        room_reading("21.0"); tick(); expect(2,"SetPowerfulMode",0); confirm();
        room_reading("21.4"); tick(); assert(sends==3);
        room_reading("21.5"); tick(); expect(3,shift,4); confirm();
        return;
    }
    if (!strcmp(name,"curve_target_change")) {
        room_reading("19.79"); tick(); expect(0,shift,5);
        panel_target_local(195); tick(); assert(!state().busy);
        feedback("Z1_Heat_Request_Temp","5"); tick(); expect(1,shift,-5);
        return;
    }
    if (!strcmp(name,"curve_timeout_arrival") || !strcmp(name,"curve_burst_arrival")) {
        bool timeout = !strcmp(name,"curve_timeout_arrival");
        room_reading("19.8");
        if (timeout) {
            tick(); expect(0,shift,5);
            now_ms+=16000; tick(); assert(!state().busy);
        }
        // The pump still reports 0. An unexecuted +5 must never turn into +4.
        room_reading("20.0"); tick();
        now_ms+=300000; tick(); assert(sends==(timeout ? 1 : 0));
        room_reading("20.2"); tick(); expect(timeout ? 1 : 0,shift,-5);
        return;
    }
    if (!strcmp(name,"curve_replay_arrival")) {
        room_reading("20.2"); tick(); expect(0,shift,-5);
        assert(panel_heishamon_receive_mqtt("pump/main/Z1_Heat_Request_Temp","-5",2,++now_ms,true));
        room_reading("20"); now_ms+=16000; tick(); tick(); assert(sends==1);
        feedback("Z1_Heat_Request_Temp","-5"); tick(); expect(1,shift,-4);
        return;
    }
    if (!strcmp(name,"curve_takeover_cold")) {
        panel_master_test_allowed=false;
        room_reading("19.9"); tick();
        feedback("Z1_Heat_Request_Temp","-3");
        panel_master_test_allowed=true; ++panel_master_test_generation; tick();
        now_ms+=299999; tick(); assert(!sends);
        ++now_ms; tick(); expect(0,shift,-2); confirm();
        room_reading("19.8"); tick(); expect(1,shift,5);
        return;
    }
    if (!strcmp(name,"curve_unconfirmed")) {
        room_reading("19.8"); tick(); expect(0,shift,5); confirm();
        room_reading("20.0"); tick(); expect(1,shift,4);
        const char *topic = "pump/main/Z1_Heat_Request_Temp";
        assert(panel_heishamon_receive_mqtt(topic,"4",1,++now_ms,true));
        tick(); assert(state().busy);
        now_ms += 16000; tick(); assert(!state().busy);
        now_ms += 300000; tick(); assert(sends==2);
        feedback("Z1_Heat_Request_Temp","4"); tick(); expect(2,shift,3);
        now_ms += 300000; tick(); tick(); assert(sends==3);
        room_reading("20.2"); tick(); expect(3,shift,-5);
        return;
    }
    if (!strcmp(name,"curve_retry_spacing")) {
        room_reading("19.9"); now_ms+=300000; tick(); expect(0,shift,1); confirm();
        now_ms += 290000;
        feedback("Z1_Heat_Request_Temp","0"); tick(); expect(1,shift,1); confirm();
        now_ms += 299998; tick(); assert(sends==2);
        ++now_ms; tick(); expect(2,shift,2);
        return;
    }
    if (!strcmp(name,"curve_takeover")) {
        panel_master_test_allowed=false;
        room_reading("20.1"); tick();
        now_ms+=610000; feedback("Z1_Heat_Request_Temp","-3"); tick(); assert(!sends);
        panel_master_test_allowed=true; ++panel_master_test_generation; tick();
        now_ms+=299999; tick(); assert(!sends);
        ++now_ms; tick(); expect(0,shift,-4); confirm();
        room_reading("20"); feedback("Z1_Heat_Request_Temp","2");
        ++panel_master_test_generation; tick(); assert(sends==1);
        now_ms+=300000; tick(); expect(1,shift,1); confirm();
        room_reading("19.8"); ++panel_master_test_generation; tick(); expect(2,shift,5);
        return;
    }
    if (!strcmp(name,"curve_fluctuations")) {
        room_reading("19.8"); tick(); expect(0,shift,5); confirm();
        room_reading("20"); tick(); expect(1,shift,4); confirm();
        for (int i=0; i<5; ++i) {
            now_ms+=5000; room_reading("19.9"); tick();
            now_ms+=5000; room_reading("20"); tick(); assert(sends==2);
        }
        now_ms+=299999; tick(); assert(sends==2);
        ++now_ms; tick(); expect(2,shift,3); confirm();
        return;
    }
    if (!strcmp(name,"curve_boundary") || !strcmp(name,"curve_boundary_stop")) {
        bool stop = !strcmp(name,"curve_boundary_stop");
        for (int sign = 1; sign >= -1; sign -= 2) {
            int base = sends;
            room_reading(sign > 0 ? "19.8" : "20.2"); tick();
            if (stop || !base) { expect(base,shift,sign*5); confirm(); ++base; }
            room_reading(sign > 0 ? "19.9" : "20.1"); tick(); assert(sends==base);
            room_reading("20"); tick(); expect(base,shift,sign*4); confirm();
            const char *reading = stop ? "20" : sign > 0 ? "20.1" : "19.9";
            for (int step=3; step>=(stop ? 0 : -5); --step) {
                now_ms += 299998; room_reading(reading); tick();
                assert(sends == base + 4 - step);
                ++now_ms; tick(); expect(base + 4 - step,shift,sign * step); confirm();
            }
            int count = sends;
            now_ms += 600000; tick(); assert(sends == count);
        }
        return;
    }
    if (!strcmp(name,"curve_boundary_pause")) {
        room_reading("20.2"); tick(); expect(0,shift,-5); confirm();
        room_reading("20.0"); tick(); expect(1,shift,-4); confirm();
        now_ms += 299998; feedback("Defrosting_State","1"); tick();
        now_ms += 300000; feedback("Defrosting_State","0"); tick();
        now_ms += 299999; tick(); assert(sends==2);
        ++now_ms; tick(); expect(2,shift,-3); confirm();
        return;
    }
    if (!strcmp(name, "curve_stages")) {
        room_reading("19.81"); tick(); assert(!sends);
        room_reading("19.8"); tick(); expect(0,shift,5); confirm();
        room_reading("20.19"); tick(); expect(1,shift,4); confirm();
        room_reading("20.2"); tick(); expect(2,shift,-5); confirm();
        room_reading("19.99"); tick(); expect(3,shift,-4); confirm();
        panel_room_set_cv_margin(4);
        room_reading("20.3"); tick(); expect(4,shift,0); confirm();
        room_reading("20.4"); tick(); expect(5,shift,-5); confirm();
        room_reading("19.6"); tick(); expect(6,shift,5); confirm();
        panel_target_local(192); tick(); expect(7,shift,-5); confirm();
        return;
    }
    if (!strcmp(name,"curve_guards")) {
        room_reading("19.7");
        panel_curve_wait_for_sync(true); tick(); assert(!sends);
        panel_master_test_allowed=false; panel_curve_wait_for_sync(false); tick(); assert(!sends);
        panel_master_test_allowed=true;
        const char *keys[] = {"Defrosting_State","ThreeWay_Valve_State","Heatpump_State","Heating_Mode",
            "Operating_Mode_State","Z1_Sensor_Settings","Error"};
        const char *bad[] = {"1","1","0","1","3","2","H72"};
        const char *ok[] = {"0","0","1","0","4","0","No error"};
        for(unsigned i=0;i<7;++i) {
            feedback(keys[i],bad[i]); tick(); assert(!sends);
            feedback(keys[i],ok[i]);
        }
        room_reading("bad"); tick(); assert(!sends);
        room_reading("19.7"); panel_room_set_curve_auto(false); tick(); assert(!sends);
        assert(panel_control_adjust_curve(-1)); tick(); expect(0,shift,-1); confirm();
        return;
    }
    if (!strcmp(name,"curve_floor_hot")) {
        panel_flow_min_restore((panel_flow_min_t){280,0});
        room_reading("20.21"); tick(); assert(!sends);
        feedback("Z1_Heat_Curve_Target_High_Temp","52");
        feedback("Z1_Heat_Curve_Target_Low_Temp","25");
        feedback("Z1_Heat_Curve_Outside_High_Temp","15");
        feedback("Z1_Heat_Curve_Outside_Low_Temp","-10");
        feedback("Outside_Temp","10"); tick(); expect(0,shift,-2); confirm();
        room_reading("20.1"); feedback("Outside_Temp","0"); tick(); expect(1,shift,-5); confirm();
        return;
    }
    room_reading("19.79"); tick(); expect(0,shift,5);
    if (!strcmp(name,"curve_timeout")) {
        now_ms+=15001; tick(); tick(); assert(!state().busy && sends==1);
        room_reading("19.7"); tick(); assert(sends==1);
        room_reading("20.21"); tick(); expect(1,shift,-5);
    } else if (!strcmp(name,"curve_dispatch")) {
        panel_hm_snapshot_t view; panel_heishamon_snapshot(now_ms,&view);
        assert(panel_control_validate_curve_shift(&view,5));
        room_reading("20.1"); assert(!panel_control_validate_curve_shift(&view,5));
        tick(); assert(!state().busy && sends==1);
    } else if (!strcmp(name,"curve_late_feedback")) {
        room_reading("20.1"); tick(); assert(sends==1 && state().busy);
        confirm(); tick(); expect(1,shift,4); confirm();
    } else abort();
}
int main(int argc, char **argv) {
    assert(argc==2); const char *scenario=argv[1];
    assert(panel_heishamon_configure("pump", !strncmp(scenario,"curve_",6) ? 36000000 : 360000)); panel_tank_goal_restore(55,true);
    feedback("Z1_Sensor_Settings","0");
    feedback("Operating_Mode_State","3"); feedback("DHW_Temp","54"); feedback("DHW_Target_Temp","55");
    feedback("DHW_Heat_Delta","-8"); feedback("Heatpump_State","1"); feedback("Defrosting_State","0");
    feedback("ThreeWay_Valve_State","0"); feedback("Compressor_Freq","0"); tick(); assert(sends==0);
    if (!strncmp(scenario, "target_retry", 12)) {
        const char *topic = "sensors/room/target_temperature";
        assert(panel_target_select(topic));
        panel_master_test_allowed = false;
        panel_target_local(200); tick(); assert(target_attempts == 1 && last_target == 200);
        now_ms += 4999; tick(); assert(target_attempts == 1);
        bool incoming = !strcmp(scenario, "target_retry_incoming");
        bool newer = !strcmp(scenario, "target_retry_newer");
        if (incoming) assert(panel_heishamon_receive(topic, "21", 2, now_ms));
        if (newer) panel_target_local(205);
        ++now_ms; tick(); now_ms += 6000; tick();
        assert(target_attempts == (incoming ? 1 : 2) && last_target == (newer ? 205 : 200));
        return 0;
    }
    if (!strncmp(scenario,"curve_",6)) { curve_case(scenario); return 0; }
    if (!strncmp(scenario,"func_",5)) { function_case(scenario); return 0; }
    if (!strcmp(scenario,"manual_tank_off_no_restart")) {
        assert(panel_control_set_function(true,false)); tick(); drain_function();
        expect(0,"SetHeatpump",0);
        panel_target_local(200);
        assert(panel_room_select("sensors/room/temperature"));
        assert(panel_heishamon_receive("sensors/room/temperature","19",2,now_ms));
        tick(); drain_function(); assert(sends==1); return 0;
    }
    if (!strcmp(scenario,"resume_after_disconnect") || !strcmp(scenario,"resume_after_handover")) {
        feedback("Operating_Mode_State","0"); panel_target_local(200);
        assert(panel_room_select("sensors/room/temperature"));
        assert(panel_heishamon_receive("sensors/room/temperature","21",2,now_ms));
        tick(); assert(!sends);
        if (!strcmp(scenario,"resume_after_disconnect")) panel_heishamon_transport_lost();
        else panel_master_test_generation += 2;
        feedback("Operating_Mode_State","0"); feedback("Heatpump_State","0"); feedback("Defrosting_State","0");
        assert(panel_heishamon_receive("sensors/room/temperature","19",2,now_ms));
        tick(); drain_function(); assert(!sends); return 0;
    }
    if (!strcmp(scenario,"guard_goal")) {
        feedback("Defrosting_State","1"); assert(panel_tank_goal_set(57)); tick();
        feedback("Defrosting_State","bad"); tick();
        feedback("Defrosting_State","0"); feedback("Error","H72"); tick(); assert(sends==0);
        feedback("Error","No error"); tick(); expect(0,"SetDHWTemp",57); return 0;
    }
    if (!strcmp(scenario,"guard_restore")) {
        panel_control_set_tank_control(true); tick(); expect(0,"SetDHWTemp",47); confirm();
        feedback("Defrosting_State","1"); panel_control_set_tank_control(false); tick(); assert(sends==1);
        feedback("Defrosting_State","0"); tick(); expect(1,"SetDHWTemp",55); return 0;
    }
    if (!strcmp(scenario,"offline_goal")) {
        const char *topic = "heisha_panel/pump/tank_target";
        panel_heishamon_transport_lost();
        assert(panel_tank_goal_set(56));
        assert(panel_heishamon_receive_mqtt(topic,"50",2,now_ms,true));
        assert(state().tank_target==56 && publications==0);
        feedback("Heatpump_State","1"); tick(); assert(publications==1);
        assert(panel_heishamon_receive_mqtt(topic,"50",2,now_ms,true));
        assert(state().tank_target==56);
        assert(panel_heishamon_receive(topic,"57",2,now_ms));
        tick(); assert(state().tank_target==57 && publications==1);
        panel_heishamon_transport_lost();
        assert(panel_heishamon_receive_mqtt(topic,"58",2,now_ms,true));
        assert(state().tank_target==58); return 0;
    }
    if (!strcmp(scenario,"dispatch_manual")) {
        assert(panel_control_set_function(false, true)); tick(); expect(0,"SetOperationMode",4);
        panel_hm_snapshot_t view; panel_heishamon_snapshot(now_ms,&view);
        assert(panel_control_validate_cv_switch(&view));
        return 0;
    }
    if (!strcmp(scenario,"auto_cv_without_tank")) {
        feedback("Operating_Mode_State","0"); panel_target_local(200);
        assert(panel_room_select("sensors/room/temperature"));
        room_reading("21"); tick(); room_reading("19"); tick(); assert(!sends); return 0;
    }
    if (!strcmp(scenario,"manual_cv_pause")) {
        feedback("Operating_Mode_State","4"); panel_target_local(200);
        assert(panel_room_select("sensors/room/temperature"));
        assert(panel_heishamon_receive("sensors/room/temperature","19",2,now_ms)); tick();
        assert(panel_control_set_function(false,false)); tick(); expect(0,"SetOperationMode",3); drain_function();
        tick(); assert(sends==1);
        assert(panel_control_set_function(false,true)); tick(); expect(1,"SetOperationMode",4); drain_function(); return 0;
    }
    panel_control_set_tank_control(true);
    if (!strcmp(scenario,"startup_still_heating")) {
        feedback("DHW_Temp","55"); feedback("Compressor_Freq","bad"); tick();
        assert(sends==0);
        feedback("ThreeWay_Valve_State","1"); feedback("Compressor_Freq","42"); tick();
        assert(sends==0 && state().tank_heating);
        feedback("Compressor_Freq","0"); tick(); expect(0,"SetDHWTemp",47); return 0;
    }
    if (!strcmp(scenario,"missing_delta_cv")) {
        feedback("DHW_Heat_Delta","bad"); assert(panel_control_set_function(false,true)); tick();
        expect(0,"SetOperationMode",4); drain_function(); assert(sends==1); return 0;
    }
    if (!strcmp(scenario,"external_off") || !strcmp(scenario,"external_power_off")) {
        tick(); expect(0,"SetDHWTemp",47);
        feedback(!strcmp(scenario,"external_off") ? "Operating_Mode_State" : "Heatpump_State","0"); tick();
        assert(panel_tank_goal_set(56)); now_ms+=500; tick(); assert(sends==1 && state().tank_target==56); return 0;
    }
    if (!strcmp(scenario,"follower")) {
        panel_master_test_allowed=false; tick(); assert(sends==0);
        assert(panel_tank_goal_set(56)); tick(); assert(publications==1 && sends==0);
        assert(panel_heishamon_receive("heisha_panel/pump/tank_target","57",2,now_ms)); tick();
        assert(state().tank_target==57 && publications==1 && sends==0); return 0;
    }
    if (!strcmp(scenario,"minimum")) {
        assert(panel_tank_goal_set(40)); tick(); expect(0,"SetDHWTemp",40); return 0;
    }
    if (!strcmp(scenario,"cv_independent")) {
        tick(); expect(0,"SetDHWTemp",47); confirm();
        assert(panel_control_set_function(false,true)); tick(); expect(1,"SetOperationMode",4); drain_function();
        assert(panel_control_set_function(false,false)); tick(); expect(2,"SetOperationMode",3); drain_function();
        assert(sends==3); return 0;
    }
    if (!strcmp(scenario,"cv_preempts_pending")) {
        tick(); expect(0,"SetDHWTemp",47);
        assert(panel_control_set_function(false,true)); tick(); expect(1,"SetOperationMode",4); return 0;
    }
    if (!strcmp(scenario,"rapid_goals")) {
        feedback("DHW_Temp","47"); feedback("DHW_Target_Temp","46"); tick(); expect(0,"SetDHWTemp",55);
        assert(panel_tank_goal_set(56)); tick(); assert(panel_tank_goal_set(57)); tick(); assert(sends==1);
        now_ms+=399; tick(); assert(sends==1); now_ms++; tick(); expect(1,"SetDHWTemp",57); return 0;
    }
    tick(); expect(0,"SetDHWTemp",47);
    if (!strcmp(scenario,"timeout")) { now_ms+=15001; tick(); tick(); assert(sends==1); return 0; }
    if (!strcmp(scenario,"handover")) { panel_master_test_allowed=false; panel_master_test_generation+=2; tick(); assert(sends==1); return 0; }
    if (!strcmp(scenario,"offline")) { panel_heishamon_transport_lost(); tick(); assert(sends==1); return 0; }
    confirm(); tick(); assert(sends==1);
    if (!strcmp(scenario, "reconnect_running") || !strcmp(scenario, "reconnect_paused")) {
        bool paused = !strcmp(scenario, "reconnect_paused");
        if (paused) {
            feedback("DHW_Temp", "47"); tick(); expect(1, "SetDHWTemp", 55); confirm();
        }
        panel_control_broker_stopped();
        panel_heishamon_transport_lost();
        feedback("Operating_Mode_State", "3"); feedback("Heatpump_State", "1");
        feedback("Defrosting_State", "0"); feedback("DHW_Temp", "54");
        feedback("DHW_Target_Temp", "55"); feedback("DHW_Heat_Delta", "-8");
        int before = sends;
        tick(); assert(sends == before);
        feedback("ThreeWay_Valve_State", "1"); tick(); assert(sends == before);
        feedback("Compressor_Freq", paused ? "0" : "42"); tick();
        assert(state().tank_heating && sends == before);
        if (!paused) {
            feedback("DHW_Temp", "55"); tick(); assert(state().tank_heating && sends == before);
            feedback("Compressor_Freq", "0");
        }
        feedback("DHW_Temp", "55"); tick();
        expect(before, "SetDHWTemp", 47); return 0;
    }
    if (!strcmp(scenario,"idle")) { feedback("DHW_Temp","52"); tick(); assert(sends==1); return 0; }
    if (!strcmp(scenario,"disable")) { panel_control_set_tank_control(false); tick(); expect(1,"SetDHWTemp",55); return 0; }
    feedback("DHW_Temp","47"); tick(); expect(1,"SetDHWTemp",55); confirm();
    feedback("DHW_Temp","50"); tick(); assert(state().tank_heating && sends==2);
    if (!strcmp(scenario,"stop_at_goal") || !strcmp(scenario,"switch_to_cv") ||
        !strcmp(scenario,"dip_before_stop") || !strcmp(scenario,"unknown_activity") ||
        !strcmp(scenario,"defrost_at_goal") || !strcmp(scenario,"stale_activity")) {
        feedback("ThreeWay_Valve_State","1"); feedback("Compressor_Freq","38"); tick();
        feedback("DHW_Temp","55"); tick();
        assert(state().tank_heating && sends==2);
        if (!strcmp(scenario,"switch_to_cv")) {
            feedback("Operating_Mode_State","4"); tick();
            assert(state().tank_heating && sends==2);
            feedback("ThreeWay_Valve_State","0");
        } else if (!strcmp(scenario,"dip_before_stop")) {
            feedback("DHW_Temp","54.5"); feedback("Compressor_Freq","0"); tick();
            assert(state().tank_heating && sends==2);
            feedback("DHW_Temp","55");
        } else if (!strcmp(scenario,"unknown_activity")) {
            feedback("Compressor_Freq","bad"); tick(); assert(state().tank_heating && sends==2);
            feedback("ThreeWay_Valve_State","bad"); feedback("Compressor_Freq","0"); tick();
            assert(state().tank_heating && sends==2);
            feedback("ThreeWay_Valve_State","1");
        } else if (!strcmp(scenario,"stale_activity")) {
            now_ms+=360001;
            feedback("Operating_Mode_State","3"); feedback("Heatpump_State","1");
            feedback("DHW_Temp","56"); feedback("DHW_Target_Temp","55");
            feedback("DHW_Heat_Delta","-8"); feedback("Defrosting_State","0");
            feedback("Compressor_Freq","0"); tick(); assert(state().tank_heating && sends==2);
            feedback("ThreeWay_Valve_State","1");
        } else if (!strcmp(scenario,"defrost_at_goal")) {
            feedback("Defrosting_State","1"); feedback("Compressor_Freq","0"); tick();
            assert(state().tank_heating && sends==2);
            feedback("Defrosting_State","0");
        } else {
            feedback("DHW_Temp","56"); tick(); assert(state().tank_heating && sends==2);
            feedback("Compressor_Freq","0");
        }
        tick(); assert(!state().tank_heating); expect(2,"SetDHWTemp",47);
        confirm(); tick(); assert(sends==3); return 0;
    }
    if (!strcmp(scenario,"peak_while_busy")) {
        feedback("Quiet_Mode_Level","0"); assert(panel_control_request(PANEL_CV_QUIET,1)); tick(); expect(2,"SetQuietMode",1);
        feedback("DHW_Temp","55"); tick(); assert(!state().tank_heating);
        feedback("DHW_Temp","54"); tick(); confirm(); tick(); expect(3,"SetDHWTemp",47); return 0;
    }
    if (!strcmp(scenario,"cycle_ui_follows")) {
        assert(panel_tank_goal_set(56)); tick(); expect(2,"SetDHWTemp",56); confirm();
        assert(panel_tank_goal_set(55)); tick(); expect(3,"SetDHWTemp",55); confirm();
        feedback("DHW_Temp","55"); tick(); expect(4,"SetDHWTemp",47); confirm();
        feedback("DHW_Temp","54"); tick(); assert(!state().tank_heating && sends==5); return 0;
    }
    if (!strcmp(scenario,"follower_observes_peak")) {
        panel_master_test_allowed=false; tick(); feedback("DHW_Temp","55"); tick();
        feedback("DHW_Temp","54"); tick(); assert(!state().tank_heating);
        panel_master_test_allowed=true; panel_master_test_generation+=2; tick(); expect(2,"SetDHWTemp",47); return 0;
    }
    abort();
}
'''
SCENARIOS = ("dispatch_manual", "reconnect_running", "reconnect_paused",
             "target_retry", "target_retry_newer", "target_retry_incoming",
             "curve_timeout_arrival", "curve_burst_arrival", "curve_replay_arrival", "curve_takeover_cold",
             "curve_unconfirmed", "curve_retry_spacing", "curve_takeover", "curve_fluctuations",
             "curve_boundary", "curve_boundary_stop", "curve_boundary_pause",
             "curve_late_feedback", "curve_stages", "curve_powerful", "curve_target_change", "curve_timeout", "curve_floor_hot",
             "curve_flow_night", "curve_flow_day", "curve_flow_reset", "curve_flow_bounds",
             "curve_flow_inflight", "curve_flow_unreachable", "curve_flow_target_drop", "curve_flow_cancel",
             "curve_flow_weather", "curve_flow_guards", "curve_flow_dispatch",
             "curve_dispatch", "curve_guards", "manual_tank_off_no_restart", "resume_after_disconnect", "resume_after_handover",
             "startup_still_heating", "stop_at_goal", "switch_to_cv", "dip_before_stop",
             "unknown_activity", "defrost_at_goal", "stale_activity",
             "guard_goal", "guard_restore", "offline_goal",
             "idle", "cycle_ui_follows", "peak_while_busy", "follower_observes_peak", "cv_independent", "cv_preempts_pending",
             "missing_delta_cv", "external_off", "external_power_off", "follower", "minimum", "rapid_goals", "timeout", "handover", "offline", "disable",
             "func_cv_on", "func_cv_off", "func_cv_on_both_off", "func_cv_off_only", "func_tank_off_cv", "func_tank_on_cv",
             "func_tank_off_only", "func_tank_on_both_off", "func_tank_on_cool", "func_tank_off_cool", "func_tank_on_auto", "func_tank_off_auto",
             "func_follower_tank_off", "func_follower_cv_on", "auto_cv_without_tank", "manual_cv_pause")
with tempfile.TemporaryDirectory(prefix="heisha-tank-control-") as temporary:
    directory = Path(temporary)
    source = directory / "test.c"
    source.write_text(HARNESS)
    binary = directory / "probe"
    subprocess.run([*shlex.split(os.environ.get("HOST_CC", "cc")), "-std=c11", "-D_POSIX_C_SOURCE=200809L",
                    "-Dclock_gettime=heisha_test_clock", "-Dtime=test_utc", "-Wall", "-Wextra", "-Werror", "-pthread",
                    "-fsanitize=address,undefined", "-I", str(ROOT / "main"), str(source),
                    *(str(ROOT / "main" / name) for name in ("panel_control.c", "panel_heishamon.c")),
                    str(ROOT / "tests/panel_master_stub.c"), "-lm", "-o", str(binary)], check=True)
    for scenario in SCENARIOS:
        subprocess.run([str(binary), scenario], check=True, timeout=5)
    print(f"Tank regulation and manual functions: {len(SCENARIOS)} clock-controlled scenarios passed.")
