/*
 * Bring-up diagnostics: fault handlers that record the faulting context in RAM (gDiag, readable with
 * test/probe.js after a hang, RAM survives the debugger attach) and print it on the CLI UART by polling,
 * plus breadcrumbs (gDiag.stage) set by the code under test.
 * The SDK's FreeRTOS fault handlers are empty loops; the vector table is in RAM (.vectors at 0x400000),
 * so Diag_init() simply points the NMI / fault entries at Diag_faultEntry.
 */
#include <stdint.h>
#include <string.h>

#include <kernel/dpl/HwiP.h>
#include <drivers/uart.h>
#include <drivers/uart/v0/cslr_app_uart.h>

#include "ti_drivers_config.h"
#include "ti_drivers_open_close.h"

#include "diag.h"

volatile Diag_Info gDiag;

volatile uint64_t  gDiagFrameDoneUs;
static Diag_Lat    gDiagLat[DIAG_LAT_COUNT];

void Diag_latAdd(Diag_LatId id, uint32_t us)
{
    Diag_Lat *l = &gDiagLat[id];
    uintptr_t key = HwiP_disable();

    if ((l->n == 0U) || (us < l->minUs))
    {
        l->minUs = us;
    }
    if (us > l->maxUs)
    {
        l->maxUs = us;
    }
    l->lastUs = us;
    l->sumUs += us;
    l->n++;
    HwiP_restore(key);
}

void Diag_latReset(void)
{
    uintptr_t key = HwiP_disable();

    memset(gDiagLat, 0, sizeof(gDiagLat));
    HwiP_restore(key);
}

void Diag_latGet(Diag_Lat *out)
{
    uintptr_t key = HwiP_disable();

    memcpy(out, gDiagLat, sizeof(gDiagLat));
    HwiP_restore(key);
}

static CSL_app_uartRegs *gDiagUart;

static void Diag_putc(char c)
{
    uint32_t i;

    if (gDiagUart == NULL)
    {
        return;
    }
    for (i = 0U; ((gDiagUart->SCIFLR & CSL_APP_UART_SCIFLR_TXRDY_MASK) == 0U) && (i < 100000U); i++) { }
    gDiagUart->SCITD = (uint32_t)(uint8_t)c;
}

static void Diag_puts(const char *s)
{
    while (*s != '\0')
    {
        Diag_putc(*s++);
    }
}

static void Diag_puthex(const char *name, uint32_t v)
{
    static const char hex[] = "0123456789abcdef";
    int32_t i;

    Diag_puts(name);
    Diag_puts("=0x");
    for (i = 7; i >= 0; i--)
    {
        Diag_putc(hex[(v >> (4 * i)) & 0xFU]);
    }
    Diag_putc(' ');
}

/* sp = exception stack frame (r0 r1 r2 r3 r12 lr pc xpsr), excLr = EXC_RETURN */
void Diag_faultReport(uint32_t *sp, uint32_t excLr)
{
    uint32_t ipsr;

    __asm volatile ("mrs %0, ipsr" : "=r" (ipsr));
    gDiag.faultIpsr  = ipsr;
    gDiag.faultPc    = sp[6];
    gDiag.faultLr    = sp[5];
    gDiag.faultXpsr  = sp[7];
    gDiag.faultSp    = (uint32_t)sp;
    gDiag.faultExcLr = excLr;
    gDiag.cfsr       = *(volatile uint32_t *)0xE000ED28U;
    gDiag.hfsr       = *(volatile uint32_t *)0xE000ED2CU;
    gDiag.mmfar      = *(volatile uint32_t *)0xE000ED34U;
    gDiag.bfar       = *(volatile uint32_t *)0xE000ED38U;
    gDiag.faultCount++;

    Diag_puts("\r\n*** FAULT ");
    Diag_puthex("ipsr", ipsr);
    Diag_puthex("pc", sp[6]);
    Diag_puthex("lr", sp[5]);
    Diag_puthex("xpsr", sp[7]);
    Diag_puthex("sp", (uint32_t)sp);
    Diag_puthex("cfsr", gDiag.cfsr);
    Diag_puthex("hfsr", gDiag.hfsr);
    Diag_puthex("mmfar", gDiag.mmfar);
    Diag_puthex("bfar", gDiag.bfar);
    Diag_puthex("stage", gDiag.stage);
    Diag_puts("\r\n");
    while (1)
    {
    }
}

__attribute__((naked)) static void Diag_faultEntry(void)
{
    __asm volatile (
        "tst lr, #4         \n"
        "ite eq             \n"
        "mrseq r0, msp      \n"
        "mrsne r0, psp      \n"
        "mov r1, lr         \n"
        "b Diag_faultReport \n");
}

void Diag_init(void)
{
    volatile uint32_t *vtor = (volatile uint32_t *)0xE000ED08U;
    uint32_t          *vec  = (uint32_t *)(*vtor);
    uint32_t           i;

    gDiagUart = ((UART_Config *)gUartHandle[CONFIG_UART0])->object->pSCIRegs;
    for (i = 2U; i <= 6U; i++)                      /* NMI, HardFault, MemManage, BusFault, UsageFault */
    {
        vec[i] = (uint32_t)&Diag_faultEntry;
    }
    *(volatile uint32_t *)0xE000ED24U |= (7U << 16); /* SHCSR: separate MemManage / BusFault / UsageFault */
    gDiag.magic = 0xD1A60001U;
}
