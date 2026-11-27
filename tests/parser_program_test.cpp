// Program-level tests for the LL grammar of docs/ll_grammar.md.
// Every test names the rule range it covers, so a failing test points at the
// production to reread. Exit codes are asserted exactly: 0 accepted,
// 2 syntax. Semantic rules (missing or duplicate @main, redefinitions, types)
// belong to the semantic analyser.
#include <gtest/gtest.h>

#include <cstdio>
#include <string>

extern "C"
{
#include "../src/ast.h"
#include "../src/lexer.h"
#include "../src/parser.h"
}

namespace
{

// Result of one whole-program parse.
struct ParseResult
{
    int code;
    Node* root;
};

// parser_parse() drives the global lexer, so a program is handed over as a
// temporary stream. The caller owns the arena (ast_release_all) on success,
// on failure parser_parse has already released it and root is NULL.
ParseResult Parse(const std::string& src)
{
    FILE* stream = tmpfile();
    EXPECT_NE(stream, nullptr);
    fwrite(src.data(), 1, src.size(), stream);
    rewind(stream);

    lexer_init(stream);
    Node* root = nullptr;
    const int code = parser_parse(&root);
    lexer_cleanup();
    fclose(stream);

    return {code, code == 0 ? root : nullptr};
}

// Parses, checks the expected code and releases the arena again.
void ExpectCode(const std::string& src, int want)
{
    const ParseResult r = Parse(src);
    EXPECT_EQ(r.code, want) << "program:\n" << src;
    if (r.root != nullptr)
    {
        ast_release_all();
    }
}

// A program with one function whose body is the given block, so a test only
// says what it is actually about.
std::string InFunc(const std::string& body)
{
    return "import ifj26.*\ndef f() =\n" + body;
}

// rules 1-4: <prog>, <prolog>, <after_prolog>

TEST(ParserProgram, AcceptsTheExactProlog)
{
    ExpectCode("import ifj26.*\n@main def main(): Unit =\n  ()\n", 0);
}

TEST(ParserProgram, RejectsAnotherPackageName)
{
    ExpectCode("import ifj27.*\n@main def main(): Unit =\n  ()\n", 2);
}

TEST(ParserProgram, RejectsExtraPrologSegments)
{
    ExpectCode("import ifj26.x\n", 2);
}

// A lone '_' is a lexeme but not an identifier (Spec 1.1, p.2), so every use
// of it is a syntax error - the three ERR_SYN programs of the trial (#187)
/*
 * AI coworked, refactor, tested:
 *   prompt: issue #187, "Lex a lone underscore as a token so its use is a
 *   syntax error"
 */
TEST(ParserProgram, RejectsALoneUnderscore)
{
    ExpectCode("import ifj26._\n", 2);
    ExpectCode(InFunc("  val _ = 1\n"), 2);
    ExpectCode(InFunc("  var x = 1\n  _ = 3\n"), 2);
}

/*
 * AI coworked, refactor, tested:
 *   prompt: issue #187, "Lex a lone underscore as a token so its use is a
 *   syntax error"
 */
TEST(ParserProgram, AcceptsIdentifiersStartingWithUnderscore)
{
    ExpectCode(InFunc("  val _x = 1\n  val __ = _x\n  val a_b = __\n"), 0);
}

// Rule 4: <after_prolog> -> TOKEN_EOF, so a prolog alone is a valid program
TEST(ParserProgram, AcceptsPrologOnly)
{
    ExpectCode("import ifj26.*", 0);
    ExpectCode("import ifj26.*\n", 0);
}

// A ')' without its '(' is a syntax error, not a lexical one (#195)
/*
 * AI coworked, refactor, tested:
 *   prompt: issue #195, "Report a stray closing parenthesis as a syntax error"
 */
TEST(ParserProgram, RejectsAStrayClosingParen)
{
    ExpectCode(InFunc("  val x = (1 + 2))\n"), 2);
    ExpectCode(InFunc("  )\n"), 2);
}

TEST(ParserProgram, RejectsMissingProlog)
{
    ExpectCode("def f(): Int = 1\n", 2);
}

// rules 5-7: <top_level>

TEST(ParserProgram, RejectsStatementsAtTopLevel)
{
    ExpectCode("import ifj26.*\nval x = 1\n", 2);
    ExpectCode("import ifj26.*\nif 1 < 2 then\n  ()\n", 2);
    ExpectCode("import ifj26.*\nprint(1)\n", 2);
}

// rules 8-12: <func_def>, <opt_main>, <main_eol>

TEST(ParserProgram, AcceptsBothMainLayouts)
{
    ExpectCode("import ifj26.*\n@main def m(): Unit =\n  ()\n", 0);
    ExpectCode("import ifj26.*\n@main\ndef m(): Unit =\n  ()\n", 0);
}

// Semantic rules, not syntax
TEST(ParserProgram, LeavesMainRuleToSemanticAnalysis)
{
    ExpectCode("import ifj26.*\ndef f(): Int = 1\n", 0);
    ExpectCode("import ifj26.*\n@main def a(): Unit =\n  ()\n"
               "@main def b(): Unit =\n  ()\n",
               0);
    ExpectCode("import ifj26.*\n@main def a(n: Int): Int = n\n", 0);
}

// rules 13-17: <func_head>, <params>, <params_rest>

TEST(ParserProgram, AcceptsEveryParamListShape)
{
    ExpectCode("import ifj26.*\ndef f = 1\n", 0);
    ExpectCode("import ifj26.*\ndef f() = 1\n", 0);
    ExpectCode("import ifj26.*\ndef f(a: Int) = a\n", 0);
    ExpectCode("import ifj26.*\ndef f()(a: Int) = a\n", 0);
    ExpectCode("import ifj26.*\ndef f(a: Int)(b: Int)(c: Int) = a\n", 0);
}

// rules 18-25: <paren_group>, <opt_param_list>, <param>, <param_rest>,
// <comma_rest>

TEST(ParserProgram, AcceptsTrailingCommaOnItsOwnLine)
{
    ExpectCode("import ifj26.*\ndef f(a: Int,\n      b: Int,\n     ) = a\n", 0);
}

TEST(ParserProgram, RejectsTrailingCommaOnTheSameLine)
{
    ExpectCode("import ifj26.*\ndef f(a: Int,) = a\n", 2);
}

TEST(ParserProgram, RejectsMalformedParamLists)
{
    ExpectCode("import ifj26.*\ndef f(, a: Int) = a\n", 2);
    ExpectCode("import ifj26.*\ndef f(a) = a\n", 2);
    ExpectCode("import ifj26.*\ndef f(a:) = a\n", 2);
}

// rules 26-32: <opt_return_type>, <type>

TEST(ParserProgram, AcceptsEveryTypeKeyword)
{
    ExpectCode("import ifj26.*\n"
               "def f(a: Int, b: Double, c: String, d: Unit, e: Boolean) = a\n",
               0);
}

// A name in place of a type is an undefined type, a semantic error 3 that
// the parser reports only once the whole program is syntactically fine (#197)
/*
 * AI refactor:
 *   prompt: issue #197, "Report a name used as a type as undefined type error
 *   3"
 */
TEST(ParserProgram, ReportsAnUnknownTypeNameAsThree)
{
    ExpectCode("import ifj26.*\ndef f(a: Foo) = a\n", 3);
    ExpectCode("import ifj26.*\ndef f(): Foo = 1\n", 3);
    ExpectCode(InFunc("  val x: Integer = 1\n"), 3);
}

/*
 * AI coworked, refactor, tested:
 *   prompt: issue #197, "Report a name used as a type as undefined type error
 *   3"
 */
TEST(ParserProgram, PrefersASyntaxErrorToAnUnknownTypeName)
{
    ExpectCode("import ifj26.*\ndef f(a: Foo): Int = 1\nval\n", 2);
}

// rules 33-35: <body>, <body_rest>

TEST(ParserProgram, AcceptsInlineAndBlockBodies)
{
    ExpectCode("import ifj26.*\ndef f(): Int = 1\n", 0);
    ExpectCode("import ifj26.*\ndef f(): Int =\n  1\n", 0);
}

TEST(ParserProgram, AcceptsABodyThatEndsAtEndOfInput)
{
    ExpectCode("import ifj26.*\ndef f(): Int = 1", 0);
}

// Specifikace 5.3: the body can be an if-expression whose branch is a block,
// then the body ends in a DEDENT and no NEWLINE follows it.
TEST(ParserProgram, AcceptsABodyEndedByAnIfExpressionBlock)
{
    ExpectCode("import ifj26.*\ndef f(x: Int): Int = if x < 0 then\n  0 - x\n"
               "else\n  x\ndef g(): Int = 1\n",
               0);
    ExpectCode("import ifj26.*\ndef f(x: Int): Int = if x < 0 then\n  0 - x\n"
               "else\n  x\n",
               0);
    ExpectCode("import ifj26.*\ndef f(x: Int): Int = if x < 0 then 0 - x else\n"
               "  x\n@main def main(): Unit =\n  print(f(1))\n",
               0);
}

TEST(ParserProgram, RejectsTwoInlineBodiesOnOneLine)
{
    ExpectCode("import ifj26.*\ndef f(): Int = 1 def g(): Int = 2\n", 2);
}

// rule 36: <block>

TEST(ParserProgram, RejectsAnEmptyBlock)
{
    ExpectCode("import ifj26.*\ndef f(): Int =\n", 2);
}

TEST(ParserProgram, AcceptsABlockThatRunsToEndOfInput)
{
    ExpectCode("import ifj26.*\ndef f(): Int =\n  1", 0);
}

// An expression whose operand ended in a block, followed by another statement.
// The lexer emits no NEWLINE between a DEDENT and the next token, so this only
// parses if the expression analysis stops on its own.
TEST(ParserProgram, AcceptsABlockEndedExpressionBeforeTheNextStatement)
{
    ExpectCode("import ifj26.*\ndef f(x: Int) =\n"
               "  val a = if x < 0 then\n"
               "    0 - x\n"
               "  else\n"
               "    x\n"
               "  a\n",
               0);
}

// rules 37-44: <stmt_list>, <stmt>

TEST(ParserProgram, AcceptsEveryStatementKind)
{
    ExpectCode(InFunc("  val a = 1\n"), 0);
    ExpectCode(InFunc("  var b: Int = 2\n"), 0);
    ExpectCode(InFunc("  b = 3\n"), 0);
    ExpectCode(InFunc("  print(1)\n"), 0);
    ExpectCode(InFunc("  return 1\n"), 0);
    ExpectCode(InFunc("  if 1 < 2 then\n    1\n  else\n    2\n"), 0);
    ExpectCode(InFunc("  while 1 < 2 do\n    1\n"), 0);
    ExpectCode(InFunc("  for i <- 1 to 5 do\n    1\n"), 0);
    ExpectCode(InFunc("  1 + 2\n"), 0);
}

// rules 45-53: <stmt_end>, <after_nl>, <after_semi>
// Acceptance criterion 3: ';' as a separator, and several statements on one
// logical line.

TEST(ParserProgram, AcceptsStatementsSeparatedBySemicolons)
{
    ExpectCode(InFunc("  val a = 1; val b = 2\n"), 0);
    ExpectCode(InFunc("  val a = 1; val b = 2; val c = 3\n"), 0);
}

TEST(ParserProgram, AcceptsASemicolonBeforeALineEnd)
{
    ExpectCode(InFunc("  val a = 1;\n  val b = 2\n"), 0);
    ExpectCode(InFunc("  val a = 1;\n"), 0);
}

TEST(ParserProgram, AcceptsStatementsOnSeparateLines)
{
    ExpectCode(InFunc("  val a = 1\n  val b = 2\n"), 0);
}

TEST(ParserProgram, RejectsTwoSeparatorsInARow)
{
    ExpectCode(InFunc("  return;;\n"), 2);
}

// rules 54-58: <var_def>, <var_decl>, <opt_annotation>

TEST(ParserProgram, AcceptsDefinitionsWithAndWithoutAnnotation)
{
    ExpectCode(InFunc("  val x = 1\n"), 0);
    ExpectCode(InFunc("  var x: Int = 1\n"), 0);
    ExpectCode(InFunc("  var x: Double = 1\n"), 0);
}

TEST(ParserProgram, RejectsAnInitialiserlessDefinition)
{
    ExpectCode(InFunc("  val x\n"), 2);
    ExpectCode(InFunc("  var x: Int\n"), 2);
}

// rule 59: <id_stmt>

TEST(ParserProgram, DistinguishesAssignmentFromAnExpressionStatement)
{
    ExpectCode(InFunc("  var x = 1\n  x = 2\n"), 0);
    ExpectCode(InFunc("  x\n"), 0);
    ExpectCode(InFunc("  x = \n"), 2);
}

// rules 60-66: <if_stmt>, <else_part>, <after_nl_else>, <else_next>
// Acceptance criterion 4: dangling else, both binding variants.

TEST(ParserProgram, AcceptsElseOnTheSameLine)
{
    ExpectCode(InFunc("  if 1 < 2 then 1 else 2\n"), 0);
}

TEST(ParserProgram, AcceptsElseAfterALineEnd)
{
    ExpectCode(InFunc("  if 1 < 2 then\n    1\n  else\n    2\n"), 0);
}

TEST(ParserProgram, AcceptsNestedIfsWithEitherElsePlacement)
{
    ExpectCode(InFunc("  if 1 < 2 then if 1 < 3 then 1 else 2\n"), 0);
    ExpectCode(InFunc("  if 1 < 2 then if 1 < 3 then 1\n  else 2\n"), 0);
}

TEST(ParserProgram, RejectsElseIndentedDeeperThanItsIf)
{
    ExpectCode(InFunc("  if 1 < 2 then\n    1\n    else\n      2\n"), 2);
}

// Specifikace 1.2: a block cannot start inside parentheses, so a branch body
// there has to stay on the line of its 'then' or 'else'.
TEST(ParserProgram, RejectsABranchBlockInsideParentheses)
{
    ExpectCode(
        InFunc("  val x = (if 1 < 2 then\n      1\n    else\n      2)\n"), 2);
    ExpectCode(InFunc("  val x = (if 1 < 2 then 1 else\n      2)\n"), 2);
    ExpectCode(
        InFunc(
            "  val x = (if 1 < 2 then 1 else\n      if 1 < 3 then 2 else 3)\n"),
        2);
}

TEST(ParserProgram, AcceptsAnIfInsideParenthesesWithElseOnTheNextLine)
{
    ExpectCode(InFunc("  val x = (if 1 < 2 then 1 else 2)\n"), 0);
    ExpectCode(InFunc("  val x = (if 1 < 2 then 1\n      else 2)\n"), 0);
}

TEST(ParserProgram, AcceptsElseIfChains)
{
    ExpectCode(InFunc("  if 1 < 2 then 1\n  else if 1 < 3 then 2\n  else 3\n"),
               0);
    // BOOLTHEN makes the final else optional in statement position
    ExpectCode(InFunc("  if 1 < 2 then 1\n  else if 1 < 3 then 2\n"), 0);
    ExpectCode(InFunc("  if 1 < 2 then 1\n"), 0);
}

// rule 67: <while_stmt>

TEST(ParserProgram, AcceptsWhileWithInlineOrBlockBody)
{
    ExpectCode(InFunc("  while 1 < 2 do 1\n"), 0);
    ExpectCode(InFunc("  while 1 < 2 do\n    1\n"), 0);
}

TEST(ParserProgram, RejectsWhileWithoutABody)
{
    ExpectCode(InFunc("  while 1 < 2 do\n"), 2);
}

// rules 68-70: <return_stmt>, <return_rest>

TEST(ParserProgram, AcceptsReturnWithAndWithoutAValue)
{
    ExpectCode("import ifj26.*\ndef f(): Int =\n  return 1\n", 0);
    ExpectCode("import ifj26.*\ndef f(): Unit =\n  return\n", 0);
    ExpectCode("import ifj26.*\ndef f(): Unit =\n  return;\n", 0);
}

// rules 71-78: <branch_body>, <inline_stmt>
TEST(ParserProgram, RejectsADefinitionInAnInlineBody)
{
    // <inline_stmt> has no <var_def> alternative
    ExpectCode(InFunc("  if 1 < 2 then val x = 1 else 2\n"), 2);
}

// rules 79-85: <for_stmt>, <for_head>, <generator>, <range_op>, <opt_step>

TEST(ParserProgram, AcceptsEveryRangeForm)
{
    ExpectCode(InFunc("  for i <- 1 to 5 do 1\n"), 0);
    ExpectCode(InFunc("  for i <- 1 until 5 do 1\n"), 0);
    ExpectCode(InFunc("  for i <- 1 to 5 by 2 do 1\n"), 0);
}

TEST(ParserProgram, RejectsByAfterUntil)
{
    ExpectCode(InFunc("  for i <- 1 until 5 by 2 do 1\n"), 2);
}

TEST(ParserProgram, RejectsMalformedGenerators)
{
    ExpectCode(InFunc("  for i <- 1 to 5 by do 1\n"), 2);
    ExpectCode(InFunc("  for i <- 1 thru 5 do 1\n"), 2);
}

TEST(ParserProgram, AcceptsACompoundLowerBound)
{
    ExpectCode(InFunc("  for i <- 1 + 2 to 9 do 1\n"), 0);
}

// rules 86-90: <inline_guards>, <multiline_guards>, <guard>

TEST(ParserProgram, AcceptsInlineGuards)
{
    ExpectCode(InFunc("  for i <- 1 to 5 if i > 1 do 1\n"), 0);
    ExpectCode(InFunc("  for i <- 1 to 5 if i > 1 if i < 4 do 1\n"), 0);
}

TEST(ParserProgram, AcceptsAMultilineHead)
{
    ExpectCode(InFunc("  for\n    i <- 1 to 5\n    if i > 1\n  do\n    1\n"),
               0);
}

// rules 91-96: <ext_def>, <ext_body>, <ext_list>, <ext_list_rest>,
// <ext_method>

TEST(ParserProgram, AcceptsExtensionMethods)
{
    ExpectCode("import ifj26.*\nextension (v: Int)\n  def twice: Int = v * 2\n",
               0);
    ExpectCode("import ifj26.*\nextension (v: Int)\n"
               "  def a: Int = v\n  def b: Int = v\n  def c: Int = v\n",
               0);
}

TEST(ParserProgram, AcceptsABlockBodiedExtensionMethod)
{
    ExpectCode("import ifj26.*\nextension (v: Int)\n  def twice: Int =\n"
               "    v * 2\n",
               0);
}

TEST(ParserProgram, RejectsMalformedExtensions)
{
    ExpectCode("import ifj26.*\nextension (v: Int)\n", 2);
    ExpectCode("import ifj26.*\nextension v: Int\n  def a: Int = v\n", 2);
}

// interpolated strings (INTERPOLATEDS, Spec 5.6, p.13, #146)
TEST(ParserProgram, AcceptsInterpolatedStringsWhereverAnExpressionGoes)
{
    ExpectCode(InFunc("  val s = s\"$a${b + 1} costs $$0\"\n"), 0);
    ExpectCode(InFunc("  print(s\"x=$x\")\n"), 0);
    ExpectCode(InFunc("  if s\"$a\" == \"\" then\n    1\n  else\n    2\n"), 0);
    ExpectCode(InFunc("  val s = s\"a\" + s\"\"\"b\n$c\"\"\"\n"), 0);
    ExpectCode(InFunc("  val s = s\"${f(\"abc\", s\"$x\")}\"\n"), 0);
}

// The lexer accepts the boundary, the expression inside it is the parser's
TEST(ParserProgram, RejectsAMalformedExpressionInsideAnInterpolation)
{
    ExpectCode(InFunc("  val s = s\"${a +}\"\n"), 2);
    ExpectCode(InFunc("  val s = s\"${a b}\"\n"), 2);
    ExpectCode(InFunc("  val s = s\"${a, b}\"\n"), 2);
    ExpectCode(InFunc("  val s = s\"${val}\"\n"), 2);
}

// Malformed boundaries are lexical errors and stay so through the parser
TEST(ParserProgram, MalformedInterpolationIsLexicalError)
{
    ExpectCode(InFunc("  val s = s\"$\"\n"), 1);
    ExpectCode(InFunc("  val s = s\"${}\"\n"), 1);
    ExpectCode(InFunc("  val s = s\"${a\n"), 1);
}

} // namespace
