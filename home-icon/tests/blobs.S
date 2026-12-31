# The console's files, for the test on a PC (the same names, x86-64 or any other)
    .section .rodata
    .macro blob name file
    .balign 16
    .global \name, \name\()_end
\name:
    .incbin "\file"
\name\()_end:
    .endm
    blob icon_loader build/loader_main
    blob seedswap_standin_nso standin/standin.nso
    blob seedswap_sig_nso plugin/seedswap-sig.nso
    .section .note.GNU-stack,"",%progbits
