// *******************************************************************************************
// *******************************************************************************************
//
//      Name :      cvasm.c
//      Purpose :   Cassette Vision assembler : source to a .cvc cartridge
//      Date :      19th December 2026
//      Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
//
// *******************************************************************************************
// *******************************************************************************************
//
//      cvasm <source.asm> [-o <out.cvc>] [-l <listing>] [-b <out.bin777>] [-q]
//
//      The syntax is asm777's (PD777supplement), which is the Design Note's : so asm777's
//      sources assemble unchanged, and so does cvdis's output. Instructions come from the
//      CPU's own table (upd777_table.c). Added to asm777 :
//
//          name EQU expr  /  name = expr       constants
//          expressions                         numbers ($hex, decimal, %binary), names,
//                                              + - * / & | (left to right) and brackets ;
//                                              '*' as a term is the address
//          INCLUDE "file"                      another source file
//          INFO key,"value"  NOTE "line"       the cartridge's INFO and NOTE
//          KEY_MAP B9=>K7                      (as well as asm777's B9=>$40)
//          DPAD n  SLIDE  GUN                  how the front end maps the controls
//          PADDLE PD1=>n  XREPEAT a,b,c,d      the PADL and XREP chunks
//          QUIRK name                          a QURK flag (HK_NOSKIP, ...)
//          PATTERN n  ROW "XX.X..."  ROW0 ".." a pattern : rows 1-7 (ROW0 is row 0)
//          BENT n,n,...                        bent patterns
//          WORD expr                           a word (a bare $hhh does the same)
//          ALIGN                               the next page
//
//      Code is placed in the order the CPU runs it : each word goes at the address after
//      the last (the LFSR's next), so a page holds 127 words.
//
// *******************************************************************************************
// *******************************************************************************************

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdarg.h>
#include "upd777_module.h"
#include "cvcart.h"

#define MAX_SYMBOLS     (4096)
#define MAX_LINE        (512)
#define MAX_DEPTH       (8)

typedef struct { char name[48];int value;bool isLabel; } SYMBOL;

static SYMBOL symbols[MAX_SYMBOLS];
static int symbolCount = 0;
static CVCART cart;
static bool written[UPD_ROM_SIZE];
static int pass,errors;
static int address;                                                                 // Where the next word goes
static int patternNumber = -1,patternRow;
static const char *fileName;
static int lineNumber;
static FILE *listing;
static char listText[MAX_LINE];
static bool undefinedSeen;

static const char *quirkNames[] = { "HK_NOSKIP","MA1_LSB","A2A1_MOVE","ADD_SKIP","HA_7BIT" };

// *******************************************************************************************
//
//                                    Errors and symbols
//
// *******************************************************************************************

static bool silent = false;                                                         // Trying rows : errors are kept
static char pending[160];                                                           // (the first), not printed.

static void _Error(const char *fmt,...) {
    va_list a;va_start(a,fmt);
    if (silent) {
        if (pending[0] == '\0') vsnprintf(pending,sizeof(pending),fmt,a);
        va_end(a);
        return;
    }
    fprintf(stderr,"%s:%d: error : ",fileName,lineNumber);
    vfprintf(stderr,fmt,a);
    fprintf(stderr,"\n");
    va_end(a);
    errors++;
}

static SYMBOL *_Find(const char *name,int length) {
    for (int i = 0;i < symbolCount;i++) {
        if ((int)strlen(symbols[i].name) == length && strncmp(symbols[i].name,name,length) == 0) return &symbols[i];
    }
    return NULL;
}

static void _Define(const char *name,int value,bool isLabel) {
    SYMBOL *s = _Find(name,strlen(name));
    if (pass == 1) {
        if (s != NULL) { _Error("'%s' is defined twice",name);return; }
        if (symbolCount == MAX_SYMBOLS) { _Error("too many names");return; }
        s = &symbols[symbolCount++];
        snprintf(s->name,sizeof(s->name),"%s",name);
        s->isLabel = isLabel;
    }
    if (s != NULL) s->value = value;
}

// *******************************************************************************************
//
//                                       Expressions
//
// *******************************************************************************************

static const char *exprPtr;
static bool exprFailed;

static void _Spaces(void) { while (*exprPtr == ' ' || *exprPtr == '\t') exprPtr++; }

static int _Expression(void);

static int _Term(void) {
    _Spaces();
    char c = *exprPtr;
    if (c == '-') { exprPtr++;return -_Term(); }
    if (c == '(') {
        exprPtr++;
        int v = _Expression();
        _Spaces();
        if (*exprPtr == ')') exprPtr++; else exprFailed = true;
        return v;
    }
    if (c == '*') { exprPtr++;return address; }
    if (c == '$' || c == '%' || isdigit((unsigned char)c)) {
        int base = (c == '$') ? 16 : (c == '%') ? 2 : 10;
        if (c == '$' || c == '%') exprPtr++;
        if (c == '0' && (exprPtr[1] == 'x' || exprPtr[1] == 'X')) { base = 16;exprPtr += 2; }
        int v = 0,digits = 0;
        while (isxdigit((unsigned char)*exprPtr)) {
            int d = isdigit((unsigned char)*exprPtr) ? *exprPtr - '0' : toupper(*exprPtr) - 'A' + 10;
            if (d >= base) break;
            v = v * base + d;exprPtr++;digits++;
        }
        if (digits == 0) exprFailed = true;
        return v;
    }
    if (isalpha((unsigned char)c) || c == '_' || c == '.') {
        const char *start = exprPtr;
        while (isalnum((unsigned char)*exprPtr) || *exprPtr == '_' || *exprPtr == '.') exprPtr++;
        SYMBOL *s = _Find(start,exprPtr - start);
        if (s == NULL) {
            undefinedSeen = true;
            if (pass == 2) _Error("'%.*s' is not defined",(int)(exprPtr - start),start);
            return 0;
        }
        return s->value;
    }
    exprFailed = true;
    return 0;
}

static int _Expression(void) {
    int v = _Term();
    for (;;) {
        _Spaces();
        char op = *exprPtr;
        if (op != '+' && op != '-' && op != '&' && op != '|' && op != '*' && op != '/') return v;
        exprPtr++;
        int r = _Term();
        if (op == '/' && r == 0) { exprFailed = true;return 0; }
        v = (op == '+') ? v + r : (op == '-') ? v - r : (op == '&') ? (v & r) :
            (op == '|') ? (v | r) : (op == '*') ? v * r : v / r;
    }
}

/**
 * @brief      Evaluate all of a string as an expression.
 *
 * @return     false if it is not one.
 */
static bool _Evaluate(const char *text,int length,int *value) {
    char buffer[MAX_LINE];
    if (length < 0) length = strlen(text);
    snprintf(buffer,sizeof(buffer),"%.*s",length,text);
    exprPtr = buffer;exprFailed = false;
    *value = _Expression();
    _Spaces();
    return !exprFailed && *exprPtr == '\0' && length > 0;
}

// *******************************************************************************************
//
//                                     Placing the code
//
// *******************************************************************************************

static int listCount;
static uint16_t listAddress[4],listCode[4];

static void _Emit(int code) {
    if (address >= CVC_PROG_WORDS) { _Error("the address $%03X is past the end of the program",address);return; }
    if (UPDPagePosition(address) < 0) { _Error("$%03X can never be run (offset 7Fh)",address);return; }
    if (pass == 2) {
        if (written[address]) _Error("$%03X is written twice (does a page overflow ?)",address);
        written[address] = true;
        cart.prog[address] = code & 0xFFF;
        if (listCount < 4) { listAddress[listCount] = address;listCode[listCount] = code & 0xFFF;listCount++; }
    }
    address = UPDNextAddress(address);
}

// *******************************************************************************************
//
//                                       Instructions
//
// *******************************************************************************************

static const char *judges[] = { "EQJ/","EQJ","BOJ/","BOJ","CAJ","J/","J",NULL };

/**
 * @brief      Strip spaces from text, copying it.
 */
static void _Compact(const char *text,char *out,int size) {
    int n = 0;
    for (;*text != '\0' && n < size - 1;text++) if (*text != ' ' && *text != '\t') out[n++] = *text;
    out[n] = '\0';
}

/**
 * @brief      Does a compacted source line match a table row's text ? If so, make the code.
 *
 * @param[in]  row     The row
 * @param[in]  source  The source, compacted, without its judge
 * @param      code    The code it makes
 *
 * @return     true if it matches.
 */
static bool _Match(const UPDOPCODE *row,const char *source,int *code) {
    char text[80];
    _Compact(row->text,text,sizeof(text));
    const char *t = text,*s = source;
    *code = row->value;
    while (*t != '\0') {
        if (*t == '%') {                                                            // An operand : runs to the next
            int shift = t[1] - '0',width = isdigit((unsigned char)t[2]) ? t[2] - '0' : t[2] - 'A' + 10;
            t += 3;
            char literal[40];int n = 0;                                             // literal text, or the end.
            while (t[n] != '\0' && t[n] != '%' && t[n] != '$' && n < 39) { literal[n] = t[n];n++; }
            literal[n] = '\0';
            const char *end = (n == 0) ? s + strlen(s) : strstr(s,literal);
            if (end == NULL || end == s) return false;
            int value;
            undefinedSeen = false;
            if (!_Evaluate(s,end - s,&value)) return false;
            if (width == 10) {                                                      // A jump : checked, then trimmed.
                if (pass == 2 && !undefinedSeen) {
                    if ((row->value & 0xC00) == 0xC00 && value >= 0x400) {
                        _Error("JS can only call $000-$3FF, not $%03X",value);
                    } else if ((row->value & 0xC00) == 0x800 && (value & 0x400) != (address & 0x400)) {
                        _Error("JP can't cross the A11 boundary (to $%03X from $%03X)",value,address);
                    }
                }
                value &= 0x3FF;
            }
            if (value < 0 || value >= (1 << width)) {
                if (pass == 2) _Error("$%X does not fit in %d bits",value,width);
                value &= (1 << width) - 1;
            }
            *code |= value << shift;
            s = end;
        } else if (*t == '$') {                                                     // A number written in the text
            t++;                                                                    // (e.g. $2=>L) : any spelling.
            int expect = 0;
            while (isxdigit((unsigned char)*t)) { expect = expect * 16 + (isdigit((unsigned char)*t) ? *t - '0' : *t - 'A' + 10);t++; }
            const char *start = s;
            while (*s == '$' || isxdigit((unsigned char)*s) || *s == 'x' || *s == 'X' || *s == '%') s++;
            int value;
            if (s == start || !_Evaluate(start,s - start,&value) || value != expect) return false;
        } else {
            if (toupper((unsigned char)*t) != toupper((unsigned char)*s)) return false;
            t++;s++;
        }
    }
    return *s == '\0';
}

//
//      asm777's macros for indexed RAM : the operands are an offset (a), L (b) and a
//      constant (c) ; each makes three (or two) instructions.
//
typedef struct { const char *text;int codes[3];int params[3]; } MACRO;
static const MACRO macros[] = {
    { "A1+%a,%b=>H,L",       { 0x580,0x3E4,-1 },   { 'a','b',0 } },
    { "A2+%a,%b=>H,L",       { 0x580,0x3F4,-1 },   { 'a','b',0 } },
    { "M[A1+%a,%b]=>A1",     { 0x580,0x3E4,0x38C },{ 'a','b','b' } },
    { "M[A1+%a,%b]=>A2",     { 0x580,0x3E4,0x39C },{ 'a','b','b' } },
    { "M[A2+%a,%b]=>A1",     { 0x580,0x3F4,0x38C },{ 'a','b','b' } },
    { "M[A2+%a,%b]=>A2",     { 0x580,0x3F4,0x39C },{ 'a','b','b' } },
    { "A2=>M[A1+%a,%b]",     { 0x580,0x3E4,0x390 },{ 'a','b','b' } },
    { "A1=>M[A2+%a,%b]",     { 0x580,0x3F4,0x380 },{ 'a','b','b' } },
    { "%c=>M[A1+%a,%b]",     { 0x580,0x3E4,0x500 },{ 'a','b','c' } },
    { "%c=>M[A2+%a,%b]",     { 0x580,0x3F4,0x500 },{ 'a','b','c' } },
};

static bool _Macro(const char *source) {
    for (int m = 0;m < (int)(sizeof(macros) / sizeof(macros[0]));m++) {
        const char *t = macros[m].text,*s = source;
        int values[3] = { 0,0,0 };
        bool ok = true;
        while (*t != '\0' && ok) {
            if (*t == '%') {
                char which = t[1];t += 2;
                const char *end = (*t == '\0') ? s + strlen(s) : strchr(s,*t);
                if (end == NULL || end == s || !_Evaluate(s,end - s,&values[which - 'a'])) ok = false;
                s = (end != NULL) ? end : s;
            } else {
                ok = toupper((unsigned char)*t) == toupper((unsigned char)*s);
                t++;s++;
            }
        }
        if (!ok || *s != '\0') continue;
        if (values[0] < 0 || values[0] > 0x7F || values[1] < 0 || values[1] > 3 || values[2] < 0 || values[2] > 0x7F) {
            _Error("an operand is out of range");
        }
        for (int i = 0;i < 3 && macros[m].codes[i] >= 0;i++) {
            int p = values[macros[m].params[i] - 'a'];
            _Emit(macros[m].codes[i] | p);
        }
        return true;
    }
    return false;
}

/**
 * @brief      Assemble an instruction.
 *
 * @param[in]  line  The line, from its first non-space
 */
static void _Instruction(const char *line) {
    const char *judge = "";
    for (int i = 0;judges[i] != NULL;i++) {                                         // A judge, followed by a space
        int n = strlen(judges[i]);
        if (strncasecmp(line,judges[i],n) == 0 && (line[n] == ' ' || line[n] == '\t')) {
            judge = judges[i];line += n;break;
        }
    }
    char source[MAX_LINE];
    _Compact(line,source,sizeof(source));
    int found = -1;                                                                 // The first row that matches,
    char foundError[160] = "";                                                      // preferring one with no errors.
    for (int i = 0;i < updOpcodeCount;i++) {
        const UPDOPCODE *row = &updOpcodes[i];
        if (strcmp(row->judge,judge) != 0) continue;
        int code;
        silent = true;pending[0] = '\0';
        bool matched = _Match(row,source,&code);
        silent = false;
        if (!matched) continue;
        if (pending[0] == '\0') { found = code;foundError[0] = '\0';break; }
        if (found < 0) { found = code;strcpy(foundError,pending); }
    }
    if (found >= 0) {
        if (foundError[0] != '\0') _Error("%s",foundError);
        _Emit(found);
        return;
    }
    if (judge[0] == '\0' && _Macro(source)) return;
    int value;
    undefinedSeen = false;
    if (judge[0] == '\0' && source[0] == '$' && _Evaluate(source,-1,&value)) {      // A bare word
        if (value < 0 || value > 0xFFF) _Error("$%X is not a 12 bit word",value);
        _Emit(value);
        return;
    }
    _Error("'%s%s%s' is not an instruction",judge,judge[0] ? " " : "",line);
    _Emit(0);
}

// *******************************************************************************************
//
//                                        Directives
//
// *******************************************************************************************

/**
 * @brief      Read a quoted string ("..." or '...', with \ escapes).
 *
 * @return     The text after it, or NULL if there is no string.
 */
static const char *_String(const char *p,char *out,int size) {
    while (*p == ' ' || *p == '\t') p++;
    char quote = *p;
    if (quote != '"' && quote != '\'') return NULL;
    p++;
    int n = 0;
    while (*p != '\0' && *p != quote) {
        if (*p == '\\' && p[1] != '\0') p++;
        if (n < size - 1) out[n++] = *p;
        p++;
    }
    out[n] = '\0';
    return (*p == quote) ? p + 1 : NULL;
}

static bool _Word(const char **p,const char *word) {
    int n = strlen(word);
    if (strncasecmp(*p,word,n) != 0) return false;
    char c = (*p)[n];
    if (c != '\0' && c != ' ' && c != '\t') return false;
    *p += n;
    while (**p == ' ' || **p == '\t') (*p)++;
    return true;
}

static int _Value(const char *text,int low,int high,const char *what) {
    int v;
    if (!_Evaluate(text,-1,&v)) { _Error("%s is not a number",what);return low; }
    if (v < low || v > high) { _Error("%s must be %d-%d",what,low,high);return low; }
    return v;
}

static void _Row(int row,const char *text) {
    if (patternNumber < 0) { _Error("ROW before PATTERN");return; }
    int width = (patternNumber >= 0x70) ? 8 : 7,bits = 0;
    char s[32];
    if (_String(text,s,sizeof(s)) != NULL) {
        if ((int)strlen(s) != width) _Error("pattern $%02X's rows are %d dots wide",patternNumber,width);
        for (int i = 0;s[i] != '\0' && i < width;i++) if (s[i] != '.' && s[i] != ' ' && s[i] != '0') bits |= 1 << (width - 1 - i);
    } else {
        bits = _Value(text,0,(1 << width) - 1,"a row");
    }
    if (row > 7) { _Error("a pattern has 7 rows");return; }
    cart.patt[patternNumber * 8 + row] = bits;
}

static void _Assemble(const char *path,int depth);

/**
 * @brief      A directive.
 *
 * @return     true if the line was one.
 */
static bool _Directive(const char *p) {
    char s[CVC_TEXT_SIZE];
    if (_Word(&p,"ORG")) { address = _Value(p,0,CVC_PROG_WORDS - 1,"ORG");return true; }
    if (_Word(&p,"ALIGN")) { if ((address & 0x7F) != 0) address = (address & 0x780) + 0x80;return true; }
    if (_Word(&p,"WORD")) { _Emit(_Value(p,0,0xFFF,"a word"));return true; }
    if (_Word(&p,"TITLE")) {
        if (_String(p,s,sizeof(s)) == NULL) _Error("TITLE needs a string"); else if (pass == 2) CVCartSetInfo(&cart,"title",s);
        return true;
    }
    if (_Word(&p,"INFO")) {
        char key[32];int n = 0;
        while (*p != ',' && *p != '\0' && n < 31) { if (*p != ' ') key[n++] = *p;p++; }
        key[n] = '\0';
        if (*p != ',' || _String(p + 1,s,sizeof(s)) == NULL) { _Error("INFO key,\"value\"");return true; }
        if (pass == 2) CVCartSetInfo(&cart,key,s);
        return true;
    }
    if (_Word(&p,"NOTE")) {
        if (_String(p,s,sizeof(s)) == NULL) { _Error("NOTE needs a string");return true; }
        if (pass == 2 && strlen(cart.note) + strlen(s) + 2 < sizeof(cart.note)) {
            if (cart.note[0] != '\0') strcat(cart.note,"\n");
            strcat(cart.note,s);
        }
        return true;
    }
    if (_Word(&p,"INCLUDE")) {
        if (_String(p,s,sizeof(s)) == NULL) { _Error("INCLUDE needs a file name");return true; }
        char full[1024];
        const char *slash = strrchr(fileName,'/');
        if (s[0] != '/' && slash != NULL) snprintf(full,sizeof(full),"%.*s%s",(int)(slash - fileName + 1),fileName,s);
        else snprintf(full,sizeof(full),"%s",s);
        const char *saveName = fileName;int saveLine = lineNumber;
        _Assemble(full,1);
        fileName = saveName;lineNumber = saveLine;
        return true;
    }
    if (_Word(&p,"KEY_MAP")) {                                                      // A8=>S1 ; B9=>K7 or B9=>$40
        char c[64];_Compact(p,c,sizeof(c));
        int pin = 0,value = 0;
        char *arrow = strstr(c,"=>");
        if (arrow == NULL || (toupper(c[0]) != 'A' && toupper(c[0]) != 'B')) { _Error("KEY_MAP A8=>S1 or B9=>K7");return true; }
        *arrow = '\0';pin = atoi(c + 1);
        const char *v = arrow + 2;
        if (toupper(c[0]) == 'A') {
            if (pin < 8 || pin > 12 || toupper(v[0]) != 'S') { _Error("KEY_MAP A8-A12=>S1-S4");return true; }
            value = strtol(v + 1,NULL,16);
            if (value < 0 || value > 4) _Error("strobes are S1-S4");
            cart.keys[pin - 8] = value;
        } else {
            if (pin < 9 || pin > 15) { _Error("KEY_MAP B9-B15");return true; }
            if (toupper(v[0]) == 'K') {
                value = atoi(v + 1);
                if (value < 0 || value > 7) _Error("inputs are K1-K7");
            } else {                                                                // asm777 : the K bit
                int bits = _Value(v,0,0x7F,"a K bit");
                value = 0;
                for (int b = 0;b < 7;b++) if (bits & (1 << b)) value = b + 1;
            }
            cart.keys[5 + pin - 9] = value;
        }
        return true;
    }
    if (_Word(&p,"DPAD")) { cart.keys[12] = (cart.keys[12] & ~CVC_DPAD_MASK) | _Value(p,0,2,"DPAD");return true; }
    if (_Word(&p,"SLIDE")) { cart.keys[12] |= CVC_USES_SLIDE;return true; }
    if (_Word(&p,"GUN")) { cart.keys[12] |= CVC_USES_GUN;return true; }
    if (_Word(&p,"PADDLE")) {                                                       // PADDLE PD1=>n
        char c[32];_Compact(p,c,sizeof(c));
        if (strncasecmp(c,"PD",2) != 0 || c[2] < '1' || c[2] > '4' || strncmp(c + 3,"=>",2) != 0) { _Error("PADDLE PD1=>n");return true; }
        cart.padl[c[2] - '1'] = _Value(c + 5,0,4,"a dial");
        return true;
    }
    if (_Word(&p,"XREPEAT")) {
        int v[4];
        if (sscanf(p,"%d , %d , %d , %d",&v[0],&v[1],&v[2],&v[3]) != 4) { _Error("XREPEAT a,b,c,d");return true; }
        for (int i = 0;i < 4;i++) cart.xrep[i] = v[i];
        cart.hasXrep = true;
        return true;
    }
    if (_Word(&p,"QUIRK")) {
        for (int i = 0;i < 5;i++) if (strcasecmp(p,quirkNames[i]) == 0) { cart.quirks |= 1u << i;return true; }
        cart.quirks |= 1u << _Value(p,0,31,"a quirk");
        return true;
    }
    if (_Word(&p,"PATTERN")) { patternNumber = _Value(p,0,127,"a pattern");patternRow = 1;return true; }
    if (_Word(&p,"ROW0")) { _Row(0,p);return true; }
    if (_Word(&p,"ROW")) { _Row(patternRow++,p);return true; }
    if (_Word(&p,"BENT")) {
        char *copy = strdup(p);
        for (char *item = strtok(copy,",");item != NULL;item = strtok(NULL,",")) {
            int n = _Value(item,0,127,"a pattern");
            cart.bent[n >> 3] |= 1 << (n & 7);
        }
        free(copy);
        return true;
    }
    return false;
}

// *******************************************************************************************
//
//                                          Lines
//
// *******************************************************************************************

static void _Line(char *line) {
    char *comment = NULL;                                                           // Remove the comment (not in a string)
    char quote = 0;
    for (char *c = line;*c != '\0';c++) {
        if (quote) { if (*c == '\\' && c[1]) c++; else if (*c == quote) quote = 0; }
        else if (*c == '"' || *c == '\'') quote = *c;
        else if (*c == ';') { comment = c;break; }
    }
    if (comment != NULL) *comment = '\0';
    int n = strlen(line);
    while (n > 0 && isspace((unsigned char)line[n - 1])) line[--n] = '\0';
    char *p = line;
    if (isalpha((unsigned char)*p) || *p == '_' || *p == '.') {                    // name: or name EQU / =
        char *q = p;
        while (isalnum((unsigned char)*q) || *q == '_' || *q == '.') q++;
        char *after = q;
        while (*after == ' ' || *after == '\t') after++;
        char name[48];
        snprintf(name,sizeof(name),"%.*s",(int)(q - p),p);
        if (*q == ':') {
            _Define(name,address,true);
            p = q + 1;
        } else if (strncasecmp(after,"EQU",3) == 0 && isspace((unsigned char)after[3])) {
            int v;undefinedSeen = false;
            if (!_Evaluate(after + 4,-1,&v) && pass == 2) _Error("EQU needs a value");
            _Define(name,v,false);
            return;
        } else if (*after == '=' && after[1] != '>') {
            int v;undefinedSeen = false;
            if (!_Evaluate(after + 1,-1,&v) && pass == 2) _Error("= needs a value");
            _Define(name,v,false);
            return;
        }
    }
    while (*p == ' ' || *p == '\t') p++;
    if (*p == '\0') return;
    if (_Directive(p)) return;
    _Instruction(p);
}

static void _Assemble(const char *path,int depth) {
    if (depth > MAX_DEPTH) { _Error("INCLUDEs nest too deeply");return; }
    FILE *f = fopen(path,"r");
    if (f == NULL) { _Error("can't open '%s'",path);return; }
    fileName = path;lineNumber = 0;
    char line[MAX_LINE];
    while (fgets(line,sizeof(line),f) != NULL) {
        lineNumber++;
        snprintf(listText,sizeof(listText),"%s",line);
        listCount = 0;
        int startAddress = address;
        _Line(line);
        if (pass == 2 && listing != NULL) {
            char *nl = strchr(listText,'\n');if (nl) *nl = '\0';
            if (listCount == 0) {
                fprintf(listing,"%-14s%s\n","",listText);
            } else {
                fprintf(listing,"%03X  %03X      %s\n",listAddress[0],listCode[0],listText);
                for (int i = 1;i < listCount;i++) fprintf(listing,"%03X  %03X\n",listAddress[i],listCode[i]);
            }
        }
        (void)startAddress;
    }
    fclose(f);
}

/**
 * @brief      Write asm777's .bin777 (version 0001), so asm777's emulators can run the code.
 */
static void _WriteBin777(const char *path) {
    FILE *f = fopen(path,"wb");
    if (f == NULL) { fprintf(stderr,"cvasm : can't write %s\n",path);errors++;return; }
    uint8_t header[256] = { 0 };
    memcpy(header,"_CassetteVision_0001",20);
    for (int i = 0;i < 5;i++) header[24 + i] = cart.keys[i];
    for (int i = 0;i < 7;i++) header[32 + i] = cart.keys[5 + i] ? 1 << (cart.keys[5 + i] - 1) : 0;
    snprintf((char *)header + 40,216,"%s",cart.title);
    fwrite(header,1,256,f);
    for (int a = 0;a < CVC_PROG_WORDS;a++) {
        if (!written[a]) continue;
        uint8_t w[4] = { a & 0xFF,a >> 8,cart.prog[a] & 0xFF,cart.prog[a] >> 8 };
        fwrite(w,1,4,f);
    }
    fclose(f);
}

int main(int argc,char *argv[]) {
    const char *input = NULL,*output = NULL,*listName = NULL,*binName = NULL;
    bool quiet = false;
    for (int i = 1;i < argc;i++) {
        if (strcmp(argv[i],"-o") == 0 && i + 1 < argc) output = argv[++i];
        else if (strcmp(argv[i],"-l") == 0 && i + 1 < argc) listName = argv[++i];
        else if (strcmp(argv[i],"-b") == 0 && i + 1 < argc) binName = argv[++i];
        else if (strcmp(argv[i],"-q") == 0) quiet = true;
        else input = argv[i];
    }
    if (input == NULL) {
        fprintf(stderr,"cvasm <source> [-o out.cvc] [-l listing] [-b out.bin777] [-q]\n");
        return 2;
    }
    UPDInitialiseTable();
    char defaultOutput[1024];
    if (output == NULL) {
        snprintf(defaultOutput,sizeof(defaultOutput),"%s",input);
        char *dot = strrchr(defaultOutput,'.'),*slash = strrchr(defaultOutput,'/');
        if (dot != NULL && (slash == NULL || dot > slash)) *dot = '\0';
        strcat(defaultOutput,".cvc");
        output = defaultOutput;
    }
    for (pass = 1;pass <= 2 && errors == 0;pass++) {
        memset(&cart,0,sizeof(cart));
        memset(written,0,sizeof(written));
        static const uint8_t defaultB[7] = { 7,6,5,4,3,2,1 };                       // asm777's default wiring
        memcpy(cart.keys + 5,defaultB,7);
        memcpy(cart.xrep,(uint8_t[]){ 69,77,85,91 },4);
        address = 0;patternNumber = -1;
        if (pass == 2 && listName != NULL) listing = fopen(listName,"w");
        _Assemble(input,0);
        if (listing != NULL) { fclose(listing);listing = NULL; }
    }
    if (errors != 0) { fprintf(stderr,"cvasm : %d error%s\n",errors,errors == 1 ? "" : "s");return 1; }
    char value[16];
    if (!CVCartInfo(&cart,"title",value,sizeof(value))) CVCartSetInfo(&cart,"title","Untitled");
    if (!CVCartInfo(&cart,"chip",value,sizeof(value))) CVCartSetInfo(&cart,"chip","homebrew");
    static uint8_t file[65536];
    int size = CVCartWrite(&cart,file,sizeof(file));
    FILE *f = fopen(output,"wb");
    if (f == NULL || size == 0) { fprintf(stderr,"cvasm : can't write %s\n",output);return 1; }
    fwrite(file,1,size,f);
    fclose(f);
    if (binName != NULL) _WriteBin777(binName);
    if (!quiet) {
        int used = 0;
        for (int a = 0;a < CVC_PROG_WORDS;a++) used += written[a];
        printf("cvasm : %s -> %s, %d words, %d bytes\n",input,output,used,size);
    }
    return errors != 0;
}
