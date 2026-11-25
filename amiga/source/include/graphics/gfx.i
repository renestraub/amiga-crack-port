; graphics/gfx.i - NEW file (2026), not an original.
; Replaces the file of the same name of the Amiga developer kit, which is not part of this project. Contains only what
; iff.s, iff.i and constr.s use: the structure macros and the BitMap structure.

	IFND	GRAPHICS_GFX_I
GRAPHICS_GFX_I	SET	1

STRUCTURE	MACRO			; name, initial offset
\1		EQU	0
SOFFSET		SET	\2
		ENDM

BYTE		MACRO
\1		EQU	SOFFSET
SOFFSET		SET	SOFFSET+1
		ENDM

UBYTE		MACRO
\1		EQU	SOFFSET
SOFFSET		SET	SOFFSET+1
		ENDM

WORD		MACRO
\1		EQU	SOFFSET
SOFFSET		SET	SOFFSET+2
		ENDM

UWORD		MACRO
\1		EQU	SOFFSET
SOFFSET		SET	SOFFSET+2
		ENDM

STRUCT		MACRO			; name, size
\1		EQU	SOFFSET
SOFFSET		SET	SOFFSET+\2
		ENDM

LABEL		MACRO
\1		EQU	SOFFSET
		ENDM

	STRUCTURE BitMap,0
		UWORD	bm_BytesPerRow
		UWORD	bm_Rows
		UBYTE	bm_Flags
		UBYTE	bm_Depth
		UWORD	bm_Pad
		STRUCT	bm_Planes,8*4
	LABEL	bm_SIZEOF

	ENDC
