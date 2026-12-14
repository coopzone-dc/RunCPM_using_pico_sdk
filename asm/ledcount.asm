; LEDCOUNT.COM - binary counter for the RunCPM Pico LED latch
; Assemble as a CP/M .COM program with origin 0100h.
;
; Port 10h bits 0..3 drive GP2..GP5 (1 = on). The delay loop is about
; 1 second at an estimated emulated Z80 speed of 20 MHz; adjust DELAY_OUTER
; if your board's displayed Z80 estimate differs significantly.

        ORG     0100H

START:  XOR     A
        LD      (COUNT),A

COUNT_LOOP:
        LD      A,(COUNT)
        OUT     (10H),A         ; display 0000 through 1111 on GP2..GP5
        CALL    DELAY

        LD      A,(COUNT)
        INC     A
        CP      16
        JR      NZ,STORE_COUNT
        XOR     A               ; wrap from 15 back to 0
STORE_COUNT:
        LD      (COUNT),A
        JR      COUNT_LOOP

; 12 * (65536 * 26 + overhead) ~= 20.4 million T-states.
DELAY:  LD      E,DELAY_OUTER
DELAY_OUTER_LOOP:
        LD      BC,0
DELAY_INNER_LOOP:
        DEC     BC
        LD      A,B
        OR      C
        JR      NZ,DELAY_INNER_LOOP
        DEC     E
        JR      NZ,DELAY_OUTER_LOOP
        RET

DELAY_OUTER EQU 12
COUNT:  DEFB    0
