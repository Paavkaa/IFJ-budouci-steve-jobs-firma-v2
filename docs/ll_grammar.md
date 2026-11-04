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

12: <func_head> -> TOKEN_ID <params> <opt_return_type>

13: <params> -> TOKEN_LPAR <opt_param_list> TOKEN_RPAR
14: <params> -> ε

15: <opt_param_list> -> <param> <param_rest>
16: <opt_param_list> -> ε

17: <param> -> TOKEN_ID TOKEN_COLON <type>

18: <param_rest> -> TOKEN_COMMA <comma_rest>
19: <param_rest> -> ε

20: <comma_rest> -> <param> <param_rest>
# The lexer emits no TOKEN_NEWLINE inside parentheses, meaning rule 20 rejects the allowed form too
# The code therefore needs to check line numbers:
# comma.line < rpar.line is accepted
# comma.line == rpar.line is rejected with error 2

21: <opt_return_type> -> TOKEN_COLON <type>
22: <opt_return_type> -> ε

23: <type> -> TOKEN_INT
24: <type> -> TOKEN_DOUBLE
25: <type> -> TOKEN_STRING
26: <type> -> TOKEN_UNIT

27: <body> -> TOKEN_ASSIGN <expr> TOKEN_NEWLINE
28: <body> -> TOKEN_NEWLINE <block>

29: <block> -> TOKEN_INDENT <stmt_list> TOKEN_DEDENT

30: <stmt_list> -> <stmt> <stmt_end>

31: <stmt> -> TOKEN_LPAR TOKEN_RPAR

32: <stmt_end> -> TOKEN_NEWLINE <after_nl>
33: <after_nl> -> <stmt_list>
34: <after_nl> -> ε