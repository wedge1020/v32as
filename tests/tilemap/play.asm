; the first layer (CSV) and a named one (Base64, zlib); the constants are known from the %tilemap line on
    jmp _main
%tilemap _ground "level.tmx"
%tilemap _walls "level.tmx" "Walls"     ; a comment
_main:
    mov R0, _ground_WIDTH
    imul R0, _ground_HEIGHT
    mov R1, _walls_TILE_WIDTH
    mov R2, _walls_TILE_HEIGHT
    mov R3, _ground
    mov R4, _walls
    hlt
