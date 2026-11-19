1: <prog> -> <prolog> <after_prolog>

2: <prolog> -> TOKEN_IMPORT TOKEN_ID TOKEN_DOT TOKEN_MUL
# Rule 2 checks whether TOKEN_ID is "ifj26", error 2 otherwise

3: <after_prolog> -> TOKEN_NEWLINE <top_level> TOKEN_EOF
4: <after_prolog> -> TOKEN_EOF

5: <top_level> -> <func_def> <top_level>
6: <top_level> -> <ext_def> <top_level>
7: <top_level> -> ε

8: <func_def> -> <opt_main> TOKEN_DEF <func_head> <body>

9: <opt_main> -> TOKEN_AT_MAIN <main_eol>
10: <opt_main> -> ε

11: <main_eol> -> TOKEN_NEWLINE
12: <main_eol> -> ε

13: <func_head> -> TOKEN_ID <params> <opt_return_type>

14: <params> -> <paren_group> <params_rest>
15: <params> -> ε

16: <params_rest> -> <paren_group> <params_rest>
17: <params_rest> -> ε

18: <paren_group> -> TOKEN_LPAR <opt_param_list> TOKEN_RPAR

19: <opt_param_list> -> <param> <param_rest>
20: <opt_param_list> -> ε

21: <param> -> TOKEN_ID TOKEN_COLON <type>

22: <param_rest> -> TOKEN_COMMA <comma_rest>
23: <param_rest> -> ε

24: <comma_rest> -> <param> <param_rest>
25: <comma_rest> -> ε
# A trailing comma is only legal if comma.line < rpar.line, error 2 otherwise

26: <opt_return_type> -> TOKEN_COLON <type>
27: <opt_return_type> -> ε

28: <type> -> TOKEN_INT
29: <type> -> TOKEN_DOUBLE
30: <type> -> TOKEN_STRING
31: <type> -> TOKEN_UNIT
32: <type> -> TOKEN_BOOLEAN

33: <body> -> TOKEN_ASSIGN <body_rest>

34: <body_rest> -> <expr> TOKEN_NEWLINE
35: <body_rest> -> TOKEN_NEWLINE <block>
# At EOF, synthesize NEWLINE for an unterminated logical line before pending DEDENT/EOF
# Don't duplicate an existing NEWLINE

36: <block> -> TOKEN_INDENT <stmt_list> TOKEN_DEDENT

37: <stmt_list> -> <stmt> <stmt_end>

38: <stmt> -> <var_def>
39: <stmt> -> <id_stmt>
40: <stmt> -> <expr>
41: <stmt> -> <return_stmt>
42: <stmt> -> <if_stmt>
43: <stmt> -> <while_stmt>
44: <stmt> -> <for_stmt>
# A logical line must not begin with an operator
# ID followed by ASSIGN selects rule 39, otherwise 40
# IF uses the shared structural if parser

45: <stmt_end> -> TOKEN_NEWLINE <after_nl>
46: <stmt_end> -> TOKEN_SEMICOLON <after_semi>
47: <stmt_end> -> <stmt_list>
48: <stmt_end> -> ε
# Rule 47 is allowed only when the preceding construct consumed its closing DEDENT
# Direct continuation without that terminator is error 2

49: <after_nl> -> <stmt_list>
50: <after_nl> -> ε

51: <after_semi> -> <stmt> <stmt_end>
52: <after_semi> -> TOKEN_NEWLINE <after_nl>
53: <after_semi> -> ε

54: <var_def> -> TOKEN_VAL <var_decl>
55: <var_def> -> TOKEN_VAR <var_decl>

56: <var_decl> -> TOKEN_ID <opt_annotation> TOKEN_ASSIGN <expr>

57: <opt_annotation> -> TOKEN_COLON <type>
58: <opt_annotation> -> ε

59: <id_stmt> -> TOKEN_ID TOKEN_ASSIGN <expr>

60: <if_stmt> -> TOKEN_IF <expr> TOKEN_THEN <branch_body> <else_part>

61: <else_part> -> TOKEN_ELSE <else_next>
62: <else_part> -> TOKEN_NEWLINE <after_nl_else>
63: <else_part> -> ε

64: <after_nl_else> -> TOKEN_ELSE <else_next>

65: <else_next> -> <branch_body>
66: <else_next> -> <if_stmt>
# Bind ELSE or NEWLINE ELSE to the nearest unfinished IF
# For NEWLINE, only consume it if ELSE follows, otherwise rule 63
# After ELSE, IF selects rule 66
# A line-leading ELSE must have the same logical-line indentation as its IF

67: <while_stmt> -> TOKEN_WHILE <expr> TOKEN_DO <branch_body>

68: <return_stmt> -> TOKEN_RETURN <return_rest>

69: <return_rest> -> <expr>
70: <return_rest> -> ε
# Empty return is selected on NEWLINE, SEMICOLON, DEDENT or ELSE, consume none of them
# Bare return is Unit-only (semantic check)

71: <branch_body> -> <inline_stmt>
72: <branch_body> -> TOKEN_NEWLINE <block>

73: <inline_stmt> -> <id_stmt>
74: <inline_stmt> -> <return_stmt>
75: <inline_stmt> -> <if_stmt>
76: <inline_stmt> -> <while_stmt>
77: <inline_stmt> -> <for_stmt>
78: <inline_stmt> -> <expr>
# Inline-body separators belong to the enclosing statement/if
# ID dispatch and nearest-else binding are the same as for <stmt>

79: <for_stmt> -> TOKEN_FOR <for_head> TOKEN_DO <branch_body>

80: <for_head> -> <generator> <inline_guards>
81: <for_head> -> TOKEN_NEWLINE TOKEN_INDENT <generator> TOKEN_NEWLINE <multiline_guards> TOKEN_DEDENT

82: <generator> -> TOKEN_ID TOKEN_LEFT_ARROW <expr> <range_op> <expr> <opt_step>

83: <range_op> -> TOKEN_ID

84: <opt_step> -> TOKEN_ID <expr>
85: <opt_step> -> ε
# <range_op> text must be "to" or "until"
# "by" is legal only after "to", error 2 otherwise

86: <inline_guards> -> <guard> <inline_guards>
87: <inline_guards> -> ε

88: <multiline_guards> -> <guard> TOKEN_NEWLINE <multiline_guards>
89: <multiline_guards> -> ε

90: <guard> -> TOKEN_IF <expr>

91: <ext_def> -> TOKEN_EXTENSION TOKEN_LPAR <param> TOKEN_RPAR TOKEN_NEWLINE <ext_body>

92: <ext_body> -> TOKEN_INDENT <ext_list> TOKEN_DEDENT

93: <ext_list> -> <ext_method> <ext_list_rest>

94: <ext_list_rest> -> <ext_method> <ext_list_rest>
95: <ext_list_rest> -> ε

96: <ext_method> -> TOKEN_DEF <func_head> <body>