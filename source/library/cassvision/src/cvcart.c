// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cvcart.c
//      Purpose :   Reading and writing .cvc cartridge files (documents/cartformat.md)
//      Date :      19th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdio.h>
#include <string.h>
#include "cvcart.h"

static const uint8_t defaultXrep[4] = { 69,77,85,91 };

static uint32_t _Read32(const uint8_t *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((uint32_t)p[3] << 24); }
static void _Write32(uint8_t *p,uint32_t v) { p[0] = v;p[1] = v >> 8;p[2] = v >> 16;p[3] = v >> 24; }

/**
 * @brief      CRC32 (the zlib one), continued from crc.
 */
static uint32_t _CRC(uint32_t crc,const uint8_t *data,int size) {
    crc = ~crc;
    while (size-- > 0) {
        crc ^= *data++;
        for (int b = 0;b < 8;b++) crc = (crc >> 1) ^ (0xEDB88320 & -(crc & 1));
    }
    return ~crc;
}

/**
 * @brief      The CRC32 of PROG (as stored, little endian) followed by PATT.
 */
uint32_t CVCartCRC(const CVCART *cart) {
    uint8_t prog[CVC_PROG_WORDS * 2];
    for (int i = 0;i < CVC_PROG_WORDS;i++) { prog[i * 2] = cart->prog[i] & 0xFF;prog[i * 2 + 1] = cart->prog[i] >> 8; }
    return _CRC(_CRC(0,prog,sizeof(prog)),cart->patt,CVC_PATT_BYTES);
}

/**
 * @brief      Find a key in INFO.
 *
 * @return     true if it is there, its value copied to value.
 */
bool CVCartInfo(const CVCART *cart,const char *key,char *value,int size) {
    int keyLength = strlen(key);
    const char *p = cart->info;
    while (*p != '\0') {
        const char *end = strchr(p,'\n');
        int length = (end != NULL) ? end - p : (int)strlen(p);
        if (length > keyLength && strncmp(p,key,keyLength) == 0 && p[keyLength] == '=') {
            int n = length - keyLength - 1;
            if (n > size - 1) n = size - 1;
            memcpy(value,p + keyLength + 1,n);value[n] = '\0';
            return true;
        }
        p += length + (end != NULL);
    }
    return false;
}

/**
 * @brief      Set a key in INFO, replacing it if it is there.
 */
void CVCartSetInfo(CVCART *cart,const char *key,const char *value) {
    char result[CVC_TEXT_SIZE];
    int n = 0,keyLength = strlen(key);
    const char *p = cart->info;
    result[0] = '\0';
    while (*p != '\0') {                                                            // Every other line
        const char *end = strchr(p,'\n');
        int length = (end != NULL) ? end - p : (int)strlen(p);
        bool same = length > keyLength && strncmp(p,key,keyLength) == 0 && p[keyLength] == '=';
        if (!same && length > 0) n += snprintf(result + n,sizeof(result) - n,"%.*s\n",length,p);
        if (n >= (int)sizeof(result)) n = sizeof(result) - 1;
        p += length + (end != NULL);
    }
    if (value != NULL && value[0] != '\0') snprintf(result + n,sizeof(result) - n,"%s=%s\n",key,value);
    strcpy(cart->info,result);
    if (strcmp(key,"title") == 0) snprintf(cart->title,sizeof(cart->title),"%s",value != NULL ? value : "");
}

bool CVCartIsBent(const CVCART *cart,int pattern) {
    return (cart->bent[(pattern >> 3) & 15] >> (pattern & 7)) & 1;
}

/**
 * @brief      Read a cartridge file.
 *
 * @param[in]  data       The file
 * @param[in]  size       Its size
 * @param      cart       What it holds
 * @param      error      Why it could not be read
 * @param[in]  errorSize  The size of error
 *
 * @return     true if it was read.
 */
bool CVCartRead(const uint8_t *data,int size,CVCART *cart,char *error,int errorSize) {
    memset(cart,0,sizeof(*cart));
    memcpy(cart->xrep,defaultXrep,4);
    if (size < 16 || memcmp(data,"CVCART",6) != 0) { snprintf(error,errorSize,"not a .cvc file");return false; }
    if (data[6] != 1) { snprintf(error,errorSize,"format version %d, not 1",data[6]);return false; }
    int count = data[8] | (data[9] << 8),pos = 16;
    uint32_t found = 0;
    for (int c = 0;c < count;c++) {
        if (pos + 8 > size) { snprintf(error,errorSize,"the file ends inside a chunk");return false; }
        const uint8_t *tag = data + pos;
        uint32_t length = _Read32(data + pos + 4);
        const uint8_t *body = data + pos + 8;
        if (length > (uint32_t)(size - pos - 8)) { snprintf(error,errorSize,"%.4s runs past the end",tag);return false; }
        #define TAG(t,bit,need) if (memcmp(tag,t,4) == 0) { \
            if (need >= 0 && length != (uint32_t)need) { snprintf(error,errorSize,"%s is %u bytes, not %d",t,(unsigned)length,need);return false; } \
            found |= bit;
        TAG("INFO",1,-1)
            int n = length < CVC_TEXT_SIZE - 1 ? length : CVC_TEXT_SIZE - 1;
            memcpy(cart->info,body,n);cart->info[n] = '\0';
        }
        TAG("PROG",2,CVC_PROG_WORDS * 2)
            for (int i = 0;i < CVC_PROG_WORDS;i++) cart->prog[i] = (body[i * 2] | (body[i * 2 + 1] << 8)) & 0xFFF;
        }
        TAG("PATT",4,CVC_PATT_BYTES) memcpy(cart->patt,body,CVC_PATT_BYTES); }
        TAG("BENT",8,16) memcpy(cart->bent,body,16); }
        TAG("KEYS",16,16) memcpy(cart->keys,body,16); }
        TAG("XREP",0,4) memcpy(cart->xrep,body,4);cart->hasXrep = true; }
        TAG("PADL",0,4) memcpy(cart->padl,body,4); }
        TAG("QURK",0,4) cart->quirks = _Read32(body); }
        TAG("NOTE",0,-1)
            int n = length < CVC_TEXT_SIZE - 1 ? length : CVC_TEXT_SIZE - 1;
            memcpy(cart->note,body,n);cart->note[n] = '\0';
        }
        #undef TAG
        pos += 8 + length + (length & 1);
    }
    const char *names[] = { "INFO","PROG","PATT","BENT","KEYS" };
    for (int i = 0;i < 5;i++) {
        if ((found & (1 << i)) == 0) { snprintf(error,errorSize,"there is no %s chunk",names[i]);return false; }
    }
    if (!CVCartInfo(cart,"title",cart->title,sizeof(cart->title))) strcpy(cart->title,"(untitled)");
    char crc[16];
    if (CVCartInfo(cart,"crc",crc,sizeof(crc))) {
        unsigned stored = 0;
        sscanf(crc,"%x",&stored);
        if (stored != CVCartCRC(cart)) { snprintf(error,errorSize,"the crc does not match");return false; }
    }
    error[0] = '\0';
    return true;
}

/**
 * @brief      Append a chunk.
 */
static int _Chunk(uint8_t *buffer,int pos,int size,const char *tag,const void *data,int length,int *count) {
    if (pos < 0 || pos + 8 + length + 1 > size) return -1;
    memcpy(buffer + pos,tag,4);_Write32(buffer + pos + 4,length);
    memcpy(buffer + pos + 8,data,length);
    pos += 8 + length;
    if (length & 1) buffer[pos++] = 0;
    (*count)++;
    return pos;
}

/**
 * @brief      Write a cartridge file. INFO's crc is set first.
 *
 * @param      cart    The cartridge
 * @param      buffer  Where the file goes
 * @param[in]  size    Its size
 *
 * @return     The file's size, or 0 if the buffer is too small.
 */
int CVCartWrite(CVCART *cart,uint8_t *buffer,int size) {
    char crc[16];
    snprintf(crc,sizeof(crc),"%08x",(unsigned)CVCartCRC(cart));
    CVCartSetInfo(cart,"crc",crc);
    uint8_t prog[CVC_PROG_WORDS * 2],quirks[4];
    for (int i = 0;i < CVC_PROG_WORDS;i++) { prog[i * 2] = cart->prog[i] & 0xFF;prog[i * 2 + 1] = (cart->prog[i] >> 8) & 0x0F; }
    _Write32(quirks,cart->quirks);
    int count = 0,pos = 16;
    if (size < 16) return 0;
    memset(buffer,0,16);memcpy(buffer,"CVCART",6);buffer[6] = 1;
    pos = _Chunk(buffer,pos,size,"INFO",cart->info,strlen(cart->info),&count);
    pos = _Chunk(buffer,pos,size,"PROG",prog,sizeof(prog),&count);
    pos = _Chunk(buffer,pos,size,"PATT",cart->patt,CVC_PATT_BYTES,&count);
    pos = _Chunk(buffer,pos,size,"BENT",cart->bent,16,&count);
    pos = _Chunk(buffer,pos,size,"KEYS",cart->keys,16,&count);
    if (cart->hasXrep) pos = _Chunk(buffer,pos,size,"XREP",cart->xrep,4,&count);
    if (cart->padl[0] | cart->padl[1] | cart->padl[2] | cart->padl[3]) pos = _Chunk(buffer,pos,size,"PADL",cart->padl,4,&count);
    if (cart->quirks != 0) pos = _Chunk(buffer,pos,size,"QURK",quirks,4,&count);
    if (cart->note[0] != '\0') pos = _Chunk(buffer,pos,size,"NOTE",cart->note,strlen(cart->note),&count);
    if (pos < 0) return 0;
    buffer[8] = count & 0xFF;buffer[9] = count >> 8;
    return pos;
}
