; an IF / ENDIF with no ELSE and no enclosing context (the skipped "%$end:" branch of ENDIF after its %pop)
%include "control.inc"
  mov R0, 1
  IF R0
    mov R1, 2
  ENDIF
  IF R1
    mov R2, 3
  ELSE
    mov R2, 4
  ENDIF
  hlt
