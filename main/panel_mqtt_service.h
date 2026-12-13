#pragma once

/* Only before worker creation, after any previous worker has joined. */
void panel_mqtt_service_prepare(void);
/* Settings changes are applied on the worker. */
void panel_mqtt_service_run(void);
void panel_mqtt_service_stop(void);
