// The phone's main menu board at 1920x1080, 2560x1080, 1440x1080 and 1280x720.  Included into
// test_gameengine.cpp.

#include "GameClient/MainMenuLayout.h"

static void mainMenuCheckRect( const MainMenuLayout::Rect &r, Int left, Int top, Int right, Int bottom )
{
	CHECK_EQ( r.left, left );
	CHECK_EQ( r.top, top );
	CHECK_EQ( r.right, right );
	CHECK_EQ( r.bottom, bottom );
}

TEST( main_menu_board_keeps_its_size_off_the_right_edge )
{
	using namespace MainMenuLayout;
	const Rect box = rect( 1336, 28, 1888, 656 );
	mainMenuCheckRect( onScreen( box, 1920, 1080 ), 1336, 28, 1888, 656 );
	// 21:9 and 4:3 keep a box 32 off the right edge at 1080's size; 720 is two thirds of 1080
	mainMenuCheckRect( onScreen( box, 2560, 1080 ), 1976, 28, 2528, 656 );
	mainMenuCheckRect( onScreen( box, 1440, 1080 ), 856, 28, 1408, 656 );
	mainMenuCheckRect( onScreen( box, 1280, 720 ), 891, 19, 1259, 437 );
	CHECK_EQ( length( 14.0f, 720 ), 9 );
	CHECK_EQ( length( 0.4f, 720 ), 1 );
}
