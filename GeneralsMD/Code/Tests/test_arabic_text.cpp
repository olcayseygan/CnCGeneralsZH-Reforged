// test_arabic_text.cpp: Arabic typed by a player made drawable (Lib/ArabicText.h, GitHub #321).
// Letters take their joined forms, lam and alef their ligature, and a line holding Arabic is laid out
// right to left with Latin words and numbers kept left to right inside it.

#include "test_harness.h"

#include "Lib/ArabicText.h"

#include <string.h>
#include <vector>

namespace {

std::vector<WideChar> prepared( const WideChar *text )
{
	size_t length = 0;
	while( text[ length ] != 0 )
		++length;
	std::vector<WideChar> out( length + 1 );
	ArabicText::prepare( text, &out[ 0 ], (int)out.size() );
	size_t written = 0;
	while( out[ written ] != 0 )
		++written;
	out.resize( written );
	return out;
}

/// every character one unit wide, so a wrap width is a count of drawn characters
struct UnitWidth
{
	float operator()( WideChar ) const { return 1.0f; }
};

bool equals( const std::vector<WideChar> &got, const WideChar *expected, size_t count )
{
	return got.size() == count && ( count == 0 || memcmp( &got[ 0 ], expected, count * sizeof( WideChar ) ) == 0 );
}

}

TEST(arabic_salam_joins_its_letters_and_reads_right_to_left)
{
	// seen lam alef meem: initial seen, the final lam-alef ligature, an isolated meem after the alef
	const WideChar text[] = { 0x0633, 0x0644, 0x0627, 0x0645, 0 };
	const WideChar drawn[] = { 0xFEE1, 0xFEFC, 0xFEB3 };
	CHECK( equals( prepared( text ), drawn, 3 ) );
}

TEST(arabic_marhaba_takes_all_four_forms)
{
	// meem reh hah beh alef: initial, final, initial after a right-joining reh, medial, final
	const WideChar text[] = { 0x0645, 0x0631, 0x062D, 0x0628, 0x0627, 0 };
	const WideChar drawn[] = { 0xFE8E, 0xFE92, 0xFEA3, 0xFEAE, 0xFEE3 };
	CHECK( equals( prepared( text ), drawn, 5 ) );
}

TEST(arabic_keeps_latin_and_numbers_left_to_right_inside_the_line)
{
	// the line starts in Arabic, so it reads right to left and "abc 12" sits at its left, in order
	const WideChar text[] = { 0x0633, 0x0644, 0x0627, 0x0645, ' ', 'a', 'b', 'c', ' ', '1', '2', 0 };
	const WideChar drawn[] = { 'a', 'b', 'c', ' ', '1', '2', ' ', 0xFEE1, 0xFEFC, 0xFEB3 };
	CHECK( equals( prepared( text ), drawn, 10 ) );
}

TEST(arabic_name_inside_a_latin_sentence_keeps_the_sentence_in_order)
{
	// "Player salam has been defeated": only the name turns round
	const WideChar text[] = { 'P', 'l', 'a', 'y', 'e', 'r', ' ', 0x0633, 0x0644, 0x0627, 0x0645, ' ', 'w', 'o', 'n', 0 };
	const WideChar drawn[] = { 'P', 'l', 'a', 'y', 'e', 'r', ' ', 0xFEE1, 0xFEFC, 0xFEB3, ' ', 'w', 'o', 'n' };
	CHECK( equals( prepared( text ), drawn, 14 ) );
	// chat "[salam] hello": the bracket opens the line, the name inside it, then the message
	const WideChar chat[] = { '[', 0x0633, 0x0644, 0x0627, 0x0645, ']', ' ', 'h', 'i', 0 };
	const WideChar chatDrawn[] = { '[', 0xFEE1, 0xFEFC, 0xFEB3, ']', ' ', 'h', 'i' };
	CHECK( equals( prepared( chat ), chatDrawn, 8 ) );
	// "[ab] salam": a Latin name before an Arabic message, the line reads right to left
	const WideChar arabicChat[] = { '[', 'a', 'b', ']', ' ', 0x0633, 0x0644, 0x0627, 0x0645, 0 };
	const WideChar arabicChatDrawn[] = { 0xFEE1, 0xFEFC, 0xFEB3, ' ', '[', 'a', 'b', ']' };
	CHECK( equals( prepared( arabicChat ), arabicChatDrawn, 8 ) );
	// "salam [AB] cd#1 salam": a clan's tag stays whole before its member's name
	const WideChar clan[] = { 0x0633, 0x0644, 0x0627, 0x0645, ' ', '[', 'A', 'B', ']', ' ', 'c', 'd', '#', '1', ' ', 0x0633, 0x0644, 0x0627, 0x0645, 0 };
	const WideChar clanDrawn[] = { 0xFEE1, 0xFEFC, 0xFEB3, ' ', '[', 'A', 'B', ']', ' ', 'c', 'd', '#', '1', ' ', 0xFEE1, 0xFEFC, 0xFEB3 };
	CHECK( equals( prepared( clan ), clanDrawn, 17 ) );
}

TEST(arabic_persian_digits_read_left_to_right)
{
	const WideChar digits[] = { 0x06F1, 0x06F2, 0x06F3, 0 };
	CHECK( !ArabicText::needsPreparing( digits ) );
	const WideChar text[] = { 0x0633, 0x0644, 0x0627, 0x0645, ' ', 0x06F1, 0x06F2, 0 };
	const WideChar drawn[] = { 0x06F1, 0x06F2, ' ', 0xFEE1, 0xFEFC, 0xFEB3 };
	CHECK( equals( prepared( text ), drawn, 6 ) );
}

TEST(arabic_mirrors_brackets_and_leaves_other_lines_alone)
{
	const WideChar text[] = { '(', 0x0633, 0x0644, 0x0627, 0x0645, ')', '\n', 'h', 'i', ' ', '(', 'x', ')', 0 };
	const WideChar drawn[] = { '(', 0xFEE1, 0xFEFC, 0xFEB3, ')', '\n', 'h', 'i', ' ', '(', 'x', ')' };
	CHECK( equals( prepared( text ), drawn, 12 ) );
}

TEST(arabic_paragraph_wraps_before_it_is_turned_round)
{
	// "salam marhaba", three and five characters drawn: too wide for eight, so salam keeps the first line
	const WideChar text[] = { 0x0633, 0x0644, 0x0627, 0x0645, ' ', 0x0645, 0x0631, 0x062D, 0x0628, 0x0627, 0 };
	const WideChar wrapped[] = { 0xFEE1, 0xFEFC, 0xFEB3, '\n', 0xFE8E, 0xFE92, 0xFEA3, 0xFEAE, 0xFEE3, 0 };
	WideChar out[ 16 ];
	ArabicText::prepareWrapped( text, out, 16, 8.0f, UnitWidth() );
	CHECK( memcmp( out, wrapped, sizeof( wrapped ) ) == 0 );
	// with room for both it is one line, read from the right
	const WideChar whole[] = { 0xFE8E, 0xFE92, 0xFEA3, 0xFEAE, 0xFEE3, ' ', 0xFEE1, 0xFEFC, 0xFEB3, 0 };
	ArabicText::prepareWrapped( text, out, 16, 20.0f, UnitWidth() );
	CHECK( memcmp( out, whole, sizeof( whole ) ) == 0 );
}

TEST(arabic_lines_say_which_way_each_of_them_reads)
{
	// an English line naming "beh", "salam marhaba" broken in two, an English line: only the paragraph goes right
	const WideChar text[] = { 'a', 'b', ' ', 0x0628, '\n',
		0x0633, 0x0644, 0x0627, 0x0645, ' ', 0x0645, 0x0631, 0x062D, 0x0628, 0x0627, '\n', 'c', 0 };
	WideChar out[ 32 ];
	std::vector<bool> fromTheRight;
	ArabicText::prepareWrapped( text, out, 32, 8.0f, UnitWidth(), &fromTheRight );
	CHECK_EQ( fromTheRight.size(), (size_t)4 );
	CHECK( !fromTheRight[ 0 ] && fromTheRight[ 1 ] && fromTheRight[ 2 ] && !fromTheRight[ 3 ] );
	// a space that ends a full line still leaves one entry a line written
	const WideChar trailing[] = { 0x0628, 0x0628, 0x0628, ' ', '\n', 'c', 0 };
	fromTheRight.clear();
	ArabicText::prepareWrapped( trailing, out, 32, 4.0f, UnitWidth(), &fromTheRight );
	CHECK( out[ 3 ] == '\n' && out[ 4 ] == '\n' );
	CHECK_EQ( fromTheRight.size(), (size_t)3 );
	CHECK( !fromTheRight[ 2 ] );
}

TEST(arabic_leaves_leading_spaces_at_the_left_for_the_badges)
{
	const WideChar text[] = { ' ', ' ', '[', 'a', ']', ' ', 0x0633, 0x0644, 0x0627, 0x0645, 0 };
	const WideChar drawn[] = { ' ', ' ', 0xFEE1, 0xFEFC, 0xFEB3, ' ', '[', 'a', ']' };
	CHECK( equals( prepared( text ), drawn, 9 ) );
}

TEST(arabic_interface_reads_a_line_with_a_longer_latin_name_from_the_right)
{
	const WideChar text[] = { 'a', 'b', 'c', 'd', 'e', ' ', 0x0633, 0x0644, 0x0627, 0x0645, 0 };
	const WideChar inEnglish[] = { 'a', 'b', 'c', 'd', 'e', ' ', 0xFEE1, 0xFEFC, 0xFEB3 };
	CHECK( equals( prepared( text ), inEnglish, 9 ) );
	const WideChar inArabic[] = { 0xFEE1, 0xFEFC, 0xFEB3, ' ', 'a', 'b', 'c', 'd', 'e' };
	ArabicText::interfaceReadsRightToLeft() = true;
	const std::vector<WideChar> drawn = prepared( text );
	ArabicText::interfaceReadsRightToLeft() = false;
	CHECK( equals( drawn, inArabic, 9 ) );
}

TEST(arabic_keeps_a_sign_on_its_number)
{
	const WideChar minus[] = { 0x0633, 0x0644, 0x0627, 0x0645, ' ', '-', '5', 0 };
	const WideChar minusDrawn[] = { '-', '5', ' ', 0xFEE1, 0xFEFC, 0xFEB3 };
	CHECK( equals( prepared( minus ), minusDrawn, 6 ) );
	const WideChar percent[] = { 0x0633, 0x0644, 0x0627, 0x0645, ' ', '5', '5', '%', 0 };
	const WideChar percentDrawn[] = { '5', '5', '%', ' ', 0xFEE1, 0xFEFC, 0xFEB3 };
	CHECK( equals( prepared( percent ), percentDrawn, 7 ) );
	// a dash between two words is no sign: it stays between them
	const WideChar dash[] = { 0x0628, ' ', '-', ' ', '5', 0 };
	const WideChar dashDrawn[] = { '5', ' ', '-', ' ', 0xFE8F };
	CHECK( equals( prepared( dash ), dashDrawn, 5 ) );
}

TEST(arabic_joins_through_a_vowel_mark)
{
	// beh, fatha, beh: the mark does not break the join, and is not drawn
	const WideChar text[] = { 0x0628, 0x064E, 0x0628 };
	WideChar shaped[ 3 ];
	CHECK_EQ( ArabicText::shapeLine( text, 3, shaped ), 2 );
	CHECK_EQ( (int)shaped[ 0 ], 0xFE91 );
	CHECK_EQ( (int)shaped[ 1 ], 0xFE90 );
	// nor does it come between a lam and its alef
	const WideChar lamAlef[] = { 0x0644, 0x064E, 0x0627 };
	CHECK_EQ( ArabicText::shapeLine( lamAlef, 3, shaped ), 1 );
	CHECK_EQ( (int)shaped[ 0 ], 0xFEFB );
	// a line of marks alone draws nothing
	const WideChar marks[] = { 0x064E, 0x0651, 0 };
	CHECK( prepared( marks ).empty() );
}

TEST(arabic_leaves_text_without_it_untouched)
{
	const WideChar text[] = { 'G', 0x00FC, 'n', 'e', 0x015F, 0 };
	CHECK( !ArabicText::needsPreparing( text ) );
	CHECK( equals( prepared( text ), text, 5 ) );
}

TEST(arabic_hamza_and_persian_letters)
{
	// a lone hamza never joins; Persian peh, gaf and yeh take Forms-A: initial peh, medial gaf, final yeh
	const WideChar hamza[] = { 0x0628, 0x0621, 0x0628, 0 };
	const WideChar hamzaDrawn[] = { 0xFE8F, 0xFE80, 0xFE8F };
	CHECK( equals( prepared( hamza ), hamzaDrawn, 3 ) );
	const WideChar persian[] = { 0x067E, 0x06AF, 0x06CC, 0 };
	const WideChar persianDrawn[] = { 0xFBFD, 0xFB95, 0xFB58 };
	CHECK( equals( prepared( persian ), persianDrawn, 3 ) );
}

TEST(arabic_persian_zwnj_breaks_joining_without_emitting_glyph)
{
	// meem, yeh, ZWNJ, teh, waw: initial meem, final yeh, initial teh, final waw; ZWNJ is not drawn
	const WideChar text[] = { 0x0645, 0x06CC, 0x200C, 0x062A, 0x0648, 0 };
	const WideChar drawn[] = { 0xFEEE, 0xFE97, 0xFBFD, 0xFEE3 };
	CHECK( equals( prepared( text ), drawn, 4 ) );
	WideChar shaped[ 5 ];
	CHECK_EQ( ArabicText::shapeLine( text, 5, shaped ), 4 );
	CHECK_EQ( (int)shaped[ 0 ], 0xFEE3 );
	CHECK_EQ( (int)shaped[ 1 ], 0xFBFD );
	CHECK_EQ( (int)shaped[ 2 ], 0xFE97 );
	CHECK_EQ( (int)shaped[ 3 ], 0xFEEE );
}

TEST(arabic_mirrors_persian_guillemets)
{
	const WideChar text[] = { 0x00AB, 0x0633, 0x0644, 0x0627, 0x0645, 0x00BB, 0 };
	const WideChar drawn[] = { 0x00AB, 0xFEE1, 0xFEFC, 0xFEB3, 0x00BB };
	CHECK( equals( prepared( text ), drawn, 5 ) );
}
