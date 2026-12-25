/* The code generator: a checked syntax tree in, nanoFahr assembly out. It is simple on purpose. Every local lives in memory,
   every expression is worked out in the temporaries r6 to r11, and nothing is optimised.

   It never decides whether a program is safe: the machine keeps it in its sandbox whatever this writes, and a bug here makes a wrong program,
   not an escape. It does have to keep the language's promises about Undefined, which the tests check against a model written separately.

   Registers: r0 returns, r1 to r5 are arguments, r6 to r11 are temporaries, r12 and r13 are scratch for a single operation, r14 is the stack
   pointer, r15 the return address. r0 to r5 are free while an expression is being worked out, as arguments are only loaded just before the
   call, which is why r5 can stand in when the temporaries run out.

   A value in a register is a whole word: signed types sign-extended, unsigned zero-extended, and Undefined is the word -2^63 whatever the type.
   In memory each signed type reserves its own lowest value, so a load and a store of a narrow signed value translate between the two.

   A frame, from the stack pointer upward: outgoing arguments, locals, spill slots, the saved return address. Each function is generated twice,
   first to measure those and then to write it, so no offset has to be patched afterwards. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ast.h"

#define MAX_LOCALS 1024
#define DBG_MAX_FILES 256
#define TEMPS 6
#define DEEP_REG 5
#define WORD 8
#define ARG_REGS 5
#define GEN_SHIFT 48        /* a pointer's generation sits above its address */
#define GEN_MAX 32767       /* 15 bits: the top bit of a word is what makes it Undefined */
#define HEADER 16           /* a block starts with its size and generation, then its length */
#define MIN_BLOCK 32
#define MIN_CLASS 5         /* MIN_BLOCK is 2^5 */
#define HEAP_STATE 512      /* one word per power of two, whose first words are free: word 0 is the bump pointer */

enum { V_VALUE, V_BORROW };

/* A local or parameter: a value in the frame, or a slot holding the address of what it borrows, followed by the length if it has no fixed one. */
typedef struct {
    const char *name;
    Type *type;
    int kind;
    int64_t off;
    int64_t lo_instr;   /* the instruction index where this local came into scope, for -g */
} Local;

/* The debug sidecar (-g): one row per record type. Instruction indices are body-relative while
   generating and shifted by the startup block's length when the sidecar is written. */
typedef struct {
    int64_t instr;
    int file, line, col;
} DbgLine;

typedef struct {
    int64_t entry, lo, hi;
    int file, line;
    const char *name;
} DbgFun;

typedef struct {
    int64_t lo, hi;
    int base;           /* a register, or -1 for an absolute data address */
    int64_t off, size;
    char tag[40];
    const char *name;
} DbgVar;

typedef struct {
    Node *program;
    char *out;
    size_t out_len;
    size_t out_cap;
    int emitting;
    int labels;
    Local locals[MAX_LOCALS];
    int local_count;
    int64_t local_top;
    int64_t max_locals;
    int spill_top;
    int max_spill;
    int max_out;
    int64_t frame;
    int return_label;
    int break_label;
    int continue_label;
    int64_t hidden_slot;
    Type *return_type;
    int uses_copy;
    int uses_clear;
    int uses_alloc;
    int uses_free;
    int uses_dead;
    int copy_label;
    int clear_label;
    int alloc_label;
    int free_label;
    int dead_label;
    int64_t strings_base;
    char *strings;
    int64_t strings_len;
    int64_t io;
    int64_t *frames;    /* each function's frame, by index, measured before anything is written */
    int *calls_from;    /* who calls whom, one entry per call, as found while measuring */
    int *calls_to;
    int call_count;
    int call_cap;
    int current_fn;
    int collecting;
    /* -g: debug-info collection. All instruction counts are body-relative; the startup block,
       which is emitted last but placed first, is counted into startup_instr and added on output. */
    int gen_dbg;
    int dbg_startup;        /* 1 while gen_startup runs: count into startup_instr, record nothing */
    int64_t body_instr;     /* code instructions emitted in the body so far (0-based next index) */
    int64_t startup_instr;  /* code instructions in the startup block */
    int64_t runtime_start;  /* body_instr where the runtime helpers begin (the last fun's hi) */
    const char *cur_file;   /* the source position the next instruction will be tagged with */
    int cur_line, cur_col;
    const char *dbg_files[DBG_MAX_FILES];
    int dbg_file_count;
    DbgLine *dlines; int dline_count; int dline_cap;
    DbgFun *dfuns; int dfun_count; int dfun_cap;
    DbgVar *dvars; int dvar_count; int dvar_cap;
} Gen;

static void gen_expr(Gen *g, Node *n, int d, Type *want);
static void gen_addr(Gen *g, Node *n, int d);
static void gen_statement(Gen *g, Node *n);
static void gen_block(Gen *g, const Node *block);
static void gen_dead(Gen *g, int reg);
static int64_t size_of(Gen *g, const Node *at, const Type *t);

static Type WORD_I64 = {TY_I64, NULL, 0, NULL, 0, 0, 0, 0};

/* fail
 *
 *   static void fail(const Gen *g, const Node *n, const char *message);
 *
 * Reports something the compiler cannot generate yet, or that a host call cannot express.
 *
 * Parameters
 *   g       - the generator
 *   n       - where
 *   message - what is wrong
 *
 * Return value
 *   Does not return.
 */
static void fail(const Gen *g, const Node *n, const char *message)
{
    (void)g;
    mf_error(n->file, n->line, n->col, message, NULL);
}

/* dbg_file_id
 *
 *   static int dbg_file_id(Gen *g, const char *path);
 *
 * The small integer naming a source file in the sidecar (-g), adding it to the table the first
 * time it is seen.
 *
 * Parameters
 *   g    - the generator
 *   path - the source file's path, as the lexer interned it
 *
 * Return value
 *   The file's id, from 0. Paths past DBG_MAX_FILES all share id 0.
 */
static int dbg_file_id(Gen *g, const char *path)
{
    int i;
    for (i = 0; i < g->dbg_file_count; i = i + 1) {
        if (g->dbg_files[i] == path || strcmp(g->dbg_files[i], path) == 0) {
            return i;
        }
    }
    if (g->dbg_file_count < DBG_MAX_FILES) {
        g->dbg_files[g->dbg_file_count] = path;
        g->dbg_file_count = g->dbg_file_count + 1;
        return g->dbg_file_count - 1;
    }
    return 0;
}

/* dbg_at
 *
 *   static void dbg_at(Gen *g, const Node *n);
 *
 * Remembers the source position that following instructions came from, so out_text can tag them
 * in the line table (-g).
 *
 * Parameters
 *   g - the generator
 *   n - the node being generated, or NULL; one with no file leaves the position unchanged
 *
 * Return value
 *   None.
 */
static void dbg_at(Gen *g, const Node *n)
{
    if (!g->gen_dbg || n == NULL || n->file == NULL) {
        return;
    }
    g->cur_file = n->file;
    g->cur_line = n->line;
    g->cur_col = n->col;
}

/* dbg_is_instr
 *
 *   static int dbg_is_instr(const char *s);
 *
 * Whether a generated line is a code instruction (as nfas would count it), rather than a label or
 * a blank line. mfc's assembly holds only labels and code instructions below the header: a label
 * is an identifier run ended by ':', everything else with content is an instruction. There is no
 * data section and the header's directives are written straight to the file, not through out_text.
 *
 * Parameters
 *   s - the generated line
 *
 * Return value
 *   1 if it is one 8-byte code instruction, else 0.
 */
static int dbg_is_instr(const char *s)
{
    while (*s == ' ' || *s == '\t') {
        s = s + 1;
    }
    if (*s == 0 || *s == '\n' || *s == '\r' || *s == ';') {
        return 0;
    }
    {
        const char *p = s;
        while ((*p >= 'a' && *p <= 'z') || (*p >= 'A' && *p <= 'Z') || (*p >= '0' && *p <= '9') || *p == '_' || *p == '.') {
            p = p + 1;
        }
        if (p != s && *p == ':') {
            return 0;   /* a label */
        }
    }
    return 1;
}

/* dbg_count_instr
 *
 *   static void dbg_count_instr(Gen *g, const char *text);
 *
 * Accounts for one emitted line in the -g line table: records the source span of a code
 * instruction and advances the instruction counter for the current phase (body or startup).
 *
 * Parameters
 *   g    - the generator
 *   text - the line about to be written
 *
 * Return value
 *   None.
 */
static void dbg_count_instr(Gen *g, const char *text)
{
    if (!g->gen_dbg || !dbg_is_instr(text)) {
        return;
    }
    if (g->dbg_startup) {
        g->startup_instr = g->startup_instr + 1;
        return;
    }
    if (g->cur_file != NULL) {
        if (g->dline_count == g->dline_cap) {
            g->dline_cap = g->dline_cap == 0 ? 256 : g->dline_cap * 2;
            g->dlines = realloc(g->dlines, (size_t)g->dline_cap * sizeof(DbgLine));
            if (g->dlines == NULL) {
                fprintf(stderr, "out of memory\n");
                exit(1);
            }
        }
        g->dlines[g->dline_count].instr = g->body_instr;
        g->dlines[g->dline_count].file = dbg_file_id(g, g->cur_file);
        g->dlines[g->dline_count].line = g->cur_line;
        g->dlines[g->dline_count].col = g->cur_col;
        g->dline_count = g->dline_count + 1;
    }
    g->body_instr = g->body_instr + 1;
}

/* out_text
 *
 *   static void out_text(Gen *g, const char *text);
 *
 * Adds text to the output, unless this is the measuring pass.
 *
 * Parameters
 *   g    - the generator
 *   text - the text
 *
 * Return value
 *   None.
 *
 * Errors
 *   Exits with status 1 if memory runs out.
 */
static void out_text(Gen *g, const char *text)
{
    size_t len = strlen(text);
    if (!g->emitting) {
        return;
    }
    dbg_count_instr(g, text);
    if (g->out_len + len + 1 > g->out_cap) {
        g->out_cap = (g->out_len + len + 1) * 2;
        g->out = realloc(g->out, g->out_cap);
        if (g->out == NULL) {
            fprintf(stderr, "out of memory\n");
            exit(1);
        }
    }
    memcpy(g->out + g->out_len, text, len + 1);
    g->out_len = g->out_len + len;
}

/* op3
 *
 *   static void op3(Gen *g, const char *op, int a, int b, int c);
 *
 * Writes a three-register instruction.
 *
 * Parameters
 *   g       - the generator
 *   op      - the instruction
 *   a, b, c - the registers
 *
 * Return value
 *   None.
 *
 * Example
 *   op3(g, "add", 6, 6, 7) writes add r6, r6, r7.
 */
static void op3(Gen *g, const char *op, int a, int b, int c)
{
    char line[80];
    snprintf(line, sizeof line, "    %s r%d, r%d, r%d\n", op, a, b, c);
    out_text(g, line);
}

/* op2
 *
 *   static void op2(Gen *g, const char *op, int a, int b);
 *
 * Writes a two-register instruction.
 *
 * Parameters
 *   g    - the generator
 *   op   - the instruction
 *   a, b - the registers
 *
 * Return value
 *   None.
 */
static void op2(Gen *g, const char *op, int a, int b)
{
    char line[80];
    snprintf(line, sizeof line, "    %s r%d, r%d\n", op, a, b);
    out_text(g, line);
}

/* mem
 *
 *   static void mem(Gen *g, const char *op, int value, int base, int64_t off);
 *
 * Writes a load or a store.
 *
 * Parameters
 *   g     - the generator
 *   op    - the instruction
 *   value - the register loaded or stored
 *   base  - the register holding the address
 *   off   - added to the address
 *
 * Return value
 *   None.
 */
static void mem(Gen *g, const char *op, int value, int base, int64_t off)
{
    char line[80];
    snprintf(line, sizeof line, "    %s r%d, r%d, %lld\n", op, value, base, (long long)off);
    out_text(g, line);
}

/* li
 *
 *   static void li(Gen *g, int reg, int64_t value);
 *
 * Loads a value that fits a signed 32 bits, which is all the instruction can hold.
 *
 * Parameters
 *   g     - the generator
 *   reg   - the register
 *   value - the value
 *
 * Return value
 *   None.
 */
static void li(Gen *g, int reg, int64_t value)
{
    char line[80];
    snprintf(line, sizeof line, "    li r%d, %lld\n", reg, (long long)value);
    out_text(g, line);
}

/* load_const
 *
 *   static void load_const(Gen *g, int reg, uint64_t value);
 *
 * Loads any 64-bit value, building one too large for li from its two halves.
 *
 * Parameters
 *   g     - the generator
 *   reg   - the register. It cannot be r12 or r13
 *   value - the value
 *
 * Return value
 *   None. r12 and r13 are clobbered for a large value.
 */
static void load_const(Gen *g, int reg, uint64_t value)
{
    int64_t s = (int64_t)value;
    int64_t high;
    int64_t low;
    if (s >= -2147483647LL - 1 && s <= 2147483647LL) {
        li(g, reg, s);
        return;
    }
    high = (int64_t)(int32_t)(uint32_t)(value >> 32);
    low = (int64_t)(int32_t)(uint32_t)value;
    li(g, reg, high);
    li(g, 12, 32);
    op3(g, "shl", reg, reg, 12);
    li(g, 13, low);
    op2(g, "zext32", 13, 13);
    op3(g, "or", reg, reg, 13);
}

/* new_label
 *
 *   static int new_label(Gen *g);
 *
 * Takes a new label number. Both passes over a function take the same numbers.
 *
 * Parameters
 *   g - the generator
 *
 * Return value
 *   The number.
 */
static int new_label(Gen *g)
{
    g->labels = g->labels + 1;
    return g->labels;
}

/* place
 *
 *   static void place(Gen *g, int label);
 *
 * Puts a label here.
 *
 * Parameters
 *   g     - the generator
 *   label - the label
 *
 * Return value
 *   None.
 */
static void place(Gen *g, int label)
{
    char line[40];
    snprintf(line, sizeof line, "L%d:\n", label);
    out_text(g, line);
}

/* jump
 *
 *   static void jump(Gen *g, int label);
 *
 * Writes a jump to a label.
 *
 * Parameters
 *   g     - the generator
 *   label - the label
 *
 * Return value
 *   None.
 */
static void jump(Gen *g, int label)
{
    char line[40];
    snprintf(line, sizeof line, "    jmp L%d\n", label);
    out_text(g, line);
}

/* branch
 *
 *   static void branch(Gen *g, int reg, int label);
 *
 * Writes a jump taken if a register is not zero.
 *
 * Parameters
 *   g     - the generator
 *   reg   - the register
 *   label - the label
 *
 * Return value
 *   None.
 */
static void branch(Gen *g, int reg, int label)
{
    char line[40];
    snprintf(line, sizeof line, "    bnz r%d, L%d\n", reg, label);
    out_text(g, line);
}

/* jal
 *
 *   static void jal(Gen *g, int label);
 *
 * Writes a call to a label, with the return address in r15.
 *
 * Parameters
 *   g     - the generator
 *   label - the label
 *
 * Return value
 *   None.
 */
static void jal(Gen *g, int label)
{
    char line[40];
    snprintf(line, sizeof line, "    jal r15, L%d\n", label);
    out_text(g, line);
}

/* temp
 *
 *   static int temp(int d);
 *
 * Gives the register of a depth of expression.
 *
 * Parameters
 *   d - the depth, from 0 to TEMPS - 1
 *
 * Return value
 *   The register, r6 to r11.
 */
static int temp(int d)
{
    return 6 + d;
}

/* undefined_word
 *
 *   static void undefined_word(Gen *g, int reg);
 *
 * Loads the word that means Undefined, -2^63, in as few instructions as it can be done.
 *
 * Parameters
 *   g   - the generator
 *   reg - the register. It cannot be r12
 *
 * Return value
 *   None. r12 is clobbered.
 */
static void undefined_word(Gen *g, int reg)
{
    li(g, reg, 1);
    li(g, 12, 63);
    op3(g, "shl", reg, reg, 12);
}

/* is_signed_type
 *
 *   static int is_signed_type(const Type *t);
 *
 * Tests for a signed integer type.
 *
 * Parameters
 *   t - the type
 *
 * Return value
 *   1 for i8 to i64, otherwise 0.
 */
static int is_signed_type(const Type *t)
{
    return t->kind == TY_I8 || t->kind == TY_I16 || t->kind == TY_I32 || t->kind == TY_I64;
}

/* is_big
 *
 *   static int is_big(const Type *t);
 *
 * Tests for a type too large for a register, which is handled by its address.
 *
 * Parameters
 *   t - the type
 *
 * Return value
 *   1 for an array or a struct, otherwise 0.
 */
static int is_big(const Type *t)
{
    return t->kind == TY_ARRAY || t->kind == TY_STRUCT;
}

/* align_of
 *
 *   static int64_t align_of(Gen *g, const Node *at, const Type *t);
 *
 * Gives the alignment of a type: its size for a scalar, the largest member's for an array or a struct.
 *
 * Parameters
 *   g  - the generator
 *   at - where, for an error
 *   t  - the type
 *
 * Return value
 *   The alignment in bytes.
 */
static int64_t align_of(Gen *g, const Node *at, const Type *t)
{
    if (t->kind == TY_ARRAY) {
        return align_of(g, at, t->elem);
    }
    if (t->kind == TY_STRUCT) {
        int64_t best = 1;
        const Node *f;
        for (f = t->def->a; f != NULL; f = f->next) {
            int64_t a = align_of(g, at, f->type);
            if (a > best) {
                best = a;
            }
        }
        return best;
    }
    return size_of(g, at, t);
}

/* field_offset
 *
 *   static int64_t field_offset(Gen *g, const Node *at, const Type *t, const char *name, int64_t *size);
 *
 * Lays out a struct as C would, each field at the next multiple of its alignment. It gives a field's offset, or the size of the whole.
 *
 * Parameters
 *   g    - the generator
 *   at   - where, for an error
 *   t    - the struct
 *   name - the field, or NULL to measure the whole
 *   size - receives the size of the whole, if not NULL
 *
 * Return value
 *   The field's offset, or 0 with no name.
 */
static int64_t field_offset(Gen *g, const Node *at, const Type *t, const char *name, int64_t *size)
{
    int64_t off = 0;
    int64_t align = align_of(g, at, t);
    const Node *f;
    for (f = t->def->a; f != NULL; f = f->next) {
        int64_t a = align_of(g, at, f->type);
        off = (off + a - 1) / a * a;
        if (name != NULL && strcmp(f->text, name) == 0) {
            return off;
        }
        off = off + size_of(g, at, f->type);
    }
    if (size != NULL) {
        *size = (off + align - 1) / align * align;
    }
    return 0;
}

/* size_of
 *
 *   static int64_t size_of(Gen *g, const Node *at, const Type *t);
 *
 * Gives the size of a type in memory.
 *
 * Parameters
 *   g  - the generator
 *   at - where, for an error
 *   t  - the type
 *
 * Return value
 *   The size in bytes.
 *
 * Errors
 *   A compile error for an array with no fixed size, or one too large to address.
 */
static int64_t size_of(Gen *g, const Node *at, const Type *t)
{
    int64_t s;
    switch (t->kind) {
    case TY_I8: case TY_U8: case TY_BOOL:
        return 1;
    case TY_I16: case TY_U16:
        return 2;
    case TY_I32: case TY_U32:
        return 4;
    case TY_ARRAY:
        if (t->len < 0) {
            fail(g, at, "an array with no fixed size cannot be copied whole");
        }
        s = size_of(g, at, t->elem);
        if (s != 0 && t->len > 2147483647LL / s) {
            fail(g, at, "this array is too large");
        }
        return s * t->len;
    case TY_STRUCT:
        s = 0;
        field_offset(g, at, t, NULL, &s);
        return s;
    default:
        return WORD;
    }
}

/* load_typed
 *
 *   static void load_typed(Gen *g, int reg, int base, int64_t off, const Type *t, int known);
 *
 * Loads a scalar. A narrow signed type's reserved value becomes the word for Undefined, unless the checker proved it is not there.
 *
 * Parameters
 *   g    - the generator
 *   reg  - the register loaded. It cannot be r12 or r13
 *   base - the register holding the address
 *   off  - added to the address
 *   t    - the type
 *   known - 1 if the checker proved the value is not Undefined, so the translation can be left out
 *
 * Return value
 *   None. r12 and r13 are clobbered for a narrow signed type.
 */
static void load_typed(Gen *g, int reg, int base, int64_t off, const Type *t, int known)
{
    int64_t lowest = 0;
    const char *extend = NULL;
    switch (t->kind) {
    case TY_U8: case TY_BOOL: mem(g, "load8", reg, base, off); return;
    case TY_U16: mem(g, "load16", reg, base, off); return;
    case TY_U32: mem(g, "load32", reg, base, off); return;
    case TY_I8: mem(g, "load8", reg, base, off); extend = "sext8"; lowest = -128; break;
    case TY_I16: mem(g, "load16", reg, base, off); extend = "sext16"; lowest = -32768; break;
    case TY_I32: mem(g, "load32", reg, base, off); extend = "sext32"; lowest = -2147483647LL - 1; break;
    default: mem(g, "load64", reg, base, off); return;
    }
    op2(g, extend, reg, reg);
    if (!known) {
        int done = new_label(g);
        li(g, 12, lowest);
        op3(g, "sub", 13, reg, 12);
        branch(g, 13, done);
        undefined_word(g, reg);
        place(g, done);
    }
}

/* store_typed
 *
 *   static void store_typed(Gen *g, int reg, int base, int64_t off, const Type *t, int known);
 *
 * Stores a scalar. The word for Undefined becomes a narrow signed type's reserved value, unless the checker proved the value is not Undefined.
 *
 * Parameters
 *   g    - the generator
 *   reg  - the register stored, which may be changed. It cannot be r12 or r13
 *   base - the register holding the address. It cannot be r12 or r13
 *   off  - added to the address
 *   t    - the type
 *   known - 1 if the checker proved the value is not Undefined
 *
 * Return value
 *   None. r12 and r13 are clobbered for a narrow signed type.
 */
static void store_typed(Gen *g, int reg, int base, int64_t off, const Type *t, int known)
{
    int64_t lowest = 0;
    const char *op = NULL;
    switch (t->kind) {
    case TY_U8: case TY_BOOL: mem(g, "store8", reg, base, off); return;
    case TY_U16: mem(g, "store16", reg, base, off); return;
    case TY_U32: mem(g, "store32", reg, base, off); return;
    case TY_I8: op = "store8"; lowest = -128; break;
    case TY_I16: op = "store16"; lowest = -32768; break;
    case TY_I32: op = "store32"; lowest = -2147483647LL - 1; break;
    default: mem(g, "store64", reg, base, off); return;
    }
    if (known) {
        mem(g, op, reg, base, off);
        return;
    }
    {
        int done = new_label(g);
        undefined_word(g, 13);
        op3(g, "sub", 13, reg, 13);
        branch(g, 13, done);
        li(g, reg, lowest);
        place(g, done);
        mem(g, op, reg, base, off);
    }
}

/* fit_signed
 *
 *   static void fit_signed(Gen *g, int reg, const Type *t);
 *
 * Makes a word Undefined if it is outside a narrow signed type. The word for Undefined is outside every one of them, so it stays.
 *
 * Parameters
 *   g   - the generator
 *   reg - the register. It cannot be r12 or r13
 *   t   - the type. Nothing is done for i64
 *
 * Return value
 *   None. r12 and r13 are clobbered.
 */
static void fit_signed(Gen *g, int reg, const Type *t)
{
    int64_t most;
    int bad;
    int done;
    switch (t->kind) {
    case TY_I8: most = 127; break;
    case TY_I16: most = 32767; break;
    case TY_I32: most = 2147483647LL; break;
    default: return;
    }
    bad = new_label(g);
    done = new_label(g);
    li(g, 12, most);
    op3(g, "slt", 13, 12, reg);
    branch(g, 13, bad);
    li(g, 12, -most);
    op3(g, "slt", 13, reg, 12);
    branch(g, 13, bad);
    jump(g, done);
    place(g, bad);
    undefined_word(g, reg);
    place(g, done);
}

/* wrap_unsigned
 *
 *   static void wrap_unsigned(Gen *g, int reg, const Type *t);
 *
 * Keeps the low bits of a word that belong to an unsigned type.
 *
 * Parameters
 *   g   - the generator
 *   reg - the register
 *   t   - the type. Nothing is done for u64
 *
 * Return value
 *   None. r12 is clobbered.
 */
static void wrap_unsigned(Gen *g, int reg, const Type *t)
{
    switch (t->kind) {
    case TY_U8: li(g, 12, 255); op3(g, "and", reg, reg, 12); return;
    case TY_U16: li(g, 12, 65535); op3(g, "and", reg, reg, 12); return;
    case TY_U32: op2(g, "zext32", reg, reg); return;
    default: return;
    }
}

/* take_spill
 *
 *   static int64_t take_spill(Gen *g);
 *
 * Takes a spill slot, for a word to be kept while something else is worked out. Give it back with spill_top - 1.
 *
 * Parameters
 *   g - the generator
 *
 * Return value
 *   The slot's offset from the stack pointer.
 */
static int64_t take_spill(Gen *g)
{
    int64_t off = (int64_t)g->max_out * WORD + g->max_locals + (int64_t)g->spill_top * WORD;
    g->spill_top = g->spill_top + 1;
    if (g->spill_top > g->max_spill) {
        g->max_spill = g->spill_top;
    }
    return off;
}

/* take_local
 *
 *   static int64_t take_local(Gen *g, const Node *at, int64_t size);
 *
 * Takes room among the locals, until the end of the block.
 *
 * Parameters
 *   g    - the generator
 *   at   - where, for an error
 *   size - how many bytes
 *
 * Return value
 *   Its offset from the start of the locals.
 *
 * Errors
 *   A compile error if a frame would not fit.
 */
static int64_t take_local(Gen *g, const Node *at, int64_t size)
{
    int64_t off = g->local_top;
    g->local_top = off + (size + WORD - 1) / WORD * WORD;
    if (g->local_top > 1073741824LL) {
        fail(g, at, "this function's locals are too large");
    }
    if (g->local_top > g->max_locals && !g->emitting) {
        g->max_locals = g->local_top;
    }
    return off;
}

/* add_local
 *
 *   static Local *add_local(Gen *g, const Node *at, const char *name, Type *type, int kind, int64_t size);
 *
 * Declares a local or a parameter.
 *
 * Parameters
 *   g    - the generator
 *   at   - where, for an error
 *   name - its name
 *   type - its type
 *   kind - V_VALUE or V_BORROW
 *   size - how many bytes of the frame it needs
 *
 * Return value
 *   The local.
 *
 * Errors
 *   A compile error for too many in scope.
 */
static Local *add_local(Gen *g, const Node *at, const char *name, Type *type, int kind, int64_t size)
{
    Local *l;
    if (g->local_count == MAX_LOCALS) {
        fail(g, at, "too many variables in scope");
    }
    l = &g->locals[g->local_count];
    g->local_count = g->local_count + 1;
    l->name = name;
    l->type = type;
    l->kind = kind;
    l->off = take_local(g, at, size);
    l->lo_instr = g->body_instr;
    return l;
}

/* find_local
 *
 *   static const Local *find_local(const Gen *g, const char *name);
 *
 * Looks up a local, the innermost first.
 *
 * Parameters
 *   g    - the generator
 *   name - its name
 *
 * Return value
 *   The local, or NULL if the name is a global.
 */
static const Local *find_local(const Gen *g, const char *name)
{
    int i;
    for (i = g->local_count - 1; i >= 0; i = i - 1) {
        if (strcmp(g->locals[i].name, name) == 0) {
            return &g->locals[i];
        }
    }
    return NULL;
}

/* find_item
 *
 *   static const Node *find_item(const Gen *g, NodeKind kind, const char *name);
 *
 * Finds a top-level item by name.
 *
 * Parameters
 *   g    - the generator
 *   kind - the kind of item
 *   name - its name
 *
 * Return value
 *   The item, or NULL.
 */
static const Node *find_item(const Gen *g, NodeKind kind, const char *name)
{
    const Node *n;
    for (n = g->program->a; n != NULL; n = n->next) {
        if (n->kind == kind && strcmp(n->text, name) == 0) {
            return n;
        }
    }
    return NULL;
}

/* frame_off
 *
 *   static int64_t frame_off(const Gen *g, const Local *l);
 *
 * Gives a local's offset from the stack pointer.
 *
 * Parameters
 *   g - the generator
 *   l - the local
 *
 * Return value
 *   The offset.
 */
static int64_t frame_off(const Gen *g, const Local *l)
{
    return (int64_t)g->max_out * WORD + l->off;
}

/* dbg_type_tag
 *
 *   static void dbg_type_tag(char *out, size_t n, const Local *l);
 *
 * The rendering tag the sidecar gives a local's type: a width for a scalar, ptr for an address,
 * and @name for a struct. A borrow's slot holds the address of what it names, so it is a ptr.
 *
 * Parameters
 *   out - receives the tag
 *   n   - its room, in bytes
 *   l   - the local
 *
 * Return value
 *   None.
 */
static void dbg_type_tag(char *out, size_t n, const Local *l)
{
    const Type *t = l->type;
    const char *s = "u64";
    if (l->kind == V_BORROW) {
        s = "ptr";
    } else {
        switch (t->kind) {
        case TY_I8: s = "i8"; break;
        case TY_I16: s = "i16"; break;
        case TY_I32: s = "i32"; break;
        case TY_I64: s = "i64"; break;
        case TY_U8: s = "u8"; break;
        case TY_U16: s = "u16"; break;
        case TY_U32: s = "u32"; break;
        case TY_U64: s = "u64"; break;
        case TY_F64: s = "f64"; break;
        case TY_BOOL: s = "u8"; break;
        case TY_PTR: s = "ptr"; break;
        case TY_STRUCT:
            snprintf(out, n, "@%s", t->def != NULL ? t->def->text : "struct");
            return;
        case TY_ARRAY: s = "ptr"; break;   /* an inline array: shown by its address */
        default: s = "u64"; break;
        }
    }
    snprintf(out, n, "%s", s);
}

/* dbg_flush_vars
 *
 *   static void dbg_flush_vars(Gen *g, int keep);
 *
 * When a scope ends, records a var line for every local above `keep` that holds a named value:
 * its slot at r14 + frame_off, live over [lo_instr, now). mfc keeps every local in memory, so the
 * convention's frame pointer, r14, is the base of each.
 *
 * Parameters
 *   g    - the generator
 *   keep - how many locals remain in scope; those at this index and above are leaving
 *
 * Return value
 *   None.
 */
static void dbg_flush_vars(Gen *g, int keep)
{
    int i;
    if (!g->gen_dbg || !g->emitting) {
        return;
    }
    for (i = g->local_count - 1; i >= keep; i = i - 1) {
        const Local *l = &g->locals[i];
        DbgVar *v;
        if (l->name == NULL || l->lo_instr >= g->body_instr) {
            continue;   /* unnamed spill, or a slot no instruction ever saw live */
        }
        if (g->dvar_count == g->dvar_cap) {
            g->dvar_cap = g->dvar_cap == 0 ? 64 : g->dvar_cap * 2;
            g->dvars = realloc(g->dvars, (size_t)g->dvar_cap * sizeof(DbgVar));
            if (g->dvars == NULL) {
                fprintf(stderr, "out of memory\n");
                exit(1);
            }
        }
        v = &g->dvars[g->dvar_count];
        v->lo = l->lo_instr;
        v->hi = g->body_instr;
        v->base = 14;
        v->off = frame_off(g, l);
        v->size = l->kind == V_BORROW ? WORD : size_of(g, g->program, l->type);
        v->name = l->name;
        dbg_type_tag(v->tag, sizeof v->tag, l);
        g->dvar_count = g->dvar_count + 1;
    }
}

/* dbg_record_fun
 *
 *   static void dbg_record_fun(Gen *g, const Node *f);
 *
 * Records a fun line as a function's label is written: its entry is the body-relative index of
 * the instruction that follows the label. hi is filled in once the next function's entry is known.
 *
 * Parameters
 *   g - the generator
 *   f - the N_FUNC whose label was just emitted
 *
 * Return value
 *   None.
 */
static void dbg_record_fun(Gen *g, const Node *f)
{
    DbgFun *fn;
    if (!g->gen_dbg || !g->emitting) {
        return;
    }
    if (g->dfun_count == g->dfun_cap) {
        g->dfun_cap = g->dfun_cap == 0 ? 16 : g->dfun_cap * 2;
        g->dfuns = realloc(g->dfuns, (size_t)g->dfun_cap * sizeof(DbgFun));
        if (g->dfuns == NULL) {
            fprintf(stderr, "out of memory\n");
            exit(1);
        }
    }
    fn = &g->dfuns[g->dfun_count];
    fn->entry = g->body_instr;
    fn->lo = g->body_instr;
    fn->hi = g->body_instr;   /* patched to the next function's entry, or runtime_start */
    fn->file = dbg_file_id(g, f->file);
    fn->line = f->line;
    fn->name = f->text;
    g->dfun_count = g->dfun_count + 1;
}

/* is_const
 *
 *   static int is_const(const Node *n);
 *
 * Tests for an expression of number literals alone, which the checker has already shown to fit.
 *
 * Parameters
 *   n - the expression
 *
 * Return value
 *   1 if it can be worked out now, otherwise 0.
 */
static int is_const(const Node *n)
{
    if (n->kind == N_INT || n->kind == N_CHAR) {
        return 1;
    }
    if (n->kind == N_UNARY) {
        return strcmp(n->text, "-") == 0 && is_const(n->a);
    }
    if (n->kind == N_BINARY) {
        return strchr("+-*/%", n->text[0]) != NULL && n->text[1] == 0 && is_const(n->a) && is_const(n->b);
    }
    return 0;
}

/* const_value
 *
 *   static int64_t const_value(const Node *n);
 *
 * Works out an expression is_const accepted. The checker refused anything that divides by zero or does not fit.
 *
 * Parameters
 *   n - the expression
 *
 * Return value
 *   Its value. A literal above 2^63 - 1 comes back as the same 64 bits.
 */
static int64_t const_value(const Node *n)
{
    int64_t a;
    int64_t b;
    if (n->kind == N_INT || n->kind == N_CHAR) {
        return (int64_t)n->value;
    }
    if (n->kind == N_UNARY) {
        return -const_value(n->a);
    }
    a = const_value(n->a);
    b = const_value(n->b);
    switch (n->text[0]) {
    case '+': return a + b;
    case '-': return a - b;
    case '*': return a * b;
    case '/': return a / b;
    default: return a % b;
    }
}

/* float_bits
 *
 *   static uint64_t float_bits(double d);
 *
 * Gives the IEEE encoding of a number, which is how a float sits in a register.
 *
 * Parameters
 *   d - the number
 *
 * Return value
 *   Its 64 bits.
 */
static uint64_t float_bits(double d)
{
    uint64_t bits;
    memcpy(&bits, &d, sizeof bits);
    return bits;
}

/* add_string
 *
 *   static int64_t add_string(Gen *g, const char *text, int64_t len);
 *
 * Puts a string's bytes in the string table, sharing them with an identical one.
 *
 * Parameters
 *   g    - the generator
 *   text - the bytes
 *   len  - how many
 *
 * Return value
 *   Its offset in the table.
 */
static int64_t add_string(Gen *g, const char *text, int64_t len)
{
    int64_t i;
    for (i = 0; i + len <= g->strings_len; i = i + 1) {
        if (memcmp(g->strings + i, text, (size_t)len) == 0) {
            return i;
        }
    }
    g->strings = realloc(g->strings, (size_t)(g->strings_len + len + 1));
    if (g->strings == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    memcpy(g->strings + g->strings_len, text, (size_t)len);
    i = g->strings_len;
    g->strings_len = g->strings_len + len;
    return i;
}

/* second
 *
 *   static int second(Gen *g, Node *n, int d, Type *want);
 *
 * Works out a second value while temp(d) holds the first. When the temporaries have run out it spills the first, and the second lands in r5.
 *
 * Parameters
 *   g    - the generator
 *   n    - the expression
 *   d    - the first value's depth
 *   want - the type it should take, for a literal
 *
 * Return value
 *   The register holding the second value.
 */
static int second(Gen *g, Node *n, int d, Type *want)
{
    int64_t slot;
    if (d + 1 < TEMPS) {
        gen_expr(g, n, d + 1, want);
        return temp(d + 1);
    }
    slot = take_spill(g);
    mem(g, "store64", temp(d), 14, slot);
    gen_expr(g, n, d, want);
    op2(g, "mov", DEEP_REG, temp(d));
    mem(g, "load64", temp(d), 14, slot);
    g->spill_top = g->spill_top - 1;
    return DEEP_REG;
}

/* gen_arith
 *
 *   static void gen_arith(Gen *g, const Node *n, const Type *t, char op, int a, int b, int fits);
 *
 * Writes arithmetic. Signed gives Undefined when the result does not fit or an input was it, unsigned wraps, and floats follow IEEE.
 *
 * Parameters
 *   g  - the generator
 *   n  - where, for an error
 *   t  - the type
 *   op - one of + - * / %
 *   a  - the register of the first value, which receives the result. It cannot be r12 or r13
 *   b  - the register of the second. It cannot be r12 or r13
 *   fits - 1 if the checker proved the result fits, so a narrow signed type needs no range test
 *
 * Return value
 *   None.
 */
static void gen_arith(Gen *g, const Node *n, const Type *t, char op, int a, int b, int fits)
{
    if (t->kind == TY_F64) {
        op3(g, op == '+' ? "fadd" : op == '-' ? "fsub" : op == '*' ? "fmul" : "fdiv", a, a, b);
        return;
    }
    if (is_signed_type(t)) {
        if (op == '/' || op == '%') {
            /* The machine divides the word for Undefined like any other, so it has to be caught. The divisor is proved. */
            int ok = new_label(g);
            int done = new_label(g);
            undefined_word(g, 13);
            op3(g, "sub", 13, a, 13);
            branch(g, 13, ok);
            jump(g, done);
            place(g, ok);
            op3(g, op == '/' ? "divs" : "rems", a, a, b);
            place(g, done);
            return;
        }
        op3(g, op == '+' ? "cadd" : op == '-' ? "csub" : "cmul", a, a, b);
        if (!fits) {
            fit_signed(g, a, t);
        }
        return;
    }
    if (t->kind == TY_U8 || t->kind == TY_U16 || t->kind == TY_U32 || t->kind == TY_U64) {
        switch (op) {
        case '+': op3(g, "add", a, a, b); break;
        case '-': op3(g, "sub", a, a, b); break;
        case '*': op3(g, "mul", a, a, b); break;
        case '/': op3(g, "divu", a, a, b); return;
        default: op3(g, "remu", a, a, b); return;
        }
        wrap_unsigned(g, a, t);
        return;
    }
    fail(g, n, "this arithmetic cannot be generated");
}

/* gen_compare
 *
 *   static void gen_compare(Gen *g, const char *op, const Type *t, int rd, int a, int b);
 *
 * Writes a comparison, giving 1 or 0. Both sides are proved, so neither is Undefined.
 *
 * Parameters
 *   g  - the generator
 *   op - the operator
 *   t  - the type compared
 *   rd - the register receiving the answer
 *   a  - the left register
 *   b  - the right register
 *
 * Return value
 *   None. r12 is clobbered.
 */
static void gen_compare(Gen *g, const char *op, const Type *t, int rd, int a, int b)
{
    int is_float = t->kind == TY_F64;
    const char *less = is_float ? "flt" : is_signed_type(t) ? "slt" : "ltu";
    int flip = 0;
    if (strcmp(op, "==") == 0) {
        op3(g, is_float ? "feq" : "eq", rd, a, b);
    } else if (strcmp(op, "!=") == 0) {
        op3(g, is_float ? "feq" : "eq", rd, a, b);
        flip = 1;
    } else if (strcmp(op, "<") == 0) {
        op3(g, less, rd, a, b);
    } else if (strcmp(op, ">") == 0) {
        op3(g, less, rd, b, a);
    } else if (is_float) {
        /* Not by flipping a less-than: with a NaN every one of these has to be false. */
        if (strcmp(op, "<=") == 0) {
            op3(g, "fle", rd, a, b);
        } else {
            op3(g, "fle", rd, b, a);
        }
    } else if (strcmp(op, "<=") == 0) {
        op3(g, less, rd, b, a);
        flip = 1;
    } else {
        op3(g, less, rd, a, b);
        flip = 1;
    }
    if (flip) {
        li(g, 12, 1);
        op3(g, "xor", rd, rd, 12);
    }
}

/* strip_generation
 *
 *   static void strip_generation(Gen *g, int reg);
 *
 * Turns a pointer into an address, by clearing the generation above it. A pointer used without this is out of bounds, so forgetting it traps.
 *
 * Parameters
 *   g   - the generator
 *   reg - the register
 *
 * Return value
 *   None. r12 is clobbered.
 */
static void strip_generation(Gen *g, int reg)
{
    li(g, 12, 64 - GEN_SHIFT);
    op3(g, "shl", reg, reg, 12);
    op3(g, "shr", reg, reg, 12);
}

/* gen_len
 *
 *   static void gen_len(Gen *g, Node *base, int d);
 *
 * Works out an array's length.
 *
 * Parameters
 *   g    - the generator
 *   base - the array, or a pointer to it
 *   d    - the depth to leave it at
 *
 * Return value
 *   None.
 *
 * Errors
 *   A compile error if the length cannot be found.
 */
static void gen_len(Gen *g, Node *base, int d)
{
    const Type *t = base->type;
    if (t->kind == TY_PTR) {
        t = t->elem;
    }
    if (t->len >= 0) {
        load_const(g, temp(d), (uint64_t)t->len);
        return;
    }
    if (base->kind == N_NAME) {
        const Local *l = find_local(g, base->text);
        if (l != NULL && l->kind == V_BORROW) {
            mem(g, "load64", temp(d), 14, frame_off(g, l) + WORD);
            return;
        }
    }
    if (base->type->kind == TY_PTR || base->kind == N_DEREF) {
        /* Only alloc gives a pointer to an array with no fixed length, and the block holds it just before the array. */
        gen_expr(g, base->type->kind == TY_PTR ? base : base->a, d, NULL);
        strip_generation(g, temp(d));
        mem(g, "load64", temp(d), temp(d), -WORD);
        return;
    }
    fail(g, base, "code generation does not know this array's length");
}

/* gen_addr
 *
 *   static void gen_addr(Gen *g, Node *n, int d);
 *
 * Works out where something is in memory.
 *
 * Parameters
 *   g - the generator
 *   n - a name, an index, a member, a dereference, or a call returning something big
 *   d - the depth to leave the address at
 *
 * Return value
 *   None.
 *
 * Errors
 *   A compile error for anything else.
 */
static void gen_addr(Gen *g, Node *n, int d)
{
    int r = temp(d);
    dbg_at(g, n);
    switch (n->kind) {
    case N_NAME: {
        const Local *l = find_local(g, n->text);
        if (l == NULL) {
            const Node *global = find_item(g, N_GVAR, n->text);
            if (global == NULL) {
                fail(g, n, "this name has no place in memory");
            }
            load_const(g, r, global->value);
        } else if (l->kind == V_BORROW) {
            mem(g, "load64", r, 14, frame_off(g, l));
        } else {
            li(g, 12, frame_off(g, l));
            op3(g, "add", r, 14, 12);
        }
        return;
    }
    case N_INDEX: {
        int64_t size;
        const Type *array = n->a->type;
        int idx;
        if (array->kind == TY_PTR) {
            gen_expr(g, n->a, d, NULL);
            strip_generation(g, r);
            array = array->elem;
        } else {
            gen_addr(g, n->a, d);
        }
        size = size_of(g, n, array->elem);
        idx = second(g, n->b, d, &WORD_I64);
        if (size == 1) {
            op3(g, "add", r, r, idx);
        } else {
            li(g, 12, size);
            op3(g, "mul", 13, idx, 12);
            op3(g, "add", r, r, 13);
        }
        return;
    }
    case N_MEMBER: {
        const Type *t = n->a->type;
        if (t->kind == TY_PTR) {
            gen_expr(g, n->a, d, NULL);
            strip_generation(g, r);
            t = t->elem;
        } else {
            gen_addr(g, n->a, d);
        }
        {
            int64_t off = field_offset(g, n, t, n->text, NULL);
            if (off != 0) {
                li(g, 12, off);
                op3(g, "add", r, r, 12);
            }
        }
        return;
    }
    case N_DEREF:
        gen_expr(g, n->a, d, NULL);
        strip_generation(g, r);
        return;
    case N_CALL:
        gen_expr(g, n, d, NULL);
        return;
    default:
        fail(g, n, "this has no place in memory");
    }
}

/* call_copy
 *
 *   static void call_copy(Gen *g, int dst, int src, int64_t size);
 *
 * Copies a big value with the runtime's byte loop. It uses only r0 to r5 and r15, so temporaries survive it.
 *
 * Parameters
 *   g    - the generator
 *   dst  - the register holding where to
 *   src  - the register holding where from
 *   size - how many bytes
 *
 * Return value
 *   None.
 */
static void call_copy(Gen *g, int dst, int src, int64_t size)
{
    op2(g, "mov", 1, dst);
    op2(g, "mov", 2, src);
    load_const(g, 3, (uint64_t)size);
    g->uses_copy = 1;
    jal(g, g->copy_label);
}

/* call_clear
 *
 *   static void call_clear(Gen *g, int dst, int64_t size);
 *
 * Clears a big value with the runtime's byte loop. It uses only r0 to r5 and r15, so temporaries survive it.
 *
 * Parameters
 *   g    - the generator
 *   dst  - the register holding where
 *   size - how many bytes
 *
 * Return value
 *   None.
 */
static void call_clear(Gen *g, int dst, int64_t size)
{
    op2(g, "mov", 1, dst);
    load_const(g, 2, (uint64_t)size);
    g->uses_clear = 1;
    jal(g, g->clear_label);
}

/* gen_host_call
 *
 *   static void gen_host_call(Gen *g, const Node *n, const Node *def, const int64_t *slots);
 *
 * Loads the registers of a host call from the spill slots its arguments were worked out into, and makes it. With no borrow it is a word call,
 * with values in r1 and r2. With one it is a byte call: a read borrow in r1 and r2, an edit borrow in r3 and r4, and a value in r5.
 *
 * Parameters
 *   g     - the generator
 *   n     - the call
 *   def   - the host function
 *   slots - where each word of the arguments is
 *
 * Return value
 *   None. The answer is in r0.
 *
 * Errors
 *   A compile error for a host function whose parameters do not fit those registers.
 */
static void gen_host_call(Gen *g, const Node *n, const Node *def, const int64_t *slots)
{
    const Node *p;
    int word = 0;
    int borrows = 0;
    int reads = 0;
    int edits = 0;
    int values = 0;
    char line[40];
    for (p = def->b; p != NULL; p = p->next) {
        if (p->flag != PASS_VALUE) {
            borrows = 1;
        }
    }
    if (borrows) {
        li(g, 1, 0);
        li(g, 2, 0);
        li(g, 3, 0);
        li(g, 4, 0);
        li(g, 5, 0);
    }
    for (p = def->b; p != NULL; p = p->next) {
        if (p->flag == PASS_VALUE) {
            if (is_big(p->type)) {
                fail(g, n, "a host function takes a big value by read or edit");
            }
            values = values + 1;
            if (borrows) {
                if (values > 1) {
                    fail(g, n, "a host function with a borrow can take one value");
                }
                mem(g, "load64", 5, 14, slots[word]);
            } else {
                if (values > 2) {
                    fail(g, n, "a host function with no borrow can take two values");
                }
                mem(g, "load64", values, 14, slots[word]);
            }
            word = word + 1;
        } else {
            int base = p->flag == PASS_READ ? 1 : 3;
            if (p->flag == PASS_READ) {
                reads = reads + 1;
            } else {
                edits = edits + 1;
            }
            if (reads > 1 || edits > 1) {
                fail(g, n, "a host function can take one read borrow and one edit borrow");
            }
            mem(g, "load64", base, 14, slots[word]);
            mem(g, "load64", base + 1, 14, slots[word + 1]);
            word = word + 2;
        }
    }
    snprintf(line, sizeof line, "    %s %lld\n", borrows ? "hostio" : "host", (long long)def->value);
    out_text(g, line);
}

/* note_call
 *
 *   static void note_call(Gen *g, int from, int to);
 *
 * Records that one function calls another, for working out how deep the stack can go.
 *
 * Parameters
 *   g    - the generator
 *   from - the caller's index
 *   to   - the callee's index
 *
 * Return value
 *   None.
 *
 * Errors
 *   Exits with status 1 if memory runs out.
 */
static void note_call(Gen *g, int from, int to)
{
    if (g->call_count == g->call_cap) {
        g->call_cap = g->call_cap == 0 ? 64 : g->call_cap * 2;
        g->calls_from = realloc(g->calls_from, (size_t)g->call_cap * sizeof(int));
        g->calls_to = realloc(g->calls_to, (size_t)g->call_cap * sizeof(int));
        if (g->calls_from == NULL || g->calls_to == NULL) {
            fprintf(stderr, "out of memory\n");
            exit(1);
        }
    }
    g->calls_from[g->call_count] = from;
    g->calls_to[g->call_count] = to;
    g->call_count = g->call_count + 1;
}

/* gen_call
 *
 *   static void gen_call(Gen *g, Node *n, int d);
 *
 * Writes a call. Live temporaries are kept in spill slots, as is each argument until they are all known, as working one out can call
 * something else. The first five words go in r1 to r5 and the rest on the stack. A big value goes by its address, and the callee copies it. A
 * borrow is an address, followed by the length if the parameter has no fixed one. A returned struct goes through a hidden first word.
 *
 * Parameters
 *   g - the generator
 *   n - the N_CALL
 *   d - the depth to leave the answer at
 *
 * Return value
 *   None.
 */
static void gen_call(Gen *g, Node *n, int d)
{
    const Node *def;
    int is_host = 0;
    Node *arg;
    const Node *p;
    int i;
    int words = 0;
    int spill_start = g->spill_top;
    int64_t slots[64];
    int64_t saved[TEMPS];
    int64_t hidden = -1;
    if (strcmp(n->text, "free") == 0) {
        gen_expr(g, n->a, d, NULL);
        op2(g, "mov", 1, temp(d));
        g->uses_free = 1;
        jal(g, g->free_label);
        return;
    }
    def = find_item(g, N_FUNC, n->text);
    if (def == NULL) {
        def = find_item(g, N_HOST, n->text);
        is_host = 1;
    }
    for (i = 0; i < d; i = i + 1) {
        saved[i] = take_spill(g);
        mem(g, "store64", temp(i), 14, saved[i]);
    }
    if (is_big(def->a->type)) {
        hidden = take_local(g, n, size_of(g, n, def->a->type));
        slots[0] = take_spill(g);
        li(g, 12, (int64_t)g->max_out * WORD + hidden);
        op3(g, "add", 6, 14, 12);
        mem(g, "store64", 6, 14, slots[0]);
        words = 1;
    }
    p = def->b;
    for (arg = n->a; arg != NULL; arg = arg->next) {
        if (words + 2 > 64) {
            fail(g, n, "this call has too many arguments");
        }
        if (arg->kind == N_STRING) {
            int64_t at = add_string(g, arg->text, (int64_t)arg->value);
            load_const(g, 6, (uint64_t)(g->strings_base + at));
            slots[words] = take_spill(g);
            mem(g, "store64", 6, 14, slots[words]);
            li(g, 6, (int64_t)arg->value);
            slots[words + 1] = take_spill(g);
            mem(g, "store64", 6, 14, slots[words + 1]);
            words = words + 2;
        } else if (p->flag == PASS_VALUE) {
            gen_expr(g, arg, 0, p->type);
            slots[words] = take_spill(g);
            mem(g, "store64", 6, 14, slots[words]);
            words = words + 1;
        } else {
            int wants_len = is_host || (p->type->kind == TY_ARRAY && p->type->len < 0);
            gen_addr(g, arg, 0);
            slots[words] = take_spill(g);
            mem(g, "store64", 6, 14, slots[words]);
            words = words + 1;
            if (wants_len) {
                /* A host is told bytes, and an unsized borrow's length is in elements. */
                if (is_host && arg->type->kind != TY_ARRAY) {
                    li(g, 6, size_of(g, arg, arg->type));
                } else {
                    gen_len(g, arg, 0);
                    if (is_host && size_of(g, arg, arg->type->elem) != 1) {
                        li(g, 12, size_of(g, arg, arg->type->elem));
                        op3(g, "mul", 6, 6, 12);
                    }
                    if (is_host && arg->type->len * size_of(g, arg, arg->type->elem) > g->io && !g->emitting) {
                        g->io = arg->type->len * size_of(g, arg, arg->type->elem);
                    }
                }
                slots[words] = take_spill(g);
                mem(g, "store64", 6, 14, slots[words]);
                words = words + 1;
            }
        }
        p = p->next;
    }
    if (is_host) {
        gen_host_call(g, n, def, hidden >= 0 ? slots + 1 : slots);
    } else {
        char line[40];
        if (g->collecting) {
            note_call(g, g->current_fn, (int)def->value);
        }
        if (words > ARG_REGS && words - ARG_REGS > g->max_out && !g->emitting) {
            g->max_out = words - ARG_REGS;
        }
        for (i = ARG_REGS; i < words; i = i + 1) {
            mem(g, "load64", 13, 14, slots[i]);
            mem(g, "store64", 13, 14, (int64_t)(i - ARG_REGS) * WORD);
        }
        for (i = 0; i < words && i < ARG_REGS; i = i + 1) {
            mem(g, "load64", i + 1, 14, slots[i]);
        }
        snprintf(line, sizeof line, "    jal r15, F%lld\n", (long long)def->value);
        out_text(g, line);
    }
    op2(g, "mov", temp(d), 0);
    for (i = 0; i < d; i = i + 1) {
        mem(g, "load64", temp(i), 14, saved[i]);
    }
    g->spill_top = spill_start;
}

/* gen_cast
 *
 *   static void gen_cast(Gen *g, Node *n, int d);
 *
 * Writes value as type. To an unsigned type it keeps the low bits. To a signed type, what does not fit gives Undefined. An f64 that is a NaN or
 * out of range is what does not fit it, and going to an unsigned type it first goes through ftoi, which stops at the ends of a signed 64 bits.
 *
 * Parameters
 *   g - the generator
 *   n - the N_CAST
 *   d - the depth to leave the answer at
 *
 * Return value
 *   None.
 */
static void gen_cast(Gen *g, Node *n, int d)
{
    int r = temp(d);
    const Type *to = n->type;
    const Type *from = n->a->type;
    Type *want = from->kind == TY_LITERAL ? &WORD_I64 : NULL;
    if (from->kind == TY_LITERAL) {
        from = &WORD_I64;
    }
    gen_expr(g, n->a, d, want);
    if (from->kind == TY_F64) {
        if (to->kind == TY_F64) {
            return;
        }
        if (is_signed_type(to)) {
            int bad = new_label(g);
            int done = new_label(g);
            int ok = new_label(g);
            /* In range means -2^63 < value < 2^63, which leaves out a NaN. Saturating would otherwise give a real number. */
            undefined_word(g, 13);
            op2(g, "itof", 13, 13);
            op3(g, "flt", 13, 13, r);
            branch(g, 13, ok);
            jump(g, bad);
            place(g, ok);
            load_const(g, DEEP_REG, float_bits(9223372036854775808.0));
            op3(g, "flt", 13, r, DEEP_REG);
            branch(g, 13, done);
            place(g, bad);
            undefined_word(g, r);
            {
                int end = new_label(g);
                jump(g, end);
                place(g, done);
                op2(g, "ftoi", r, r);
                fit_signed(g, r, to);
                place(g, end);
            }
            return;
        }
        op2(g, "ftoi", r, r);
        wrap_unsigned(g, r, to);
        return;
    }
    if (to->kind == TY_F64) {
        if (from->kind == TY_U64) {
            /* The top bit would read as a sign. Halve it, keeping a low bit so that it still rounds correctly, and double afterwards. */
            int small = new_label(g);
            int done = new_label(g);
            li(g, 12, 0);
            op3(g, "slt", 13, r, 12);
            branch(g, 13, small);
            op2(g, "itof", r, r);
            jump(g, done);
            place(g, small);
            li(g, 12, 1);
            op3(g, "and", 13, r, 12);
            op3(g, "shr", r, r, 12);
            op3(g, "or", r, r, 13);
            op2(g, "itof", r, r);
            op3(g, "fadd", r, r, r);
            place(g, done);
            return;
        }
        op2(g, "itof", r, r);
        return;
    }
    if (is_signed_type(to)) {
        if (from->kind == TY_U64) {
            int fits = new_label(g);
            li(g, 12, 0);
            op3(g, "slt", 13, r, 12);
            li(g, 12, 1);
            op3(g, "xor", 13, 13, 12);
            branch(g, 13, fits);
            undefined_word(g, r);
            place(g, fits);
        }
        if (!n->proved) {
            fit_signed(g, r, to);
        }
        return;
    }
    wrap_unsigned(g, r, to);
}

/* gen_in
 *
 *   static void gen_in(Gen *g, Node *n, int d);
 *
 * Writes value in from..to, which holds if value >= from and value < to.
 *
 * Parameters
 *   g - the generator
 *   n - the N_IN
 *   d - the depth to leave the answer at
 *
 * Return value
 *   None.
 */
static void gen_in(Gen *g, Node *n, int d)
{
    int r = temp(d);
    int done = new_label(g);
    int next = new_label(g);
    Type *t = n->a->type->kind == TY_LITERAL ? &WORD_I64 : n->a->type;
    int64_t slot;
    gen_expr(g, n->a, d, t);
    slot = take_spill(g);
    mem(g, "store64", r, 14, slot);
    gen_expr(g, n->b, d, t);
    mem(g, "load64", 13, 14, slot);
    op3(g, is_signed_type(t) ? "slt" : "ltu", r, 13, r);
    li(g, 12, 1);
    op3(g, "xor", r, r, 12);
    branch(g, r, next);
    jump(g, done);
    place(g, next);
    gen_expr(g, n->c, d, t);
    mem(g, "load64", 13, 14, slot);
    op3(g, is_signed_type(t) ? "slt" : "ltu", r, 13, r);
    place(g, done);
    g->spill_top = g->spill_top - 1;
}

/* gen_dead
 *
 *   static void gen_dead(Gen *g, int reg);
 *
 * Tests a pointer with the runtime's check, which uses only r0 to r5, r12, r13 and r15, so temporaries survive it.
 *
 * Parameters
 *   g   - the generator
 *   reg - the register holding the pointer
 *
 * Return value
 *   None. r0 is 1 if the pointer is Undefined or what it pointed at has been freed, and otherwise 0.
 */
static void gen_dead(Gen *g, int reg)
{
    op2(g, "mov", 1, reg);
    g->uses_dead = 1;
    jal(g, g->dead_label);
}

/* gen_binary
 *
 *   static void gen_binary(Gen *g, Node *n, int d);
 *
 * Writes a binary operator. The right side of and and or runs only if it is needed.
 *
 * Parameters
 *   g - the generator
 *   n - the N_BINARY
 *   d - the depth to leave the answer at
 *
 * Return value
 *   None.
 */
static void gen_binary(Gen *g, Node *n, int d)
{
    const char *op = n->text;
    int r = temp(d);
    int b;
    if (strcmp(op, "and") == 0 || strcmp(op, "&") == 0) {
        int next = new_label(g);
        int done = new_label(g);
        gen_expr(g, n->a, d, NULL);
        branch(g, r, next);
        jump(g, done);
        place(g, next);
        gen_expr(g, n->b, d, NULL);
        place(g, done);
        return;
    }
    if (strcmp(op, "or") == 0 || strcmp(op, "|") == 0) {
        int done = new_label(g);
        gen_expr(g, n->a, d, NULL);
        branch(g, r, done);
        gen_expr(g, n->b, d, NULL);
        place(g, done);
        return;
    }
    if (n->type->kind == TY_BOOL) {
        Type *t = n->a->type->kind == TY_LITERAL ? n->b->type : n->a->type;
        if (t->kind == TY_LITERAL) {
            t = &WORD_I64;
        }
        gen_expr(g, n->a, d, t);
        b = second(g, n->b, d, t);
        gen_compare(g, op, t, r, r, b);
        return;
    }
    gen_expr(g, n->a, d, n->type);
    b = second(g, n->b, d, n->type);
    gen_arith(g, n, n->type, op[0], r, b, n->proved);
}

/* gen_expr
 *
 *   static void gen_expr(Gen *g, Node *n, int d, Type *want);
 *
 * Works out an expression into temp(d), leaving the temporaries below it alone. A big value is left as its address.
 *
 * Parameters
 *   g    - the generator
 *   n    - the expression
 *   d    - the depth
 *   want - the type a literal or Undefined should take, as it has none of its own, or NULL
 *
 * Return value
 *   None.
 */
static void gen_expr(Gen *g, Node *n, int d, Type *want)
{
    int r = temp(d);
    const Type *t = n->type;
    dbg_at(g, n);
    if (is_const(n)) {
        int64_t value = const_value(n);
        if (want != NULL && want->kind == TY_F64) {
            load_const(g, r, float_bits((double)value));
        } else {
            load_const(g, r, (uint64_t)value);
        }
        return;
    }
    switch (n->kind) {
    case N_FLOAT: {
        double v = strtod(n->text, NULL);
        load_const(g, r, float_bits(v));
        return;
    }
    case N_BOOL:
        li(g, r, (int64_t)n->value);
        return;
    case N_UNDEFINED:
        undefined_word(g, r);
        return;
    case N_NAME: {
        const Local *l = find_local(g, n->text);
        if (l != NULL && l->kind == V_VALUE && !is_big(t)) {
            load_typed(g, r, 14, frame_off(g, l), t, n->proved);
            return;
        }
        gen_addr(g, n, d);
        if (!is_big(t)) {
            load_typed(g, r, r, 0, t, n->proved);
        }
        return;
    }
    case N_MEMBER:
        if (strcmp(n->text, "len") == 0 && (n->a->type->kind == TY_ARRAY || (n->a->type->kind == TY_PTR && n->a->type->elem->kind == TY_ARRAY))) {
            gen_len(g, n->a, d);
            return;
        }
        gen_addr(g, n, d);
        if (!is_big(t)) {
            load_typed(g, r, r, 0, t, n->proved);
        }
        return;
    case N_INDEX:
    case N_DEREF:
        gen_addr(g, n, d);
        if (!is_big(t)) {
            load_typed(g, r, r, 0, t, n->proved);
        }
        return;
    case N_UNARY:
        gen_expr(g, n->a, d, want);
        if (strcmp(n->text, "not") == 0) {
            li(g, 12, 1);
            op3(g, "xor", r, r, 12);
        } else if (t->kind == TY_F64) {
            undefined_word(g, 13);
            op3(g, "xor", r, r, 13);
        } else {
            li(g, 13, 0);
            op3(g, "csub", r, 13, r);
        }
        return;
    case N_BINARY:
        gen_binary(g, n, d);
        return;
    case N_CALL:
        gen_call(g, n, d);
        return;
    case N_CAST:
        gen_cast(g, n, d);
        return;
    case N_ADDR:
        gen_addr(g, n->a, d);
        return;
    case N_IS_UNDEFINED:
        gen_expr(g, n->a, d, NULL);
        if (n->a->type->kind == TY_PTR) {
            gen_dead(g, r);
            op2(g, "mov", r, 0);
            return;
        }
        undefined_word(g, 13);
        op3(g, "eq", r, r, 13);
        return;
    case N_IN:
        gen_in(g, n, d);
        return;
    case N_ALLOC:
        gen_expr(g, n->b, d, &WORD_I64);
        op2(g, "mov", 1, r);
        li(g, 2, size_of(g, n, n->type->elem->elem));
        g->uses_alloc = 1;
        jal(g, g->alloc_label);
        op2(g, "mov", r, 0);
        return;
    default:
        fail(g, n, "this expression cannot be generated");
    }
}

/* gen_leave
 *
 *   static void gen_leave(Gen *g);
 *
 * Jumps to the end of the function, with the answer in r0.
 *
 * Parameters
 *   g - the generator
 *
 * Return value
 *   None.
 */
static void gen_leave(Gen *g)
{
    jump(g, g->return_label);
}

/* gen_value_handled
 *
 *   static void gen_value_handled(Gen *g, Node *stmt, Type *want);
 *
 * Works out the value of a declaration or an assignment into temp(0), then takes its else block, or its skip, if it is Undefined. For a pointer that
 * includes being dead, as what follows treats it as proved.
 *
 * Parameters
 *   g    - the generator
 *   stmt - the N_VAR or N_ASSIGN
 *   want - the type being given a value
 *
 * Return value
 *   None.
 */
static void gen_value_handled(Gen *g, Node *stmt, Type *want)
{
    gen_expr(g, stmt->b, 0, want);
    if (stmt->c != NULL || stmt->flag) {
        int fine = new_label(g);
        if (want->kind == TY_PTR) {
            int handle = new_label(g);
            gen_dead(g, temp(0));
            branch(g, 0, handle);
            jump(g, fine);
            place(g, handle);
        } else {
            undefined_word(g, 13);
            op3(g, "sub", 13, temp(0), 13);
            branch(g, 13, fine);
        }
        if (stmt->c != NULL) {
            gen_block(g, stmt->c);
        } else {
            undefined_word(g, 0);
            gen_leave(g);
        }
        place(g, fine);
    }
}

/* value_known
 *
 *   static int value_known(const Node *stmt);
 *
 * Tests whether the value a declaration or an assignment stores is known not to be Undefined: proved by the checker, or handled by else or skip,
 * which leave before an Undefined value is stored.
 *
 * Parameters
 *   stmt - the N_VAR or N_ASSIGN
 *
 * Return value
 *   1 if it is known, otherwise 0.
 */
static int value_known(const Node *stmt)
{
    return stmt->b->proved || stmt->c != NULL || stmt->flag;
}

/* is_clear
 *
 *   static int is_clear(const Node *stmt, const Type *t);
 *
 * Tests for = 0 given to an array or a struct, which clears all of it.
 *
 * Parameters
 *   stmt - the N_VAR or N_ASSIGN
 *   t    - the type being given a value
 *
 * Return value
 *   1 if it is, otherwise 0.
 */
static int is_clear(const Node *stmt, const Type *t)
{
    return is_big(t) && stmt->b->kind == N_INT;
}

/* gen_var
 *
 *   static void gen_var(Gen *g, Node *n);
 *
 * Writes a local's declaration. The value is worked out first, as it cannot see the new name.
 *
 * Parameters
 *   g - the generator
 *   n - the N_VAR
 *
 * Return value
 *   None.
 */
static void gen_var(Gen *g, Node *n)
{
    Type *t = n->type;
    const Local *l;
    if (n->b == NULL) {
        add_local(g, n, n->text, t, V_VALUE, size_of(g, n, t));
        return;
    }
    if (is_clear(n, t)) {
        l = add_local(g, n, n->text, t, V_VALUE, size_of(g, n, t));
        li(g, 12, frame_off(g, l));
        op3(g, "add", temp(0), 14, 12);
        call_clear(g, temp(0), size_of(g, n, t));
        return;
    }
    gen_value_handled(g, n, t);
    l = add_local(g, n, n->text, t, V_VALUE, size_of(g, n, t));
    if (is_big(t)) {
        li(g, 12, frame_off(g, l));
        op3(g, "add", temp(1), 14, 12);
        call_copy(g, temp(1), temp(0), size_of(g, n, t));
        return;
    }
    store_typed(g, temp(0), 14, frame_off(g, l), t, value_known(n));
}

/* gen_assign
 *
 *   static void gen_assign(Gen *g, Node *n);
 *
 * Writes an assignment. Where it goes is worked out first, as the checker proved it before seeing the value, and a call in the value could change an index.
 *
 * Parameters
 *   g - the generator
 *   n - the N_ASSIGN
 *
 * Return value
 *   None.
 */
static void gen_assign(Gen *g, Node *n)
{
    Type *t = n->a->type;
    const Local *l = n->a->kind == N_NAME ? find_local(g, n->a->text) : NULL;
    int64_t slot;
    if (is_clear(n, t)) {
        gen_addr(g, n->a, 0);
        call_clear(g, temp(0), size_of(g, n, t));
        return;
    }
    if (l != NULL && l->kind == V_VALUE && !is_big(t)) {
        gen_value_handled(g, n, t);
        store_typed(g, temp(0), 14, frame_off(g, l), t, value_known(n));
        return;
    }
    gen_addr(g, n->a, 0);
    slot = take_spill(g);
    mem(g, "store64", temp(0), 14, slot);
    gen_value_handled(g, n, t);
    mem(g, "load64", temp(1), 14, slot);
    g->spill_top = g->spill_top - 1;
    if (is_big(t)) {
        call_copy(g, temp(1), temp(0), size_of(g, n, t));
        return;
    }
    store_typed(g, temp(0), temp(1), 0, t, value_known(n));
}

/* gen_step
 *
 *   static void gen_step(Gen *g, Node *n);
 *
 * Writes ++ or --.
 *
 * Parameters
 *   g - the generator
 *   n - the N_STEP
 *
 * Return value
 *   None.
 */
static void gen_step(Gen *g, Node *n)
{
    const Type *t = n->a->type;
    gen_addr(g, n->a, 0);
    load_typed(g, temp(1), temp(0), 0, t, n->proved);
    li(g, temp(2), 1);
    gen_arith(g, n, t, n->text[0], temp(1), temp(2), n->proved);
    store_typed(g, temp(1), temp(0), 0, t, n->proved);
}

/* gen_if
 *
 *   static void gen_if(Gen *g, Node *n);
 *
 * Writes an if.
 *
 * Parameters
 *   g - the generator
 *   n - the N_IF
 *
 * Return value
 *   None.
 */
static void gen_if(Gen *g, Node *n)
{
    int then_label = new_label(g);
    int else_label = new_label(g);
    int done = new_label(g);
    gen_expr(g, n->a, 0, NULL);
    branch(g, temp(0), then_label);
    jump(g, else_label);
    place(g, then_label);
    gen_block(g, n->b);
    jump(g, done);
    place(g, else_label);
    if (n->c != NULL) {
        gen_statement(g, n->c);
    }
    place(g, done);
}

/* gen_loop
 *
 *   static void gen_loop(Gen *g, Node *cond, Node *update, const Node *body);
 *
 * Writes the part a while and a for share: test, body, update, again.
 *
 * Parameters
 *   g      - the generator
 *   cond   - the condition, or NULL for always
 *   update - the update, or NULL
 *   body   - the block
 *
 * Return value
 *   None.
 */
static void gen_loop(Gen *g, Node *cond, Node *update, const Node *body)
{
    int top = new_label(g);
    int inside = new_label(g);
    int next = new_label(g);
    int done = new_label(g);
    int saved_break = g->break_label;
    int saved_continue = g->continue_label;
    g->break_label = done;
    g->continue_label = next;
    place(g, top);
    if (cond != NULL) {
        gen_expr(g, cond, 0, NULL);
        branch(g, temp(0), inside);
        jump(g, done);
    }
    place(g, inside);
    gen_block(g, body);
    place(g, next);
    if (update != NULL) {
        gen_statement(g, update);
    }
    jump(g, top);
    place(g, done);
    g->break_label = saved_break;
    g->continue_label = saved_continue;
}

/* gen_return
 *
 *   static void gen_return(Gen *g, Node *n);
 *
 * Writes ret. A big value is copied to the caller's hidden address, which is also the answer.
 *
 * Parameters
 *   g - the generator
 *   n - the N_RETURN
 *
 * Return value
 *   None.
 */
static void gen_return(Gen *g, Node *n)
{
    if (n->a != NULL) {
        gen_expr(g, n->a, 0, g->return_type);
        if (is_big(g->return_type)) {
            mem(g, "load64", temp(1), 14, (int64_t)g->max_out * WORD + g->hidden_slot);
            call_copy(g, temp(1), temp(0), size_of(g, n, g->return_type));
            op2(g, "mov", 0, temp(1));
        } else {
            op2(g, "mov", 0, temp(0));
        }
    }
    gen_leave(g);
}

/* gen_block
 *
 *   static void gen_block(Gen *g, const Node *block);
 *
 * Writes a block. Its locals end with it, and their room can be used again.
 *
 * Parameters
 *   g     - the generator
 *   block - the N_BLOCK
 *
 * Return value
 *   None.
 */
static void gen_block(Gen *g, const Node *block)
{
    int count = g->local_count;
    int64_t top = g->local_top;
    Node *s;
    for (s = block->a; s != NULL; s = s->next) {
        gen_statement(g, s);
    }
    dbg_flush_vars(g, count);
    g->local_count = count;
    g->local_top = top;
}

/* gen_statement
 *
 *   static void gen_statement(Gen *g, Node *n);
 *
 * Writes a statement.
 *
 * Parameters
 *   g - the generator
 *   n - the statement
 *
 * Return value
 *   None.
 */
static void gen_statement(Gen *g, Node *n)
{
    dbg_at(g, n);
    switch (n->kind) {
    case N_BLOCK:
        gen_block(g, n);
        return;
    case N_IF:
        gen_if(g, n);
        return;
    case N_WHILE:
        gen_loop(g, n->a, NULL, n->b);
        return;
    case N_FOR: {
        int count = g->local_count;
        int64_t top = g->local_top;
        if (n->a != NULL) {
            gen_statement(g, n->a);
        }
        gen_loop(g, n->b, n->c, n->d);
        dbg_flush_vars(g, count);
        g->local_count = count;
        g->local_top = top;
        return;
    }
    case N_RETURN:
        gen_return(g, n);
        return;
    case N_BREAK:
        jump(g, g->break_label);
        return;
    case N_CONTINUE:
        jump(g, g->continue_label);
        return;
    case N_VAR:
        gen_var(g, n);
        return;
    case N_ASSIGN:
        gen_assign(g, n);
        return;
    case N_STEP:
        gen_step(g, n);
        return;
    case N_EXPR:
        gen_expr(g, n->a, 0, NULL);
        return;
    default:
        fail(g, n, "this statement cannot be generated");
    }
}

/* gen_params
 *
 *   static void gen_params(Gen *g, Node *f);
 *
 * Moves a function's arguments from where the call left them into its frame, then copies any big value in, as the caller keeps its own.
 *
 * Parameters
 *   g - the generator
 *   f - the N_FUNC
 *
 * Return value
 *   None.
 */
static void gen_params(Gen *g, Node *f)
{
    int word = 0;
    Node *p;
    if (is_big(f->a->type)) {
        g->hidden_slot = take_local(g, f, WORD);
        mem(g, "store64", 1, 14, (int64_t)g->max_out * WORD + g->hidden_slot);
        word = 1;
    }
    /* Words past the fifth arrive in the caller's frame, just above this one. r6 is free here. */
    for (p = f->b; p != NULL; p = p->next) {
        int unsized = p->type->kind == TY_ARRAY && p->type->len < 0;
        int count = p->flag != PASS_VALUE && unsized ? 2 : 1;
        int is_value = p->flag == PASS_VALUE && !is_big(p->type);
        const Local *l;
        int i;
        if (p->flag == PASS_VALUE) {
            l = add_local(g, p, p->text, p->type, V_VALUE, is_big(p->type) ? size_of(g, p, p->type) + WORD : WORD);
        } else {
            l = add_local(g, p, p->text, p->type, V_BORROW, (int64_t)count * WORD);
        }
        for (i = 0; i < count; i = i + 1) {
            int from = word + i < ARG_REGS ? word + i + 1 : 6;
            if (from == 6) {
                mem(g, "load64", 6, 14, g->frame + (int64_t)(word + i - ARG_REGS) * WORD);
            }
            if (is_value) {
                store_typed(g, from, 14, frame_off(g, l), p->type, 0);
            } else if (p->flag == PASS_VALUE) {
                /* The caller's address waits past the value's own room until everything is safe in the frame. */
                mem(g, "store64", from, 14, frame_off(g, l) + size_of(g, p, p->type));
            } else {
                mem(g, "store64", from, 14, frame_off(g, l) + (int64_t)i * WORD);
            }
        }
        word = word + count;
    }
    for (p = f->b; p != NULL; p = p->next) {
        if (p->flag == PASS_VALUE && is_big(p->type)) {
            const Local *l = find_local(g, p->text);
            li(g, 12, frame_off(g, l));
            op3(g, "add", temp(0), 14, 12);
            mem(g, "load64", temp(1), 14, frame_off(g, l) + size_of(g, p, p->type));
            call_copy(g, temp(0), temp(1), size_of(g, p, p->type));
        }
    }
}

/* gen_function_pass
 *
 *   static void gen_function_pass(Gen *g, Node *f, int first_label);
 *
 * Generates one function once. The stack is sized to the deepest the calls can go, so the frame always fits, and needs no check here.
 *
 * Parameters
 *   g           - the generator
 *   f           - the N_FUNC
 *   first_label - where its labels start, the same for both passes
 *
 * Return value
 *   None.
 */
static void gen_function_pass(Gen *g, Node *f, int first_label)
{
    char line[160];
    g->current_fn = (int)f->value;
    g->labels = first_label;
    g->local_count = 0;
    g->local_top = 0;
    g->spill_top = 0;
    g->return_label = new_label(g);
    g->return_type = f->a->type;
    g->break_label = 0;
    g->continue_label = 0;
    g->frame = (int64_t)g->max_out * WORD + g->max_locals + (int64_t)g->max_spill * WORD + WORD;
    snprintf(line, sizeof line, "F%lld: ; %s\n", (long long)f->value, f->text);
    out_text(g, line);
    dbg_at(g, f);
    dbg_record_fun(g, f);
    load_const(g, 12, (uint64_t)g->frame);
    op3(g, "sub", 14, 14, 12);
    mem(g, "store64", 15, 14, g->frame - WORD);
    gen_params(g, f);
    gen_block(g, f->c);
    place(g, g->return_label);
    mem(g, "load64", 15, 14, g->frame - WORD);
    load_const(g, 12, (uint64_t)g->frame);
    op3(g, "add", 14, 14, 12);
    out_text(g, "    jr r15\n");
    dbg_flush_vars(g, 0);
}

/* stack_need
 *
 *   static int64_t stack_need(Gen *g, int fn, int64_t *memo);
 *
 * Works out the most stack a function can use: its own frame, and the most any function it calls can use. The checker refused recursion, so this
 * ends.
 *
 * Parameters
 *   g    - the generator
 *   fn   - the function's index
 *   memo - per function, what was already worked out, or -1
 *
 * Return value
 *   The bytes.
 */
static int64_t stack_need(Gen *g, int fn, int64_t *memo)
{
    int64_t deepest = 0;
    int i;
    if (memo[fn] >= 0) {
        return memo[fn];
    }
    for (i = 0; i < g->call_count; i = i + 1) {
        if (g->calls_from[i] == fn) {
            int64_t need = stack_need(g, g->calls_to[i], memo);
            if (need > deepest) {
                deepest = need;
            }
        }
    }
    memo[fn] = g->frames[fn] + deepest;
    return memo[fn];
}

/* place_globals
 *
 *   static int64_t place_globals(Gen *g, int64_t at);
 *
 * Gives every global its address, each aligned, from a starting point.
 *
 * Parameters
 *   g  - the generator
 *   at - where the first may go
 *
 * Return value
 *   Where the globals end.
 *
 * Errors
 *   A compile error if they do not fit in memory.
 */
static int64_t place_globals(Gen *g, int64_t at)
{
    Node *n;
    for (n = g->program->a; n != NULL; n = n->next) {
        if (n->kind == N_GVAR) {
            int64_t a = align_of(g, n, n->type);
            at = (at + a - 1) / a * a;
            n->value = (uint64_t)at;
            at = at + size_of(g, n, n->type);
            if (at > 2147483647LL) {
                fail(g, n, "the globals do not fit in memory");
            }
        }
    }
    return at;
}

/* gen_function
 *
 *   static void gen_function(Gen *g, Node *f);
 *
 * Generates a function: once silently to measure its frame, then again to write it.
 *
 * Parameters
 *   g - the generator
 *   f - the N_FUNC
 *
 * Return value
 *   None.
 */
static void gen_function(Gen *g, Node *f)
{
    int first_label = g->labels;
    g->max_out = 0;
    g->max_locals = 0;
    g->max_spill = 0;
    g->emitting = 0;
    gen_function_pass(g, f, first_label);
    g->emitting = 1;
    gen_function_pass(g, f, first_label);
}

/* gen_rt_dead
 *
 *   static void gen_rt_dead(Gen *g);
 *
 * Writes the test of a pointer, taking it in r1 and answering in r0. A word of zero is what a cleared pointer holds, and counts as Undefined. A generation
 * of zero is a pointer to a global, which never dies. Otherwise it is dead unless its generation is the one in its block's header, which can always be
 * read, as a block is never split, merged or given back.
 *
 * Parameters
 *   g - the generator
 *
 * Return value
 *   None.
 */
static void gen_rt_dead(Gen *g)
{
    int not_zero = new_label(g);
    int has_gen = new_label(g);
    int done = new_label(g);
    place(g, g->dead_label);
    li(g, 0, 1);
    branch(g, 1, not_zero);
    jump(g, done);
    place(g, not_zero);
    li(g, 2, GEN_SHIFT);
    op3(g, "shr", 3, 1, 2);
    branch(g, 3, has_gen);
    li(g, 0, 0);
    jump(g, done);
    place(g, has_gen);
    li(g, 4, 0);
    op3(g, "slt", 0, 1, 4);
    branch(g, 0, done);
    li(g, 4, 64 - GEN_SHIFT);
    op3(g, "shl", 2, 1, 4);
    op3(g, "shr", 2, 2, 4);
    mem(g, "load64", 2, 2, -HEADER);
    li(g, 4, GEN_MAX);
    op3(g, "and", 2, 2, 4);
    op3(g, "eq", 0, 2, 3);
    li(g, 4, 1);
    op3(g, "xor", 0, 0, 4);
    place(g, done);
    out_text(g, "    jr r15\n");
}

/* gen_rt_class
 *
 *   static void gen_rt_class(Gen *g, int size, int cls, int block, int scratch, int one, int64_t state);
 *
 * Writes the search for the power of two that holds a size, then leaves the address of that class's free list head. It ends, at most, 58 doublings on.
 *
 * Parameters
 *   g       - the generator
 *   size    - the register holding the size wanted, unchanged
 *   cls     - a register, which receives the address of the head
 *   block   - a register, which receives the block's size
 *   scratch - a register to use
 *   one     - a register to use
 *   state   - the address of the allocator's state
 *
 * Return value
 *   None. r12 and r13 are clobbered.
 */
static void gen_rt_class(Gen *g, int size, int cls, int block, int scratch, int one, int64_t state)
{
    int top = new_label(g);
    int grow = new_label(g);
    int found = new_label(g);
    li(g, block, MIN_BLOCK);
    li(g, cls, MIN_CLASS);
    li(g, one, 1);
    place(g, top);
    op3(g, "ltu", scratch, block, size);
    branch(g, scratch, grow);
    jump(g, found);
    place(g, grow);
    op3(g, "shl", block, block, one);
    op3(g, "add", cls, cls, one);
    jump(g, top);
    place(g, found);
    li(g, one, WORD);
    op3(g, "mul", cls, cls, one);
    load_const(g, one, (uint64_t)state);
    op3(g, "add", cls, cls, one);
}

/* gen_rt_alloc
 *
 *   static void gen_rt_alloc(Gen *g, int64_t state, int64_t heap_size);
 *
 * Writes alloc, taking a count in r1 and an element's size in r2, and answering in r0. Blocks come in powers of two, each with a free list, so it takes the
 * same few steps every time, and a block keeps its place and its size forever, which is what makes a generation in its header trustworthy. A new block comes
 * from the top of the heap, which is still zero, and a used one is cleared here.
 *
 * Parameters
 *   g         - the generator
 *   state     - the address of the allocator's state
 *   heap_size - the bytes the heap has
 *
 * Return value
 *   None.
 */
static void gen_rt_alloc(Gen *g, int64_t state, int64_t heap_size)
{
    int bad = new_label(g);
    int reuse = new_label(g);
    int done = new_label(g);
    int wipe = new_label(g);
    int wiped = new_label(g);
    int more = new_label(g);
    place(g, g->alloc_label);
    /* A negative count, and a size that overflowed to Undefined, are both a negative word. */
    li(g, 0, 0);
    op3(g, "slt", 3, 1, 0);
    branch(g, 3, bad);
    op3(g, "cmul", 3, 1, 2);
    li(g, 0, HEADER);
    op3(g, "cadd", 3, 3, 0);
    li(g, 0, 0);
    op3(g, "slt", 0, 3, 0);
    branch(g, 0, bad);
    load_const(g, 0, (uint64_t)heap_size);
    op3(g, "ltu", 0, 0, 3);
    branch(g, 0, bad);
    gen_rt_class(g, 3, 4, 5, 2, 0, state);
    mem(g, "load64", 0, 4, 0);
    branch(g, 0, reuse);
    load_const(g, 4, (uint64_t)state);
    mem(g, "load64", 0, 4, 0);
    op3(g, "add", 3, 0, 5);
    load_const(g, 2, (uint64_t)(state + HEAP_STATE + heap_size));
    op3(g, "ltu", 2, 2, 3);
    branch(g, 2, bad);
    mem(g, "store64", 3, 4, 0);
    li(g, 2, 16);
    op3(g, "shl", 3, 5, 2);
    li(g, 2, 1);
    op3(g, "or", 3, 3, 2);
    mem(g, "store64", 3, 0, 0);
    li(g, 3, 1);
    jump(g, done);
    place(g, reuse);
    mem(g, "load64", 3, 0, HEADER);
    mem(g, "store64", 3, 4, 0);
    li(g, 3, HEADER);
    op3(g, "add", 3, 0, 3);
    op3(g, "add", 4, 0, 5);
    li(g, 2, WORD);
    place(g, wipe);
    op3(g, "sub", 5, 4, 3);
    branch(g, 5, more);
    jump(g, wiped);
    place(g, more);
    li(g, 5, 0);
    mem(g, "store64", 5, 3, 0);
    op3(g, "add", 3, 3, 2);
    jump(g, wipe);
    place(g, wiped);
    mem(g, "load64", 3, 0, 0);
    li(g, 2, GEN_MAX);
    op3(g, "and", 3, 3, 2);
    place(g, done);
    mem(g, "store64", 1, 0, WORD);
    li(g, 2, GEN_SHIFT);
    op3(g, "shl", 3, 3, 2);
    li(g, 2, HEADER);
    op3(g, "add", 0, 0, 2);
    op3(g, "or", 0, 0, 3);
    out_text(g, "    jr r15\n");
    place(g, bad);
    undefined_word(g, 0);
    out_text(g, "    jr r15\n");
}

/* gen_rt_free
 *
 *   static void gen_rt_free(Gen *g, int64_t state);
 *
 * Writes free, taking a pointer in r1. Raising the generation is what kills every copy of the pointer. A block whose generation has reached the top is never
 * used again, and its generation becomes 0, which no pointer to a block has, rather than wrapping round to one an old pointer could have. A pointer already
 * dead cannot arrive here in a checked program, and if one did, using it unstripped traps.
 *
 * Parameters
 *   g     - the generator
 *   state - the address of the allocator's state
 *
 * Return value
 *   None.
 */
static void gen_rt_free(Gen *g, int64_t state)
{
    int alive = new_label(g);
    int retire = new_label(g);
    place(g, g->free_label);
    li(g, 2, GEN_SHIFT);
    op3(g, "shr", 3, 1, 2);
    li(g, 2, 64 - GEN_SHIFT);
    op3(g, "shl", 4, 1, 2);
    op3(g, "shr", 4, 4, 2);
    li(g, 2, HEADER);
    op3(g, "sub", 4, 4, 2);
    mem(g, "load64", 5, 4, 0);
    li(g, 2, GEN_MAX);
    op3(g, "and", 0, 5, 2);
    op3(g, "sub", 0, 0, 3);
    {
        int same = new_label(g);
        branch(g, 0, same);
        jump(g, alive);
        place(g, same);
        mem(g, "load8", 0, 1, 0);
        out_text(g, "    jr r15\n");
    }
    place(g, alive);
    op3(g, "eq", 0, 3, 2);
    branch(g, 0, retire);
    li(g, 2, 1);
    op3(g, "add", 5, 5, 2);
    mem(g, "store64", 5, 4, 0);
    li(g, 2, 16);
    op3(g, "shr", 5, 5, 2);
    gen_rt_class(g, 5, 3, 2, 1, 0, state);
    mem(g, "load64", 2, 3, 0);
    mem(g, "store64", 2, 4, HEADER);
    mem(g, "store64", 4, 3, 0);
    out_text(g, "    jr r15\n");
    place(g, retire);
    op3(g, "xor", 5, 5, 2);
    mem(g, "store64", 5, 4, 0);
    out_text(g, "    jr r15\n");
}

/* gen_runtime
 *
 *   static void gen_runtime(Gen *g, int64_t state, int64_t heap_size);
 *
 * Writes what the generated code calls, if anything does: the two byte loops, and the allocator.
 *
 * Parameters
 *   g         - the generator
 *   state     - the address of the allocator's state
 *   heap_size - the bytes the heap has
 *
 * Return value
 *   None.
 */
static void gen_runtime(Gen *g, int64_t state, int64_t heap_size)
{
    int inner;
    if (g->uses_dead) {
        gen_rt_dead(g);
    }
    if (g->uses_alloc) {
        gen_rt_alloc(g, state, heap_size);
    }
    if (g->uses_free) {
        gen_rt_free(g, state);
    }
    if (g->uses_copy) {
        inner = new_label(g);
        place(g, g->copy_label);
        branch(g, 3, inner);
        out_text(g, "    jr r15\n");
        place(g, inner);
        mem(g, "load8", 0, 2, 0);
        mem(g, "store8", 0, 1, 0);
        li(g, 0, 1);
        op3(g, "add", 1, 1, 0);
        op3(g, "add", 2, 2, 0);
        op3(g, "sub", 3, 3, 0);
        jump(g, g->copy_label);
    }
    if (g->uses_clear) {
        inner = new_label(g);
        place(g, g->clear_label);
        branch(g, 2, inner);
        out_text(g, "    jr r15\n");
        place(g, inner);
        li(g, 0, 0);
        mem(g, "store8", 0, 1, 0);
        li(g, 0, 1);
        op3(g, "add", 1, 1, 0);
        op3(g, "sub", 2, 2, 0);
        jump(g, g->clear_label);
    }
}

/* gen_startup
 *
 *   static void gen_startup(Gen *g, FILE *to, int64_t main_index, int64_t stack, int64_t state);
 *
 * Writes the start of the program, which sets up the stack, stores the strings and the globals' initial values, and calls main. The machine's data
 * section loads at address 0, where the stack is, so these are stored rather than loaded. Strings go four bytes at a time, so a last partial chunk
 * writes up to three zero bytes past the table, which is why memory has four bytes more than the table needs.
 *
 * Parameters
 *   g          - the generator
 *   to         - the output
 *   main_index - main's number
 *   stack      - the stack's size
 *   state      - the address of the allocator's state, whose first word is where the heap continues
 *
 * Return value
 *   None.
 */
static void gen_startup(Gen *g, FILE *to, int64_t main_index, int64_t stack, int64_t state)
{
    const Node *n;
    int64_t i;
    char line[80];
    g->out_len = 0;
    if (g->out != NULL) {
        g->out[0] = 0;
    }
    g->emitting = 1;
    li(g, 14, stack);
    for (i = 0; i < g->strings_len; i = i + 4) {
        uint32_t chunk = 0;
        int k;
        for (k = 0; k < 4 && i + k < g->strings_len; k = k + 1) {
            chunk = chunk | ((uint32_t)(uint8_t)g->strings[i + k] << (8 * k));
        }
        if (chunk != 0) {
            load_const(g, 6, g->strings_base + i);
            li(g, 7, (int64_t)(int32_t)chunk);
            mem(g, "store32", 7, 6, 0);
        }
    }
    if (g->uses_alloc) {
        load_const(g, 6, (uint64_t)state);
        load_const(g, 7, (uint64_t)(state + HEAP_STATE));
        mem(g, "store64", 7, 6, 0);
    }
    for (n = g->program->a; n != NULL; n = n->next) {
        if (n->kind == N_GVAR && n->b != NULL) {
            load_const(g, 6, n->value);
            gen_expr(g, n->b, 1, n->type);
            store_typed(g, 7, 6, 0, n->type, 1);
        }
    }
    snprintf(line, sizeof line, "    jal r15, F%lld\n", (long long)main_index);
    out_text(g, line);
    out_text(g, "    halt r0\n");
    if (g->out_len != 0) {
        fwrite(g->out, 1, g->out_len, to);
    }
}

/* write_sidecar
 *
 *   static int write_sidecar(Gen *g, const char *dbg_path);
 *
 * Writes the .nfdbg debug-info sidecar (nanoFahr debug/nfdbg-format.md) that mfc has collected
 * while generating: a run-length line table mapping each instruction to its .mfahr source span,
 * a var record per named local (its slot in the frame), a fun record per function, and a frame
 * record declaring mfc's own call convention. Body-relative instruction indices are shifted by
 * the startup block's length, since the startup block is written first in the .nfb.
 *
 * Parameters
 *   g        - the generator, holding the collected records
 *   dbg_path - where to write the sidecar
 *
 * Return value
 *   0 on success, or 1 after reporting a write failure. The caller cross-checks the declared
 *   code_len against the assembled file.
 */
static int write_sidecar(Gen *g, const char *dbg_path)
{
    FILE *out = fopen(dbg_path, "wb");
    int64_t base = g->startup_instr;
    int i;
    int prev_file = -1, prev_line = -1, prev_col = -1;
    if (out == NULL) {
        fprintf(stderr, "%s: cannot write\n", dbg_path);
        return 1;
    }
    fprintf(out, "nfdbg 1\n");
    fprintf(out, "producer mfc 1\n");
    fprintf(out, "target code_len %lld\n", (long long)(base + g->body_instr));
    for (i = 0; i < g->dbg_file_count; i = i + 1) {
        fprintf(out, "file %d %s\n", i, g->dbg_files[i]);
    }
    for (i = 0; i < g->dline_count; i = i + 1) {
        DbgLine *r = &g->dlines[i];
        if (r->file == prev_file && r->line == prev_line && r->col == prev_col) {
            continue;
        }
        fprintf(out, "line %lld %d %d %d %d %d\n", (long long)(base + r->instr), r->file, r->line, r->col, r->line, r->col);
        prev_file = r->file;
        prev_line = r->line;
        prev_col = r->col;
    }
    for (i = 0; i < g->dfun_count; i = i + 1) {
        DbgFun *fn = &g->dfuns[i];
        fprintf(out, "fun %lld %lld %lld %d %d %s\n", (long long)(base + fn->entry), (long long)(base + fn->lo),
                (long long)(base + fn->hi), fn->file, fn->line, fn->name);
    }
    for (i = 0; i < g->dvar_count; i = i + 1) {
        DbgVar *v = &g->dvars[i];
        fprintf(out, "var %lld %lld mem %d %lld %lld %s %s\n", (long long)(base + v->lo), (long long)(base + v->hi),
                v->base, (long long)v->off, (long long)v->size, v->tag, v->name);
    }
    /* mfc's call convention: jal rA, t writes the return index to r15 and jumps; the epilogue does
       jr r15. Every local lives in the frame at an offset from the stack pointer r14, which the
       prologue lowers and the epilogue restores. Frames are in the instance's memory. */
    fprintf(out, "frame convention=jal ret_reg=15 fp_reg=14 stack=mem\n");
    if (fclose(out) != 0) {
        fprintf(stderr, "%s: cannot write\n", dbg_path);
        remove(dbg_path);
        return 1;
    }
    return 0;
}

/* generate_program
 *
 *   void generate_program(const char *file, Node *program, FILE *to, int64_t heap, const char *dbg_path);
 *
 * Writes a checked program as nanoFahr assembly.
 *
 * Parameters
 *   file     - the first source file's name, for a comment in the output
 *   program  - the N_PROGRAM, which check_program has accepted
 *   to       - the output
 *   heap     - the heap's size in bytes, which only a program using alloc takes up
 *   dbg_path - where to write a .nfdbg debug-info sidecar (-g), or NULL to write none
 *
 * Return value
 *   None.
 *
 * Errors
 *   A compile error for what cannot be generated yet, or memory too large to address.
 */
void generate_program(const char *file, Node *program, FILE *to, int64_t heap, const char *dbg_path)
{
    static Gen g;
    Node *n;
    int64_t at;
    int64_t index = 0;
    int64_t main_index = 0;
    int64_t stack;
    int64_t *memo;
    int64_t state;
    int64_t mem_size;
    char *body;
    size_t body_len;
    memset(&g, 0, sizeof g);
    g.program = program;
    g.io = 65536;
    g.gen_dbg = dbg_path != NULL;
    if (g.gen_dbg) {
        dbg_file_id(&g, file);   /* the first source file is id 0 */
    }
    for (n = program->a; n != NULL; n = n->next) {
        if (n->kind == N_FUNC) {
            n->value = (uint64_t)index;
            if (strcmp(n->text, "main") == 0) {
                main_index = index;
            }
            index = index + 1;
        }
    }
    g.copy_label = new_label(&g);
    g.clear_label = new_label(&g);
    g.alloc_label = new_label(&g);
    g.free_label = new_label(&g);
    g.dead_label = new_label(&g);
    /* First measure every frame and note every call, with the globals anywhere, as no frame depends on where they are. */
    g.frames = calloc((size_t)index + 1, sizeof(int64_t));
    memo = malloc(((size_t)index + 1) * sizeof(int64_t));
    if (g.frames == NULL || memo == NULL) {
        fprintf(stderr, "out of memory\n");
        exit(1);
    }
    g.strings_base = place_globals(&g, 0);
    g.collecting = 1;
    for (n = program->a; n != NULL; n = n->next) {
        if (n->kind == N_FUNC) {
            g.max_out = 0;
            g.max_locals = 0;
            g.max_spill = 0;
            g.emitting = 0;
            gen_function_pass(&g, n, g.labels);
            g.frames[n->value] = (int64_t)g.max_out * WORD + g.max_locals + (int64_t)g.max_spill * WORD + WORD;
        }
    }
    g.collecting = 0;
    {
        int64_t i;
        int64_t count = 0;
        for (n = program->a; n != NULL; n = n->next) {
            if (n->kind == N_FUNC) {
                count = count + 1;
            }
        }
        for (i = 0; i < count; i = i + 1) {
            memo[i] = -1;
        }
    }
    stack = (stack_need(&g, (int)main_index, memo) + 15) / 16 * 16;
    if (stack > 1073741824LL) {
        fail(&g, program, "the stack these calls need is over 1 GiB");
    }
    /* The stack sits at the bottom of memory, so the globals start where it ends. */
    at = place_globals(&g, stack);
    g.strings_base = at;
    for (n = program->a; n != NULL; n = n->next) {
        if (n->kind == N_FUNC) {
            gen_function(&g, n);
        }
    }
    /* After the strings, which are only all known now, and four bytes past them: see gen_startup. */
    state = (at + g.strings_len + 4 + WORD - 1) / WORD * WORD;
    if (!g.uses_alloc && !g.uses_free) {
        heap = 0;
    }
    mem_size = g.uses_alloc || g.uses_free ? state + HEAP_STATE + heap : at + g.strings_len + 4;
    if (mem_size > 4611686018427387904LL) {
        fail(&g, program, "the heap is too large");
    }
    g.runtime_start = g.body_instr;   /* the runtime helpers begin here, so the last fun ends here */
    gen_runtime(&g, state, heap);
    body = g.out;
    body_len = g.out_len;
    g.out = NULL;
    g.out_len = 0;
    g.out_cap = 0;
    fprintf(to, "; Compiled by mfc from %s.\n.mem %lld\n.io %lld\n.code\n", file, (long long)mem_size, (long long)g.io);
    g.dbg_startup = 1;
    gen_startup(&g, to, main_index, stack, state);
    g.dbg_startup = 0;
    if (body_len != 0) {
        fwrite(body, 1, body_len, to);
    }
    if (g.gen_dbg) {
        int i;
        for (i = 0; i < g.dfun_count; i = i + 1) {
            g.dfuns[i].hi = i + 1 < g.dfun_count ? g.dfuns[i + 1].entry : g.runtime_start;
        }
        if (write_sidecar(&g, dbg_path) != 0) {
            fail(&g, program, "cannot write the debug-info sidecar");
        }
    }
    free(g.dlines);
    free(g.dfuns);
    free(g.dvars);
}
