#pragma once
/* How a new design reaches the running program, and where it is kept. This example reads it from the USB serial cable:
 * in a product, put your own way here (a web page, an app, MQTT). The designs these return last until the next call. */

#include <stdbool.h>

void receive_start(void);
const char *design_received(void);       /* a design that has just arrived, or NULL */
const char *design_kept(void);           /* the one kept in flash, or NULL */
bool design_keep(const char *design);    /* keep this one over a restart, NULL forgets it; false: that failed */
