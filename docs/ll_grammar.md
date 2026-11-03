# Rule numbers are assigned once and never renumbered

1: <prog> -> <prolog> <after_prolog>

2: <prolog> -> TOKEN_IMPORT TOKEN_ID TOKEN_DOT TOKEN_MUL
# Rule 2 needs to check whether TOKEN_ID is "ifj26", if not, exit 2

3: <after_prolog> -> TOKEN_NEWLINE <top_level> TOKEN_EOF
4: <after_prolog> -> TOKEN_EOF

5: <top_level> -> <func_def> <top_level>
6: <top_level> -> ε

7: <func_def> -> <opt_main> TOKEN_DEF <func_head> <body>

8: <opt_main> -> TOKEN_AT_MAIN <main_eol>
9: <opt_main> -> ε

10: <main_eol> -> TOKEN_NEWLINE
11: <main_eol> -> ε

# <func_def> consumes the line end that terminates its own body, which is why rule 5 carries no separator