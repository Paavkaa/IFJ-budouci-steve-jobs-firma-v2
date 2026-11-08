1: <prog> -> <prolog> <after_prolog>

2: <prolog> -> TOKEN_IMPORT TOKEN_ID TOKEN_DOT TOKEN_MUL
# Rule 2 needs to check whether TOKEN_ID is "ifj26", if not, error 2

3: <after_prolog> -> TOKEN_NEWLINE <top_level> TOKEN_EOF
4: <after_prolog> -> TOKEN_EOF

5: <top_level> -> <func_def> <top_level>
6: <top_level> -> <ext_def> <top_level>
7: <top_level> -> ε

8: <func_def> -> <opt_main> TOKEN_DEF <func_head> <body>
# <func_def> consumes the line end that terminates its own body, which is why rule 5 carries no separator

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
# The lexer emits no TOKEN_NEWLINE inside parentheses, meaning rule 23 rejects the allowed form too
# The code therefore needs to check line numbers:
# comma.line < rpar.line is accepted
# comma.line == rpar.line is rejected with error 2

25: <opt_return_type> -> TOKEN_COLON <type>
26: <opt_return_type> -> ε

27: <type> -> TOKEN_INT
28: <type> -> TOKEN_DOUBLE
29: <type> -> TOKEN_STRING
30: <type> -> TOKEN_UNIT
31: <type> -> TOKEN_BOOLEAN

32: <body> -> TOKEN_ASSIGN <expr> TOKEN_NEWLINE
33: <body> -> TOKEN_NEWLINE <block>

34: <block> -> TOKEN_INDENT <stmt_list> TOKEN_DEDENT

35: <stmt_list> -> <stmt> <stmt_end>

36: <stmt> -> <var_def>
37: <stmt> -> <id_stmt>
38: <stmt> -> <expr>
39: <stmt> -> <return_stmt>
40: <stmt> -> <if_stmt>
41: <stmt> -> <while_stmt>
42: <stmt> -> <for_stmt>
# <stmt> has multiple conflicts because an expression may begin with an identifier or with if
# Rules for the identifier-initial statement and the if-statement take priority over the plain-expression alternative
# Both are resolved by priority and by looking one token further in the parser

43: <stmt_end> -> TOKEN_NEWLINE <after_nl>
44: <stmt_end> -> TOKEN_SEMICOLON <after_semi>
45: <stmt_end> -> ε
46: <stmt_end> -> <stmt_list>
# A statement whose body is a block has already consumed the block's closing DEDENT
# So the next statement can follow with no separator between them
# This rule continues the list in that case
# The side effect is that two inline statements on one line are also accepted
# The parser must reject those with error 2, as it knows whether the previous statement ended in a block

47: <after_nl> -> <stmt_list>
48: <after_nl> -> TOKEN_NEWLINE <after_nl>
49: <after_nl> -> ε

50: <after_semi> -> <stmt> <stmt_end>
51: <after_semi> -> TOKEN_NEWLINE <after_nl>
52: <after_semi> -> ε

53: <var_def> -> TOKEN_VAL <var_decl>
54: <var_def> -> TOKEN_VAR <var_decl>

55: <var_decl> -> TOKEN_ID <opt_annotation> TOKEN_ASSIGN <expr>

56: <opt_annotation> -> TOKEN_COLON <type>
57: <opt_annotation> -> ε

58: <id_stmt> -> TOKEN_ID <after_id>

59: <after_id> -> TOKEN_ASSIGN <expr>
60: <after_id> -> TOKEN_LPAR <arg_list> TOKEN_RPAR
61: <after_id> -> <expr_rest>
# <expr_rest> resumes the precedence parser with the consumed TOKEN_ID as its left operand
# It may consume nothing and must stop before TOKEN_ASSIGN, TOKEN_NEWLINE, TOKEN_SEMICOLON and TOKEN_DEDENT
# TOKEN_ASSIGN isn't an expression operator

62: <arg_list> -> ε
63: <arg_list> -> <expr> <arg_list_rest>

64: <arg_list_rest> -> TOKEN_COMMA <expr> <arg_list_rest>
65: <arg_list_rest> -> ε

66: <if_stmt> -> TOKEN_IF <expr> TOKEN_THEN <branch_body> <else_part>

67: <else_part> -> TOKEN_ELSE <else_next>
68: <else_part> -> TOKEN_NEWLINE <after_nl_else>
69: <else_part> -> ε

70: <after_nl_else> -> TOKEN_ELSE <else_next>
71: <after_nl_else> -> ε

72: <else_next> -> <branch_body>
73: <else_next> -> <if_stmt>
# Both alternatives begin on IF once an if may be an expression
# Inside an else-if chain an IF continues the chain rather than starting a new statement
# Resolved by rule priority

74: <while_stmt> -> TOKEN_WHILE <expr> TOKEN_DO <branch_body>

75: <return_stmt> -> TOKEN_RETURN <return_rest>

76: <return_rest> -> <expr>
77: <return_rest> -> ε
# Empty return is Unit-only - semantic check

78: <branch_body> -> <expr>
79: <branch_body> -> TOKEN_NEWLINE <block>

80: <for_stmt> -> TOKEN_FOR <for_head> TOKEN_DO <branch_body>

81: <for_head> -> <generator> <guards>
82: <for_head> -> TOKEN_NEWLINE TOKEN_INDENT <generator> TOKEN_NEWLINE <guards> TOKEN_DEDENT

83: <generator> -> TOKEN_ID TOKEN_LEFT_ARROW <expr> <range_op> <expr> <opt_step>

84: <range_op> -> TOKEN_ID
# The identifier must be "to" or "until", error 2 otherwise

85: <opt_step> -> TOKEN_ID <expr>
# The identifier must be "by", error 2 otherwise
86: <opt_step> -> ε

87: <guards> -> <guard> <guards>
88: <guards> -> ε

89: <guard> -> TOKEN_IF <expr> TOKEN_NEWLINE

90: <ext_def> -> TOKEN_EXTENSION TOKEN_LPAR <param> TOKEN_RPAR TOKEN_NEWLINE <ext_body>

91: <ext_body> -> TOKEN_INDENT <ext_list> TOKEN_DEDENT

92: <ext_list> -> <ext_method> <ext_list>
93: <ext_list> -> ε

94: <ext_method> -> TOKEN_DEF <func_head> <body>

# If and While functions end with a TOKEN_DEDENT
# <expr> must stop at THEN, DO and ASSIGN, as they aren't operators