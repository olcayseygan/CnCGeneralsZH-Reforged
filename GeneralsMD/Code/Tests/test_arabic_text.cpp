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

TEST(arabic_joins_through_a_vowel_mark)
{
	// beh, fatha, beh: the mark does not break the join
	const WideChar text[] = { 0x0628, 0x064E, 0x0628 };
	WideChar shaped[ 3 ];
	CHECK_EQ( ArabicText::shapeLine( text, 3, shaped ), 3 );
	CHECK_EQ( (int)shaped[ 0 ], 0xFE91 );
	CHECK_EQ( (int)shaped[ 1 ], 0x064E );
	CHECK_EQ( (int)shaped[ 2 ], 0xFE90 );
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
