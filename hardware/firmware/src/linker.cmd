/* make sure below retain is there in your linker command file, it keeps the vector table in the final binary */
--retain="*(.vectors)"
/* Stack used by main() until vTaskStartScheduler(); tasks have their own static stacks */
--stack_size=4096
/* malloc()/pvPortMalloc heap. The drivers and FreeRTOS objects are allocated statically. */
--heap_size=8192

/*
 * Lean memory map for the micro-Doppler (HWA) -> SPI firmware.
 * Compared to the SDK mmwave_demo:
 *   - no .l3 section (the 416 KB HWASS L3 pool for the radar cube / detection matrix is not used)
 *   - stack and heap live in the 32 KB RBL scratch area, which is free after boot
 *   - everything else (code + data + 48 KB ADC frame buffer + 2 x 16 KB HWA staging buffers + SPI packet) is expected to fit in RAM12
 */
SECTIONS
{
    /* This has the M4F entry point and vector table, this MUST be at 0x0 */
    .vectors:{} palign(8) > M4F_VECS
    .bss:    {} palign(8) > M4F_RAM12 | M4F_RAM3     /* uninitialized globals (incl. ADC frame buffer) */
    RUN_START(__BSS_START)
    RUN_END(__BSS_END)
    .text:   {} align(8) >> M4F_RAM12 | M4F_RAM3     /* code */
    .data:   {} align(8) >> M4F_RAM12 | M4F_RAM3     /* initialized globals and statics */
    .rodata: {} align(8) >> M4F_RAM12 | M4F_RAM3     /* constants (model weights) */
    .sysmem: {} palign(8) > M4F_RBL                  /* malloc heap */
    .stack:  {} palign(8) > M4F_RBL                  /* main() stack */
    /* gesture classifier buffers (ring, window, scratch, complex bin): not loaded, zeroed with 32-bit
     * stores by Udop_gestBufInit() (valid ECC before the byte stores of the int8 model input) */
    .gestbuf (NOLOAD): {} palign(8) > M4F_RAM3
    RUN_START(__GESTBUF_START)
    RUN_END(__GESTBUF_END)
}

MEMORY
{
    M4F_VECS  : ORIGIN = 0x00400000 , LENGTH = 0x00000200
    M4F_RAM12 : ORIGIN = 0x00400200 , LENGTH = (0x00058000 - 0x200)
    M4F_RBL   : ORIGIN = 0x00458000 , LENGTH = 0x8000 /* 32KB of RAM2 is used by the RBL during boot */
    M4F_RAM3  : ORIGIN = 0x00460000 , LENGTH = 0x00020000
}
