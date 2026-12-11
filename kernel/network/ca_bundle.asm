section .rodata
global ph_cacert_pem_start
global ph_cacert_pem_end
ph_cacert_pem_start:
    incbin "assets/cacert.pem"
    db 0
ph_cacert_pem_end:
