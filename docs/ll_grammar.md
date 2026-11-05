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

31: <stmt> -> <var_def>
32: <stmt> -> <id_stmt>
33: <stmt> -> <expr>
34: <stmt> -> <return_stmt>
35: <stmt> -> <if_stmt>
36: <stmt> -> <while_stmt>

37: <stmt_end> -> TOKEN_NEWLINE <after_nl>
38: <stmt_end> -> TOKEN_SEMICOLON <after_semi>
39: <stmt_end> -> ε

40: <after_nl> -> <stmt_list>
41: <after_nl> -> TOKEN_NEWLINE <after_nl>
42: <after_nl> -> ε

43: <after_semi> -> <stmt> <stmt_end>
44: <after_semi> -> TOKEN_NEWLINE <after_nl>
45: <after_semi> -> ε

46: <var_def> -> TOKEN_VAL <var_decl>
47: <var_def> -> TOKEN_VAR <var_decl>

48: <var_decl> -> TOKEN_ID <opt_annotation> TOKEN_ASSIGN <expr>

49: <opt_annotation> -> TOKEN_COLON <type>
50: <opt_annotation> -> ε

51: <id_stmt> -> TOKEN_ID <after_id>

52: <after_id> -> TOKEN_ASSIGN <expr>
53: <after_id> -> TOKEN_LPAR <arg_list> TOKEN_RPAR
54: <after_id> -> <expr_rest>
# <expr_rest> resumes the precedence parser with the consumed TOKEN_ID as its left operand
# It may consume nothing and must stop before TOKEN_ASSIGN, TOKEN_NEWLINE, TOKEN_SEMICOLON and TOKEN_DEDENT
# TOKEN_ASSIGN isn't an expression operator

55: <arg_list> -> ε
56: <arg_list> -> <expr> <arg_list_rest>

57: <arg_list_rest> -> TOKEN_COMMA <expr> <arg_list_rest>
58: <arg_list_rest> -> ε

59: <if_stmt> -> TOKEN_IF <expr> TOKEN_THEN TOKEN_NEWLINE <block> TOKEN_ELSE TOKEN_NEWLINE <block>

60: <while_stmt> -> TOKEN_WHILE <expr> TOKEN_DO TOKEN_NEWLINE <block>

61: <return_stmt> -> TOKEN_RETURN <return_rest>

62: <return_rest> -> <expr>
63: <return_rest> -> ε

# Expressions must stop at TOKEN_THEN and TOKEN_DO
# Empty return is Unit-only and needs to be checked
# If and While functions end with a TOKEN_DEDENT
# Else is mandatory