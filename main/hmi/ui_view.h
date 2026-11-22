#pragma once
#include <stdint.h>

#include "machine/machine.h"
#include "status/status_bus.h"
#include "ui/ui_logic.h"

void ui_view_init(void);
void ui_view_render(const ui_model_t *ui, const machine_status_t *machine,
                    const scale_snapshot_t *scale, const io_snapshot_t *io, uint32_t now_ms);
