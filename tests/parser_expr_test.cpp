// Jadro precedencni analyzy (#37): tabulka, zarazka a ukonceni, a tvar AST,
// ktery z redukci podle pravidel (#123) vznikne (#38). PrecedenceCore hlida
// vstupy koncici na prazdne bunce nebo na chybejicim pravidle, ExprAst to,
// co se postavi z prijatych.
#include <gtest/gtest.h>

#include <string>

extern "C"
{
#include "../src/lexer.h"
#include "../src/parser_expr.h"
}

namespace
{

FILE* StreamOf(const std::string& text)
{
    FILE* stream = tmpfile();
    EXPECT_NE(stream, nullptr);
    fwrite(text.data(), 1, text.size(), stream);
    rewind(stream);
    return stream;
}

// Drzi arenu nazivu, dokud se test kouka na uzly, a uklidi ji za nim.
// Lexer se zavira uz v konstruktoru, takze cteni retezce z uzlu zaroven
// dokazuje, ze si ho arena zkopirovala a nedrzi ukazatel do lexeru.
class ParsedExpr
{
  public:
    explicit ParsedExpr(const std::string& src) : stream_(StreamOf(src))
    {
        lexer_init(stream_);
        root_ = parse_expr();
        status_ = parse_expr_status();
        lexer_cleanup();
    }

    ~ParsedExpr()
    {
        ast_release_all();
        fclose(stream_);
    }

    ParsedExpr(const ParsedExpr&) = delete;
    ParsedExpr& operator=(const ParsedExpr&) = delete;

    Node* root() const
    {
        return root_;
    }
    int status() const
    {
        return status_;
    }

  private:
    FILE* stream_;
    Node* root_ = nullptr;
    int status_ = 0;
};

// Prozene vyraz analyzou a vrati jeji navratovy kod.
int StatusOf(const std::string& src)
{
    FILE* stream = StreamOf(src);
    lexer_init(stream);
    parse_expr();
    const int code = parse_expr_status();
    lexer_cleanup();
    ast_release_all();
    fclose(stream);
    return code;
}

// [<, <=] je prazdna: relacni operatory jsou bez asociativity (Spec 3, s. 7)
TEST(PrecedenceCore, RejectsChainedRelational)
{
    EXPECT_EQ(StatusOf("a < b <= c\n"), 2);
}

// [==, !=] je prazdna ze stejneho duvodu, jen o hladinu niz
TEST(PrecedenceCore, RejectsChainedEquality)
{
    EXPECT_EQ(StatusOf("a == b != c\n"), 2);
}

// [(, $] je prazdna: vyraz skoncil uvnitr zavorek
TEST(PrecedenceCore, RejectsUnclosedParen)
{
    EXPECT_EQ(StatusOf("(a + b\n"), 2);
}

// Zaviraci zavorka bez oteviraci je platny lexem, chybna je az syntaxe
// (Spec 6, s. 17, #195)
/*
 * AI refactor:
 *   prompt: issue #195, "Report a stray closing parenthesis as a syntax error"
 */
TEST(PrecedenceCore, RejectsStrayClosingParen)
{
    EXPECT_EQ(StatusOf(")\n"), 2);
}

// [i, i] je prazdna: dva operandy vedle sebe nejsou vyraz
TEST(PrecedenceCore, RejectsAdjacentOperands)
{
    EXPECT_EQ(StatusOf("a b\n"), 2);
}

// [$, $] je prazdna a telo cyklu bezi driv nez test, takze prazdny vstup
// skonci chybou, ne prijetim (R3 v docs/precedencni_tabulka.md)
TEST(PrecedenceCore, RejectsEmptyExpression)
{
    EXPECT_EQ(StatusOf("\n"), 2);
}

// --- prijate vyrazy: obe trasovani z docs/pravidla_redukce.md ---

TEST(PrecedenceCore, AcceptsUnaryMinusBeforeDivision)
{
    EXPECT_EQ(StatusOf("-7 / 2\n"), 0);
}

TEST(PrecedenceCore, AcceptsBinaryAndUnaryMinusSideBySide)
{
    EXPECT_EQ(StatusOf("a - -b\n"), 0);
}

TEST(PrecedenceCore, AcceptsNestedParens)
{
    EXPECT_EQ(StatusOf("(a + b) * (c - 1)\n"), 0);
}

TEST(PrecedenceCore, AcceptsRelationalAcrossPriorityLevels)
{
    EXPECT_EQ(StatusOf("a < b == c < d\n"), 0);
}

// --- odmitnute na chybejicim pravidle, ne na prazdne bunce ---

// Spec 4, pozn. 2 (s. 8): unarni plus neni podporovan, handle '+u E' nema
// pravidlo
TEST(PrecedenceCore, RejectsUnaryPlus)
{
    EXPECT_EQ(StatusOf("+a\n"), 2);
}

// '()' je literal hodnoty Unit: bunka [(, )] je '=', handle
// '( )' ma pravidlo 17 a vznikne uzel N_IDENT se jmenem UNIT_LITERAL_NAME
TEST(ExprAst, EmptyParensAreTheUnitLiteral)
{
    const ParsedExpr parsed("()\n");
    ASSERT_EQ(parsed.status(), 0);
    ASSERT_NE(parsed.root(), nullptr);
    ASSERT_EQ(parsed.root()->kind, N_IDENT);
    EXPECT_STREQ(parsed.root()->ident.name, UNIT_LITERAL_NAME);
}

// Handle 'E +' nema pravidlo
TEST(PrecedenceCore, RejectsTrailingOperator)
{
    EXPECT_EQ(StatusOf("a +\n"), 2);
}

// --- Tvar AST z redukci (#38) ---------------------------------------------

// Nizsi priorita je vys ve strome, takze nasobeni visi pod scitanim
TEST(ExprAst, PriorityPutsMulBelowPlus)
{
    const ParsedExpr parsed("a + b * c\n");
    ASSERT_EQ(parsed.status(), 0);
    ASSERT_NE(parsed.root(), nullptr);

    const Node* root = parsed.root();
    ASSERT_EQ(root->kind, N_BIN_OP);
    EXPECT_EQ(root->bin_op.op, TOKEN_PLUS);
    EXPECT_EQ(root->bin_op.lhs->kind, N_IDENT);
    ASSERT_EQ(root->bin_op.rhs->kind, N_BIN_OP);
    EXPECT_EQ(root->bin_op.rhs->bin_op.op, TOKEN_MUL);
}

// Leva asociativita: 'a - b - c' je '(a - b) - c', ne 'a - (b - c)'
TEST(ExprAst, MinusAssociatesLeft)
{
    const ParsedExpr parsed("a - b - c\n");
    ASSERT_EQ(parsed.status(), 0);
    ASSERT_NE(parsed.root(), nullptr);

    const Node* root = parsed.root();
    ASSERT_EQ(root->kind, N_BIN_OP);
    EXPECT_EQ(root->bin_op.op, TOKEN_MINUS);
    ASSERT_EQ(root->bin_op.lhs->kind, N_BIN_OP);
    EXPECT_EQ(root->bin_op.lhs->bin_op.op, TOKEN_MINUS);
    EXPECT_EQ(root->bin_op.rhs->kind, N_IDENT);
}

// Pravidlo 2 uzel nestavi, prioritu uz nese tvar stromu
TEST(ExprAst, ParensLeaveNoNode)
{
    const ParsedExpr parsed("(a + b) * c\n");
    ASSERT_EQ(parsed.status(), 0);
    ASSERT_NE(parsed.root(), nullptr);

    const Node* root = parsed.root();
    ASSERT_EQ(root->kind, N_BIN_OP);
    EXPECT_EQ(root->bin_op.op, TOKEN_MUL);
    ASSERT_EQ(root->bin_op.lhs->kind, N_BIN_OP);
    EXPECT_EQ(root->bin_op.lhs->bin_op.op, TOKEN_PLUS);
}

// Zavorka kolem operandu nesmi pridat obal
TEST(ExprAst, ParenthesisedOperandStaysALeaf)
{
    const ParsedExpr parsed("(a)\n");
    ASSERT_EQ(parsed.status(), 0);
    ASSERT_NE(parsed.root(), nullptr);
    EXPECT_EQ(parsed.root()->kind, N_IDENT);
}

// --- Clen za uzavorkovanym operandem (#193) -------------------------------

// '.clen' po ')' se vaze jen na zavorku, ne na cely dosavadni vyraz:
// '1 + ("ab").length' je 1 + 2, ne (1 + "ab").length
/*
 * AI coworked, refactor, tested:
 *   prompt: issue #193, "Fix member access on a parenthesized operand inside a
 *   larger expression"
 */
TEST(ExprAst, MemberAfterParenBindsToTheParenOnly)
{
    const ParsedExpr parsed("1 + (\"ab\").length\n");
    ASSERT_EQ(parsed.status(), 0);
    ASSERT_NE(parsed.root(), nullptr);

    const Node* root = parsed.root();
    ASSERT_EQ(root->kind, N_BIN_OP);
    EXPECT_EQ(root->bin_op.op, TOKEN_PLUS);
    EXPECT_EQ(root->bin_op.lhs->kind, N_INT_LIT);
    const Node* member = root->bin_op.rhs;
    ASSERT_EQ(member->kind, N_MEMBER);
    EXPECT_STREQ(member->member.name, "length");
    EXPECT_EQ(member->member.receiver->kind, N_STRING_LIT);
}

// Unarni minus bere cely clen: '-("ab").length' je -2
/*
 * AI coworked, refactor, tested:
 *   prompt: issue #193, "Fix member access on a parenthesized operand inside a
 *   larger expression"
 */
TEST(ExprAst, UnaryMinusTakesTheWholeMemberChain)
{
    const ParsedExpr parsed("-(\"ab\").length\n");
    ASSERT_EQ(parsed.status(), 0);
    ASSERT_NE(parsed.root(), nullptr);

    const Node* root = parsed.root();
    ASSERT_EQ(root->kind, N_UNARY_OP);
    EXPECT_EQ(root->unary_op.op, TOKEN_MINUS);
    ASSERT_EQ(root->unary_op.operand->kind, N_MEMBER);
    EXPECT_STREQ(root->unary_op.operand->member.name, "length");
}

// Uvnitr dalsich zavorek uz to neni syntakticka chyba
/*
 * AI coworked, refactor, tested:
 *   prompt: issue #193, "Fix member access on a parenthesized operand inside a
 *   larger expression"
 */
TEST(ExprAst, MemberAfterParenInsideParens)
{
    const ParsedExpr parsed("((s).length) + 1\n");
    ASSERT_EQ(parsed.status(), 0);
    ASSERT_NE(parsed.root(), nullptr);

    const Node* root = parsed.root();
    ASSERT_EQ(root->kind, N_BIN_OP);
    ASSERT_EQ(root->bin_op.lhs->kind, N_MEMBER);
    EXPECT_EQ(root->bin_op.lhs->member.receiver->kind, N_IDENT);
    EXPECT_EQ(root->bin_op.rhs->kind, N_INT_LIT);
}

// Zavorka kolem celeho vyrazu dal dava clen celemu vyrazu
// a retezeni pokracuje: '(1 + 2).toString.length'
/*
 * AI coworked, refactor, tested:
 *   prompt: issue #193, "Fix member access on a parenthesized operand inside a
 *   larger expression"
 */
TEST(ExprAst, MemberChainOnAParenthesisedSum)
{
    const ParsedExpr parsed("\"a\" + (1 + 2).toString.length\n");
    ASSERT_EQ(parsed.status(), 0);
    ASSERT_NE(parsed.root(), nullptr);

    const Node* root = parsed.root();
    ASSERT_EQ(root->kind, N_BIN_OP);
    const Node* length = root->bin_op.rhs;
    ASSERT_EQ(length->kind, N_MEMBER);
    EXPECT_STREQ(length->member.name, "length");
    const Node* to_string = length->member.receiver;
    ASSERT_EQ(to_string->kind, N_MEMBER);
    EXPECT_STREQ(to_string->member.name, "toString");
    ASSERT_EQ(to_string->member.receiver->kind, N_BIN_OP);
    EXPECT_EQ(to_string->member.receiver->bin_op.op, TOKEN_PLUS);
}

// Metoda s argumenty na zavorce uprostred vyrazu: '(v - 1).f(2) * v'
/*
 * AI coworked, refactor, tested:
 *   prompt: issue #193, "Fix member access on a parenthesized operand inside a
 *   larger expression"
 */
TEST(ExprAst, MethodCallAfterParenIsAnOperand)
{
    const ParsedExpr parsed("(v - 1).f(2) * v\n");
    ASSERT_EQ(parsed.status(), 0);
    ASSERT_NE(parsed.root(), nullptr);

    const Node* root = parsed.root();
    ASSERT_EQ(root->kind, N_BIN_OP);
    EXPECT_EQ(root->bin_op.op, TOKEN_MUL);
    const Node* call = root->bin_op.lhs;
    ASSERT_EQ(call->kind, N_MEMBER);
    EXPECT_STREQ(call->member.name, "f");
    EXPECT_NE(call->member.arg_lists.head, nullptr);
    EXPECT_EQ(call->member.receiver->kind, N_BIN_OP);
}

// '()' je taky operand v zavorkach: '().toString'
/*
 * AI coworked, refactor, tested:
 *   prompt: issue #193, "Fix member access on a parenthesized operand inside a
 *   larger expression"
 */
TEST(ExprAst, MemberOnTheUnitLiteral)
{
    const ParsedExpr parsed("\"x\" + ().toString\n");
    ASSERT_EQ(parsed.status(), 0);
    ASSERT_NE(parsed.root(), nullptr);

    const Node* member = parsed.root()->bin_op.rhs;
    ASSERT_EQ(member->kind, N_MEMBER);
    ASSERT_EQ(member->member.receiver->kind, N_IDENT);
    EXPECT_STREQ(member->member.receiver->ident.name, UNIT_LITERAL_NAME);
}

// Unarni minus ma prioritu 1, takze vaze driv nez nasobeni
TEST(ExprAst, UnaryMinusBindsTighterThanMul)
{
    const ParsedExpr parsed("-a * b\n");
    ASSERT_EQ(parsed.status(), 0);
    ASSERT_NE(parsed.root(), nullptr);

    const Node* root = parsed.root();
    ASSERT_EQ(root->kind, N_BIN_OP);
    EXPECT_EQ(root->bin_op.op, TOKEN_MUL);
    ASSERT_EQ(root->bin_op.lhs->kind, N_UNARY_OP);
    EXPECT_EQ(root->bin_op.lhs->unary_op.op, TOKEN_MINUS);
    EXPECT_EQ(root->bin_op.lhs->unary_op.operand->kind, N_IDENT);
}

// Binarni a unarni minus vedle sebe: 'a - -b'
TEST(ExprAst, TellsBinaryAndUnaryMinusApart)
{
    const ParsedExpr parsed("a - -b\n");
    ASSERT_EQ(parsed.status(), 0);
    ASSERT_NE(parsed.root(), nullptr);

    const Node* root = parsed.root();
    ASSERT_EQ(root->kind, N_BIN_OP);
    EXPECT_EQ(root->bin_op.op, TOKEN_MINUS);
    EXPECT_EQ(root->bin_op.lhs->kind, N_IDENT);
    ASSERT_EQ(root->bin_op.rhs->kind, N_UNARY_OP);
    EXPECT_EQ(root->bin_op.rhs->unary_op.op, TOKEN_MINUS);
}

// Pravidlo 1 vybira uzel podle typu tokenu, ne podle symbolu tabulky
TEST(ExprAst, IntLiteralKeepsItsValue)
{
    const ParsedExpr parsed("42\n");
    ASSERT_EQ(parsed.status(), 0);
    ASSERT_NE(parsed.root(), nullptr);
    ASSERT_EQ(parsed.root()->kind, N_INT_LIT);
    EXPECT_EQ(parsed.root()->int_lit.value, 42);
}

TEST(ExprAst, DoubleLiteralKeepsItsValue)
{
    const ParsedExpr parsed("1.5\n");
    ASSERT_EQ(parsed.status(), 0);
    ASSERT_NE(parsed.root(), nullptr);
    ASSERT_EQ(parsed.root()->kind, N_DOUBLE_LIT);
    EXPECT_DOUBLE_EQ(parsed.root()->double_lit.value, 1.5);
}

// Retezec se cte az po lexer_cleanup, takze projde jen vlastni kopie v arene
TEST(ExprAst, StringLiteralIsCopiedIntoTheArena)
{
    const ParsedExpr parsed("\"ahoj\"\n");
    ASSERT_EQ(parsed.status(), 0);
    ASSERT_NE(parsed.root(), nullptr);
    ASSERT_EQ(parsed.root()->kind, N_STRING_LIT);
    ASSERT_NE(parsed.root()->string_lit.value, nullptr);
    EXPECT_STREQ(parsed.root()->string_lit.value, "ahoj");
}

TEST(ExprAst, IdentifierNameIsCopiedIntoTheArena)
{
    const ParsedExpr parsed("promenna\n");
    ASSERT_EQ(parsed.status(), 0);
    ASSERT_NE(parsed.root(), nullptr);
    ASSERT_EQ(parsed.root()->kind, N_IDENT);
    ASSERT_NE(parsed.root()->ident.name, nullptr);
    EXPECT_STREQ(parsed.root()->ident.name, "promenna");
}

// Pozici binarniho uzlu dava operator, aby chyba ukazala na nej
TEST(ExprAst, BinaryNodeTakesThePositionOfItsOperator)
{
    const ParsedExpr parsed("a + b\n");
    ASSERT_EQ(parsed.status(), 0);
    ASSERT_NE(parsed.root(), nullptr);
    EXPECT_EQ(parsed.root()->pos.line, 1);
    EXPECT_EQ(parsed.root()->pos.col, 3);
}

// Kontrakt z parser_expr.h: pri chybe se vraci NULL, ne rozdelany podstrom
TEST(ExprAst, ReturnsNullOnError)
{
    const ParsedExpr parsed("a b\n");
    EXPECT_EQ(parsed.status(), 2);
    EXPECT_EQ(parsed.root(), nullptr);
}

// --- Relacni operatory a zavorky (#39) ------------------------------------

// Kazdy operator hladin 4 a 5 musi postavit vlastni uzel. Radky tabulky,
// na ktere se zadny test nepodiva, jsou presne ty, kde se schova posunuta
// bunka, takze tady jde o pokryti, ne o chytrost.
TEST(ExprRelational, EveryOperatorBuildsItsOwnNode)
{
    const struct
    {
        const char* src;
        token_type_t op;
    } cases[] = {
        {"a < b\n", TOKEN_LT},  {"a <= b\n", TOKEN_LEQ},
        {"a > b\n", TOKEN_GT},  {"a >= b\n", TOKEN_GEQ},
        {"a == b\n", TOKEN_EQ}, {"a != b\n", TOKEN_NEQ},
    };

    for (const auto& c : cases)
    {
        SCOPED_TRACE(c.src);
        const ParsedExpr parsed(c.src);

        ASSERT_EQ(parsed.status(), 0);
        ASSERT_NE(parsed.root(), nullptr);
        ASSERT_EQ(parsed.root()->kind, N_BIN_OP);
        EXPECT_EQ(parsed.root()->bin_op.op, c.op);
        EXPECT_EQ(parsed.root()->bin_op.lhs->kind, N_IDENT);
        EXPECT_EQ(parsed.root()->bin_op.rhs->kind, N_IDENT);
    }
}

// Hladina 4 je nad hladinami 2 a 3, takze relace je korenem a aritmetika
// visi pod ni z obou stran
TEST(ExprRelational, RelationSitsAboveArithmetic)
{
    const ParsedExpr parsed("a + b < c * d\n");
    ASSERT_EQ(parsed.status(), 0);
    ASSERT_NE(parsed.root(), nullptr);

    const Node* root = parsed.root();
    ASSERT_EQ(root->kind, N_BIN_OP);
    EXPECT_EQ(root->bin_op.op, TOKEN_LT);
    ASSERT_EQ(root->bin_op.lhs->kind, N_BIN_OP);
    EXPECT_EQ(root->bin_op.lhs->bin_op.op, TOKEN_PLUS);
    ASSERT_EQ(root->bin_op.rhs->kind, N_BIN_OP);
    EXPECT_EQ(root->bin_op.rhs->bin_op.op, TOKEN_MUL);
}

// Skutecne vnorene zavorky, ne dvoje vedle sebe: ((a + b) * c) - d
TEST(ExprRelational, NestedParensNestTheTree)
{
    const ParsedExpr parsed("((a + b) * c) - d\n");
    ASSERT_EQ(parsed.status(), 0);
    ASSERT_NE(parsed.root(), nullptr);

    const Node* root = parsed.root();
    ASSERT_EQ(root->kind, N_BIN_OP);
    EXPECT_EQ(root->bin_op.op, TOKEN_MINUS);
    EXPECT_EQ(root->bin_op.rhs->kind, N_IDENT);

    const Node* mul = root->bin_op.lhs;
    ASSERT_EQ(mul->kind, N_BIN_OP);
    EXPECT_EQ(mul->bin_op.op, TOKEN_MUL);
    ASSERT_EQ(mul->bin_op.lhs->kind, N_BIN_OP);
    EXPECT_EQ(mul->bin_op.lhs->bin_op.op, TOKEN_PLUS);
    EXPECT_EQ(mul->bin_op.rhs->kind, N_IDENT);
}

// Kolikrat zavorku obalis, tolikrat ji pravidlo 2 zahodi
TEST(ExprRelational, RepeatedParensCollapse)
{
    const ParsedExpr parsed("((a))\n");
    ASSERT_EQ(parsed.status(), 0);
    ASSERT_NE(parsed.root(), nullptr);
    EXPECT_EQ(parsed.root()->kind, N_IDENT);
}

// Bunka [-u, -u] je '<', tedy pravoasociativni: '- -a' je '-(-a)'.
// Je to jedina pravoasociativni hladina v cele tabulce.
TEST(ExprRelational, DoubleUnaryMinusNests)
{
    const ParsedExpr parsed("- -a\n");
    ASSERT_EQ(parsed.status(), 0);
    ASSERT_NE(parsed.root(), nullptr);

    const Node* root = parsed.root();
    ASSERT_EQ(root->kind, N_UNARY_OP);
    EXPECT_EQ(root->unary_op.op, TOKEN_MINUS);
    ASSERT_EQ(root->unary_op.operand->kind, N_UNARY_OP);
    EXPECT_EQ(root->unary_op.operand->unary_op.operand->kind, N_IDENT);
}

// '+' na String je pro parser obycejne scitani; ze String + String neni
// Int resi az semanticka analyza, ne precedencni tabulka
TEST(ExprRelational, StringConcatPassesTheParser)
{
    const ParsedExpr parsed("\"a\" + \"b\"\n");
    ASSERT_EQ(parsed.status(), 0);
    ASSERT_NE(parsed.root(), nullptr);

    const Node* root = parsed.root();
    ASSERT_EQ(root->kind, N_BIN_OP);
    EXPECT_EQ(root->bin_op.op, TOKEN_PLUS);
    EXPECT_EQ(root->bin_op.lhs->kind, N_STRING_LIT);
    EXPECT_EQ(root->bin_op.rhs->kind, N_STRING_LIT);
}

} // namespace
