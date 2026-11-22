<h1><img src="../logo/microfahr-mark.svg" alt="" height="32"> <code>src/lex.c</code></h1>

The lexer: source text in, a list of tokens out.

## `show_line`

```c
static void show_line(const char *file, int line, int col);
```

Prints the source line an error is on, and a caret under the column.


**Parameters**

- file - the file
- line - the line, from 1
- col  - the column, from 1


**Return value**

- None. Nothing is printed if the file's text is not known.

## `joins_directly`

```c
static int joins_directly(const char *what, size_t len);
```

Decides whether the text an error is about follows its message as part of the sentence, as in "this is written ret, not 'return'", or after a colon.
A message ending in its own colon keeps it.


**Parameters**

- what - the message
- len  - how much of it is the message, before any fix


**Return value**

- 1 if the message ends with a word that leads into the text, or with a colon of its own, otherwise 0.

## `remember_source`

```c
void remember_source(const char *file, const char *text);
```

Keeps a file's text, so that an error in it can show its line.


**Parameters**

- file - the file's name
- text - its contents, which have to last as long as the compiler runs


**Return value**

- None. Past MAX_SOURCES files, errors show no line.

## `mf_error`

```c
void mf_error(const char *file, int line, int col, const char *message, const char *detail);
```

Reports a compile error and stops the compiler: where it is, what is wrong, the line with a caret under the place, how to fix it, and the page of the
reference that explains it. There is no recovery, so a program has at most one error reported per run.


**Parameters**

- file    - the source file's name
- line    - the line, from 1
- col     - the column, from 1
- message - what is wrong, then, after a |, how to fix it, if the message knows
- detail  - the text it is about, shown in quotes, or NULL


**Return value**

- Does not return. The process exits with status 1.


**Example**

- mf_error("a.mfahr", 4, 11, "this divisor is not proved to be non-zero|test it first", NULL) prints
- a.mfahr:4:11: error: this divisor is not proved to be non-zero, then the line, a caret, the fix, and the page about division.

## `lex_fail`

```c
static void lex_fail(const Lexer *lx, const char *message, const char *detail);
```

Reports a compile error at the lexer's current position.


**Parameters**

- lx      - the lexer
- message - what is wrong
- detail  - the text it is about, or NULL


**Return value**

- Does not return.

## `advance`

```c
static void advance(Lexer *lx);
```

Moves past one character, keeping the line and column up to date.


**Parameters**

- lx - the lexer, which must not be at the end of the source


**Return value**

- None.

## `copy_range`

```c
static char *copy_range(const char *start, size_t len);
```

Copies part of the source into its own string, which lasts as long as the compiler runs.


**Parameters**

- start - the first character
- len   - how many characters


**Return value**

- A new string, terminated by a zero byte.


**Errors**

- Exits with status 1 if out of memory.

## `push`

```c
static void push(Lexer *lx, const Token *t);
```

Appends a token to the output, growing it as needed.


**Parameters**

- lx - the lexer
- t  - the token, which is copied


**Return value**

- None.


**Errors**

- Exits with status 1 if out of memory.

## `skip_space`

```c
static void skip_space(Lexer *lx);
```

Moves past whitespace and comments, both // to the end of the line and block comments.


**Parameters**

- lx - the lexer


**Return value**

- None.


**Errors**

- A compile error if a block comment does not end.

## `is_name_char`

```c
static int is_name_char(char c);
```

Tests whether a character can appear in a name after its first character.


**Parameters**

- c - the character


**Return value**

- 1 for a letter, a digit or an underscore, otherwise 0.

## `scan_name`

```c
static void scan_name(Lexer *lx);
```

Moves past a name: English letters, digits after the first character, _ and -. A - continues a name only when
a letter or _ comes right after it, so x-1 is a subtraction, as is i--, while my-value is one name, and
subtracting b from a is written a - b.


**Parameters**

- lx - the lexer, positioned on the name's first character


**Return value**

- None.

## `read_escape`

```c
static char read_escape(Lexer *lx);
```

Reads the character after a backslash, in a character or string literal.


**Parameters**

- lx - the lexer, positioned on the character after the backslash


**Return value**

- The byte it stands for. One of \n \t \0 \\ \' \".


**Errors**

- A compile error for any other escape.

## `lex_number`

```c
static void lex_number(Lexer *lx);
```

Reads an integer, in decimal or with 0x, or a float, which has digits on both sides of its point. A
float keeps its spelling, to be converted later. 0..9 is two integers and a range.


**Parameters**

- lx - the lexer, positioned on the first digit


**Return value**

- None. The token is appended to the output.


**Errors**

- A compile error for an integer above 2^64 - 1, or a number running straight into a name.

## `expand_label`

```c
static int expand_label(Lexer *lx, const Token *name);
```

Replaces a name with its label's tokens, if it has one. The new tokens take the position of the name, so
an error in them points at the use. The first of them remembers its label, so declaring that name can be
refused, while a name inside a label's value can still be declared, as in @LOOP (for (i64 i = 0; i < 3; i++)).


**Parameters**

- lx   - the lexer
- name - the T_NAME token just read


**Return value**

- 1 if the name was a label and its tokens were appended, otherwise 0.

## `lex_name`

```c
static void lex_name(Lexer *lx);
```

Reads a name, which may turn out to be a keyword or a type.


**Parameters**

- lx - the lexer, positioned on the first letter


**Return value**

- None. The token is appended to the output.


**Errors**

- A compile error for a type whose width C leaves to the platform, like long, since every integer type
- here states its width, and for return, which is written ret.


**Notes**

- A name with a label is replaced by the label's tokens here, as soon as it is seen.

## `lex_char`

```c
static void lex_char(Lexer *lx);
```

Reads a character literal, like '#' or '\n', whose value is the byte.


**Parameters**

- lx - the lexer, positioned on the opening quote


**Return value**

- None. The token is appended to the output.


**Errors**

- A compile error if it is empty, holds more than one byte, or does not end.

## `lex_string`

```c
static void lex_string(Lexer *lx);
```

Reads a string literal, with its escapes replaced by the bytes they stand for.


**Parameters**

- lx - the lexer, positioned on the opening quote


**Return value**

- None. The token is appended to the output, with its bytes in text and their count in value.


**Errors**

- A compile error if it does not end on the same line.

## `lex_symbol`

```c
static void lex_symbol(Lexer *lx);
```

Reads punctuation, taking the longest match, so <= is one token and not two.


**Parameters**

- lx - the lexer, positioned on the symbol


**Return value**

- None. The token is appended to the output.


**Errors**

- A compile error for a character that means nothing here.

## `lex_one`

```c
static void lex_one(Lexer *lx);
```

Reads one token, whatever kind it is.


**Parameters**

- lx - the lexer, positioned on the token's first character


**Return value**

- None. The token is appended to the output, or a label's tokens are.


**Errors**

- A compile error for a byte outside ASCII, as code and names use English letters. Comments and strings may
- hold anything.

## `check_label_name`

```c
static void check_label_name(const Lexer *lx, const char *name);
```

Refuses a label name that would break the language. A label replaces every later use of its name, so one
named if or i64 would make the language unusable. A name already used earlier in the file is refused too,
as its earlier uses would silently mean something else.


**Parameters**

- lx   - the lexer
- name - the proposed name


**Return value**

- None.


**Errors**

- A compile error for a keyword, a type, free, return, a label that already exists, or a name already used.
- A later declaration using the name is refused by the parser, as the name is then no longer a name.

## `value_is_expression`

```c
static int value_is_expression(const Token *tokens, int count);
```

Decides whether a label's value stands for a value, so that it stays grouped wherever it is used, or for
code, which is used exactly as written. Code starts with a keyword, a type or a brace, or holds an = or a ;
at its top level.


**Parameters**

- tokens - the tokens between the value's parentheses
- count  - how many


**Return value**

- 1 for an expression, 0 for code or for nothing at all.

## `lex_label`

```c
static void lex_label(Lexer *lx);
```

Reads a label definition, the analog of C's #define: @NAME, then its value in parentheses, which can be a
number, an expression or any code, and can span lines. A label takes no arguments. Labels used in the value
are replaced when it is defined, so a label cannot refer to itself or to a later one.


**Parameters**

- lx - the lexer, positioned on the @


**Return value**

- None. The label is recorded, and nothing is appended to the output.


**Errors**

- A compile error if @ does not start its line, if it has no name, if the name is refused by
- check_label_name, if the value has no parentheses or they do not close, if anything follows them on the
- line, or if there are more than MAX_LABELS labels.


**Notes**

- This replaces tokens, not text, so a label cannot paste part of a word. A value that is an expression keeps
- its parentheses, so after @SUM (1 + 2), SUM * 3 is 9, avoiding the trap in C. Code loses them. See
- value_is_expression.


**Example**

- @WIDTH (320)
- @AREA (WIDTH * 200)
- @THREE_TIMES (for (i64 i = 0; i < 3; i++))
- THREE_TIMES { print(line); }

## `lex_source`

```c
void lex_source(const char *file, const char *src, TokenList *out);
```

Turns source text into tokens, added to what earlier calls produced, so that files named together share one stream and one set of labels.
Whitespace and comments are dropped. Each file ends with T_EOF.


**Parameters**

- file - the file's name, for error messages
- src  - the source, terminated by a zero byte
- out  - receives the tokens, which last as long as the compiler runs


**Return value**

- None.


**Errors**

- A compile error for anything the lexer refuses. See lex_number, lex_name, lex_char, lex_string,
- lex_symbol, lex_label and skip_space.


**Example**

- lex_source("a.mfahr", "i64 x = 0..3;", &tokens) gives i64, x, =, 0, .., 3, ;, and T_EOF.

## `token_name`

```c
const char *token_name(TokenKind kind);
```

Gives a token kind's name, for error messages that say what was expected.


**Parameters**

- kind - the kind


**Return value**

- The spelling for a fixed token, like "{", and a description otherwise, like "a name".
