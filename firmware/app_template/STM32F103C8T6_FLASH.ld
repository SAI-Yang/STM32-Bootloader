/**
 * @file    STM32F103C8T6_FLASH.ld
 * @brief   STM32F103C8T6 链接脚本 — APP 用
 * @note    Flash 起始地址改为 0x08008000 (Bootloader 后的第一个 Slot)
 *          Flash 大小仍为 64KB，但实际可用为 32KB (App Slot A)
 *
 * 使用方式（Keil）：
 *   在 Options for Target → Linker → Scatter File 选择本文件
 *   或在 「Linker」 选项卡中直接指定 --scatter 路径
 *
 * 使用方式（GCC / CubeIDE）：
 *   在链接器设置中指向本 .ld 文件
 *
 * 确保同时在编译选项中添加:
 *   C/C++ → Preprocessor → Define: VECT_TAB_OFFSET=0x8000
 *
 * 或在 system_stm32f1xx.c 中手动设置:
 *   #define VECT_TAB_OFFSET  0x8000
 */

/* 入口点 */
ENTRY(Reset_Handler)

/* 内存布局 */
_Min_Heap_Size = 0x200;    /* 最小堆大小 */
_Min_Stack_Size = 0x400;   /* 最小栈大小 */

MEMORY
{
    /* Bootloader 占用 0x08000000 - 0x08007FFF */
    /* APP 从 0x08008000 开始，32KB */
    FLASH (rx)    : ORIGIN = 0x08008000, LENGTH = 32K

    /* SRAM 从 0x20000000 开始，20KB */
    RAM (xrw)     : ORIGIN = 0x20000000, LENGTH = 20K
}

/* 段定义 */
SECTIONS
{
    /* 中断向量表 — 必须在最前面 */
    .isr_vector :
    {
        . = ALIGN(4);
        KEEP(*(.isr_vector))        /* 中断向量表 */
        . = ALIGN(4);
    } > FLASH

    /* 程序代码 */
    .text :
    {
        . = ALIGN(4);
        *(.text)                    /* .text 段 */
        *(.text*)                   /* .text* 段 */
        *(.glue_7)                  /* glue arm to thumb code */
        *(.glue_7t)                 /* glue thumb to arm code */
        *(.eh_frame)
        *(.rodata)                  /* 只读数据 */
        *(.rodata*)
        *(.RamFunc)                 /* RAM 中执行的函数 */
        *(.RamFunc*)

        KEEP(*(.init))
        KEEP(*(.fini))

        . = ALIGN(4);
        _etext = .;                 /* 代码段结束地址 */
    } > FLASH

    /* ARM 异常处理（ unwind tables ） */
    .ARM.extab : {
        *(.ARM.extab* .gnu.linkonce.armextab.*)
    } > FLASH

    .ARM : {
        __exidx_start = .;
        *(.ARM.exidx*)
        __exidx_end = .;
    } > FLASH

    /* 初始化的数据 */
    .preinit_array :
    {
        PROVIDE_HIDDEN (__preinit_array_start = .);
        KEEP (*(.preinit_array*))
        PROVIDE_HIDDEN (__preinit_array_end = .);
    } > FLASH

    .init_array :
    {
        PROVIDE_HIDDEN (__init_array_start = .);
        KEEP (*(SORT(.init_array.*)))
        KEEP (*(.init_array*))
        PROVIDE_HIDDEN (__init_array_end = .);
    } > FLASH

    .fini_array :
    {
        PROVIDE_HIDDEN (__fini_array_start = .);
        KEEP (*(SORT(.fini_array.*)))
        KEEP (*(.fini_array*))
        PROVIDE_HIDDEN (__fini_array_end = .);
    } > FLASH

    /* 初始化的全局变量（运行时从 Flash 复制到 SRAM） */
    _sidata = LOADADDR(.data);
    .data :
    {
        . = ALIGN(4);
        _sdata = .;                 /* SRAM 中 data 段起始 */
        *(.data)
        *(.data*)
        . = ALIGN(4);
        _edata = .;                 /* SRAM 中 data 段结束 */
    } > RAM AT > FLASH

    /* 未初始化的全局变量（BSS，启动时清零） */
    . = ALIGN(4);
    .bss :
    {
        _sbss = .;                  /* BSS 起始 */
        __bss_start__ = _sbss;
        *(.bss)
        *(.bss*)
        *(COMMON)
        . = ALIGN(4);
        _ebss = .;                  /* BSS 结束 */
        __bss_end__ = _ebss;
    } > RAM

    /* 堆 */
    ._user_heap_stack :
    {
        . = ALIGN(8);
        PROVIDE ( end = . );
        PROVIDE ( _end = . );
        . = . + _Min_Heap_Size;
        . = . + _Min_Stack_Size;
        . = ALIGN(8);
    } > RAM

    /* 移除不必要的段 */
    /DISCARD/ :
    {
        libc.a ( * )
        libm.a ( * )
        libgcc.a ( * )
    }

    .ARM.attributes 0 : { *(.ARM.attributes) }
}
