        ORG     082A0H

        EXTERN  _main

_start:
        LXI     SP,0FFFFH
        CALL    _main

_exit:
        JMP     _exit
