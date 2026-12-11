OUTPUT_FORMAT(elf64-x86-64)
OUTPUT_ARCH(i386:x86-64)

ENTRY(_start)

SECTIONS
{
    . = 0x04000000;

    __kernel_start = .;

    .text ALIGN(16) :
    {
        KEEP(*(.text.entry))
        *(.text*)
    }

    .rodata ALIGN(16) :
    {
        *(.rodata*)
    }

    .data ALIGN(16) :
    {
        *(.data*)
    }

    .tdata ALIGN(16) :
    {
        __tls_template = .;
        *(.tdata*)
    }
    .tbss ALIGN(16) :
    {
        *(.tbss*)
    }
    __tls_filesz = SIZEOF(.tdata);
    __tls_memsz = ADDR(.tbss) + SIZEOF(.tbss) - ADDR(.tdata);
    ASSERT(__tls_memsz <= 4080, "Kernel TLS exceeds static block")

    .bss ALIGN(4096) :
    {
        __bss_start = .;

        *(.bss*)
        *(COMMON)

        __bss_end = .;
    }

    __kernel_end = .;

    ASSERT(
        __kernel_end <= 0x06000000,
        "Kernel exceeds reserved 32 MiB region"
    )

    /DISCARD/ :
    {
        *(.eh_frame*)
        *(.comment*)
        *(.note*)
        *(.llvm_addrsig*)
    }
}
