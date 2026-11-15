// Jadro precedencni analyzy (#37): tabulka, zarazka a ukonceni.
// Redukce podle pravidel (#123) jeste neni, takze tady jsou zatim jen
// vstupy, ktere musi skoncit na prazdne bunce tabulky.
#include <gtest/gtest.h>

#include <string>

extern "C" {
#include "../src/lexer.h"
#include "../src/parser_expr.h"
}

namespace {

FILE *StreamOf(const std::string &text) {
    FILE *stream = tmpfile();
    EXPECT_NE(stream, nullptr);
    fwrite(text.data(), 1, text.size(), stream);
    rewind(stream);
    return stream;
}

// Prozene vyraz analyzou a vrati jeji navratovy kod.
int StatusOf(const std::string &src) {
    FILE *stream = StreamOf(src);
    lexer_init(stream);
    parse_expr();
    const int code = parse_expr_status();
    lexer_cleanup();
    fclose(stream);
    return code;
}

// [<, <=] je prazdna: relacni operatory jsou bez asociativity (Spec 3, s. 7)
TEST(PrecedenceCore, RejectsChainedRelational) {
    EXPECT_EQ(StatusOf("a < b <= c\n"), 2);
}

// [==, !=] je prazdna ze stejneho duvodu, jen o hladinu niz
TEST(PrecedenceCore, RejectsChainedEquality) {
    EXPECT_EQ(StatusOf("a == b != c\n"), 2);
}

// [(, $] je prazdna: vyraz skoncil uvnitr zavorek
TEST(PrecedenceCore, RejectsUnclosedParen) {
    EXPECT_EQ(StatusOf("(a + b\n"), 2);
}

// [$, )] je prazdna: zaviraci zavorka bez oteviraci
TEST(PrecedenceCore, RejectsStrayClosingParen) {
    EXPECT_EQ(StatusOf(")\n"), 2);
}

// [i, i] je prazdna: dva operandy vedle sebe nejsou vyraz
TEST(PrecedenceCore, RejectsAdjacentOperands) {
    EXPECT_EQ(StatusOf("a b\n"), 2);
}

// [$, $] je prazdna a telo cyklu bezi driv nez test, takze prazdny vstup
// skonci chybou, ne prijetim (R3 v docs/precedencni_tabulka.md)
TEST(PrecedenceCore, RejectsEmptyExpression) {
    EXPECT_EQ(StatusOf("\n"), 2);
}

// --- prijate vyrazy: obe trasovani z docs/pravidla_redukce.md ---

TEST(PrecedenceCore, AcceptsUnaryMinusBeforeDivision) {
    EXPECT_EQ(StatusOf("-7 / 2\n"), 0);
}

TEST(PrecedenceCore, AcceptsBinaryAndUnaryMinusSideBySide) {
    EXPECT_EQ(StatusOf("a - -b\n"), 0);
}

TEST(PrecedenceCore, AcceptsNestedParens) {
    EXPECT_EQ(StatusOf("(a + b) * (c - 1)\n"), 0);
}

TEST(PrecedenceCore, AcceptsRelationalAcrossPriorityLevels) {
    EXPECT_EQ(StatusOf("a < b == c < d\n"), 0);
}

// --- odmitnute na chybejicim pravidle, ne na prazdne bunce ---

// Spec 4, pozn. 2 (s. 8): unarni plus neni podporovan, handle '+u E' nema pravidlo
TEST(PrecedenceCore, RejectsUnaryPlus) {
    EXPECT_EQ(StatusOf("+a\n"), 2);
}

// Handle '( )' nema pravidlo
TEST(PrecedenceCore, RejectsEmptyParens) {
    EXPECT_EQ(StatusOf("()\n"), 2);
}

// Handle 'E +' nema pravidlo
TEST(PrecedenceCore, RejectsTrailingOperator) {
    EXPECT_EQ(StatusOf("a +\n"), 2);
}

}  // namespace
