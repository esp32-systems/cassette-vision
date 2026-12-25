// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cvcart.h
//      Purpose :   Reading and writing .cvc cartridge files (documents/cartformat.md)
//      Date :      19th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      Plain C, no platform dependencies : the emulator and the PC tools both use it.
//
// *******************************************************************************************
// *******************************************************************************************

#pragma once
#include <stdint.h>
#include <stdbool.h>

#define CVC_PROG_WORDS      (0x780)                                                 // Words in PROG
#define CVC_PATT_BYTES      (1024)                                                  // 128 patterns x 8 rows
#define CVC_TEXT_SIZE       (1024)                                                  // INFO and NOTE, at most

#define CVC_DPAD_MASK       (0x03)                                                  // KEYS front end flags
#define CVC_USES_SLIDE      (0x04)
#define CVC_USES_GUN        (0x08)

typedef struct _CVCART {
    char     info[CVC_TEXT_SIZE];                                                   // INFO : key=value lines
    char     title[64];                                                             // (From INFO.)
    uint16_t prog[CVC_PROG_WORDS];
    uint8_t  patt[CVC_PATT_BYTES];
    uint8_t  bent[16];
    uint8_t  keys[16];
    uint8_t  xrep[4];                                                               // 69 77 85 91 if not given
    uint8_t  padl[4];                                                               // All 0 if not given
    uint32_t quirks;
    char     note[CVC_TEXT_SIZE];                                                   // "" if not given
    bool     hasXrep;
} CVCART;

bool CVCartRead(const uint8_t *data,int size,CVCART *cart,char *error,int errorSize);
int CVCartWrite(CVCART *cart,uint8_t *buffer,int size);                             // Bytes written (0 : too small)
uint32_t CVCartCRC(const CVCART *cart);                                             // CRC32 of PROG then PATT
bool CVCartInfo(const CVCART *cart,const char *key,char *value,int size);           // A key from INFO
void CVCartSetInfo(CVCART *cart,const char *key,const char *value);                 // Add or replace one
bool CVCartIsBent(const CVCART *cart,int pattern);
