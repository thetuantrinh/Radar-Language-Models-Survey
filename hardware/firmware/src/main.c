/*
 *  Copyright (C) 2018-2021 Texas Instruments Incorporated
 *
 *  Redistribution and use in source and binary forms, with or without
 *  modification, are permitted provided that the following conditions
 *  are met:
 *
 *    Redistributions of source code must retain the above copyright
 *    notice, this list of conditions and the following disclaimer.
 *
 *    Redistributions in binary form must reproduce the above copyright
 *    notice, this list of conditions and the following disclaimer in the
 *    documentation and/or other materials provided with the
 *    distribution.
 *
 *    Neither the name of Texas Instruments Incorporated nor the names of
 *    its contributors may be used to endorse or promote products derived
 *    from this software without specific prior written permission.
 *
 *  THIS SOFTWARE IS PROVIDED BY THE COPYRIGHT HOLDERS AND CONTRIBUTORS
 *  "AS IS" AND ANY EXPRESS OR IMPLIED WARRANTIES, INCLUDING, BUT NOT
 *  LIMITED TO, THE IMPLIED WARRANTIES OF MERCHANTABILITY AND FITNESS FOR
 *  A PARTICULAR PURPOSE ARE DISCLAIMED. IN NO EVENT SHALL THE COPYRIGHT
 *  OWNER OR CONTRIBUTORS BE LIABLE FOR ANY DIRECT, INDIRECT, INCIDENTAL,
 *  SPECIAL, EXEMPLARY, OR CONSEQUENTIAL DAMAGES (INCLUDING, BUT NOT
 *  LIMITED TO, PROCUREMENT OF SUBSTITUTE GOODS OR SERVICES; LOSS OF USE,
 *  DATA, OR PROFITS; OR BUSINESS INTERRUPTION) HOWEVER CAUSED AND ON ANY
 *  THEORY OF LIABILITY, WHETHER IN CONTRACT, STRICT LIABILITY, OR TORT
 *  (INCLUDING NEGLIGENCE OR OTHERWISE) ARISING IN ANY WAY OUT OF THE USE
 *  OF THIS SOFTWARE, EVEN IF ADVISED OF THE POSSIBILITY OF SUCH DAMAGE.
 */

#include <stdlib.h>
#include <kernel/dpl/DebugP.h>
#include "ti_drivers_config.h"
#include "ti_board_config.h"
#include "FreeRTOS.h"
#include "task.h"

#include "udop.h"

/* Init task that becomes the CLI task (SDK demo: 16 KB main + 16 KB CLI stacks).
 * It runs at CLI priority from the start: the polled UART read spins, so it must
 * sit below the SPI stream task. */
#define MAIN_TASK_PRI  (UDOP_CLI_TASK_PRI)
#define MAIN_TASK_SIZE (8192U / sizeof(configSTACK_DEPTH_TYPE))
StackType_t gMainTaskStack[MAIN_TASK_SIZE] __attribute__((aligned(32)));

StaticTask_t gMainTaskObj;
TaskHandle_t gMainTask;

/* SCB->CCR bit 3 UNALIGN_TRP. After a flash boot it is SET (the debugger's reset leaves it clear), and the
 * Arm CMSIS-NN kernels load int8 data with 32-bit LDRs at any address (arm_s8_to_s16_unordered_with_offset
 * in arm_convolve_s8): with the trap on, the first inference ends in a UsageFault (CFSR UNALIGNED). The M4
 * handles unaligned LDR/STR in hardware, so clear the trap. */
#define SCB_CCR                 (*(volatile uint32_t *)0xE000ED14U)
#define SCB_CCR_UNALIGN_TRP     (1U << 3)

int main(void)
{
    SCB_CCR &= ~SCB_CCR_UNALIGN_TRP;

    /* init SOC specific modules */
    System_init();
    Board_init();

    gMainTask = xTaskCreateStatic(Udop_main, "udop_main", MAIN_TASK_SIZE, NULL, MAIN_TASK_PRI,
                                  gMainTaskStack, &gMainTaskObj);
    configASSERT(gMainTask != NULL);

    vTaskStartScheduler();

    /* Only reached if the scheduler could not start */
    DebugP_assertNoLog(0);

    return 0;
}
