; Spans for pages in the PC's own memory, two pixels a byte, and how such a page gets to a CGA card.
        .286
        .model small
        .data
        extrn _t_a:dword, _t_b:dword, _t_da:dword, _t_db:dword, _t_h:word, _t_row:word, _t_seg:word, _t_back:word
        public _t_colour, _p_new, _p_old, _p_all, _dots
_t_colour db 0, 0               ; twice, for both pixels of a byte
_p_new  dw 0                    ; the page to show, and the one that is on the screen
_p_old  dw 0
_p_all  db 0                    ; 1: every line, as the colours have changed
        even
_dots   db 1024 dup (0)         ; what a byte of the page is on the card: as its left half and its right, on even lines and on odd ones
        .code

; The lines between the two edges. ONE does what the pixels of the mask in al need at es:[di], ALL does cx bytes from there.
spans   macro ONE, ALL
        local next, l1, l2, even1, odd2, bytes, done, fin
        push bx
        push cx
        push dx
        push si
        push di
        push bp
        push es
        mov es, _t_seg
        mov bp, _t_row
        cld
next:   mov bx, word ptr _t_a+2
        mov dx, word ptr _t_b+2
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
l1:     cmp dx, 319
        jle short l2
        mov dx, 319
l2:     cmp bx, dx
        jg short done
        mov di, bx
        shr di, 1
        jnc short even1
        add di, bp
        mov al, 0Fh
        ONE
        inc bx
        mov di, bx
        shr di, 1
even1:  inc dx                  ; now the first pixel that is not in it
        test dl, 1
        jz short odd2
        cmp dx, bx              ; nothing left after the first?
        jle short done
        push di
        mov di, dx
        shr di, 1
        add di, bp
        mov al, 0F0h
        ONE
        pop di
odd2:   shr dx, 1
        mov cx, dx
        sub cx, di
        jle short done
        add di, bp
        ALL
done:   add bp, 160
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
        endm

one_fill macro
        mov ah, al
        not ah
        and al, _t_colour
        and ah, es:[di]
        or al, ah
        mov es:[di], al
        endm
all_fill macro
        mov ax, word ptr _t_colour
        shr cx, 1
        rep stosw
        adc cx, cx
        rep stosb
        endm
one_light macro
        and al, 88h
        or es:[di], al
        endm
all_light macro
        local again
again:  or byte ptr es:[di], 88h
        inc di
        loop again
        endm
one_back macro
        mov ah, al
        not ah
        push ds
        mov ds, _t_back
        and al, [di]
        pop ds
        and ah, es:[di]
        or al, ah
        mov es:[di], al
        endm
all_back macro
        push ds
        mov ds, _t_back
        mov si, di
        shr cx, 1
        rep movsw
        adc cx, cx
        rep movsb
        pop ds
        endm

        public ram_fill_, ram_light_, ram_back_
ram_fill_ proc near
        spans one_fill, all_fill
ram_fill_ endp
ram_light_ proc near
        spans one_light, all_light
ram_light_ endp
ram_back_ proc near
        spans one_back, all_back
ram_back_ endp

; void to_cga(void): the lines of p_new that are not as in p_old
dots4   macro table
        lodsw
        mov bl, al
        mov dl, ss:_dots[bx + table]
        mov bl, ah
        or dl, ss:_dots[bx + table + 256]
        lodsw
        mov bl, al
        mov dh, ss:_dots[bx + table]
        mov bl, ah
        or dh, ss:_dots[bx + table + 256]
        mov ax, dx
        stosw
        endm
line    macro table
        local again, last
        xor bx, bx
        mov cx, 10
again:  dots4 table
        dots4 table
        dots4 table
        dots4 table
        dec cx
        jz short last
        jmp again
last:
        endm

        public to_cga_
to_cga_ proc near
        push bx
        push cx
        push dx
        push si
        push di
        push bp
        push ds
        push es
        assume ds:nothing, es:nothing, ss:DGROUP
        cld
        mov ds, ss:_p_new
        xor bp, bp              ; where the line is in the page
        xor di, di              ; and on the card
row:    cmp ss:_p_all, 0
        jne short differs
        push di
        mov es, ss:_p_old
        mov si, bp
        mov di, bp
        mov cx, 80
        repe cmpsw
        pop di
        jne short differs
        jmp same
differs: mov ax, 0B800h
        mov es, ax
        mov si, bp
        push di
        test di, 2000h
        jz short even3
        jmp odd
even3:
        line 0
        jmp ready
odd:    line 512
ready:  pop di
same:   add bp, 160
        xor di, 2000h
        test di, 2000h
        jnz short on
        add di, 80
on:     cmp bp, 32000
        jae short over
        jmp row
over:   pop es
        pop ds
        pop bp
        pop di
        pop si
        pop dx
        pop cx
        pop bx
        ret
to_cga_ endp
        end
