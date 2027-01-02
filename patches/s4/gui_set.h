#ifndef S4R_GUI_SET_H
#define S4R_GUI_SET_H

#include "addr.h"
#include "cpu.h"

/* The GUI set's format (docs/game-notes.md, Graphics options) */
#define SET_DIALOGS 4u                  /* dword: how many */
#define SET_SIZE 12u
#define SET_OFFSETS 16u                 /* a dword per dialog, from the set's start */
#define DIALOG_TYPE 0u                  /* words: the type is also its GUI surface's number */
#define DIALOG_X 2u
#define DIALOG_Y 4u
#define DIALOG_W 6u
#define DIALOG_H 8u
#define DIALOG_PIC 10u
#define DIALOG_CONTROLS 12u
#define DIALOG_HEAD 14u
#define CONTROL 36u
#define C_X 2u
#define C_Y 4u
#define C_W 6u
#define C_H 8u
#define C_PIC 10u
#define C_ID 12u
#define C_PIC_PRESSED 16u
#define C_TIP 22u
#define C_TIP_EXT 24u
#define C_TYPE 26u                      /* byte */
#define C_GROUP 30u                     /* word, the radio group */
#define C_DIALOG 33u                    /* byte, the index of its dialog */
#define TYPE_BUTTON 0x00u
#define TYPE_RADIO 0x02u
#define TYPE_TEXT 0x04u
#define TYPE_PICTURE 0x06u

static inline uint32_t control_of(uint32_t dialog, uint32_t id)
{
    uint32_t n = RW(dialog + DIALOG_CONTROLS);
    for (uint32_t k = 0; k < n; k++)
        if (RW(dialog + DIALOG_HEAD + k * CONTROL + C_ID) == id)
            return dialog + DIALOG_HEAD + k * CONTROL;
    return 0;
}

#endif
