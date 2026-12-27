; Spans for a card with four planes: 8 pixels a byte, all planes at once, the colour coming from the card's set/reset.
        .286
        .model small
        .data
        public _t_a, _t_b, _t_da, _t_db, _t_h, _t_row, _t_seg, _t_back
_t_a    dd 0                    ; the left and right edge, 16.16, and what they move by a line
_t_b    dd 0
_t_da   dd 0
_t_db   dd 0
_t_h    dw 0                    ; lines
_t_row  dw 0                    ; where the first line starts in the page
_t_seg  dw 0                    ; the page's segment
_t_back dw 0                    ; page 0's segment, for shapes that show it through
        public _m_off, _m_seg, _m_to, _m_n, _m_volume, _m_frac, _m_step, _s_at, _s_busy
_m_off  dw 0
_m_seg  dw 0
_m_to   dw 0
_m_n    dw 0
_m_frac dw 0
_m_step dd 0
_m_volume db 0
_s_busy db 0
_s_at   dw 0
_s_part dw 0
        extrn _ring:byte, _ticks:dword
left    db 0FFh,07Fh,03Fh,01Fh,00Fh,007h,003h,001h
right   db 080h,0C0h,0E0h,0F0h,0F8h,0FCh,0FEh,0FFh
plane   db 0
x1      dw 0
x2      dw 0
        .code

; void fill(void): the lines between the two edges, in the colour set. The bit mask's number (8) is in 3CEh and the mask is FF, before and after.
        public fill_
fill_   proc near
        push bx
        push cx
        push dx
        push si
        push di
        push bp
        push es
        mov es, _t_seg
        mov dx, 3CFh
        mov bp, _t_row
        cld
next:   mov bx, word ptr _t_a+2
        mov cx, word ptr _t_b+2
        mov ax, word ptr _t_da
        add word ptr _t_a, ax
        mov ax, word ptr _t_da+2
        adc word ptr _t_a+2, ax
        mov ax, word ptr _t_db
        add word ptr _t_b, ax
        mov ax, word ptr _t_db+2
        adc word ptr _t_b+2, ax
        or bx, bx
        jns short l1
        xor bx, bx
l1:     cmp cx, 319
        jle short l2
        mov cx, 319
l2:     cmp bx, cx
        jg short done1
        mov di, bx
        shr di, 3
        mov si, cx
        shr si, 3
        sub si, di              ; whole bytes from the first to the last
        add di, bp
        and bx, 7
        and cx, 7
        mov ah, left[bx]
        mov bx, cx
        mov al, right[bx]
        or si, si
        jnz short wide
        and al, ah              ; all in one byte
        out dx, al
        mov ah, es:[di]
        stosb
        mov al, 0FFh
        out dx, al
        jmp short done1
wide:   mov bl, al
        mov cx, si
        cmp ah, 0FFh
        je short full
        mov al, ah
        out dx, al
        mov ah, es:[di]
        stosb
        mov al, 0FFh
        out dx, al
        dec cx
full:   cmp bl, 0FFh
        jne short part
        inc cx
        rep stosb
        jmp short done1
part:   rep stosb
        mov al, bl
        out dx, al
        mov ah, es:[di]
        stosb
        mov al, 0FFh
        out dx, al
done1:  add bp, 40
        dec _t_h
        jz short fin
        jmp next
fin:    pop es
        pop bp
        pop di
        pop si
        pop dx
        pop cx
        pop bx
        ret
fill_   endp

; void see_through(void): the same lines, taken from page 0. Write mode 0 without set/reset for the ends, mode 1 for what is between.
        public see_through_
see_through_ proc near
        push bx
        push cx
        push dx
        push si
        push di
        push bp
        push es
        mov es, _t_seg
s_next: mov bx, word ptr _t_a+2
        mov cx, word ptr _t_b+2
        mov ax, word ptr _t_da
        add word ptr _t_a, ax
        mov ax, word ptr _t_da+2
        adc word ptr _t_a+2, ax
        mov ax, word ptr _t_db
        add word ptr _t_b, ax
        mov ax, word ptr _t_db+2
        adc word ptr _t_b+2, ax
        or bx, bx
        jns short s1
        xor bx, bx
s1:     cmp cx, 319
        jle short s2
        mov cx, 319
s2:     cmp bx, cx
        jle short s3
        jmp s_done
s3:     mov di, bx
        shr di, 3
        mov si, cx
        shr si, 3
        sub si, di
        add di, _t_row
        and bx, 7
        and cx, 7
        mov ah, left[bx]
        mov bx, cx
        mov al, right[bx]
        or si, si
        jnz short s_wide
        and ah, al
        call edge
        jmp short s_done
s_wide: push ax
        call edge               ; the first byte, by ah
        inc di
        mov cx, si
        dec cx
        jcxz s_none
        push cx
        mov dx, 3CEh
        mov ax, 0105h           ; write mode 1: the four planes at once, as they were read
        out dx, ax
        mov si, di
        mov ax, _t_back
        push ds
        mov ds, ax
        cld
        rep movsb
        pop ds
        mov ax, 0005h
        out dx, ax
        pop cx
s_none: pop ax
        mov ah, al
        call edge               ; and the last
s_done: add _t_row, 40
        dec _t_h
        jz short s_end
        jmp s_next
s_end:  pop es
        pop bp
        pop di
        pop si
        pop dx
        pop cx
        pop bx
        ret
see_through_ endp

; the pixels ah of the byte di, one plane after the other. Keeps ax, cx and di.
edge    proc near
        push ax
        push cx
        mov dx, 3CEh
        mov al, 8
        out dx, ax              ; the bit mask
        mov cx, 0100h           ; ch: the plane's bit, cl: its number
e1:     mov dx, 3CEh
        mov al, 4
        mov ah, cl
        out dx, ax
        mov dx, 3C4h
        mov al, 2
        mov ah, ch
        out dx, ax
        mov bx, _t_back
        push ds
        mov ds, bx
        mov bl, [di]
        pop ds
        mov bh, es:[di]
        mov es:[di], bl
        inc cl
        shl ch, 1
        cmp cl, 4
        jb short e1
        mov ax, 0F02h
        out dx, ax
        mov dx, 3CEh
        mov ax, 0FF08h
        out dx, ax
        pop cx
        pop ax
        ret
edge    endp

; void copy_bytes(u16 from_seg, u16 to_seg, u16 from, u16 to, u16 n), registers ax dx bx cx, si: in write mode 1
        public copy_bytes_
copy_bytes_ proc near
        push es
        push di
        push ds
        mov es, dx
        mov di, cx
        mov cx, si
        mov si, bx
        mov ds, ax
        cld
        rep movsb
        pop ds
        pop di
        pop es
        ret
copy_bytes_ endp

; void mix_run(void): one voice into the sums, m_n samples from m_seg:m_off on, a step of 16.16 at a time
        public mix_run_
mix_run_ proc near
        push bx
        push cx
        push dx
        push si
        push di
        push bp
        push ds
        push es
        push ds
        pop es
        mov si, _m_off
        mov di, _m_to
        mov cx, _m_n
        mov bl, _m_volume
        mov dx, _m_frac
        mov bp, word ptr _m_step
        mov ds, _m_seg
        assume ds:nothing, es:DGROUP ; or the address below counts from the wrong start
m1:     mov al, [si]
        imul bl
        add es:[di], ax
        add di, 2
        add dx, bp
        adc si, word ptr es:_m_step+2
        dec cx
        jnz short m1
        push es
        pop ds
        assume ds:DGROUP, es:nothing
        mov _m_off, si
        mov _m_frac, dx
        pop es
        pop ds
        pop bp
        pop di
        pop si
        pop dx
        pop cx
        pop bx
        ret
mix_run_ endp

; The timer when the PC's speaker plays: for every sample a pulse as long as it is loud. It asks for more at the end of each half.
        public speaker_tick_
speaker_tick_ proc far
        push ax
        push bx
        push ds
        mov ax, DGROUP
        mov ds, ax
        mov bx, _s_at
        mov al, _ring[bx]
        out 42h, al
        inc bx
        and bx, 511
        mov _s_at, bx
        add _s_part, 1318       ; 200 a second for the clock
        adc word ptr _ticks, 0
        adc word ptr _ticks+2, 0
        mov al, 20h
        out 20h, al
        test bl, bl
        jnz short t1
        cmp _s_busy, 0
        jne short t1
        mov _s_busy, 1
        sti
        pusha
        push es
        cld
        call more_
        pop es
        popa
        cli
        mov _s_busy, 0
t1:     pop ds
        pop bx
        pop ax
        iret
speaker_tick_ endp
        extrn more_:near
        end
